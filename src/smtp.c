#define _GNU_SOURCE
#include "smtp.h"
#include "signature_internal.h"
#include "attachment.h"
#include "encoding.h"
#include "recipients.h"
#include "threading.h"
#include <glib.h>
#include <Ecore.h>
#include <Ecore_Con.h>
#include <Eina.h>
#include <ctype.h>
#include <iconv.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <openssl/ssl.h>
#include <openssl/err.h>
#include <openssl/x509v3.h>

enum { GREETING, EHLO, AUTH, AUTH_ERROR, MAIL, RCPT, DATA, RESULT, FINISHED };
struct Eflmail_Smtp {
   char *host, *user, *password, *token, *from, *message;
   Eflmail_Recipients recipients;size_t recipient_index;
   int port, tls, state, auth_plain, auth_xoauth2, reply_code;
   Eflmail_Smtp_Outcome outcome;
   size_t reply_bytes;
   double seconds;
   Ecore_Con_Server *server;
   SSL_CTX *tls_context;
   SSL *ssl;
   Ecore_Event_Handler *handlers[4];
   Ecore_Timer *timer;
   Eina_Strbuf *input;
   Eflmail_Smtp_Cbs cbs;
};

static void secret_free(char *value)
{
   if (!value) return;
   volatile unsigned char *p = (volatile unsigned char *)value;
   size_t n = strlen(value);
   while (n--) *p++ = 0;
   free(value);
}

static int valid_utf8(const char *text)
{
   size_t n = strlen(text), remaining = n+1;
   char *buffer = malloc(remaining), *out = buffer, *in = (char *)text;
   iconv_t cd = iconv_open("UTF-8","UTF-8");
   if (!buffer || cd == (iconv_t)-1) { free(buffer); if (cd != (iconv_t)-1) iconv_close(cd); return 0; }
   int ok = iconv(cd,&in,&n,&out,&remaining) != (size_t)-1;
   free(buffer); iconv_close(cd); return ok;
}

static void status(Eflmail_Smtp *s, const char *text)
{ if (s->cbs.status) s->cbs.status(s->cbs.data, text); }

static void complete(Eflmail_Smtp *s, Eflmail_Smtp_Outcome outcome, const char *text)
{
   if (s->state == FINISHED) return;
   s->outcome = outcome;
   s->state = FINISHED;
   secret_free(s->token); s->token = NULL;
   secret_free(s->password); s->password = NULL;
   if (s->timer) ecore_timer_del(s->timer);
   s->timer = NULL;
   if (s->server) ecore_con_server_del(s->server);
   s->server = NULL;
   status(s, text);
   if (s->cbs.done) s->cbs.done(s->cbs.data, outcome == EFLMAIL_SMTP_ACCEPTED, text);
}

static void finish(Eflmail_Smtp *s, int ok, const char *text)
{
   if (!ok && s->state == RESULT)
      complete(s, EFLMAIL_SMTP_UNCERTAIN, "Delivery status unknown; check before retrying");
   else complete(s, ok ? EFLMAIL_SMTP_ACCEPTED : EFLMAIL_SMTP_REJECTED, text);
}

static const char *lost_message(Eflmail_Smtp *s)
{
   return s->state == RESULT ? "Delivery status unknown; check before retrying" :
                               "SMTP connection failed before acceptance";
}

static Eina_Bool expired(void *data)
{
   Eflmail_Smtp *s = data;
   s->timer = NULL;
   finish(s, 0, s->state == RESULT ? lost_message(s) : "SMTP operation timed out");
   return ECORE_CALLBACK_CANCEL;
}

static void smtp_plain_receive(Eflmail_Smtp *,const void *,size_t);
#include "smtp_tls.inc"

