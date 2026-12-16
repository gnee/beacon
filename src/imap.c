#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include "imap.h"

#include <Eina.h>
#include <stdlib.h>
#include <errno.h>
#include <stdint.h>
#include <string.h>

enum { ST_NORMAL = 0, ST_LITERAL, ST_LITERAL_TAIL };

struct Eflmail_Imap_Parser
{
   char *buf;
   size_t cap;
   size_t used;
   size_t max_buffer;
   int overflowed;
   int state;
   size_t literal_need;
   Eflmail_Imap_Response pending; /* response under assembly (literal) */
   Eina_List *queue;
   size_t queue_bytes;
};

static void *
xmalloc(size_t n)
{
   void *r = malloc(n);
   if (!r) abort();
   return r;
}

static char *
xstrdup(const char *s)
{
   char *r = strdup(s ? s : "");
   if (!r) abort();
   return r;
}

static char *
dup_range(const char *s, size_t n)
{
   char *r = xmalloc(n + 1);
   memcpy(r, s, n);
   r[n] = '\0';
   return r;
}

static void
consume(Eflmail_Imap_Parser *p, size_t n)
{
   memmove(p->buf, p->buf + n, p->used - n);
   p->used -= n;
}

static void
queue_pending(Eflmail_Imap_Parser *p)
{
   size_t bytes = sizeof p->pending +
      (p->pending.tag ? strlen(p->pending.tag) : 0) +
      (p->pending.name ? strlen(p->pending.name) : 0) +
      (p->pending.rest ? strlen(p->pending.rest) : 0) + p->pending.literal_len;
   if (bytes > p->max_buffer * 2 || p->queue_bytes > p->max_buffer * 2 - bytes)
   {
      p->overflowed = 1;
      eflmail_imap_response_free(&p->pending);
      return;
   }
   p->queue_bytes += bytes;
   Eflmail_Imap_Response *r = xmalloc(sizeof *r);
   *r = p->pending;
   p->queue = eina_list_append(p->queue, r);
   memset(&p->pending, 0, sizeof p->pending);
}

/* Parse the fields after "* " or "TAG ": optional response number,
   then a name token, then the remainder. */
static void
parse_fields(Eflmail_Imap_Response *r, const char *body)
{
   char *sp;

   r->number = -1;
   if (body[0] >= '0' && body[0] <= '9')
   {
      char *e;
      long n = strtol(body, &e, 10);
      if (e != body && (*e == ' ' || *e == '\0'))
      {
         r->number = n;
         body = (*e == ' ') ? e + 1 : e;
      }
   }

   sp = strchr(body, ' ');
   if (sp)
   {
      r->name = dup_range(body, (size_t)(sp - body));
      r->rest = xstrdup(sp + 1);
   }
   else
      r->name = xstrdup(body);
}

/* If *rest ends with "{<digits>}", truncate it there and return the
   literal length; otherwise return 0. */
static int
detect_literal(char **rest, size_t *length)
{
   char *b = strrchr(*rest, '{');
   char *p;
   unsigned long long n;

   if (!b || !b[1]) return 0;
   for (p = b + 1; *p && *p != '}'; p++)
      if (*p < '0' || *p > '9') return 0;
   if (p == b + 1 || *p != '}' || p[1] != '\0') return 0; /* must end with "}" */
   errno = 0;
   n = strtoull(b + 1, NULL, 10);
   if (errno == ERANGE || n > SIZE_MAX) return -1;
   *length = (size_t)n;
   char *old = *rest;
   *rest = dup_range(old, (size_t)(b - old));
   free(old);
   return 1;
}

/* Parse one complete CRLF-terminated line into the pending response.
   Returns 0 when the response is queued immediately or when a literal
   must be collected next (state changed). */
