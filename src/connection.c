/* Ecore_Con-based IMAP session: non-blocking connect, TLS verification and
 * a greeting-driven state machine (GREETING -> LOGIN -> LIST). */

#ifndef _GNU_SOURCE
# define _GNU_SOURCE
#endif

#include "connection.h"
#include "imap.h"
#include "message.h"

#include <Elementary.h>
#include <Ecore_Con.h>
#include <openssl/ssl.h>
#include <openssl/err.h>
#include <openssl/x509v3.h>
#include <arpa/inet.h>
#include <stdarg.h>
#include <strings.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef enum
{
   ST_CONNECTING = 0, /* waiting for ECORE_CON_EVENT_SERVER_ADD           */
   ST_GREETING,       /* connected, waiting for the server greeting       */
   ST_TOKEN_WAIT,
   ST_LOGIN_SENT,     /* LOGIN sent, waiting for the tagged response      */
   ST_LIST_SENT,      /* LIST sent, collecting folder names               */
   ST_CAPABILITY_SENT,
   ST_READY,
   ST_SELECT_SENT,
   ST_FETCH_SENT,
   ST_BODY_SENT,
   ST_DECODING,
   ST_IDLE_START,
   ST_IDLE_ACTIVE,
   ST_IDLE_STOP,
   ST_POLL_SENT,
   ST_ACTION_SELECT, ST_ACTION_FETCH, ST_ACTION_STORE, ST_ACTION_VERIFY,
   ST_ACTION_DEST_SELECT, ST_ACTION_DEST_SEARCH, ST_ACTION_DEST_FETCH, ST_ACTION_RESTORE,
   ST_FAILED
} Eflmail_Connection_State;

typedef struct
{
   unsigned long uid;
   char *body, *error;
   Eflmail_Content *content;
} Body_Cache;

typedef struct
{
   Eflmail_Connection *conn; /* accessed only by the main loop */
   Ecore_Thread *thread;
   char *raw, *body, *error;
   Eflmail_Content *content;
   size_t length;
} Decode_Job;

struct _Eflmail_Connection
{
   char *host;
   int port;
   int use_tls;
   char *user;
   char *password;
   void (*token_needed)(void *); void *token_data; int oauth_rejected;
   Eflmail_Connection_Cbs cbs;

   Eflmail_Connection_State state;
   Eflmail_Imap_Parser *parser;
   Ecore_Con_Server *svr;
   SSL_CTX *tls_context; SSL *tls;
   Eina_List *folders; /* collected char* folder names */
   unsigned folder_roles[1024];
   Ecore_Event_Handler *handlers[4]; /* removed on free, else dangling */
   int n_handlers;
   Ecore_Timer *timeout;
   double timeout_seconds;
   char *ca_file;
   int login_reported;
   int supports_idle,supports_gmail;
   unsigned long exists;
   uint32_t uidvalidity;
   int history_enabled,history_wait,history_queued,history_first,history_new_mail;
   uint64_t history_serial,queued_body_serial; int queued_body_raw;
   unsigned long history_start,history_end,history_total;
   uint64_t history_upper_uid; uint32_t history_uids[50];
   Eflmail_Message messages[50];
   int message_count;
   unsigned long body_uid,large_uid;
   int body_raw_reported;
   char *body_raw, *body_error;
   size_t body_length;
   Decode_Job *decode;
   Eflmail_Content *content; unsigned long content_uid;
   Body_Cache cache[8];
   unsigned int cache_next;
   char *mailbox, *queued_mailbox;
   unsigned long queued_uid;
   Ecore_Timer *monitor, *reconnect;
   double idle_seconds, poll_seconds, reconnect_seconds;
   int ever_ready, retries, refresh_needed, retry_initial;
   int action_pending,action_cancel,action_seen,action_store_sent,action_found,action_observed;
   int action_writable,action_permanent,action_select_invalid;
   uint32_t action_uid,action_validity,action_selected_validity;
   uint64_t action_serial;
   Eflmail_Action_Result action_result;
   int action_kind,action_dest_matches;
   char action_gmid[21]; char *action_target,*action_destination;
   Eina_List *action_labels;
   uint32_t action_dest_validity,action_dest_uid,action_dest_flags;
   int action_reconcile,verify_kind; uint32_t verify_uid;
   char verify_gmid[21]; char *verify_target,*verify_destination; Eina_List *verify_labels;
};

static int fetch_body(Eflmail_Connection *,unsigned long,int);
static void schedule_monitor(Eflmail_Connection *conn);
static void transient_fail(Eflmail_Connection *conn, const char *error);
static void stop_idle(Eflmail_Connection *conn);
static void clear_messages(Eflmail_Connection *conn);
static void clear_cache(Eflmail_Connection *conn);
static void run_queued(Eflmail_Connection *);
static void action_report(Eflmail_Connection *,Eflmail_Action_Result);
static void action_begin(Eflmail_Connection *);
static int action_response(Eflmail_Connection *,Eflmail_Imap_Response *);
static const char *label_attribute(const char *,const char *);

static void
set_status(Eflmail_Connection *conn, const char *text)
{
   if (conn->cbs.on_status)
      conn->cbs.on_status(conn->cbs.user_data, text);
}

static void
cancel_timeout(Eflmail_Connection *conn)
{
   if (conn->timeout) ecore_timer_del(conn->timeout);
   conn->timeout = NULL;
}

static void
fail(Eflmail_Connection *conn, const char *error)
{
   if (conn->state == ST_FAILED) return;
   int body_pending = conn->state == ST_BODY_SENT || conn->state == ST_DECODING;
   conn->state = ST_FAILED;
   if (conn->action_pending) action_report(conn,conn->action_store_sent ? EFLMAIL_ACTION_UNCERTAIN : EFLMAIL_ACTION_FAILED);
   if (conn->monitor) ecore_timer_del(conn->monitor);
   conn->monitor = NULL;
   cancel_timeout(conn);
   if (conn->decode)
   {
      conn->decode->conn = NULL;
      ecore_thread_cancel(conn->decode->thread);
      conn->decode = NULL;
   }
   set_status(conn, error);
   if (!conn->login_reported && conn->cbs.on_login)
      conn->cbs.on_login(conn->cbs.user_data, 0, error);
   conn->login_reported = 1;
   if (conn->svr) ecore_con_server_del(conn->svr);
   conn->svr = NULL;
   if (body_pending && conn->cbs.on_body)
      conn->cbs.on_body(conn->cbs.user_data, conn->body_uid, NULL, error);
}

static Eina_Bool
on_timeout(void *data)
{
   Eflmail_Connection *conn = data;
   conn->timeout = NULL;
   transient_fail(conn, "IMAP operation timed out");
   return ECORE_CALLBACK_CANCEL;
}

static void
arm_timeout(Eflmail_Connection *conn)
{
   cancel_timeout(conn);
   if (conn->state == ST_FAILED) return;
   conn->timeout = ecore_timer_add(conn->timeout_seconds, on_timeout, conn);
}

/* IMAP quoted strings reject control characters and escape quote/backslash.
 * Do not interpolate credentials or mailbox names directly into commands. */