static void send_command(Eflmail_Smtp *s, int state, const char *command)
{
   if (s->state == FINISHED) return;
   s->state = state;
   if (s->timer) ecore_timer_del(s->timer);
   s->timer = ecore_timer_add(s->seconds, expired, s);
   size_t n = strlen(command);
   if (!s->server || (s->tls ? smtp_tls_send(s,command,(int)n) : ecore_con_server_send(s->server, command, n)) != (int)n)
      finish(s, 0, "Could not queue SMTP data");
}

static void mail_from(Eflmail_Smtp *s)
{
   char line[300];
   snprintf(line, sizeof line, "MAIL FROM:<%s>\r\n", s->from);
   status(s, "Submitting message…");
   send_command(s, MAIL, line);
}

static void next_recipient(Eflmail_Smtp *s)
{
   char line[300];snprintf(line,sizeof line,"RCPT TO:<%s>\r\n",s->recipients.envelope[s->recipient_index]);send_command(s,RCPT,line);
}
static void response(Eflmail_Smtp *s, int code)
{
   switch (s->state) {
      case GREETING:
         if (code == 220) send_command(s, EHLO, "EHLO eflmail.local\r\n");
         else finish(s, 0, "SMTP greeting rejected");
         break;
      case EHLO:
         if (code != 250) { finish(s, 0, "SMTP EHLO rejected"); break; }
         if (s->token) {
            if (!s->auth_xoauth2) { finish(s, 0, "Server does not advertise AUTH XOAUTH2"); break; }
            char *raw = NULL, *command = NULL;
            if (asprintf(&raw, "user=%s\001auth=Bearer %s\001\001", s->user, s->token) < 0) raw = NULL;
            char *encoded = raw ? eflmail_base64_encode((const unsigned char *)raw, strlen(raw)) : NULL;
            secret_free(raw);
            if (encoded && asprintf(&command, "AUTH XOAUTH2 %s\r\n", encoded) < 0) command = NULL;
            secret_free(encoded);
            if (command) { send_command(s, AUTH, command); secret_free(command); }
            else finish(s, 0, "Out of memory");
         } else if (*s->password) {
            if (!s->auth_plain) { finish(s, 0, "Server does not advertise AUTH PLAIN"); break; }
            size_t u = strlen(s->user), p = strlen(s->password);
            unsigned char *raw = calloc(u + p + 2, 1);
            if (!raw) { finish(s, 0, "Out of memory"); break; }
            memcpy(raw + 1, s->user, u); memcpy(raw + u + 2, s->password, p);
            char *encoded = eflmail_base64_encode(raw, u + p + 2), *command = NULL;
            volatile unsigned char *clear = raw;
            for (size_t i = 0; i < u + p + 2; i++) clear[i] = 0;
            free(raw);
            if (encoded) asprintf(&command, "AUTH PLAIN %s\r\n", encoded);
            secret_free(encoded);
            if (command) { send_command(s, AUTH, command); secret_free(command); }
            else finish(s, 0, "Out of memory");
         } else mail_from(s);
         break;
      case AUTH:
         if (code == 235) mail_from(s);
         else if (s->token && code == 334) send_command(s, AUTH_ERROR, "\r\n");
         else finish(s, 0, "SMTP authentication rejected");
         break;
      case AUTH_ERROR:
         finish(s, 0, "SMTP authentication rejected");
         break;
      case MAIL:
         if (code == 250) { s->recipient_index=0;next_recipient(s); }
         else finish(s, 0, "SMTP sender rejected");
         break;
      case RCPT:
         if (code == 250 || code == 251) {
            if (++s->recipient_index<s->recipients.count) next_recipient(s);
            else send_command(s,DATA,"DATA\r\n");
         }
         else finish(s, 0, "SMTP recipient rejected");
         break;
      case DATA:
         if (code == 354) send_command(s, RESULT, s->message);
         else finish(s, 0, "SMTP DATA rejected");
         break;
      case RESULT:
         if (code == 250) finish(s, 1, "Message accepted by SMTP server");
         else if (code >= 400 && code <= 599)
            complete(s, EFLMAIL_SMTP_REJECTED, "SMTP message rejected");
         else finish(s, 0, "Unexpected SMTP result");
         break;
   }
}