static void
parse_line(Eflmail_Imap_Parser *p, const char *line)
{
   Eflmail_Imap_Response *r = &p->pending;
   size_t n;

   memset(r, 0, sizeof *r);

   if (line[0] == '+' && (line[1] == ' ' || line[1] == 0))
   {
      r->kind = EFLMAIL_IMAP_CONT;
      r->number = -1;
      r->rest = xstrdup(line + (line[1] ? 2 : 1));
      queue_pending(p);
      return;
   }

   if (line[0] == '*' && (line[1] == ' ' || line[1] == '\0'))
   {
      r->kind = EFLMAIL_IMAP_UNTAGGED;
      parse_fields(r, line[1] == ' ' ? line + 2 : line + 1);
   }
   else if (line[0] != '*' && line[0] != '+' && strchr(line, ' '))
   {
      char *sp = strchr(line, ' ');
      r->kind = EFLMAIL_IMAP_TAGGED;
      r->tag = dup_range(line, (size_t)(sp - line));
      parse_fields(r, sp + 1);
   }
   else
   {
      r->kind = EFLMAIL_IMAP_MALFORMED;
      r->number = -1;
      r->rest = xstrdup(line);
      queue_pending(p);
      return;
   }

   int literal = r->rest ? detect_literal(&r->rest, &n) : 0;
   if (literal < 0 || (literal && n > p->max_buffer))
   {
      p->overflowed = 1;
      return;
   }
   if (literal)
   {
      r->literal_len = n;
      p->literal_need = n;
      p->state = ST_LITERAL;
      return; /* queued once the literal and its tail arrive */
   }
   queue_pending(p);
}

/* Drain complete responses out of the buffer. Returns 0 on success or
   -1 when the bounded buffer overflowed on a partial line. */
static int
process(Eflmail_Imap_Parser *p)
{
   for (;;)
   {
      if (p->overflowed) return -1;
      /* Literal bytes are counted, never scanned for line delimiters. */
      if (p->state == ST_LITERAL)
      {
         if (p->used < p->literal_need) return 0;
         p->pending.literal = dup_range(p->buf, p->literal_need);
         consume(p, p->literal_need);
         p->literal_need = 0;
         p->state = ST_LITERAL_TAIL;
      }
      size_t i, eol = (size_t)-1;

      for (i = 0; i + 1 < p->used; i++)
         if (p->buf[i] == '\r' && p->buf[i + 1] == '\n') { eol = i; break; }

      if (eol == (size_t)-1)
      {
         if (p->used > p->max_buffer)
         {
            p->overflowed = 1;
            return -1;
         }
         return 0;
      }

      if (eol > p->max_buffer ||
          (p->state == ST_LITERAL_TAIL &&
           eol > p->max_buffer - p->pending.literal_len))
      { p->overflowed = 1; return -1; }
      if (p->state == ST_NORMAL)
      {
         char *line = dup_range(p->buf, eol);
         consume(p, eol + 2);
         parse_line(p, line);
         free(line);
      }
      else /* ST_LITERAL_TAIL: bytes after the literal up to CRLF */
      {
         char *tail = dup_range(p->buf, eol);
         consume(p, eol + 2);
         if (p->pending.rest)
         {
            size_t a = strlen(p->pending.rest), b = strlen(tail);
            char *j = xmalloc(a + b + 1);
            memcpy(j, p->pending.rest, a);
            memcpy(j + a, tail, b);
            j[a + b] = '\0';
            free(p->pending.rest);
            p->pending.rest = j;
            free(tail);
         }
         else
            p->pending.rest = tail; /* ownership transferred */
         queue_pending(p);
         p->state = ST_NORMAL;
      }
   }
}

Eflmail_Imap_Parser *
eflmail_imap_parser_new(size_t max_buffer)
{
   Eflmail_Imap_Parser *p = calloc(1, sizeof *p);
   if (!p) abort();
   p->max_buffer = max_buffer ? max_buffer : 4096;
   if (p->max_buffer > (64 * 1024 * 1024 + 65536)) p->max_buffer = (64 * 1024 * 1024 + 65536);
   return p;
}

int
eflmail_imap_parser_feed(Eflmail_Imap_Parser *p, const char *data, size_t len)
{
   if (p->overflowed) return -1;
   /* Append bounded slices, process before allocating more. A single huge
    * feed must not allocate an unbounded buffer before detecting overflow. */
   while (len)
   {
      size_t room = p->max_buffer + 2 - p->used;
      size_t take = len < room ? len : room;
      if (!take) { p->overflowed = 1; return -1; }
      if (p->used + take > p->cap)
      {
         size_t needed=p->used+take;
         size_t capacity=p->cap ? p->cap : 4096;
         while (capacity<needed && capacity<(p->max_buffer+2)/2) capacity*=2;
         if (capacity<needed) capacity=needed;
         if (capacity>p->max_buffer+2) capacity=p->max_buffer+2;
         p->cap = capacity;
         char *nb = realloc(p->buf, p->cap);
         if (!nb) abort();
         p->buf = nb;
      }
      memcpy(p->buf + p->used, data, take);
      p->used += take;
      data += take;
      len -= take;
      if (process(p) < 0) return -1;
   }
   return 0;
}