static char *
quote(const char *text)
{
   size_t n = strlen(text);
   if (n > 8192) return NULL;
   char *out = malloc(2 * n + 3), *p = out;
   if (!out) return NULL;
   *p++ = '"';
   for (; *text; text++)
   {
      unsigned char c = (unsigned char)*text;
      if (c < 32 || c == 127) { free(out); return NULL; }
      if (c == '"' || c == '\\') *p++ = '\\';
      *p++ = c;
   }
   *p++ = '"';
   *p = 0;
   return out;
}

static void imap_plain_receive(Eflmail_Connection *,const void *,int);
#include "imap_tls.inc"

static void
send_line(Eflmail_Connection *conn, const char *fmt, ...)
{
   char *buf = NULL;
   va_list ap;
   va_start(ap, fmt);
   int len = vasprintf(&buf, fmt, ap);
   va_end(ap);
   if (len < 0 || !conn->svr ||
       (conn->use_tls ? imap_tls_send(conn,buf,len) : ecore_con_server_send(conn->svr,buf,len)) != len)
      fail(conn, "Could not queue IMAP command");
   if (buf && len>0) explicit_bzero(buf,(size_t)len);
   free(buf);
}

static void
list_folders(Eflmail_Connection *conn)
{
   conn->state = ST_LIST_SENT;
   send_line(conn, "A002 LIST \"\" \"*\"\r\n");
   arm_timeout(conn);
}

static void
authenticated(Eflmail_Connection *conn)
{
   conn->state = ST_CAPABILITY_SENT;
   conn->login_reported = 1;
   if (conn->cbs.on_login) conn->cbs.on_login(conn->cbs.user_data, 1, NULL);
   send_line(conn, "A006 CAPABILITY\r\n");
   arm_timeout(conn);
}

/* Extract the folder name from a LIST response body such as
 * `(\HasNoChildren) "/" INBOX` or `(\HasNoChildren) "/" "Work Projects"`.
 * The name follows the quoted hierarchy delimiter. Caller frees. */
static char *
read_string(const char **cursor)
{
   const char *s = *cursor;
   while (*s == ' ') s++;
   char *out = malloc(strlen(s) + 1), *p = out;
   if (!out) return NULL;
   if (*s == '"')
   {
      s++;
      while (*s && *s != '"')
      {
         if (*s == '\\') { s++; if (!*s) break; }
         *p++ = *s++;
      }
      if (*s != '"') { free(out); return NULL; }
      s++;
   }
   else
      while (*s && *s != ' ') *p++ = *s++;
   *p = 0;
   *cursor = s;
   return out;
}

static char *
extract_folder_name(Eflmail_Imap_Response *r)
{
   if (!r->rest || r->rest[0] != '(') return NULL;
   const char *s = strchr(r->rest, ')');
   if (!s) return NULL;
   /* This flat list contains selectable mailboxes only. Namespace parents
    * flagged Noselect/NonExistent must never become EXAMINE targets. */
   for (const char *p=r->rest+1;p<s;) {
      while (p<s && *p==' ') p++;
      const char *flag=p; while (p<s && *p!=' ') p++;
      size_t n=(size_t)(p-flag);
      if ((n==9 && !strncasecmp(flag,"\\Noselect",n)) ||
          (n==12 && !strncasecmp(flag,"\\NonExistent",n))) return NULL;
   }
   s++;
   char *delimiter = read_string(&s);
   if (!delimiter) return NULL;
   free(delimiter);
   if (r->literal) return strndup(r->literal, r->literal_len);
   return read_string(&s);
}

static void
clear_messages(Eflmail_Connection *conn)
{
   for (int i = 0; i < conn->message_count; i++)
   {
      free(conn->messages[i].subject);
      free(conn->messages[i].from);
      free(conn->messages[i].date); free(conn->messages[i].provider_id);
   }
   conn->message_count = 0;
}

/* Unfold one bounded RFC 5322 header field; decoding follows in milestone 5. */
static char *
header_value(const char *headers, const char *field, const char *fallback)
{
   Eina_Strbuf *buf = eina_strbuf_new();
   int found = 0;
   size_t n = strlen(field);
   const char *p = headers;
   while (*p)
   {
      const char *e = strstr(p, "\r\n");
      if (!e) e = p + strlen(p);
      if (e == p) break;
      if (found && (*p == ' ' || *p == '\t'))
      {
         while (p < e && (*p == ' ' || *p == '\t')) p++;
         eina_strbuf_append_char(buf, ' ');
         eina_strbuf_append_length(buf, p, e - p);
      }
      else if (found) break;
      else if ((size_t)(e - p) > n && !strncasecmp(p, field, n) && p[n] == ':')
      {
         found = 1;
         p += n + 1;
         while (p < e && (*p == ' ' || *p == '\t')) p++;
         eina_strbuf_append_length(buf, p, e - p);
      }
      p = *e ? e + 2 : e;
   }
   char *value = eflmail_header_decode(found ? eina_strbuf_string_get(buf) : fallback);
   eina_strbuf_free(buf);
   return value;
}

static unsigned long
attribute_number(const char *rest, const char *name)
{
   const char *p = rest;
   size_t n = strlen(name);
   while (p && (p = strcasestr(p, name)))
   {
      if ((p == rest || p[-1] == '(' || p[-1] == ' ') && p[n] == ' ')
      {
         char *end;
         unsigned long value = strtoul(p + n + 1, &end, 10);
         if (end != p + n + 1 && (*end == ' ' || *end == ')')) return value;
      }
      p += n;
   }
   return 0;
}

static char *gmail_identifier(const char *rest)
{
   const char *p=strcasestr(rest,"X-GM-MSGID "); if (!p) return NULL;
   if (p!=rest && p[-1]!='(' && p[-1]!=' ') return NULL;
   p+=11; const char *end=p; while (*end>='0' && *end<='9') end++;
   size_t n=(size_t)(end-p);
   if (!n || n>20 || (n>1 && *p=='0') || (*end!=' ' && *end!=')') ||
       (n==20 && strncmp(p,"18446744073709551615",20)>0)) return NULL;
   return strndup(p,n);
}
static void send_headers(Eflmail_Connection *c,unsigned long first,unsigned long last)
{
   send_line(c,"A004 FETCH %lu:%lu (UID FLAGS RFC822.SIZE %sBODY.PEEK[HEADER.FIELDS (SUBJECT FROM DATE)])\r\n",
      first,last,c->supports_gmail ? "X-GM-MSGID " : "");
}

static void
run_queued(Eflmail_Connection *conn)
{
   if (conn->state != ST_READY) return;
   if (conn->action_pending) { action_begin(conn); return; }
   if (conn->queued_uid)
   {
      unsigned long uid = conn->queued_uid;
      int trusted=conn->queued_body_serial==conn->history_serial && conn->queued_body_serial!=0 ? (conn->queued_body_raw ? 2 : 1) : 0;
      conn->queued_uid=0; conn->queued_body_serial=0; conn->queued_body_raw=0;
      fetch_body(conn,uid,trusted);
   }
   else if (conn->queued_mailbox)
   {
      char *mailbox = conn->queued_mailbox;
      conn->queued_mailbox = NULL;
      eflmail_connection_select(conn, mailbox);
      free(mailbox);
   }
   else if (conn->history_queued) { conn->history_queued=0; eflmail_connection_history_next(conn); }
   else schedule_monitor(conn);
}