static void reply_line(Eflmail_Smtp *s, const char *line)
{
   size_t n = strlen(line);
   if (n < 4 || !isdigit((unsigned char)line[0]) || !isdigit((unsigned char)line[1]) ||
       !isdigit((unsigned char)line[2]) || (line[3] != ' ' && line[3] != '-')) {
      finish(s, 0, "Malformed SMTP response"); return;
   }
   int code = (line[0]-'0')*100 + (line[1]-'0')*10 + line[2]-'0';
   if ((s->reply_code && s->reply_code != code) || (s->reply_bytes += n) > 65536) {
      finish(s, 0, "Invalid SMTP multiline response"); return;
   }
   s->reply_code = code;
   if (s->state == EHLO && (!strncasecmp(line+4, "AUTH ", 5) || !strncasecmp(line+4, "AUTH=", 5))) {
      char *copy = strdup(line+9), *save, *token;
      if (!copy) { finish(s, 0, "Out of memory"); return; }
      for (token = strtok_r(copy, " ", &save); token; token = strtok_r(NULL, " ", &save))
         if (!strcasecmp(token, "PLAIN")) s->auth_plain = 1;
         else if (!strcasecmp(token, "XOAUTH2")) s->auth_xoauth2 = 1;
      free(copy);
   }
   if (line[3] == ' ') {
      s->reply_code = 0; s->reply_bytes = 0;
      response(s, code);
   }
}

static void smtp_plain_receive(Eflmail_Smtp *s,const void *bytes,size_t size)
{
   if (eina_strbuf_length_get(s->input) + size > 65536 || memchr(bytes, 0, size)) {
      finish(s, 0, "SMTP response exceeds limits"); return;
   }
   eina_strbuf_append_length(s->input, bytes, size);
   while (s->state != FINISHED) {
      const char *text = eina_strbuf_string_get(s->input), *end = strstr(text, "\r\n");
      if (!end) break;
      char *line = strndup(text, end-text);
      eina_strbuf_remove(s->input, 0, end-text+2);
      if (!line) { finish(s, 0, "Out of memory"); break; }
      reply_line(s, line); free(line);
   }
}
static Eina_Bool event(void *data, int type, void *ev)
{
   Eflmail_Smtp *s = data;
   if (s->state == FINISHED) return ECORE_CALLBACK_RENEW;
   if (type == ECORE_CON_EVENT_SERVER_DATA) {
      Ecore_Con_Event_Server_Data *e = ev;
      if (e->server != s->server) return ECORE_CALLBACK_RENEW;
      if (s->tls) smtp_tls_receive(s,e->data,e->size);
      else smtp_plain_receive(s,e->data,(size_t)e->size);
   } else if (type == ECORE_CON_EVENT_SERVER_ADD) {
      Ecore_Con_Event_Server_Add *e=ev;
      if (e->server==s->server && s->tls) smtp_tls_receive(s,NULL,0);
   } else if (type == ECORE_CON_EVENT_SERVER_ERROR) {
      Ecore_Con_Event_Server_Error *e = ev;
      if (e->server == s->server) finish(s, 0, lost_message(s));
   } else if (type == ECORE_CON_EVENT_SERVER_DEL) {
      Ecore_Con_Event_Server_Del *e = ev;
      if (e->server == s->server) { s->server = NULL; finish(s, 0, lost_message(s)); }
   }
   return ECORE_CALLBACK_RENEW;
}

