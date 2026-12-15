#define _GNU_SOURCE
#include "offline.h"
#include "message.h"
#include <Ecore.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <sys/stat.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
typedef struct Job Job;
struct Eflmail_Offline {
   Job *job,*pending;
   char *directory,*profile_key,*email; int explicit_directory;
   Eflmail_Stored_Account metadata; char account_id[33];
   void (*done)(void *,const Eflmail_Offline_Result *,const char *); void *data;
};
struct Job {
   Eflmail_Offline *owner; Ecore_Thread *thread; atomic_bool cancelled;
   char *directory,*profile_key,*email; int explicit_directory;
   Eflmail_Stored_Account metadata;
   Eflmail_Offline_Request request; Eflmail_Offline_Result result;
   Eflmail_Folder_Directory folder_names;
   char *label_provider,*label_removed,*label_destination;
   char *mailbox,*after,*error,*text,*decode_error; void *raw;
};
static void metadata_copy(Eflmail_Stored_Account *out,const Eflmail_Stored_Account *in)
{ *out=*in; out->label=g_strdup(in->label); out->username=g_strdup(in->username); out->imap_host=g_strdup(in->imap_host); out->smtp_host=g_strdup(in->smtp_host); }
static void work(void *data,Ecore_Thread *thread)
{
   Job *j=data; (void)thread; Eflmail_Offline_Request *q=&j->request; Eflmail_Offline_Result *r=&j->result;
   if (atomic_load(&j->cancelled)) { r->status=EFLMAIL_STORE_CANCELLED; return; }
   struct stat st;
   if ((!j->explicit_directory && g_mkdir_with_parents(j->directory,0700)<0) || lstat(j->directory,&st) ||
       !S_ISDIR(st.st_mode) || st.st_uid!=getuid() || (st.st_mode&0077)) { r->status=EFLMAIL_STORE_IO; return; }
   char *path=g_build_filename(j->directory,"accounts.sqlite",NULL); Eflmail_Store *store=NULL;
   r->status=eflmail_store_open(path,&store); g_free(path); if (r->status) return;
   char id[33]; memcpy(id,j->metadata.id,33);
   if (!*id) r->status=j->email ? eflmail_store_google_account(store,j->email,NULL,id) : eflmail_store_imap_account(store,j->profile_key,&j->metadata,id);
   if (!r->status) r->status=eflmail_store_account_get(store,id,&r->account);
   if (r->status) goto done;
   if (q->op==EFLMAIL_CACHE_DIRECTORY) {
      r->status=eflmail_store_folder_directory_set(store,id,q->directory_names,q->directory_count,&j->cancelled);goto done;
   }
   if (q->op==EFLMAIL_CACHE_OPEN) {
      r->status=eflmail_store_folder_directory_get(store,id,&r->directory);
      if (!r->status) r->status=eflmail_store_mailboxes_page(store,id,j->after,&r->folders);
      goto done;
   }
   if (q->op==EFLMAIL_CACHE_SELECT) {
      r->status=eflmail_store_mailbox_find(store,id,j->mailbox,&r->state);
      if (!r->status) r->status=eflmail_store_cached_page(store,&r->state.scope,0,0,50,&r->page);
   } else {
      if (strcmp(id,q->scope.account_id)) { r->status=EFLMAIL_STORE_INVALID; goto done; }
      r->status=eflmail_store_mailbox_get(store,id,q->scope.mailbox_id,&r->state);
      if (!r->status && (r->state.scope.generation!=q->scope.generation || r->state.scope.uidvalidity!=q->scope.uidvalidity)) r->status=EFLMAIL_STORE_STALE;
      if (r->status) goto done;
      switch (q->op) {
         case EFLMAIL_CACHE_PAGE: r->status=eflmail_store_cached_page(store,&q->scope,q->cursor,q->newer,50,&r->page); break;
         case EFLMAIL_CACHE_GET: {
            void *raw=NULL; size_t n=0; r->status=eflmail_store_body_get(store,&q->scope,q->uid,&raw,&n);
            if (r->status==EFLMAIL_STORE_NOT_FOUND) { r->missing=1; r->status=0; }
            else if (!r->status) { r->content=eflmail_message_parse(raw,n,&j->decode_error);
               if (r->content) j->text=strdup(r->content->text ? r->content->text : r->content->html ? "HTML message: use View HTML to display formatting." : "Message contains attachments only.");
               r->text=j->text ? j->text : j->decode_error; }
            free(raw); break;
         }
         case EFLMAIL_CACHE_PUT:
            r->status=eflmail_store_body_put(store,&q->scope,q->uid,j->raw,q->length,&j->cancelled);
            if (r->status==EFLMAIL_STORE_INVALID) eflmail_store_body_error(store,&q->scope,q->uid,"Incomplete or unsupported body; retry after reconnecting");
            break;
         case EFLMAIL_CACHE_ERROR: r->status=eflmail_store_body_error(store,&q->scope,q->uid,j->error); break;
         case EFLMAIL_CACHE_STATS: break;
         case EFLMAIL_CACHE_POLICY: r->status=eflmail_store_policy_set(store,id,q->account_policy ? NULL : q->scope.mailbox_id,q->policy,&j->cancelled); break;
         case EFLMAIL_CACHE_BUDGET: r->status=eflmail_store_cache_budget(store,id,q->budget,&j->cancelled); break;
         case EFLMAIL_CACHE_PIN: r->status=eflmail_store_body_pin(store,&q->scope,q->uid,q->pin,&j->cancelled); break;
         case EFLMAIL_CACHE_LABEL:
            r->status=eflmail_store_label_apply(store,&q->labels,&j->cancelled);
            if (!r->status) r->status=eflmail_store_mailbox_get(store,id,q->scope.mailbox_id,&r->state);
            break;
         case EFLMAIL_CACHE_SEEN: case EFLMAIL_CACHE_OBSERVED_SEEN:
            r->status=eflmail_store_seen_observe(store,&q->scope,q->scan_revision,q->uid,q->seen,&j->cancelled); break;
         case EFLMAIL_CACHE_CLEAR: r->status=eflmail_store_cache_clear(store,id,&j->cancelled); break;
         case EFLMAIL_CACHE_RETRY: r->status=eflmail_store_body_retry(store,&q->scope); break;
         default: r->status=EFLMAIL_STORE_INVALID; break;
      }
   }
   if (!r->status && q->op!=EFLMAIL_CACHE_SELECT && q->op!=EFLMAIL_CACHE_PAGE)
      r->status=eflmail_store_cached_page(store,&r->state.scope,q->cursor,0,50,&r->page);
   if (!r->status) r->status=eflmail_store_cache_stats(store,&r->state.scope,&r->stats);
   if (!r->status) {
      int rc=eflmail_store_body_next(store,&r->state.scope,&r->next_uid);
      if (rc!=0 && rc!=EFLMAIL_STORE_NOT_FOUND) r->status=rc;
   }
done:
   eflmail_store_close(store);
}
static int launch(Eflmail_Offline *,Job *);
static void complete(void *data,Ecore_Thread *thread)
{
   Job *j=data; (void)thread; Eflmail_Offline *o=j->owner;
   if (o) {
      o->job=NULL;
      if (atomic_load(&j->cancelled)) j->result.status=EFLMAIL_STORE_CANCELLED;
      if (*j->result.account.id) memcpy(o->account_id,j->result.account.id,33);
      if (o->pending) { Job *pending=o->pending; o->pending=NULL; if (launch(o,pending)<0) j->result.status=EFLMAIL_STORE_ERROR; }
      if (o->done) o->done(o->data,&j->result,j->result.status ? eflmail_store_result_string(j->result.status) : NULL);
   }
   eflmail_stored_account_clear(&j->metadata); eflmail_stored_account_clear(&j->result.account);
   eflmail_folder_directory_clear(&j->folder_names);eflmail_folder_directory_clear(&j->result.directory);
   eflmail_message_page_clear(&j->result.page); eflmail_mailbox_page_clear(&j->result.folders);
   g_free(j->label_provider); g_free(j->label_removed); g_free(j->label_destination);
   g_free(j->directory); g_free(j->profile_key); g_free(j->email); g_free(j->mailbox); g_free(j->after); g_free(j->error);
   eflmail_content_unref(j->result.content); free(j->text); free(j->decode_error); free(j->raw); free(j);
}
static int launch(Eflmail_Offline *o,Job *j)
{
   o->job=j; j->thread=ecore_thread_run(work,complete,complete,j);
   if (!j->thread) { o->job=NULL; j->owner=NULL; complete(j,NULL); return -1; }
   return 0;
}
Eflmail_Offline *eflmail_offline_new(const Eflmail_Offline_Config *c,void (*done)(void *,const Eflmail_Offline_Result *,const char *),void *data)
{
   if (!c || (c->account_id && (strlen(c->account_id)!=32 || strspn(c->account_id,"0123456789abcdef")!=32)) ||
       (!c->account_id && !c->google_email && (!c->profile_key || strlen(c->profile_key)!=64))) return NULL;
   Eflmail_Offline *o=calloc(1,sizeof *o); if (!o) return NULL;
   o->directory=c->directory ? g_strdup(c->directory) : g_build_filename(g_get_user_data_dir(),"eflmail",NULL); o->explicit_directory=c->directory!=NULL;
   o->profile_key=g_strdup(c->profile_key); o->email=g_strdup(c->google_email); metadata_copy(&o->metadata,&c->metadata);
   if (c->account_id) memcpy(o->account_id,c->account_id,33);
   o->done=done; o->data=data; return o;
}
int eflmail_offline_submit(Eflmail_Offline *o,const Eflmail_Offline_Request *q)
{
   int writing=q && (q->op==EFLMAIL_CACHE_PUT || q->op==EFLMAIL_CACHE_ERROR);
   if (!o || !q || o->pending || (o->job && !writing) || q->length>EFLMAIL_CACHE_BODY_MAX || (q->length && !q->raw)) return -1;
   if (q->op==EFLMAIL_CACHE_DIRECTORY) {
      if (q->directory_count>EFLMAIL_FOLDER_DIRECTORY_MAX || (q->directory_count && !q->directory_names)) return -1;
      for (size_t i=0;i<q->directory_count;i++) if (!q->directory_names[i] || !*q->directory_names[i] || strnlen(q->directory_names[i],4097)>4096) return -1;
   }
   Job *j=calloc(1,sizeof *j); if (!j) return -1;
   j->owner=o; atomic_init(&j->cancelled,0); j->directory=g_strdup(o->directory); j->explicit_directory=o->explicit_directory;
   j->profile_key=g_strdup(o->profile_key); j->email=g_strdup(o->email); metadata_copy(&j->metadata,&o->metadata); memcpy(j->metadata.id,o->account_id,33);
   j->request=*q;
   if (q->op==EFLMAIL_CACHE_DIRECTORY && q->directory_count) {
      j->folder_names.names=calloc(q->directory_count,sizeof *j->folder_names.names);
      if (!j->folder_names.names) { j->owner=NULL;complete(j,NULL);return -1; }
      for (size_t i=0;i<q->directory_count;i++) {
         char *copy=strdup(q->directory_names[i]);
         if (!copy) { j->owner=NULL;complete(j,NULL);return -1; }
         j->folder_names.names[j->folder_names.count++]=copy;
      }
      j->request.directory_names=(const char *const *)j->folder_names.names;
   }
   if (q->op==EFLMAIL_CACHE_LABEL) {
      j->label_provider=g_strdup(q->labels.provider_id); j->label_removed=g_strdup(q->labels.removed_folder); j->label_destination=g_strdup(q->labels.destination);
      j->request.labels.provider_id=j->label_provider; j->request.labels.removed_folder=j->label_removed; j->request.labels.destination=j->label_destination;
   } j->mailbox=g_strdup(q->mailbox); j->after=g_strdup(q->after_folder); j->error=g_strdup(q->error);
   if (q->length) { j->raw=malloc(q->length); if (!j->raw) { j->owner=NULL; complete(j,NULL); return -1; } memcpy(j->raw,q->raw,q->length); }
   j->result.directory_revision=q->directory_revision;
   j->result.op=q->op; j->result.uid=q->uid; j->result.serial=q->serial; j->result.seen=q->seen;
   if (o->job) { o->pending=j; return 0; }
   return launch(o,j);
}
int eflmail_offline_busy(const Eflmail_Offline *o) { return o && o->job; }
void eflmail_offline_free(Eflmail_Offline *o)
{
   if (!o) return;
   if (o->pending) { o->pending->owner=NULL; complete(o->pending,NULL); }
   if (o->job) { o->job->owner=NULL; atomic_store(&o->job->cancelled,1); ecore_thread_cancel(o->job->thread); }
   eflmail_stored_account_clear(&o->metadata); g_free(o->directory); g_free(o->profile_key); g_free(o->email); free(o);
}