static Eina_Bool
monitor_tick(void *data)
{
   Eflmail_Connection *conn = data;
   conn->monitor = NULL;
   if (conn->state == ST_IDLE_ACTIVE) stop_idle(conn);
   else if (conn->state == ST_READY && conn->mailbox)
   {
      if (conn->refresh_needed) { eflmail_connection_select(conn,conn->mailbox);return ECORE_CALLBACK_CANCEL; }
      conn->state = conn->supports_idle ? ST_IDLE_START : ST_POLL_SENT;
      send_line(conn, conn->supports_idle ? "A008 IDLE\r\n" : "A007 NOOP\r\n");
      arm_timeout(conn);
   }
   return ECORE_CALLBACK_CANCEL;
}

static void
schedule_monitor(Eflmail_Connection *conn)
{
   if (conn->monitor) ecore_timer_del(conn->monitor);
   conn->monitor = NULL;
   if (conn->state == ST_READY && conn->mailbox && !conn->history_wait)
      conn->monitor = ecore_timer_add(conn->supports_idle ? 0.01 : conn->poll_seconds,
                                     monitor_tick, conn);
}

static void
stop_idle(Eflmail_Connection *conn)
{
   if (conn->state != ST_IDLE_ACTIVE) return;
   if (conn->monitor) ecore_timer_del(conn->monitor);
   conn->monitor = NULL;
   conn->state = ST_IDLE_STOP;
   send_line(conn, "DONE\r\n");
   arm_timeout(conn);
}

static void
mailbox_changed(Eflmail_Connection *conn)
{
   if (conn->cbs.on_mailbox_change)
      conn->cbs.on_mailbox_change(conn->cbs.user_data, conn->exists);
   conn->refresh_needed = 1;
   if (!conn->queued_mailbox && conn->mailbox)
      conn->queued_mailbox = strdup(conn->mailbox);
   stop_idle(conn);
   if (conn->history_enabled && conn->state==ST_READY) run_queued(conn);
}

static void
finish_messages(Eflmail_Connection *conn)
{
   conn->state = ST_READY;
   cancel_timeout(conn);
   set_status(conn, "Connected");
   if (conn->history_enabled && conn->uidvalidity && conn->cbs.on_history) {
      if (conn->refresh_needed) { clear_messages(conn); run_queued(conn); return; }
      conn->history_wait=1;
      Eflmail_History_Page page={.messages=conn->messages,.count=conn->message_count,
         .mailbox=conn->mailbox,.uidvalidity=conn->uidvalidity,.serial=conn->history_serial,
         .first_sequence=conn->history_start,.last_sequence=conn->history_end,.total=conn->history_total,
         .first=conn->history_first,.complete=conn->history_start<=1};
      conn->history_first=0; conn->cbs.on_history(conn->cbs.user_data,&page);
   } else if (conn->cbs.on_messages)
      conn->cbs.on_messages(conn->cbs.user_data, conn->messages, conn->message_count);
   run_queued(conn);
}

/* During a writable action the selected mailbox can temporarily differ from
 * the UI source. Defer external flags to a read-only refresh after restoration. */
static void flags_refresh_pending(Eflmail_Connection *conn)
{
   if (!conn->refresh_needed && conn->cbs.on_mailbox_change)
      conn->cbs.on_mailbox_change(conn->cbs.user_data,conn->exists);
   conn->refresh_needed=1;
}
static int external_seen(const char *text,int *seen)
{
   const char *p=label_attribute(text,"FLAGS");*seen=0;
   if (!p || strncasecmp(p,"FLAGS (",7)) return 0;
   p+=7;
   for (;;) {
      while (*p==' ' || *p=='\t') p++;
      if (*p==')') return 1;
      const char *start=p;
      while (*p && *p!=')' && *p!=' ' && *p!='\t') {
         if ((unsigned char)*p<32 || *p==127 || strchr("(\"{}%*]",*p)) return 0;
         p++;
      }
      if (p==start || !*p) return 0;
      if (p-start==5 && !strncasecmp(start,"\\Seen",5)) *seen=1;
   }
}

static int draft_flag(const char *attributes)
{
   const char *p=attributes ? strcasestr(attributes,"FLAGS (") : NULL;
   if (!p) return 0;
   p+=7;
   while (*p && *p!=')') {
      while (*p==' ' || *p=='\t') p++;
      const char *start=p; while (*p && *p!=')' && *p!=' ' && *p!='\t') p++;
      if (p-start==6 && !strncasecmp(start,"\\Draft",6)) return 1;
   }
   return 0;
}
#include "imap_actions.inc"

static void
clear_cache(Eflmail_Connection *conn)
{
   eflmail_content_unref(conn->content); conn->content=NULL; conn->large_uid=0;
   for (int i = 0; i < 8; i++)
   {
      free(conn->cache[i].body);
      free(conn->cache[i].error); eflmail_content_unref(conn->cache[i].content);
      memset(&conn->cache[i], 0, sizeof conn->cache[i]);
   }
}

static void
body_complete(Eflmail_Connection *conn, char *body, char *error)
{
   conn->state = ST_READY;
   conn->large_uid=0;
   cancel_timeout(conn);
   if (error && !conn->body_raw_reported && conn->cbs.on_raw_body) {
      conn->body_raw_reported=1;
      conn->cbs.on_raw_body(conn->cbs.user_data,conn->history_serial,conn->body_uid,NULL,0,error);
   }
   if (body && strlen(body)>1024*1024) clear_cache(conn);
   Body_Cache *entry = &conn->cache[conn->cache_next++ % 8];
   free(entry->body); free(entry->error); eflmail_content_unref(entry->content);
   *entry = (Body_Cache){.uid=conn->body_uid,.body=body,.error=error};
   if (conn->content && conn->content_uid==conn->body_uid) {
      size_t bytes=(conn->content->text ? strlen(conn->content->text) : 0)+(conn->content->html ? strlen(conn->content->html) : 0);
      for (size_t i=0;i<conn->content->count;i++) bytes+=conn->content->attachments[i].length;
      if (bytes<=1024*1024) entry->content=eflmail_content_ref(conn->content);
   }
   set_status(conn, "Connected");
   if (conn->cbs.on_body)
      conn->cbs.on_body(conn->cbs.user_data, entry->uid, entry->body, entry->error);
   run_queued(conn);
}

static void
decode_work(void *data, Ecore_Thread *thread)
{
   Decode_Job *job = data;
   (void)thread;
   job->content = eflmail_message_parse(job->raw, job->length, &job->error);
   if (job->content) job->body=strdup(job->content->text ? job->content->text : job->content->html ?
      "HTML message: use View HTML to display formatting." : "Message contains attachments only.");
}