static int thread_header(Eina_Strbuf *msg,const char *label,const char *value,size_t maximum)
{
   char *ids=eflmail_thread_ids_copy(value,maximum);if (!ids) return -1;
   if (*ids) {
      eina_strbuf_append_printf(msg,"%s:",label);char *save=NULL;
      for (char *p=strtok_r(ids," ",&save);p;p=strtok_r(NULL," ",&save)) eina_strbuf_append_printf(msg,"\r\n %s",p);
      eina_strbuf_append(msg,"\r\n");
   }
   free(ids);return 0;
}
static int address_headers(Eina_Strbuf *msg,const Eflmail_Recipients *r)
{
   Eflmail_Address_List sender={.count=1,.rows={r->from}};
   char *from=eflmail_address_list_header(&sender),*to=r->to.count ? eflmail_address_list_header(&r->to) : strdup("undisclosed-recipients:;");
   char *cc=eflmail_address_list_header(&r->cc);int ok=from && to && cc;
   if (ok) {
      eina_strbuf_append_printf(msg,"From: %s\r\nTo: %s\r\n",from,to);
      if (r->cc.count) eina_strbuf_append_printf(msg,"Cc: %s\r\n",cc);
   }
   free(from);free(to);free(cc);return ok ? 0 : -1;
}
Eflmail_Smtp *eflmail_smtp_new(const Eflmail_Account *a,const char *from,const char *to,const char *subject,const char *body,const Eflmail_Smtp_Cbs *cbs,char **error)
{
   Eflmail_Submission message={.from=from,.to=to,.subject=subject,.body=body};
   return eflmail_smtp_new_message(a,&message,cbs,error);
}
static int append_base64_lines(Eina_Strbuf *msg,const unsigned char *data,size_t length)
{
   char *encoded = eflmail_base64_encode(data,length);
   if (!encoded) return -1;
   size_t n = strlen(encoded);
   for (size_t i = 0; i < n; i += 76) {
      eina_strbuf_append_length(msg, encoded + i, n-i > 76 ? 76 : n-i);
      eina_strbuf_append(msg, "\r\n");
   }
   free(encoded);
   return 0;
}

static int append_body_part(Eina_Strbuf *msg,const char *body)
{
   Eina_Strbuf *canonical = eina_strbuf_new();
   if (!canonical) return -1;
   for (const char *b = body; *b; b++) {
      if (*b == '\r') { if (b[1] == '\n') b++; eina_strbuf_append(canonical, "\r\n"); }
      else if (*b == '\n') eina_strbuf_append(canonical, "\r\n");
      else eina_strbuf_append_char(canonical, *b);
   }
   int rc = append_base64_lines(msg,(const unsigned char *)eina_strbuf_string_get(canonical),
      eina_strbuf_length_get(canonical));
   eina_strbuf_free(canonical);
   return rc;
}

static int append_text_part(Eina_Strbuf *msg,const char *type,const char *text)
{
   if (!eina_strbuf_append_printf(msg,"Content-Type: %s; charset=UTF-8\r\nContent-Transfer-Encoding: base64\r\n\r\n",type)) return -1;
   return append_body_part(msg,text);
}

