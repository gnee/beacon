#include "message.h"
#include <ctype.h>
#include <errno.h>
#include <iconv.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static int hex(unsigned char c)
{
   if (c >= '0' && c <= '9') return c - '0';
   if (c >= 'A' && c <= 'F') return c - 'A' + 10;
   if (c >= 'a' && c <= 'f') return c - 'a' + 10;
   return -1;
}

static int b64(unsigned char c)
{
   const char *table = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
   const char *p = c ? strchr(table, c) : NULL;
   return p ? (int)(p - table) : -1;
}

static char *
transfer(const char *raw, size_t length, const char *encoding, int header, size_t *outlen)
{
   char *out = malloc(length + 1);
   size_t n = 0;
   if (!out) return NULL;
   if (!strcasecmp(encoding, "base64") || !strcasecmp(encoding, "B"))
   {
      int group[4], used = 0, finished = 0;
      for (size_t i = 0; i < length; i++)
      {
         unsigned char c = raw[i];
         if (isspace(c)) continue;
         if (finished || (c != '=' && b64(c) < 0)) goto bad;
         group[used++] = c == '=' ? -1 : b64(c);
         if (used == 4)
         {
            if (group[0] < 0 || group[1] < 0 ||
                (group[2] < 0 && group[3] >= 0)) goto bad;
            out[n++] = (group[0] << 2) | (group[1] >> 4);
            if (group[2] >= 0) out[n++] = (group[1] << 4) | (group[2] >> 2);
            if (group[3] >= 0) out[n++] = (group[2] << 6) | group[3];
            finished = group[2] < 0 || group[3] < 0;
            if ((group[2] < 0 && (group[1] & 15)) ||
                (group[3] < 0 && group[2] >= 0 && (group[2] & 3))) goto bad;
            used = 0;
         }
      }
      if (used) goto bad;
   }
   else if (!strcasecmp(encoding, "quoted-printable") || !strcasecmp(encoding, "Q"))
   {
      for (size_t i = 0; i < length; i++)
      {
         if (raw[i] == '=')
         {
            if (!header && i + 2 < length && raw[i+1] == '\r' && raw[i+2] == '\n') { i += 2; continue; }
            if (!header && i + 1 < length && raw[i+1] == '\n') { i++; continue; }
            if (i + 2 >= length || hex(raw[i+1]) < 0 || hex(raw[i+2]) < 0) goto bad;
            out[n++] = (hex(raw[i+1]) << 4) | hex(raw[i+2]);
            i += 2;
         }
         else out[n++] = header && raw[i] == '_' ? ' ' : raw[i];
      }
   }
   else if (!strcasecmp(encoding, "7bit") || !strcasecmp(encoding, "8bit") || !strcasecmp(encoding, "binary") || !*encoding)
   {
      memcpy(out, raw, length);
      n = length;
   }
   else goto bad;
   out[n] = 0;
   *outlen = n;
   return out;
bad:
   free(out);
   return NULL;
}

static char *
utf8(const char *raw, size_t length, const char *charset)
{
   if (!*charset || strlen(charset)>63 || strstr(charset,"//")) return NULL;
   if (memchr(raw, 0, length)) return NULL;
   iconv_t cd = iconv_open("UTF-8", charset);
   if (cd == (iconv_t)-1) return NULL;
   size_t capacity = length * 4 + 1, remaining = capacity - 1, input = length;
   char *out = malloc(capacity), *p = out, *in = (char *)raw;
   if (!out) { iconv_close(cd); return NULL; }
   if (iconv(cd, &in, &input, &p, &remaining) == (size_t)-1)
   { free(out); iconv_close(cd); return NULL; }
   iconv_close(cd);
   *p = 0;
   /* Keep tabs/newlines; replace other controls in display text. */
   char *d = out;
   for (char *s = out; *s; s++)
   {
      if (*s == '\r' && s[1] == '\n') continue;
      unsigned char c = *s;
      *d++ = (c < 32 && c != '\n' && c != '\t') || c == 127 ? '?' : *s;
   }
   *d = 0;
   return out;
}

char *
eflmail_header_decode(const char *value)
{
   size_t length = strlen(value);
   if (length > 16384) return strdup("(oversized header)");
   char *out = calloc(length * 4 + 1, 1);
   size_t used = 0;
   const char *p = value;
   int previous_encoded = 0;
   if (!out) return NULL;
   while (*p)
   {
      const char *start = strstr(p, "=?");
      if (!start) { strcpy(out + used, p); break; }
      const char *q = strchr(start + 2, '?');
      const char *end = q && q[1] && q[2] == '?' ? strstr(q + 3, "?=") : NULL;
      if (!end || (size_t)(q - start - 2) > 40)
      { strcpy(out + used, p); break; }
      char charset[41];
      memcpy(charset, start + 2, q - start - 2);
      charset[q - start - 2] = 0;
      char encoding[] = {q[1], 0};
      size_t decoded_length;
      char *decoded = transfer(q + 3, end - q - 3, encoding, 1, &decoded_length);
      char *text = decoded ? utf8(decoded, decoded_length, charset) : NULL;
      free(decoded);
      if (!text) { free(out); return strdup("(unsupported encoded header)"); }
      int only_space = 1;
      for (const char *s = p; s < start; s++) if (!isspace((unsigned char)*s)) only_space = 0;
      if (!previous_encoded || !only_space)
      { memcpy(out + used, p, start - p); used += start - p; }
      size_t n = strlen(text);
      memcpy(out + used, text, n);
      used += n;
      free(text);
      p = end + 2;
      previous_encoded = 1;
   }
   /* Header metadata is displayed/stored as a single line. Horizontal tabs
    * are legal header whitespace, but cannot enter the strict metadata store;
    * decoded controls must not inject lines into widgets either. Body text
    * normalization remains separate and keeps its tabs/newlines. */
   for (unsigned char *s=(unsigned char *)out;*s;s++)
      if (*s<32 || *s==127) *s=' ';
   return out;
}

#include "mime.inc"

char *
eflmail_message_decode(const char *raw, size_t length, char **error)
{
   Eflmail_Content *content=eflmail_message_parse(raw,length,error);
   if (!content) return NULL;
   char *text=strdup(content->text ? content->text : content->html ?
      "HTML message: use View HTML to display formatting." : "Message contains attachments only.");
   eflmail_content_unref(content);
   return text;
}