static void
decode_done(void *data, Ecore_Thread *thread)
{
   Decode_Job *job = data;
   (void)thread;
   if (job->conn)
   {
      Eflmail_Connection *conn = job->conn;
      conn->decode = NULL;
      eflmail_content_unref(conn->content); conn->content=job->content; conn->content_uid=conn->body_uid; job->content=NULL;
      if (conn->cbs.on_content) conn->cbs.on_content(conn->cbs.user_data,conn->body_uid,conn->content);
      body_complete(conn, job->body, job->error);
      job->body = job->error = NULL;
   }
   eflmail_content_unref(job->content); free(job->raw); free(job->body); free(job->error); free(job);
}

static void
begin_decode(Eflmail_Connection *conn)
{
   cancel_timeout(conn);
   conn->body_raw_reported=1;
   const char *raw_error=conn->body_error ? conn->body_error : !conn->body_raw ? "Message body was not returned" : NULL;
   if (conn->cbs.on_raw_body)
      conn->cbs.on_raw_body(conn->cbs.user_data,conn->history_serial,conn->body_uid,
         raw_error ? NULL : conn->body_raw,raw_error ? 0 : conn->body_length,raw_error);
   if (conn->body_error || !conn->body_raw)
   {
      char *error = conn->body_error ? conn->body_error : strdup("Message body was not returned");
      conn->body_error = NULL;
      body_complete(conn, NULL, error);
      return;
   }
   Decode_Job *job = calloc(1, sizeof *job);
   if (!job) { fail(conn, "Out of memory"); return; }
   job->conn = conn;
   job->raw = conn->body_raw;
   job->length = conn->body_length;
   conn->body_raw = NULL;
   conn->decode = job;
   conn->state = ST_DECODING;
   set_status(conn, "Decoding message…");
   job->thread = ecore_thread_run(decode_work, decode_done, decode_done, job);
   if (!job->thread)
   {
      conn->decode = NULL;
      free(job->raw); free(job);
      fail(conn, "Could not start message decoder");
   }
}

static int
observe_uidvalidity(Eflmail_Connection *conn, const char *text)
{
   static const char prefix[] = "[UIDVALIDITY";
   if (!text || strncasecmp(text,prefix,sizeof prefix-1)) return 0;
   const char *number = text+sizeof prefix-1;
   if (*number++ != ' ' || *number < '1' || *number > '9')
   { fail(conn,"Invalid IMAP UIDVALIDITY"); return -1; }
   char *end;
   errno = 0;
   unsigned long long value = strtoull(number,&end,10);
   if (errno || !value || value>UINT32_MAX || *end != ']')
   { fail(conn,"Invalid IMAP UIDVALIDITY"); return -1; }
   if (conn->uidvalidity && conn->uidvalidity != value)
   { fail(conn,"Conflicting IMAP UIDVALIDITY"); return -1; }
   conn->uidvalidity = (uint32_t)value;
   return 1;
}