int
eflmail_imap_parser_next(Eflmail_Imap_Parser *p, Eflmail_Imap_Response *out)
{
   Eina_List *first = p->queue;
   Eflmail_Imap_Response *r;

   if (!first) return 0;
   r = eina_list_data_get(first);
   p->queue = eina_list_remove_list(p->queue, first);
   p->queue_bytes -= sizeof *r + (r->tag ? strlen(r->tag) : 0) +
      (r->name ? strlen(r->name) : 0) + (r->rest ? strlen(r->rest) : 0) +
      r->literal_len;
   *out = *r;
   free(r);
   return 1;
}

void
eflmail_imap_response_free(Eflmail_Imap_Response *r)
{
   if (!r) return;
   free(r->tag);
   free(r->name);
   free(r->rest);
   free(r->literal);
   memset(r, 0, sizeof *r);
}

void
eflmail_imap_parser_free(Eflmail_Imap_Parser *p)
{
   Eflmail_Imap_Response *r;

   if (!p) return;
   free(p->buf);
   while (p->queue)
   {
      r = eina_list_data_get(p->queue);
      p->queue = eina_list_remove_list(p->queue, p->queue);
      eflmail_imap_response_free(r);
      free(r);
   }
   eflmail_imap_response_free(&p->pending);
   eina_list_free(p->queue);
   free(p);
}
/* Display only: keep the original name for protocol commands and cache keys. */
static int mailbox_digit(unsigned char c)
{
   if (c>='A' && c<='Z') return c-'A';
   if (c>='a' && c<='z') return c-'a'+26;
   if (c>='0' && c<='9') return c-'0'+52;
   return c=='+' ? 62 : c==',' ? 63 : -1;
}
static void mailbox_utf8(char *out,size_t *used,uint32_t cp)
{
   if (cp<0x80) out[(*used)++]=(char)cp;
   else if (cp<0x800) { out[(*used)++]=(char)(0xc0|(cp>>6));out[(*used)++]=(char)(0x80|(cp&63)); }
   else if (cp<0x10000) { out[(*used)++]=(char)(0xe0|(cp>>12));out[(*used)++]=(char)(0x80|((cp>>6)&63));out[(*used)++]=(char)(0x80|(cp&63)); }
   else { out[(*used)++]=(char)(0xf0|(cp>>18));out[(*used)++]=(char)(0x80|((cp>>12)&63));out[(*used)++]=(char)(0x80|((cp>>6)&63));out[(*used)++]=(char)(0x80|(cp&63)); }
}
char *eflmail_imap_mailbox_label(const char *name)
{
   if (!name) return NULL;
   size_t length=strlen(name),used=0;
   if (length>(SIZE_MAX-1)/2) return NULL;
   char *out=malloc(length*2+1);if (!out) return NULL;
   for (size_t i=0;i<length;) {
      if (name[i]!='&') { out[used++]=name[i++];continue; }
      i++;
      if (name[i]=='-') { out[used++]='&';i++;continue; }
      unsigned acc=0,bits=0;int first=-1;uint32_t high=0;size_t start=i;
      for (;i<length && name[i]!='-';i++) {
         int digit=mailbox_digit((unsigned char)name[i]);if (digit<0) goto invalid;
         acc=(acc<<6)|(unsigned)digit;bits+=6;
         if (bits<8) continue;
         bits-=8;unsigned byte=(acc>>bits)&255;acc&=(1u<<bits)-1;
         if (first<0) { first=(int)byte;continue; }
         uint32_t cp=((unsigned)first<<8)|byte;first=-1;
         if (high) {
            if (cp<0xdc00 || cp>0xdfff) goto invalid;
            cp=0x10000+((high-0xd800)<<10)+(cp-0xdc00);high=0;
         } else if (cp>=0xd800 && cp<=0xdbff) { high=cp;continue; }
         else if (cp>=0xdc00 && cp<=0xdfff) goto invalid;
         /* No embedded NUL, line controls, or encoded printable ASCII. */
         if (cp<0x80) goto invalid;
         mailbox_utf8(out,&used,cp);
      }
      if (i==length || i==start || first>=0 || high || bits>=6 || acc) goto invalid;
      i++;
   }
   out[used]=0;return out;
invalid:
   free(out);return strdup(name);
}