static Eflmail_Smtp *new_message(const Eflmail_Account *a,const char *token,const Eflmail_Submission *message,const Eflmail_Smtp_Cbs *cbs,char **error)
{
   if (!error) return NULL;
   const char *subject=message ? message->subject : NULL,*body=message ? message->body : NULL,
      *html=message ? message->html_body : NULL;
   *error = NULL;
   if (!a || !a->smtp_host || !a->username || a->smtp_port < 1 || a->smtp_port > 65535 ||
       !message || !subject || !body ||
       strlen(subject) > 512 || strlen(body) > 256*1024 ||
       (!token && a->password && strlen(a->password) > 4096) || strlen(a->username) > 4096) {
      *error = strdup("Invalid account, address or message size"); return NULL;
   }
   if (html && (strlen(html) > 512*1024 || !valid_utf8(html))) {
      *error = strdup("HTML body must be valid UTF-8 within 512 KiB"); return NULL;
   }
   for (const unsigned char *p = (const unsigned char *)html; html && *p; p++)
      if ((*p < 32 && *p != '\n' && *p != '\r' && *p != '\t') || *p == 127) {
         *error = strdup("HTML body contains a control character"); return NULL;
      }
   const Eflmail_Signature *signature=message->signature;
   if (!eflmail_signature_valid(signature) || (signature && signature->count && !html)) { *error=strdup("Invalid signature snapshot or missing HTML body");return NULL; }
   if (signature && signature->identity && signature->html && *signature->html) {
      char *identity=eflmail_signature_identity(message->from);
      int same=identity && !strcmp(identity,signature->identity);free(identity);
      if (!same) { *error=strdup("Signature belongs to another sender identity");return NULL; }
      for (size_t i=0;i<signature->count;i++) {
         char *reference=g_strdup_printf("cid:%s",signature->assets[i].cid);
         int present=html && strstr(html,reference);free(reference);
         if (!present) { *error=strdup("Signature image is missing from HTML");return NULL; }
      }
   }
   if (!eflmail_attachment_list_valid(message->attachments,message->attachment_count)) {
      *error = strdup("Invalid attachment data or size"); return NULL;
   }
   if (!valid_utf8(subject) || !valid_utf8(body)) { *error = strdup("Message must be valid UTF-8"); return NULL; }
   for (const unsigned char *p = (const unsigned char *)subject; *p; p++)
      if (*p < 32 || *p == 127) { *error = strdup("Subject contains a control character"); return NULL; }
   if (!eflmail_thread_ids_valid(message->in_reply_to,1) || !eflmail_thread_ids_valid(message->references,EFLMAIL_THREAD_IDS) ||
       !eflmail_thread_ids_valid(message->message_id,1)) {
      *error=strdup("Invalid conversation identifiers");return NULL;
   }
   Eflmail_Recipients recipients={0};
   if (eflmail_recipients_parse(message->from,message->to,message->cc,message->bcc,&recipients,error)) return NULL;
   if (token && strcasecmp(a->username, recipients.from.address)) {
      eflmail_recipients_clear(&recipients);
      *error = strdup("Sender must match the OAuth account identity"); return NULL;
   }
   Eflmail_Smtp *s = calloc(1, sizeof *s);
   if (!s) { eflmail_recipients_clear(&recipients);return NULL; }
   s->recipients=recipients;
   s->host = strdup(a->smtp_host); s->user = strdup(a->username);
   s->password = strdup(!token && a->password ? a->password : "");
   s->token = token ? strdup(token) : NULL;
   s->from = strdup(recipients.from.address); s->tls = a->smtp_tls; s->port = a->smtp_port;
   s->input = eina_strbuf_new(); if (cbs) s->cbs = *cbs;
   Eina_Strbuf *msg = eina_strbuf_new();
   if (!s->host || !s->user || !s->password || (token && !s->token) || !s->from || !s->input || !msg) goto failed;
   if (address_headers(msg,&s->recipients)) goto failed;
   char date[80]; time_t now = time(NULL); struct tm tm;
   gmtime_r(&now, &tm);
   const char *days[] = {"Sun","Mon","Tue","Wed","Thu","Fri","Sat"};
   const char *months[] = {"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"};
   snprintf(date,sizeof date,"%s, %02d %s %04d %02d:%02d:%02d +0000",days[tm.tm_wday],tm.tm_mday,months[tm.tm_mon],tm.tm_year+1900,tm.tm_hour,tm.tm_min,tm.tm_sec);
   struct timespec ts; clock_gettime(CLOCK_REALTIME, &ts);
   eina_strbuf_append_printf(msg, "Date: %s\r\nMessage-ID: ",date);
   if (message->message_id && *message->message_id) {
      char *id=eflmail_thread_ids_copy(message->message_id,1);if (!id) goto failed;
      eina_strbuf_append(msg,id);free(id);
   } else eina_strbuf_append_printf(msg,"<%ld.%ld.%ld@eflmail.local>",ts.tv_sec,ts.tv_nsec,(long)getpid());
   eina_strbuf_append(msg,"\r\nSubject:");
   const unsigned char *p = (const unsigned char *)subject;
   while (*p) {
      size_t n = strlen((const char *)p); if (n > 42) n = 42;
      while (n && (p[n] & 0xc0) == 0x80) n--;
      if (!n) goto failed;
      char *word = eflmail_base64_encode(p, n); if (!word) goto failed;
      eina_strbuf_append_printf(msg, "\r\n =?UTF-8?B?%s?=", word); free(word); p += n;
   }
   eina_strbuf_append(msg,"\r\n");
   if (thread_header(msg,"In-Reply-To",message->in_reply_to,1) || thread_header(msg,"References",message->references,EFLMAIL_THREAD_IDS)) goto failed;
   eina_strbuf_append(msg, "MIME-Version: 1.0\r\n");
   if (!message->attachment_count && !html) {
      eina_strbuf_append(msg, "Content-Type: text/plain; charset=UTF-8\r\nContent-Transfer-Encoding: base64\r\n\r\n");
      if (eina_strbuf_length_get(msg)>65536 || append_body_part(msg,body)) goto failed;
   } else {
      char boundary[96];
      snprintf(boundary,sizeof boundary,"=_eflmail_%lx_%lx_%lx",(unsigned long)ts.tv_sec,
         (unsigned long)getpid(),(unsigned long)ts.tv_nsec);
      if (message->attachment_count) {
         eina_strbuf_append_printf(msg,"Content-Type: multipart/mixed; boundary=\"%s\"\r\n\r\n",boundary);
         if (eina_strbuf_length_get(msg)>65536) goto failed;
         eina_strbuf_append_printf(msg,"--%s\r\n",boundary);
      }
      if (html) {
         char alternative[96];
         snprintf(alternative,sizeof alternative,"=_eflmail_alt_%lx_%lx_%lx",(unsigned long)ts.tv_sec,
            (unsigned long)getpid(),(unsigned long)ts.tv_nsec);
         eina_strbuf_append_printf(msg,"Content-Type: multipart/alternative; boundary=\"%s\"\r\n\r\n--%s\r\n",alternative,alternative);
         if (append_text_part(msg,"text/plain",body)) goto failed;
         eina_strbuf_append_printf(msg,"--%s\r\n",alternative);
         if (signature && signature->count) {
            char related[112];snprintf(related,sizeof related,"%s_related",alternative);
            eina_strbuf_append_printf(msg,"Content-Type: multipart/related; type=\"text/html\"; boundary=\"%s\"\r\n\r\n--%s\r\n",related,related);
            if (append_text_part(msg,"text/html",html)) goto failed;
            for (size_t i=0;i<signature->count;i++) {
               const Eflmail_Signature_Asset *asset=&signature->assets[i];
               eina_strbuf_append_printf(msg,"--%s\r\nContent-Type: %s\r\nContent-ID: <%s>\r\nContent-Disposition: inline\r\nContent-Transfer-Encoding: base64\r\n\r\n",related,asset->file.type,asset->cid);
               if (append_base64_lines(msg,asset->file.data,asset->file.length)) goto failed;
            }
            eina_strbuf_append_printf(msg,"--%s--\r\n",related);
         } else if (append_text_part(msg,"text/html",html)) goto failed;
         eina_strbuf_append_printf(msg,"--%s--\r\n",alternative);
      } else {
         eina_strbuf_append(msg,"Content-Type: text/plain; charset=UTF-8\r\nContent-Transfer-Encoding: base64\r\n\r\n");
         if (append_body_part(msg,body)) goto failed;
      }
      for (size_t i=0;i<message->attachment_count;i++) {
         const Eflmail_Attachment *att=&message->attachments[i];
         char *param=eflmail_attachment_mime_parameter(att->name);
         if (!param) goto failed;
         eina_strbuf_append_printf(msg,"--%s\r\nContent-Type: %s; name*=UTF-8''%s\r\nContent-Transfer-Encoding: base64\r\nContent-Disposition: attachment; filename*=UTF-8''%s\r\n\r\n",boundary,att->type,param,param);
         free(param);
         if (append_base64_lines(msg,att->data,att->length)) goto failed;
      }
      if (message->attachment_count) eina_strbuf_append_printf(msg,"--%s--\r\n",boundary);
   }
   eina_strbuf_append(msg, ".\r\n");
   s->message = strdup(eina_strbuf_string_get(msg));
   eina_strbuf_free(msg);
   if (!s->message) { eflmail_smtp_free(s); return NULL; }
   return s;
failed:
   if (msg) eina_strbuf_free(msg);
   eflmail_smtp_free(s); *error = strdup("Could not build message"); return NULL;
}