static void
handle_response(Eflmail_Connection *conn, Eflmail_Imap_Response *r)
{
   if (conn->state == ST_FAILED) return;
   if (action_response(conn,r)) return;
   switch (r->kind)
   {
      case EFLMAIL_IMAP_UNTAGGED:
         if (!strcasecmp(r->name, "OK") && conn->state == ST_GREETING)
         {
            if (conn->token_needed) {
               conn->state=ST_TOKEN_WAIT; conn->oauth_rejected=0;
               set_status(conn,"Refreshing Google authorization…"); arm_timeout(conn);
               conn->token_needed(conn->token_data);
               break;
            }
            char *user = quote(conn->user);
            char *password = quote(conn->password ? conn->password : "");
            if (!user || !password)
               fail(conn, "Invalid IMAP credentials");
            else
            {
               conn->state = ST_LOGIN_SENT;
               send_line(conn, "A001 LOGIN %s %s\r\n", user, password);
               set_status(conn, "Logging in…");
               arm_timeout(conn);
            }
            free(user);
            free(password);
         }
         else if (!strcasecmp(r->name,"OK") && conn->state == ST_SELECT_SENT)
            observe_uidvalidity(conn,r->rest);
         else if (!strcasecmp(r->name, "PREAUTH") && conn->state == ST_GREETING)
         {
            if (conn->token_needed) fail(conn,"Unexpected preauthenticated OAuth session");
            else authenticated(conn);
         }
         else if (!strcasecmp(r->name, "CAPABILITY") && conn->state == ST_CAPABILITY_SENT)
         {
            char *copy = strdup(r->rest ? r->rest : ""), *save, *token;
            if (!copy) { fail(conn, "Out of memory"); break; }
            for (token = strtok_r(copy, " ", &save); token; token = strtok_r(NULL, " ", &save)) {
               if (!strcasecmp(token, "IDLE")) conn->supports_idle = 1;
               if (!strcasecmp(token,"X-GM-EXT-1")) conn->supports_gmail=1;
            }
            free(copy);
         }
         else if (!strcasecmp(r->name, "LIST") && conn->state == ST_LIST_SENT)
         {
            char *name = extract_folder_name(r);
            if (name && eina_list_count(conn->folders) < 1024) {
               unsigned role=0; int found=0;
               const char *flags[]={"\\All","\\Trash","\\Junk","\\Drafts","\\Sent"};
               for (unsigned n=0;n<5;n++) if (action_flag(r->rest,"(",flags[n],&found) && found) role|=1u<<n;
               conn->folder_roles[eina_list_count(conn->folders)]=role;
               conn->folders = eina_list_append(conn->folders, name);
            }
            else free(name);
         }
         else if ((!strcasecmp(r->name, "EXISTS") || !strcasecmp(r->name, "EXPUNGE")) &&
                  (conn->state == ST_IDLE_ACTIVE || conn->state == ST_IDLE_START ||
                   conn->state == ST_IDLE_STOP || conn->state == ST_POLL_SENT ||
                   conn->state == ST_FETCH_SENT || conn->state == ST_BODY_SENT ||
                   conn->state == ST_DECODING || conn->state == ST_READY))
         {
            if (r->number >= 0 && (unsigned long)r->number <= 4294967295UL)
            {
               unsigned long previous = conn->exists;
               if (!strcasecmp(r->name, "EXPUNGE")) { if (conn->exists) conn->exists--; }
               else conn->exists = (unsigned long)r->number;
               if (conn->exists != previous) {
                  if (conn->history_enabled && (conn->history_wait || conn->state==ST_FETCH_SENT) && !strcasecmp(r->name,"EXISTS")) {
                     conn->history_new_mail=1;
                     if (conn->cbs.on_mailbox_change) conn->cbs.on_mailbox_change(conn->cbs.user_data,conn->exists);
                  } else mailbox_changed(conn);
               }
            }
         }
         else if (!strcasecmp(r->name, "EXISTS") && conn->state == ST_SELECT_SENT)
         {
            if (r->number < 0 || (unsigned long)r->number > 4294967295UL)
               fail(conn, "Invalid mailbox message count");
            else conn->exists = (unsigned long)r->number;
         }
         else if (!strcasecmp(r->name,"FETCH") && !r->literal && r->number>0 && (unsigned long)r->number<=UINT32_MAX &&
                  r->rest && label_attribute(r->rest,"FLAGS") &&
                  (conn->state==ST_IDLE_ACTIVE || conn->state==ST_IDLE_START || conn->state==ST_IDLE_STOP ||
                   conn->state==ST_POLL_SENT || conn->state==ST_READY || conn->state==ST_FETCH_SENT ||
                   conn->state==ST_BODY_SENT || conn->state==ST_DECODING))
         {
            /* FLAGS-only updates are legal while another command is pending.
             * Never treat one as that command's body/header response. Sequence
             * numbers alone cannot safely identify an old persisted message. */
            if (conn->refresh_needed || conn->queued_mailbox) break;
            int seen=0;uint32_t uid=action_uid(r->rest,&seen);
            if (!external_seen(r->rest,&seen)) uid=0;
            if (conn->state==ST_FETCH_SENT || !uid || !conn->uidvalidity || !conn->history_serial ||
                !conn->cbs.on_flags || conn->cbs.on_flags(conn->cbs.user_data,conn->history_serial,uid,seen))
               mailbox_changed(conn);
         }
         else if (!strcasecmp(r->name, "FETCH") && conn->state == ST_FETCH_SENT)
         {
            if (conn->history_enabled && conn->refresh_needed) break;
            if (!r->literal && r->rest && strcasestr(r->rest,"FLAGS") && !strcasestr(r->rest,"BODY") && !strcasestr(r->rest,"RFC822.SIZE")) break;
            if (!r->rest || !r->literal || r->literal_len > 16384 ||
                memchr(r->literal, 0, r->literal_len) || conn->message_count >= 50)
            { fail(conn, "Invalid or oversized message metadata"); break; }
            unsigned long uid = attribute_number(r->rest, "UID");
            if (!uid || uid > 4294967295UL)
            { fail(conn, "Missing or invalid message UID"); break; }
            if (conn->history_enabled && conn->uidvalidity) {
               if (r->number<1 || (unsigned long)r->number<conn->history_start || (unsigned long)r->number>conn->history_end || uid>=conn->history_upper_uid) {
                  fail(conn,"Invalid history metadata sequence or UID boundary"); break;
               }
               size_t index=(unsigned long)r->number-conn->history_start;
               if (conn->history_uids[index]) { fail(conn,"Duplicate history metadata sequence"); break; }
               conn->history_uids[index]=(uint32_t)uid;
            }
            Eflmail_Message *m = &conn->messages[conn->message_count++];
            m->uid = uid;
            m->size = attribute_number(r->rest, "RFC822.SIZE");
            int seen=0;
            if (!action_flag(r->rest,"FLAGS (","\\Seen",&seen)) seen=0;
            m->seen=seen;
            m->draft = draft_flag(r->rest);
            m->subject = header_value(r->literal, "Subject", "(no subject)");
            m->from = header_value(r->literal, "From", "(unknown sender)");
            m->date = header_value(r->literal, "Date", "");
            m->provider_id=NULL;
            if (conn->supports_gmail) {
               m->provider_id=gmail_identifier(r->rest);
               if (!m->provider_id) fail(conn,"Missing or invalid Gmail message identifier");
            }
            if (!m->subject || !m->from || !m->date) fail(conn, "Out of memory");
         }
         else if (!strcasecmp(r->name, "FETCH") && conn->state == ST_BODY_SENT)
         {
            if (!r->rest || attribute_number(r->rest, "UID") != conn->body_uid) break;
            if (conn->body_raw || conn->body_error)
            { fail(conn, "Duplicate message body response"); break; }
            if (!r->literal) conn->body_error = strdup("Message body was not returned");
            else if (r->literal_len > (conn->large_uid==conn->body_uid ? EFLMAIL_BODY_MAX : EFLMAIL_BODY_LIMIT))
               conn->body_error = strdup(conn->large_uid==conn->body_uid ? "Message exceeds 64 MiB hard retrieval limit; not downloaded" : "Message exceeds automatic 4 MiB retrieval limit. Use Retrieve larger message (up to 64 MiB).");
            else
            {
               conn->body_raw = malloc(r->literal_len + 1);
               if (!conn->body_raw) { fail(conn, "Out of memory"); break; }
               memcpy(conn->body_raw, r->literal, r->literal_len);
               conn->body_raw[r->literal_len] = 0;
               conn->body_length = r->literal_len;
            }
         }
         else if (!strcasecmp(r->name, "BYE"))
            transient_fail(conn, "Server closed the connection");
         break;

      case EFLMAIL_IMAP_TAGGED:
         if (conn->state == ST_LOGIN_SENT && !strcmp(r->tag, "A001"))
         {
            if (!strcasecmp(r->name, "OK") && !conn->oauth_rejected)
            {
               authenticated(conn);
            }
            else
               fail(conn, conn->token_needed ? "Google IMAP authorization rejected; sign in again" : (r->rest ? r->rest : "Login failed"));
         }
         else if (conn->state == ST_CAPABILITY_SENT && !strcmp(r->tag, "A006"))
         {
            if (!strcasecmp(r->name, "OK")) list_folders(conn);
            else fail(conn, r->rest ? r->rest : "Capability query failed");
         }
         else if (conn->state == ST_LIST_SENT && !strcmp(r->tag, "A002"))
         {
            if (!strcasecmp(r->name, "OK"))
            {
               conn->state = ST_READY;
               conn->ever_ready = 1;
               conn->retries = 0;
               cancel_timeout(conn);
               const char **names;
               int count = eina_list_count(conn->folders);
               Eina_List *l;
               int i = 0;

               names = calloc(count + 1, sizeof *names);
               if (names)
               {
                  for (l = conn->folders; l; l = eina_list_next(l))
                     names[i++] = eina_list_data_get(l);
                  set_status(conn, count > 0 ? "Connected" : "Connected — no folders");
                  if (conn->cbs.on_folders)
                     conn->cbs.on_folders(conn->cbs.user_data, names, count);
                  free(names);
                  if (conn->state == ST_READY && conn->mailbox)
                     eflmail_connection_select(conn, conn->mailbox);
               }

            }
            else
            {
               fail(conn, r->rest ? r->rest : "Folder listing failed");
            }
         }
         else if (conn->state == ST_SELECT_SENT && !strcmp(r->tag, "A003"))
         {
            if (strcasecmp(r->name, "OK"))
               fail(conn, r->rest ? r->rest : "Mailbox selection failed");
            else
            {
               if (observe_uidvalidity(conn,r->rest)<0) break;
               if (conn->cbs.on_mailbox_selected)
                  conn->cbs.on_mailbox_selected(conn->cbs.user_data,conn->mailbox,conn->uidvalidity);
               conn->history_start=conn->exists>50 ? conn->exists-49 : conn->exists ? 1 : 0;
               conn->history_end=conn->history_total=conn->exists; conn->history_upper_uid=(uint64_t)UINT32_MAX+1;
               memset(conn->history_uids,0,sizeof conn->history_uids);
               if (!conn->exists) { finish_messages(conn); break; }
               conn->state = ST_FETCH_SENT;
               send_headers(conn,conn->exists>50 ? conn->exists-49 : 1,conn->exists);
               arm_timeout(conn);
               set_status(conn, "Loading message list…");
            }
         }
         else if (conn->state == ST_FETCH_SENT && !strcmp(r->tag, "A004"))
         {
            if (!strcasecmp(r->name, "OK")) {
               if (conn->history_enabled && conn->uidvalidity && !conn->refresh_needed) {
                  size_t count=conn->history_end-conn->history_start+1;
                  if ((size_t)conn->message_count!=count) { fail(conn,"Incomplete history metadata batch"); break; }
                  int valid=1;
                  for (size_t i=0;i<count;i++) if (!conn->history_uids[i] || (i && conn->history_uids[i]<=conn->history_uids[i-1])) valid=0;
                  if (!valid) { fail(conn,"Invalid history metadata UID ordering"); break; }
                  conn->history_upper_uid=conn->history_uids[0];
               }
               finish_messages(conn);
            }
            else fail(conn, r->rest ? r->rest : "Message listing failed");
         }
         else if (conn->state == ST_BODY_SENT && !strcmp(r->tag, "A005"))
         {
            if (!strcasecmp(r->name, "OK")) begin_decode(conn);
            else body_complete(conn, NULL, strdup(r->rest ? r->rest : "Body retrieval failed"));
         }
         else if (((conn->state == ST_IDLE_STOP || conn->state == ST_IDLE_ACTIVE || conn->state == ST_IDLE_START) &&
                   !strcmp(r->tag, "A008")) ||
                  (conn->state == ST_POLL_SENT && !strcmp(r->tag, "A007")))
         {
            if (strcasecmp(r->name, "OK"))
               transient_fail(conn, r->rest ? r->rest : "Mailbox monitor failed");
            else
            {
               conn->state = ST_READY;
               cancel_timeout(conn);
               run_queued(conn);
            }
         }
         break;

      case EFLMAIL_IMAP_CONT:
         if (conn->state==ST_LOGIN_SENT && conn->token_needed && !conn->oauth_rejected) {
            conn->oauth_rejected=1; send_line(conn,"\r\n"); arm_timeout(conn); break;
         }
         if (conn->state == ST_IDLE_START)
         {
            conn->state = ST_IDLE_ACTIVE;
            cancel_timeout(conn);
            conn->monitor = ecore_timer_add(conn->idle_seconds, monitor_tick, conn);
            set_status(conn, "Connected — IDLE");
            if (conn->queued_mailbox || conn->queued_uid || conn->action_pending) stop_idle(conn);
            break;
         }
         fail(conn, "Unexpected IMAP continuation");
         break;
      case EFLMAIL_IMAP_MALFORMED:
         fail(conn, "Malformed IMAP response");
         break;
      default:
         break;
   }
}

