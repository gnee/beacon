#define _GNU_SOURCE
#include "oauth.h"
#include <Ecore.h>
#include <gio/gio.h>
#include <curl/curl.h>
#include <json-c/json.h>
#include <stdatomic.h>
#include <sys/socket.h>
#include <sys/random.h>
#include <netinet/in.h>
#include <poll.h>
#include <unistd.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#define MAIL_SCOPE "https://mail.google.com/"
#define SCOPES "openid email " MAIL_SCOPE
#define RESPONSE_LIMIT 32768

typedef struct Job {
   Eflmail_OAuth *owner; Ecore_Thread *thread;
   Eflmail_OAuth_Config config;
   GCancellable *cancel; atomic_bool cancelled;
   int operation, listener, browser;
   char *credential, *url, *redirect, *state, *verifier, *error;
   GString *response;
   Eflmail_OAuth_Result result;
} Job;
struct Eflmail_OAuth {
   Job *job; char *url, *error; Eflmail_OAuth_Result result;
   void (*done)(void *,const Eflmail_OAuth_Result *,const char *); void *data;
};
void eflmail_oauth_google_config(Eflmail_OAuth_Config *c)
{
   *c=(Eflmail_OAuth_Config){.authorize_url="https://accounts.google.com/o/oauth2/v2/auth",
      .token_url="https://oauth2.googleapis.com/token",.userinfo_url="https://openidconnect.googleapis.com/v1/userinfo",
      .revoke_url="https://oauth2.googleapis.com/revoke",.request_timeout=15,.authorization_timeout=180};
}
void eflmail_oauth_result_clear(Eflmail_OAuth_Result *r)
{
   if (r->access_token) explicit_bzero(r->access_token,strlen(r->access_token));
   if (r->refresh_token) explicit_bzero(r->refresh_token,strlen(r->refresh_token));
   g_free(r->access_token); g_free(r->refresh_token); g_free(r->subject); g_free(r->email); memset(r,0,sizeof *r);
}
static void fail(Job *j,const char *error)
{ if (!j->error) j->error=g_strdup(error); }
static int value_valid(const char *s,size_t max,int empty)
{
   if (!s || (!empty && !*s) || strnlen(s,max+1)>max) return 0;
   for (const unsigned char *p=(const unsigned char *)s;*p;p++) if (*p<32 || *p==127) return 0;
   return 1;
}
static int endpoint(const char *url)
{
   if (!url || strlen(url)>4096) return 0;
   GUri *uri=g_uri_parse(url,G_URI_FLAGS_NONE,NULL); if (!uri) return 0;
   const char *scheme=g_uri_get_scheme(uri), *host=g_uri_get_host(uri);
   int valid=scheme && host && *host && !g_uri_get_userinfo(uri) && !g_uri_get_fragment(uri) &&
      (!strcmp(scheme,"https") || (!strcmp(scheme,"http") && !strcmp(host,"127.0.0.1")));
   g_uri_unref(uri); return valid;
}
static char *base64url(const unsigned char *bytes,size_t n)
{
   char *out=g_base64_encode(bytes,n);
   for (char *p=out;*p;p++) { if (*p=='+') *p='-'; else if (*p=='/') *p='_'; else if (*p=='=') { *p=0; break; } }
   return out;
}
static char *nonce(void)
{
   unsigned char bytes[32]; size_t used=0;
   while (used<sizeof bytes) {
      ssize_t n=getrandom(bytes+used,sizeof bytes-used,0);
      if (n<0 && errno==EINTR) continue;
      if (n<=0) return NULL;
      used+=(size_t)n;
   }
   return base64url(bytes,sizeof bytes);
}
static void parameter(GString *form,const char *name,const char *value)
{
   char *escaped=g_uri_escape_string(value ? value : "",NULL,FALSE);
   if (form->len) g_string_append_c(form,'&');
   g_string_append_printf(form,"%s=%s",name,escaped); g_free(escaped);
}
static int cancelled(Job *j)
{ return atomic_load(&j->cancelled); }
static size_t received(char *bytes,size_t size,size_t count,void *data)
{
   Job *j=data;
   if (cancelled(j) || (count && size>SIZE_MAX/count)) return 0;
   size_t n=size*count;
   if (n>RESPONSE_LIMIT-j->response->len) { fail(j,"OAuth response exceeds size limit"); return 0; }
   g_string_append_len(j->response,bytes,n); return n;
}
static int progress(void *data,curl_off_t a,curl_off_t b,curl_off_t c,curl_off_t d)
{ (void)a;(void)b;(void)c;(void)d; return cancelled(data); }
static json_object *request(Job *j,const char *url,const char *form,const char *bearer,int revoke)
{
   CURL *curl=curl_easy_init(); if (!curl) { fail(j,"Could not initialize OAuth transfer"); return NULL; }
   explicit_bzero(j->response->str,j->response->len);
   g_string_truncate(j->response,0);
   curl_easy_setopt(curl,CURLOPT_URL,url); curl_easy_setopt(curl,CURLOPT_PROTOCOLS_STR,"http,https");
   curl_easy_setopt(curl,CURLOPT_FOLLOWLOCATION,0L); curl_easy_setopt(curl,CURLOPT_NOSIGNAL,1L);
   curl_easy_setopt(curl,CURLOPT_SSL_VERIFYPEER,1L); curl_easy_setopt(curl,CURLOPT_SSL_VERIFYHOST,2L);
   if (j->config.ca_file) curl_easy_setopt(curl,CURLOPT_CAINFO,j->config.ca_file);
   curl_easy_setopt(curl,CURLOPT_TIMEOUT_MS,(long)(j->config.request_timeout*1000));
   curl_easy_setopt(curl,CURLOPT_CONNECTTIMEOUT_MS,(long)(j->config.request_timeout*1000));
   curl_easy_setopt(curl,CURLOPT_WRITEFUNCTION,received); curl_easy_setopt(curl,CURLOPT_WRITEDATA,j);
   curl_easy_setopt(curl,CURLOPT_NOPROGRESS,0L); curl_easy_setopt(curl,CURLOPT_XFERINFOFUNCTION,progress); curl_easy_setopt(curl,CURLOPT_XFERINFODATA,j);
   struct curl_slist *headers=NULL; char *authorization=NULL;
   if (form) { curl_easy_setopt(curl,CURLOPT_POSTFIELDS,form); headers=curl_slist_append(headers,"Content-Type: application/x-www-form-urlencoded"); }
   if (bearer) { authorization=g_strdup_printf("Authorization: Bearer %s",bearer); headers=curl_slist_append(headers,authorization); }
   headers=curl_slist_append(headers,"Accept: application/json"); curl_easy_setopt(curl,CURLOPT_HTTPHEADER,headers);
   CURLcode rc=curl_easy_perform(curl); long status=0; curl_easy_getinfo(curl,CURLINFO_RESPONSE_CODE,&status);
   curl_slist_free_all(headers); if (authorization) { explicit_bzero(authorization,strlen(authorization)); g_free(authorization); }
   curl_easy_cleanup(curl);
   if (cancelled(j)) { fail(j,"Authorization cancelled"); return NULL; }
   if (rc!=CURLE_OK) {
      fail(j,rc==CURLE_OPERATION_TIMEDOUT ? "OAuth request timed out; retry sign-in" :
         rc==CURLE_PEER_FAILED_VERIFICATION ? "OAuth TLS verification failed" : "OAuth request failed; check the connection"); return NULL;
   }
   if (revoke && status==200) return json_object_new_object();
   json_tokener *parser=json_tokener_new_ex(16); json_tokener_set_flags(parser,JSON_TOKENER_STRICT);
   json_object *obj=json_tokener_parse_ex(parser,j->response->str,(int)j->response->len);
   size_t used=json_tokener_get_parse_end(parser);
   while (used<j->response->len && g_ascii_isspace(j->response->str[used])) used++;
   int valid=json_tokener_get_error(parser)==json_tokener_success && used==j->response->len && obj && json_object_is_type(obj,json_type_object);
   json_tokener_free(parser);
   if (!valid) { if (obj) json_object_put(obj); fail(j,"Invalid OAuth response"); return NULL; }
   if (status!=200) {
      json_object *code=NULL;
      const char *value=json_object_object_get_ex(obj,"error",&code) && json_object_is_type(code,json_type_string) ? json_object_get_string(code) : "";
      fail(j,!strcmp(value,"invalid_grant") ? "Authorization expired or revoked; sign in again" :
         !strcmp(value,"invalid_client") ? "OAuth client registration rejected; check the desktop client settings" :
         !strcmp(value,"access_denied") ? "Authorization denied" : "OAuth provider rejected the request");
      json_object_put(obj); return NULL;
   }
   return obj;
}
static const char *string_member(json_object *obj,const char *name,size_t max)
{
   json_object *value=NULL;
   if (!json_object_object_get_ex(obj,name,&value) || !json_object_is_type(value,json_type_string)) return NULL;
   const char *text=json_object_get_string(value);
   return text && strlen(text)==(size_t)json_object_get_string_len(value) && value_valid(text,max,0) ? text : NULL;
}
static int has_scope(const char *scopes,const char *wanted)
{
   char **words=g_strsplit(scopes," ",-1); int found=0;
   for (char **p=words;*p;p++) if (!strcmp(*p,wanted)) found=1;
   g_strfreev(words); return found;
}
static int token_result(Job *j,json_object *obj)
{
   const char *access=string_member(obj,"access_token",8192), *type=string_member(obj,"token_type",32);
   const char *refresh=string_member(obj,"refresh_token",8192), *scope=string_member(obj,"scope",4096);
   json_object *expires=NULL,*refresh_value=NULL;
   int refresh_present=json_object_object_get_ex(obj,"refresh_token",&refresh_value);
   if (!access || !type || g_ascii_strcasecmp(type,"Bearer") || strchr(access,' ') ||
       !json_object_object_get_ex(obj,"expires_in",&expires) || !json_object_is_type(expires,json_type_int) ||
       json_object_get_int64(expires)<1 || json_object_get_int64(expires)>86400 ||
       (j->operation==0 && !refresh) || (refresh_present && !refresh)) { fail(j,"Incomplete OAuth token response; sign in again"); return 0; }
   json_object *scope_value=NULL;
   if ((json_object_object_get_ex(obj,"scope",&scope_value) && !scope) || (scope && !has_scope(scope,MAIL_SCOPE))) { fail(j,"Required Gmail permission was not granted"); return 0; }
   j->result.access_token=g_strdup(access);
   j->result.refresh_token=g_strdup(refresh ? refresh : j->credential);
   j->result.expires_at=time(NULL)+(time_t)json_object_get_int64(expires);
   return 1;
}
static char *decode(const char *text)
{
   char *copy=g_strdup(text); for (char *p=copy;*p;p++) if (*p=='+') *p=' ';
   char *out=g_uri_unescape_string(copy,NULL); g_free(copy); return out;
}
static char *callback_code(Job *j,int client)
{
   char buffer[8193]; size_t used=0;
   gint64 deadline=g_get_monotonic_time()+5*G_TIME_SPAN_SECOND;
   while (!cancelled(j) && used<sizeof buffer-1 && g_get_monotonic_time()<deadline) {
      struct pollfd fd={.fd=client,.events=POLLIN}; if (poll(&fd,1,100)<0 && errno!=EINTR) break;
      ssize_t n=recv(client,buffer+used,sizeof buffer-1-used,MSG_DONTWAIT);
      if (n<0 && (errno==EAGAIN || errno==EWOULDBLOCK || errno==EINTR)) continue;
      if (n<=0) break;
      if (memchr(buffer+used,0,(size_t)n)) break;
      used+=(size_t)n; buffer[used]=0;
      if (strstr(buffer,"\r\n\r\n")) break;
   }
   buffer[used]=0;
   char *code=NULL,*state=NULL,*error=NULL;
   int valid=0;
   if (strncmp(buffer,"GET /oauth2/callback?",21) || !strstr(buffer,"\r\n\r\n")) goto answer;
   GUri *redirect=g_uri_parse(j->redirect,G_URI_FLAGS_NONE,NULL);
   char expected[80]; snprintf(expected,sizeof expected,"Host: 127.0.0.1:%d",g_uri_get_port(redirect));
   g_uri_unref(redirect);
   int host_count=0; char *header=strstr(buffer,"\r\n");
   while (header && header[2] && header[2]!='\r') {
      header+=2; char *end=strstr(header,"\r\n"); if (!end) break;
      if (!g_ascii_strncasecmp(header,"Host:",5)) {
         if ((size_t)(end-header)!=strlen(expected) || g_ascii_strncasecmp(header,expected,strlen(expected))) goto answer;
         host_count++;
      }
      header=end;
   }
   if (host_count!=1) goto answer;
   char *target=buffer+21, *space=strchr(target,' ');
   if (!space || strncmp(space," HTTP/1.",8)) goto answer;
   *space=0;
   char **pairs=g_strsplit(target,"&",32);
   for (char **p=pairs;*p;p++) {
      char *equal=strchr(*p,'='); if (!equal) continue; *equal++=0;
      char **slot=!strcmp(*p,"state") ? &state : !strcmp(*p,"code") ? &code : !strcmp(*p,"error") ? &error : NULL;
      if (slot) { if (*slot) { fail(j,"Duplicate authorization callback parameter"); break; } *slot=decode(equal); }
   }
   g_strfreev(pairs);
   if (!state || strlen(state)!=strlen(j->state)) fail(j,"Authorization state mismatch; retry sign-in");
   else {
      unsigned char different=0; for (size_t i=0;state[i];i++) different|=(unsigned char)(state[i]^j->state[i]);
      if (different) fail(j,"Authorization state mismatch; retry sign-in");
      else if (error) fail(j,!strcmp(error,"access_denied") ? "Authorization denied" : "Authorization callback failed");
      else if (!value_valid(code,4096,0)) fail(j,"Authorization code missing or invalid");
      else valid=!j->error;
   }
answer:
   {
      const char *reply=valid ? "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nConnection: close\r\n\r\nAuthorization received. Return to eflmail." :
                               "HTTP/1.1 400 Bad Request\r\nConnection: close\r\n\r\nInvalid authorization callback.";
      (void)send(client,reply,strlen(reply),MSG_NOSIGNAL); close(client);
   }
   g_free(state); g_free(error); if (!valid) { g_free(code); return NULL; } return code;
}
static char *wait_code(Job *j)
{
   gint64 deadline=g_get_monotonic_time()+(gint64)(j->config.authorization_timeout*G_TIME_SPAN_SECOND);
   while (!cancelled(j) && !j->error && g_get_monotonic_time()<deadline) {
      struct pollfd fd={.fd=j->listener,.events=POLLIN};
      if (poll(&fd,1,100)<0 && errno!=EINTR) { fail(j,"Authorization callback listener failed"); break; }
      int client=accept4(j->listener,NULL,NULL,SOCK_NONBLOCK|SOCK_CLOEXEC);
      if (client<0) { if (errno==EAGAIN || errno==EWOULDBLOCK || errno==EINTR) continue; fail(j,"Authorization callback listener failed"); break; }
      char *code=callback_code(j,client); if (code) return code;
   }
   fail(j,cancelled(j) ? "Authorization cancelled" : "Authorization timed out; retry sign-in"); return NULL;
}
typedef struct { GMainLoop *loop; int ok; } Browser;
static void browser_done(GObject *source,GAsyncResult *result,void *data)
{
   (void)source; Browser *b=data; GError *error=NULL;
   b->ok=g_app_info_launch_default_for_uri_finish(result,&error); g_clear_error(&error); g_main_loop_quit(b->loop);
}
static int open_browser(Job *j)
{
   GMainContext *context=g_main_context_new(); g_main_context_push_thread_default(context);
   Browser b={.loop=g_main_loop_new(context,FALSE)};
   g_app_info_launch_default_for_uri_async(j->url,NULL,j->cancel,browser_done,&b); g_main_loop_run(b.loop);
   g_main_loop_unref(b.loop); g_main_context_pop_thread_default(context); g_main_context_unref(context);
   if (!b.ok) fail(j,cancelled(j) ? "Authorization cancelled" : "Could not open the system browser; check its desktop configuration");
   return b.ok;
}
static void work(void *data,Ecore_Thread *thread)
{
   Job *j=data; (void)thread;
   GString *form=g_string_new(NULL);
   if (j->operation==0) {
      if (j->browser && !open_browser(j)) goto done;
      char *code=wait_code(j); if (!code) goto done;
      parameter(form,"grant_type","authorization_code"); parameter(form,"code",code);
      parameter(form,"redirect_uri",j->redirect); parameter(form,"code_verifier",j->verifier);
      explicit_bzero(code,strlen(code)); g_free(code);
      close(j->listener); j->listener=-1;
   } else if (j->operation==1) {
      parameter(form,"grant_type","refresh_token"); parameter(form,"refresh_token",j->credential);
   } else parameter(form,"token",j->credential);
   if (j->operation!=2) { parameter(form,"client_id",j->config.client_id); if (j->config.client_secret && *j->config.client_secret) parameter(form,"client_secret",j->config.client_secret); }
   json_object *obj=request(j,j->operation==2 ? j->config.revoke_url : j->config.token_url,form->str,NULL,j->operation==2);
   if (!obj) goto done;
   if (j->operation==2) { json_object_put(obj); goto done; }
   int ok=token_result(j,obj); json_object_put(obj); if (!ok) goto done;
   if (j->operation==0) {
      obj=request(j,j->config.userinfo_url,NULL,j->result.access_token,0); if (!obj) goto done;
      const char *email=string_member(obj,"email",254), *subject=string_member(obj,"sub",255); json_object *verified=NULL;
      if (!email || !subject || !strchr(email,'@') || strchr(email,' ') ||
          !json_object_object_get_ex(obj,"email_verified",&verified) || !json_object_is_type(verified,json_type_boolean) || !json_object_get_boolean(verified))
         fail(j,"Verified Google account identity was not returned");
      else if (j->config.login_hint && *j->config.login_hint && g_ascii_strcasecmp(email,j->config.login_hint))
         fail(j,"A different Google account was authorized; select the requested account");
      else { j->result.email=g_strdup(email); j->result.subject=g_strdup(subject); }
      json_object_put(obj);
   }
done:
   explicit_bzero(form->str,form->len); g_string_free(form,TRUE);
}
static void config_clear(Eflmail_OAuth_Config *c)
{
   if (c->client_secret) explicit_bzero((char *)c->client_secret,strlen(c->client_secret));
   g_free((char *)c->client_id); g_free((char *)c->client_secret); g_free((char *)c->login_hint);
   g_free((char *)c->authorize_url); g_free((char *)c->token_url); g_free((char *)c->userinfo_url); g_free((char *)c->revoke_url); g_free((char *)c->ca_file);
}
static void complete(void *data,Ecore_Thread *thread)
{
   Job *j=data; (void)thread;
   if (cancelled(j)) { g_free(j->error); j->error=g_strdup("Authorization cancelled"); }
   if (j->owner) {
      Eflmail_OAuth *f=j->owner; f->job=NULL; f->result=j->result; memset(&j->result,0,sizeof j->result);
      f->error=j->error; j->error=NULL;
      if (f->done) f->done(f->data,f->error ? NULL : &f->result,f->error);
   }
   if (j->listener>=0) close(j->listener);
   eflmail_oauth_result_clear(&j->result); config_clear(&j->config);
   if (j->credential) explicit_bzero(j->credential,strlen(j->credential));
   if (j->verifier) explicit_bzero(j->verifier,strlen(j->verifier));
   if (j->response) { explicit_bzero(j->response->str,j->response->len); g_string_free(j->response,TRUE); }
   g_free(j->credential); g_free(j->url); g_free(j->redirect); g_free(j->state); g_free(j->verifier); g_free(j->error);
   g_object_unref(j->cancel); free(j); curl_global_cleanup();
}
static Eflmail_OAuth *start(const Eflmail_OAuth_Config *c,int op,const char *credential,int browser,
   void (*done)(void *,const Eflmail_OAuth_Result *,const char *),void *data,char **error)
{
   *error=NULL;
   if (!c || !value_valid(c->client_id,1024,0) || (c->client_secret && !value_valid(c->client_secret,4096,1)) ||
       (c->login_hint && !value_valid(c->login_hint,254,1)) || !endpoint(c->authorize_url) || !endpoint(c->token_url) || !endpoint(c->userinfo_url) || !endpoint(c->revoke_url) ||
       !isfinite(c->request_timeout) || c->request_timeout<0.05 || c->request_timeout>60 || !isfinite(c->authorization_timeout) || c->authorization_timeout<0.1 || c->authorization_timeout>300 ||
       (op && !value_valid(credential,8192,0))) { *error=g_strdup("Invalid OAuth settings; configure a registered desktop client"); return NULL; }
   if (curl_global_init(CURL_GLOBAL_DEFAULT)) { *error=g_strdup("Could not initialize OAuth"); return NULL; }
   Eflmail_OAuth *f=calloc(1,sizeof *f); Job *j=calloc(1,sizeof *j);
   if (!f || !j) { free(f); free(j); curl_global_cleanup(); return NULL; }
   j->listener=-1; j->cancel=g_cancellable_new(); atomic_init(&j->cancelled,0);
   j->operation=op; j->browser=browser; j->credential=g_strdup(credential); j->response=g_string_new(NULL);
   j->config=*c;
#define COPY(field) j->config.field=g_strdup(c->field)
   COPY(client_id); COPY(client_secret); COPY(login_hint); COPY(authorize_url); COPY(token_url); COPY(userinfo_url); COPY(revoke_url); COPY(ca_file);
#undef COPY
   if (!op) {
      j->state=nonce(); j->verifier=nonce();
      j->listener=socket(AF_INET,SOCK_STREAM|SOCK_CLOEXEC,0);
      struct sockaddr_in addr={.sin_family=AF_INET,.sin_addr.s_addr=htonl(INADDR_LOOPBACK)}; socklen_t len=sizeof addr;
      if (!j->state || !j->verifier || j->listener<0 || bind(j->listener,(struct sockaddr *)&addr,sizeof addr) || listen(j->listener,4) || getsockname(j->listener,(struct sockaddr *)&addr,&len)) {
         *error=g_strdup("Could not create authorization callback listener"); goto bad;
      }
      /* The listener itself must be nonblocking after poll to remain cancellable. */
      int flags=fcntl(j->listener,F_GETFL); if (flags<0 || fcntl(j->listener,F_SETFL,flags|O_NONBLOCK)<0) { *error=g_strdup("Could not configure callback listener"); goto bad; }
      j->redirect=g_strdup_printf("http://127.0.0.1:%u/oauth2/callback",ntohs(addr.sin_port));
      GChecksum *sum=g_checksum_new(G_CHECKSUM_SHA256); g_checksum_update(sum,(const guchar *)j->verifier,strlen(j->verifier));
      unsigned char digest[32]; gsize n=sizeof digest; g_checksum_get_digest(sum,digest,&n); g_checksum_free(sum);
      char *challenge=base64url(digest,n); GString *query=g_string_new(NULL);
      parameter(query,"client_id",c->client_id); parameter(query,"redirect_uri",j->redirect); parameter(query,"response_type","code");
      parameter(query,"scope",SCOPES); parameter(query,"state",j->state); parameter(query,"code_challenge",challenge); parameter(query,"code_challenge_method","S256");
      parameter(query,"access_type","offline"); parameter(query,"prompt","consent select_account"); if (c->login_hint && *c->login_hint) parameter(query,"login_hint",c->login_hint);
      j->url=g_strdup_printf("%s?%s",c->authorize_url,query->str); g_string_free(query,TRUE); g_free(challenge); f->url=g_strdup(j->url);
   }
   f->done=done; f->data=data; j->owner=f; f->job=j;
   j->thread=ecore_thread_run(work,complete,complete,j);
   if (!j->thread) { *error=g_strdup("Could not start OAuth worker"); goto bad; }
   return f;
bad:
   j->owner=NULL; complete(j,NULL); g_free(f->url); free(f); return NULL;
}
Eflmail_OAuth *eflmail_oauth_authorize(const Eflmail_OAuth_Config *c,int browser,void (*done)(void *,const Eflmail_OAuth_Result *,const char *),void *data,char **error)
{ return start(c,0,NULL,browser,done,data,error); }
Eflmail_OAuth *eflmail_oauth_refresh(const Eflmail_OAuth_Config *c,const char *token,void (*done)(void *,const Eflmail_OAuth_Result *,const char *),void *data,char **error)
{ return start(c,1,token,0,done,data,error); }
Eflmail_OAuth *eflmail_oauth_revoke(const Eflmail_OAuth_Config *c,const char *token,void (*done)(void *,const Eflmail_OAuth_Result *,const char *),void *data,char **error)
{ return start(c,2,token,0,done,data,error); }
const char *eflmail_oauth_authorization_url(const Eflmail_OAuth *f) { return f ? f->url : NULL; }
void eflmail_oauth_cancel(Eflmail_OAuth *f)
{ if (f && f->job) { atomic_store(&f->job->cancelled,1); g_cancellable_cancel(f->job->cancel); ecore_thread_cancel(f->job->thread); } }
void eflmail_oauth_free(Eflmail_OAuth *f)
{
   if (!f) return;
   if (f->job) { f->job->owner=NULL; eflmail_oauth_cancel(f); }
   eflmail_oauth_result_clear(&f->result); g_free(f->url); g_free(f->error); free(f);
}