Eflmail_Smtp *eflmail_smtp_new_message(const Eflmail_Account *a,const Eflmail_Submission *m,const Eflmail_Smtp_Cbs *cbs,char **error)
{ return new_message(a, NULL, m, cbs, error); }

Eflmail_Smtp *eflmail_smtp_new_oauth_message(const Eflmail_Account *a,const char *token,const Eflmail_Submission *m,const Eflmail_Smtp_Cbs *cbs,char **error)
{
   if (!error) return NULL;
   *error = NULL;
   if (!a || a->smtp_tls != 1 || !token || !*token || strlen(token) > 16384) {
      *error = strdup("OAuth SMTP requires verified TLS and an access token"); return NULL;
   }
   for (const unsigned char *p = (const unsigned char *)token; *p; p++)
      if (*p < 33 || *p > 126) {
         *error = strdup("Invalid OAuth access token"); return NULL;
      }
   return new_message(a, token, m, cbs, error);
}

Eflmail_Smtp_Outcome eflmail_smtp_outcome(const Eflmail_Smtp *s)
{ return s ? s->outcome : EFLMAIL_SMTP_NOT_STARTED; }

void eflmail_smtp_cancel(Eflmail_Smtp *s)
{
   if (s) finish(s, 0, "SMTP submission cancelled before acceptance");
}