static void
imap_plain_receive(Eflmail_Connection *conn,const void *data,int length)
{
   if (eflmail_imap_parser_feed(conn->parser,data,(size_t)length)<0) {
      fail(conn,"IMAP response exceeds buffer limit"); return;
   }
   Eflmail_Imap_Response r;
   while (conn->svr && conn->state!=ST_FAILED && eflmail_imap_parser_next(conn->parser,&r)) {
      handle_response(conn,&r); eflmail_imap_response_free(&r);
   }
}

static Eina_Bool
on_event(void *data, int type, void *ev)
{
   Eflmail_Connection *conn = data;

   /* ECORE_CON_EVENT_* are extern int variables, not enum constants,
    * so they cannot be used as case labels. */
   if (type == ECORE_CON_EVENT_SERVER_ADD)
   {
      Ecore_Con_Event_Server_Add *e = ev;
      if (e->server == conn->svr)
      {
         if (conn->use_tls) {
            set_status(conn,"Negotiating IMAP TLS…");
            imap_tls_receive(conn,NULL,0);
         } else {
            conn->state = ST_GREETING;
            set_status(conn, "Connected — waiting for greeting");
         }
      }
   }
   else if (type == ECORE_CON_EVENT_SERVER_DATA)
   {
      Ecore_Con_Event_Server_Data *e = ev;
      if (e->server == conn->svr) {
         if (conn->use_tls) imap_tls_receive(conn,e->data,e->size);
         else imap_plain_receive(conn,e->data,e->size);
      }
   }
   else if (type == ECORE_CON_EVENT_SERVER_ERROR)
   {
      Ecore_Con_Event_Server_Error *e = ev;
      if (e->server == conn->svr)
      {
         transient_fail(conn, e->error ? e->error : "Connection error");
      }
   }
   else if (type == ECORE_CON_EVENT_SERVER_DEL)
   {
      Ecore_Con_Event_Server_Del *e = ev;
      if (e->server == conn->svr)
      {
         conn->svr = NULL; /* Ecore owns deletion after this event. */
         transient_fail(conn, "Disconnected");
      }
   }
   return ECORE_CALLBACK_RENEW;
}

Eflmail_Connection *
eflmail_connection_new(const char *host, int port, int use_tls,
                       const char *user, const char *password,
                       const Eflmail_Connection_Cbs *cbs)
{
   if (!host || !*host || !user || port < 1 || port > 65535) return NULL;
   Eflmail_Connection *conn = calloc(1, sizeof *conn);

   if (!conn) return NULL;
   conn->host = strdup(host);
   conn->port = port;
   conn->timeout_seconds = 15.0;
   conn->idle_seconds = 25 * 60;
   conn->poll_seconds = 30;
   conn->reconnect_seconds = 1;
   conn->use_tls = use_tls;
   conn->user = strdup(user);
   conn->password = password ? strdup(password) : NULL;
   if (cbs) conn->cbs = *cbs;
   conn->parser = eflmail_imap_parser_new(EFLMAIL_BODY_MAX + 65536);
   if (!conn->host || !conn->user || !conn->parser)
   {
      eflmail_connection_free(conn);
      return NULL;
   }
   return conn;
}

int
eflmail_connection_start(Eflmail_Connection *conn)
{
   Ecore_Con_Type type = ECORE_CON_REMOTE_TCP;

   if (!conn || conn->state == ST_FAILED) return -1;
   if (conn->svr) return 0; /* already started */

   if (conn->use_tls && imap_tls_prepare(conn)<0) {
      fail(conn,"Could not initialize verified IMAP TLS or load trust anchors");
      imap_tls_clear(conn); return -1;
   }

   conn->svr = ecore_con_server_connect(type, conn->host, conn->port, conn);
   if (!conn->svr)
   {
      set_status(conn, "Could not start connection");
      return -1;
   }


   if (!conn->n_handlers)
   {
   conn->handlers[conn->n_handlers++] =
      ecore_event_handler_add(ECORE_CON_EVENT_SERVER_ADD, on_event, conn);
   conn->handlers[conn->n_handlers++] =
      ecore_event_handler_add(ECORE_CON_EVENT_SERVER_DATA, on_event, conn);
   conn->handlers[conn->n_handlers++] =
      ecore_event_handler_add(ECORE_CON_EVENT_SERVER_ERROR, on_event, conn);
   conn->handlers[conn->n_handlers++] =
      ecore_event_handler_add(ECORE_CON_EVENT_SERVER_DEL, on_event, conn);
   }
   arm_timeout(conn);
   set_status(conn, "Connecting…");
   return 0;
}

