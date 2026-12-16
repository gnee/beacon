#define _GNU_SOURCE
#include "google.h"
#include "secrets.h"
#include "store.h"
#include <Ecore.h>
#include <glib/gstdio.h>
#include <sys/stat.h>
#include <unistd.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

typedef struct Work Work;
struct Eflmail_Google {
   Work *work;
   void (*done)(void *,const Eflmail_Google_Result *,const char *); void *data;
   Eflmail_Google_Result result; char *email,*token,*error;
};
struct Work {
   Eflmail_Google *owner; Eflmail_Google_Action action;
   Ecore_Thread *thread; Eflmail_OAuth *flow;
   Eflmail_Google_Options options; GCancellable *cancel; atomic_bool cancelled;
   int stage; /* 0 load, 1 save authorized/refreshed, 2 remove */
   char *directory,*error,*access; time_t expires;
   char id[33]; Eflmail_Secret secret;
};
/* Main-loop reservations also cover detached/cancelling workers. A refresh must
 * not overwrite a simultaneous rotation or recreate a revoked secret bundle. */
static GList *operations;
static void fail(Work *w,const char *s) { if (!w->error) w->error=g_strdup(s); }
static int stopped(Work *w) { return atomic_load(&w->cancelled); }
static void cleanup(Work *w)
{
   operations=g_list_remove(operations,w);
   eflmail_oauth_free(w->flow); eflmail_secret_clear(&w->secret);
   if (w->access) explicit_bzero(w->access,strlen(w->access));
   g_free(w->access);
   Eflmail_OAuth_Config *c=&w->options.oauth;
   if (c->client_secret) explicit_bzero((char *)c->client_secret,strlen(c->client_secret));
#define DROP(field) g_free((char *)c->field)
   DROP(client_id); DROP(client_secret); DROP(login_hint); DROP(authorize_url); DROP(token_url); DROP(userinfo_url); DROP(revoke_url); DROP(ca_file);
#undef DROP
   g_free((char *)w->options.client_source_id); g_free(w->directory); g_free(w->error); g_object_unref(w->cancel); free(w);
}
static void deliver(Work *w)
{
   Eflmail_Google *g=w->owner;
   if (g) {
      g->work=NULL;
      if (stopped(w)) { g_free(w->error); w->error=g_strdup("Account operation cancelled"); }
      g->error=w->error; w->error=NULL;
      g->email=g_strdup(w->secret.email); g->token=w->access; w->access=NULL;
      memcpy(g->result.account_id,w->id,sizeof w->id);
      g->result.email=g->email; g->result.access_token=g->token; g->result.expires_at=w->expires;
      g->result.revoked=w->action==EFLMAIL_GOOGLE_REVOKE;
   }
   cleanup(w);
   if (g && g->done) g->done(g->data,g->error ? NULL : &g->result,g->error);
}
static void worker(void *data,Ecore_Thread *thread)
{
   Work *w=data; (void)thread;
   if (stopped(w) || w->error || w->stage<0) return;
   struct stat st;
   /* The default app directory may be created; an explicit test path must exist.
    * lstat rejects symlinks, including symlinks to a private directory. */
   if (w->options.directory==NULL && g_mkdir_with_parents(w->directory,0700)<0) { fail(w,"Could not create private account directory"); return; }
   if (lstat(w->directory,&st) || !S_ISDIR(st.st_mode) || st.st_uid!=getuid() || (st.st_mode&0077)) {
      fail(w,"Account directory must be private, owned by you and not a symlink"); return;
   }
   char *path=g_build_filename(w->directory,"accounts.sqlite",NULL); Eflmail_Store *store=NULL;
   int rc=eflmail_store_open(path,&store); g_free(path);
   if (rc) { fail(w,eflmail_store_result_string(rc)); return; }
   if (w->stage==3) {
      Eflmail_Stored_Account source={0};Eflmail_Secret registration={0};char checked[33];
      rc=eflmail_store_account_get(store,w->options.client_source_id,&source);
      if (rc || source.provider!=EFLMAIL_PROVIDER_GMAIL) fail(w,"Choose an existing Google account or enter the desktop client ID in Advanced settings");
      else if (!eflmail_secret_get(source.id,&registration,w->cancel,&w->error)) {
         if (!registration.email || !registration.subject || !registration.client_id || !*registration.client_id ||
             g_ascii_strcasecmp(source.username,registration.email) ||
             eflmail_store_google_account(store,source.username,registration.subject,checked) || strcmp(checked,source.id))
            fail(w,"Protected Google application registration does not match the saved account");
         else {
            g_free((char *)w->options.oauth.client_id);
            if (w->options.oauth.client_secret) explicit_bzero((char *)w->options.oauth.client_secret,strlen(w->options.oauth.client_secret));
            g_free((char *)w->options.oauth.client_secret);
            w->options.oauth.client_id=g_strdup(registration.client_id);
            w->options.oauth.client_secret=g_strdup(registration.client_secret);
         }
      }
      eflmail_secret_clear(&registration);eflmail_stored_account_clear(&source);
      eflmail_store_close(store);return;
   }
   const char *email=w->stage==1 ? w->secret.email : w->options.oauth.login_hint;
   char found[33]="";
   rc=eflmail_store_google_account(store,email,w->stage==1 ? w->secret.subject : NULL,found);
   if (rc) {
      fail(w,rc==EFLMAIL_STORE_NOT_FOUND ? "No saved Google account with this address; sign in using the browser" :
         rc==EFLMAIL_STORE_INVALID ? "Google account identity mismatch or legacy metadata; authorization was not replaced" : eflmail_store_result_string(rc));
      goto done;
   }
   if (*w->id && strcmp(w->id,found)) { fail(w,"Account identity changed during authorization; retry"); goto done; }
   memcpy(w->id,found,33);
   if (w->stage==0) {
      if (eflmail_secret_get(w->id,&w->secret,w->cancel,&w->error)) goto done;
      char checked[33];
      if (g_ascii_strcasecmp(w->secret.email,email) || eflmail_store_google_account(store,email,w->secret.subject,checked))
         fail(w,"Protected account identity mismatch; authorization was not replaced");
   } else if (w->stage==1) {
      if (!stopped(w)) eflmail_secret_put(w->id,&w->secret,w->cancel,&w->error);
   } else if (!stopped(w)) eflmail_secret_remove(w->id,w->cancel,&w->error);
done:
   eflmail_store_close(store);
}
static void worker_done(void *data,Ecore_Thread *thread);
static void launch_worker(Work *w)
{
   w->thread=ecore_thread_run(worker,worker_done,worker_done,w);
   if (!w->thread) { fail(w,"Could not start credential worker"); deliver(w); }
}
static void oauth_done(void *data,const Eflmail_OAuth_Result *r,const char *error)
{
   Work *w=data;
   if (error) fail(w,error);
   if (w->error || stopped(w)) { /* Defer destruction of the OAuth callback owner. */
      w->stage=-1; launch_worker(w); return;
   }
   if (w->action==EFLMAIL_GOOGLE_REVOKE) w->stage=2;
   else {
      g_free(w->access); w->access=g_strdup(r->access_token); w->expires=r->expires_at;
      if (w->secret.refresh_token) explicit_bzero(w->secret.refresh_token,strlen(w->secret.refresh_token));
      g_free(w->secret.refresh_token); w->secret.refresh_token=g_strdup(r->refresh_token);
      if (w->action==EFLMAIL_GOOGLE_AUTHORIZE) {
         w->secret.email=g_strdup(r->email); w->secret.subject=g_strdup(r->subject);
         w->secret.client_id=g_strdup(w->options.oauth.client_id); w->secret.client_secret=g_strdup(w->options.oauth.client_secret);
      }
      w->stage=1;
   }
   launch_worker(w);
}
static void worker_done(void *data,Ecore_Thread *thread)
{
   Work *w=data; (void)thread; w->thread=NULL;
   if (w->stage==3) {
      if (w->error || stopped(w) || !w->owner) { deliver(w);return; }
      w->stage=0;
      w->flow=eflmail_oauth_authorize(&w->options.oauth,w->options.open_browser,oauth_done,w,&w->error);
      if (!w->flow) deliver(w);
      return;
   }
   if (w->stage!=0 || w->error || stopped(w) || !w->owner) { deliver(w); return; }
   Eflmail_OAuth_Config config=w->options.oauth;
   config.client_id=w->secret.client_id; config.client_secret=w->secret.client_secret;
   w->flow=w->action==EFLMAIL_GOOGLE_CONNECT ?
      eflmail_oauth_refresh(&config,w->secret.refresh_token,oauth_done,w,&w->error) :
      eflmail_oauth_revoke(&config,w->secret.refresh_token,oauth_done,w,&w->error);
   if (!w->flow) deliver(w);
}
Eflmail_Google *eflmail_google_start(const Eflmail_Google_Options *options,Eflmail_Google_Action action,
   void (*done)(void *,const Eflmail_Google_Result *,const char *),void *data,char **error)
{
   *error=NULL;
   const char *email=options ? options->oauth.login_hint : NULL;
   const char *source=options ? options->client_source_id : NULL;
   int source_valid=source && strlen(source)==32 && strspn(source,"0123456789abcdef")==32;
   if (!options || (source && !source_valid) || action<EFLMAIL_GOOGLE_AUTHORIZE || action>EFLMAIL_GOOGLE_REVOKE || !email || !strchr(email,'@') || strlen(email)>254 || strpbrk(email," \r\n\t") ||
       (action==EFLMAIL_GOOGLE_AUTHORIZE && (!options->oauth.client_id || !*options->oauth.client_id) && !source_valid)) {
      *error=g_strdup("Enter the account email and a registered Google desktop client ID for browser sign-in"); return NULL;
   }
   Work *w=calloc(1,sizeof *w); Eflmail_Google *g=calloc(1,sizeof *g);
   if (!w || !g) { free(w); free(g); *error=g_strdup("Could not allocate account operation"); return NULL; }
   w->owner=g; g->work=w; g->done=done; g->data=data; w->action=action; w->options=*options;
   w->options.client_source_id=g_strdup(source);
   w->directory=options->directory ? g_strdup(options->directory) : g_build_filename(g_get_user_data_dir(),"eflmail",NULL);
   w->cancel=g_cancellable_new(); atomic_init(&w->cancelled,0);
   Eflmail_OAuth_Config *c=&w->options.oauth;
#define COPY(field) c->field=g_strdup(options->oauth.field)
   COPY(client_id); COPY(client_secret); COPY(login_hint); COPY(authorize_url); COPY(token_url); COPY(userinfo_url); COPY(revoke_url); COPY(ca_file);
#undef COPY
   char *requested=g_canonicalize_filename(w->directory,NULL);
   for (GList *item=operations;item;item=item->next) {
      Work *other=item->data;char *existing=g_canonicalize_filename(other->directory,NULL);
      int conflict=!strcmp(requested,existing) && !g_ascii_strcasecmp(c->login_hint,other->options.oauth.login_hint);
      g_free(existing);
      if (conflict) {
         g_free(requested);*error=g_strdup("Another operation for this Google account is still finishing; try again when it completes");
         cleanup(w);free(g);return NULL;
      }
   }
   g_free(requested);operations=g_list_prepend(operations,w);
   if (action==EFLMAIL_GOOGLE_AUTHORIZE && (!c->client_id || !*c->client_id)) {
      w->stage=3;launch_worker(w);
   } else if (action==EFLMAIL_GOOGLE_AUTHORIZE) {
      w->flow=eflmail_oauth_authorize(c,options->open_browser,oauth_done,w,&w->error);
      if (!w->flow) { *error=g_strdup(w->error); cleanup(w); free(g); return NULL; }
   } else launch_worker(w);
   return g;
}
void eflmail_google_free(Eflmail_Google *g)
{
   if (!g) return;
   Work *w=g->work;
   if (w) {
      w->owner=NULL; atomic_store(&w->cancelled,1); g_cancellable_cancel(w->cancel);
      if (w->thread) ecore_thread_cancel(w->thread);
      else if (w->flow) eflmail_oauth_cancel(w->flow);
   }
   if (g->token) explicit_bzero(g->token,strlen(g->token));
   g_free(g->token); g_free(g->email); g_free(g->error); free(g);
}

const char *eflmail_google_authorization_url(const Eflmail_Google *g)
{ return g && g->work ? eflmail_oauth_authorization_url(g->work->flow) : NULL; }
int eflmail_google_active(void) { return (int)g_list_length(operations); }