int eflmail_smtp_start(Eflmail_Smtp *s, double timeout, const char *ca)
{
   if (!s || s->server || s->state == FINISHED || timeout <= 0) return -1;
   s->outcome = EFLMAIL_SMTP_PENDING;
   s->seconds = timeout;
   if (s->tls && smtp_tls_prepare(s,ca)) { finish(s, 0, "Could not initialize verified SMTP TLS or load trust anchors"); return -1; }
   s->server = ecore_con_server_connect(ECORE_CON_REMOTE_TCP, s->host, s->port, s);
   if (!s->server) { finish(s, 0, "Could not connect to SMTP server"); return -1; }
   s->handlers[0] = ecore_event_handler_add(ECORE_CON_EVENT_SERVER_DATA, event, s);
   s->handlers[1] = ecore_event_handler_add(ECORE_CON_EVENT_SERVER_ERROR, event, s);
   s->handlers[2] = ecore_event_handler_add(ECORE_CON_EVENT_SERVER_DEL, event, s);
   s->handlers[3] = ecore_event_handler_add(ECORE_CON_EVENT_SERVER_ADD, event, s);
   s->timer = ecore_timer_add(timeout, expired, s);
   status(s, "Connecting to SMTP…");
   return 0;
}

void eflmail_smtp_free(Eflmail_Smtp *s)
{
   if (!s) return;
   if (s->timer) ecore_timer_del(s->timer);
   for (int i = 0; i < 4; i++) if (s->handlers[i]) ecore_event_handler_del(s->handlers[i]);
   if (s->server) ecore_con_server_del(s->server);
   SSL_free(s->ssl);SSL_CTX_free(s->tls_context);
   eina_strbuf_free(s->input);
   free(s->host); free(s->user); secret_free(s->password); secret_free(s->token); free(s->from);eflmail_recipients_clear(&s->recipients);free(s->message); free(s);
}