void
eflmail_connection_free(Eflmail_Connection *conn)
{
   char *name;
   int i;

   if (!conn) return;
   cancel_timeout(conn);
   if (conn->monitor) ecore_timer_del(conn->monitor);
   if (conn->reconnect) ecore_timer_del(conn->reconnect);
   for (i = 0; i < conn->n_handlers; i++)
      if (conn->handlers[i])
         ecore_event_handler_del(conn->handlers[i]);
   if (conn->svr) ecore_con_server_del(conn->svr);
   imap_tls_clear(conn);
   if (conn->parser) eflmail_imap_parser_free(conn->parser);
   EINA_LIST_FREE(conn->folders, name) free(name);
   if (conn->decode)
   {
      conn->decode->conn = NULL;
      ecore_thread_cancel(conn->decode->thread);
   }
   clear_cache(conn);
   free(conn->body_raw); free(conn->body_error);
   free(conn->mailbox); free(conn->queued_mailbox);
   free(conn->action_target); free(conn->action_destination);
   char *action_label; EINA_LIST_FREE(conn->action_labels,action_label) free(action_label);
   free(conn->verify_target); free(conn->verify_destination);
   EINA_LIST_FREE(conn->verify_labels,action_label) free(action_label);
   clear_messages(conn);
   free(conn->ca_file);
   free(conn->host);
   free(conn->user);
   if (conn->password) explicit_bzero(conn->password,strlen(conn->password));
   free(conn->password);
   free(conn);
}
int
eflmail_connection_options_set(Eflmail_Connection *conn, double timeout,
                               const char *ca_file)
{
   if (!conn || conn->svr || timeout <= 0) return -1;
   char *copy = ca_file ? strdup(ca_file) : NULL;
   if (ca_file && !copy) return -1;
   free(conn->ca_file);
   conn->ca_file = copy;
   conn->timeout_seconds = timeout;
   return 0;
}

int
eflmail_connection_select(Eflmail_Connection *conn, const char *mailbox)
{
   if (!conn || !mailbox) return -1;
   char *name = quote(mailbox);
   if (!name) return -1;
   char *copy = strdup(mailbox);
   if (!copy) { free(name); return -1; }
   if (conn->state>=ST_ACTION_SELECT && conn->state<=ST_ACTION_RESTORE) {
      free(conn->queued_mailbox); conn->queued_mailbox=copy; conn->queued_uid=0;
      conn->action_cancel=1; free(name); return 0;
   }
   if (conn->action_pending) conn->action_cancel=1;
   if (conn->state == ST_IDLE_START || conn->state == ST_IDLE_ACTIVE || conn->state == ST_IDLE_STOP)
   {
      free(conn->queued_mailbox);
      conn->queued_mailbox = copy;
      conn->queued_uid = 0;
      free(name);
      stop_idle(conn);
      return 0;
   }
   if (conn->history_enabled && (conn->state==ST_FETCH_SENT || conn->state==ST_BODY_SENT || conn->state==ST_DECODING || conn->state==ST_SELECT_SENT)) {
      free(conn->queued_mailbox); conn->queued_mailbox=copy; conn->queued_uid=0;
      conn->refresh_needed=1; conn->history_wait=0; free(name); return 0;
   }
   if (conn->state != ST_READY) { free(copy); free(name); return -1; }
   if (conn->monitor) ecore_timer_del(conn->monitor);
   conn->monitor = NULL;
   free(conn->mailbox);
   conn->mailbox = copy;
   conn->refresh_needed = 0;
   conn->history_serial++; conn->history_first=1; conn->history_wait=conn->history_queued=conn->history_new_mail=0;
   conn->queued_uid=0; conn->queued_body_serial=0;
   clear_messages(conn);
   clear_cache(conn);
   conn->exists = 0;
   conn->uidvalidity = 0;
   conn->state = ST_SELECT_SENT;
   send_line(conn, "A003 EXAMINE %s\r\n", name);
   free(name);
   arm_timeout(conn);
   set_status(conn, "Loading folder…");
   return conn->state == ST_FAILED ? -1 : 0;
}

static int
fetch_body(Eflmail_Connection *conn, unsigned long uid,int trusted)
{
   if (!conn) return -1;
   if (trusted && uid && uid<=UINT32_MAX && conn->state>=ST_ACTION_SELECT && conn->state<=ST_ACTION_RESTORE) {
      conn->queued_uid=uid; conn->queued_body_serial=conn->history_serial; conn->queued_body_raw=trusted==2; return 0;
   }
   if (trusted && uid && uid<=UINT32_MAX && (conn->state==ST_FETCH_SENT || conn->state==ST_BODY_SENT || conn->state==ST_DECODING)) {
      if ((conn->state==ST_BODY_SENT || conn->state==ST_DECODING) && uid==conn->body_uid) return 0;
      conn->queued_uid=uid; conn->queued_body_serial=conn->history_serial; conn->queued_body_raw=trusted==2; return 0;
   }
   if (conn->state != ST_READY && conn->state != ST_IDLE_ACTIVE &&
       conn->state != ST_IDLE_START && conn->state != ST_IDLE_STOP) return -1;
   int found = trusted && uid && uid<=UINT32_MAX;
   for (int i = 0; i < conn->message_count; i++)
      if (conn->messages[i].uid == uid) found = 1;
   if (!found) return -1;
   if (conn->state != ST_READY)
   {
      conn->queued_uid = uid; conn->queued_body_serial=trusted ? conn->history_serial : 0; conn->queued_body_raw=trusted==2;
      stop_idle(conn);
      return 0;
   }
   if (conn->monitor) ecore_timer_del(conn->monitor);
   conn->monitor = NULL;
   conn->queued_uid=0;
   for (int i = 0; trusted!=2 && i < 8; i++)
      if (conn->cache[i].uid == uid && (!conn->cbs.on_content || conn->cache[i].error || conn->cache[i].content || (conn->content && conn->content_uid==uid)))
      {
         if (conn->cbs.on_content) conn->cbs.on_content(conn->cbs.user_data,uid,conn->cache[i].content ? conn->cache[i].content : conn->content_uid==uid ? conn->content : NULL);
         if (conn->cbs.on_body)
            conn->cbs.on_body(conn->cbs.user_data, uid, conn->cache[i].body, conn->cache[i].error);
         run_queued(conn);
         return 0;
      }
   free(conn->body_raw); free(conn->body_error);
   conn->body_raw = conn->body_error = NULL;
   conn->body_uid = uid; conn->body_raw_reported=0; conn->body_length=0;
   conn->state = ST_BODY_SENT;
   send_line(conn, "A005 UID FETCH %lu (UID BODY.PEEK[]<0.%d>)\r\n", uid, (conn->large_uid==uid ? EFLMAIL_BODY_MAX : EFLMAIL_BODY_LIMIT) + 1);
   arm_timeout(conn);
   set_status(conn, "Loading message…");
   return conn->state == ST_FAILED ? -1 : 0;
}

static Eina_Bool
reconnect_tick(void *data)
{
   Eflmail_Connection *conn = data;
   char *folder;
   conn->reconnect = NULL;
   conn->state = ST_CONNECTING;
   conn->login_reported = 0;
   conn->supports_idle = conn->supports_gmail = 0;
   clear_messages(conn);
   clear_cache(conn);
   EINA_LIST_FREE(conn->folders, folder) free(folder);
   eflmail_imap_parser_free(conn->parser);
   conn->parser = eflmail_imap_parser_new(EFLMAIL_BODY_MAX + 65536);
   free(conn->queued_mailbox);
   conn->queued_mailbox = NULL;
   conn->queued_uid = 0;
   eflmail_connection_start(conn);
   return ECORE_CALLBACK_CANCEL;
}

static void
transient_fail(Eflmail_Connection *conn, const char *error)
{
   fail(conn, error);
   if ((!conn->ever_ready && !conn->retry_initial) || conn->reconnect) return;
   if (conn->retries >= 5) { set_status(conn, "Reconnect attempts exhausted"); return; }
   double delay = conn->reconnect_seconds * (1U << conn->retries++);
   if (delay > 60) delay = 60;
   conn->reconnect = ecore_timer_add(delay, reconnect_tick, conn);
   set_status(conn, "Disconnected — reconnecting…");
}

int eflmail_connection_startup_retry_set(Eflmail_Connection *conn,int enabled)
{
   if (!conn || conn->svr || (enabled!=0 && enabled!=1)) return -1;
   conn->retry_initial=enabled;return 0;
}

int
eflmail_connection_monitor_options_set(Eflmail_Connection *conn, double idle,
                                      double poll, double reconnect)
{
   if (!conn || conn->svr || idle <= 0 || poll <= 0 || reconnect <= 0) return -1;
   conn->idle_seconds = idle;
   conn->poll_seconds = poll;
   conn->reconnect_seconds = reconnect;
   return 0;
}

int eflmail_connection_oauth_set(Eflmail_Connection *c,void (*needed)(void *),void *data)
{
   if (!c || c->svr || !needed || (!c->use_tls && strcmp(c->host,"127.0.0.1"))) return -1;
   c->token_needed=needed; c->token_data=data; return 0;
}
int eflmail_connection_oauth_token(Eflmail_Connection *c,const char *token)
{
   if (!c || c->state!=ST_TOKEN_WAIT) return -1;
   if (!token || !*token || strlen(token)>8192 || !*c->user || strlen(c->user)>254) goto invalid;
   for (const unsigned char *p=(const unsigned char *)token;*p;p++) if (*p<=32 || *p>=127) goto invalid;
   for (const unsigned char *p=(const unsigned char *)c->user;*p;p++) if (*p<=32 || *p==127) goto invalid;
   char *raw=NULL;
   int n=asprintf(&raw,"user=%s\1auth=Bearer %s\1\1",c->user,token);
   if (n<0) goto invalid;
   const char alphabet[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
   char *b64=malloc(((size_t)n+2)/3*4+1); if (!b64) { explicit_bzero(raw,(size_t)n); free(raw); goto invalid; }
   size_t out=0;
   for (size_t i=0;i<(size_t)n;i+=3) {
      unsigned int value=(unsigned char)raw[i]<<16;
      if (i+1<(size_t)n) value|=(unsigned char)raw[i+1]<<8;
      if (i+2<(size_t)n) value|=(unsigned char)raw[i+2];
      b64[out++]=alphabet[(value>>18)&63]; b64[out++]=alphabet[(value>>12)&63];
      b64[out++]=i+1<(size_t)n ? alphabet[(value>>6)&63] : '=';
      b64[out++]=i+2<(size_t)n ? alphabet[value&63] : '=';
   }
   b64[out]=0; c->state=ST_LOGIN_SENT;
   send_line(c,"A001 AUTHENTICATE XOAUTH2 %s\r\n",b64);
   explicit_bzero(raw,(size_t)n); free(raw); explicit_bzero(b64,out); free(b64);
   arm_timeout(c); return c->state==ST_FAILED ? -1 : 0;
invalid:
   fail(c,"Google authorization unavailable; sign in again"); return -1;
}

int eflmail_connection_fetch_body(Eflmail_Connection *c,unsigned long uid)
{ return fetch_body(c,uid,0); }
int eflmail_connection_fetch_scoped_body(Eflmail_Connection *c,uint64_t serial,unsigned long uid)
{
   if (!c || !c->uidvalidity || !serial || c->history_serial!=serial) return -1;
   return fetch_body(c,uid,1);
}
int eflmail_connection_history_set(Eflmail_Connection *c,int enabled)
{
   if (!c || c->svr || (enabled!=0 && enabled!=1)) return -1;
   c->history_enabled=enabled; return 0;
}
void eflmail_connection_history_stop(Eflmail_Connection *c)
{ if (c) { c->history_wait=c->history_queued=0; schedule_monitor(c); } }
int eflmail_connection_history_next(Eflmail_Connection *c)
{
   if (!c || !c->history_enabled || !c->uidvalidity || !c->history_wait) return -1;
   if (c->state==ST_IDLE_START || c->state==ST_IDLE_ACTIVE || c->state==ST_IDLE_STOP || c->state==ST_BODY_SENT || c->state==ST_DECODING) {
      c->history_queued=1; stop_idle(c); return 0;
   }
   if (c->state!=ST_READY) return -1;
   c->history_wait=0;
   if (c->history_start<=1) {
      if (c->verify_kind) { label_reconcile(c); return 0; }
      if (c->history_new_mail && c->mailbox) return eflmail_connection_select(c,c->mailbox);
      schedule_monitor(c); return 0;
   }
   if (c->monitor) ecore_timer_del(c->monitor);
   c->monitor=NULL;
   c->history_end=c->history_start-1;
   c->history_start=c->history_end>50 ? c->history_end-49 : 1;
   clear_messages(c); memset(c->history_uids,0,sizeof c->history_uids); c->state=ST_FETCH_SENT;
   send_headers(c,c->history_start,c->history_end);
   arm_timeout(c); return c->state==ST_FAILED ? -1 : 0;
}

int eflmail_connection_fetch_raw_body(Eflmail_Connection *c,uint64_t serial,unsigned long uid)
{
   if (!c || !c->uidvalidity || !serial || c->history_serial!=serial) return -1;
   return fetch_body(c,uid,2);
}

int eflmail_connection_fetch_large(Eflmail_Connection *c,uint64_t serial,unsigned long uid)
{
   if (!c || (serial && serial!=c->history_serial)) return -1;
   c->large_uid=uid; return fetch_body(c,uid,2);
}

int eflmail_connection_online(const Eflmail_Connection *conn)
{
   return conn && conn->svr && conn->login_reported && conn->state!=ST_FAILED;
}
