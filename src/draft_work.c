#define _GNU_SOURCE
#include "draft_work.h"
#include "attachment.h"
#include <Ecore.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <sys/stat.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>

typedef struct Draft_Job Draft_Job;
struct Eflmail_Drafts {
   char *directory; char account[33],profile[65]; Eflmail_Stored_Account metadata;int explicit_directory;Draft_Job *job;
   void (*done)(void *,const Eflmail_Draft_Result *); void *data;
};
struct Draft_Job {
   Eflmail_Drafts *owner; Ecore_Thread *thread; atomic_bool cancelled;
   char *directory;char account[33],id[33],profile[65];Eflmail_Stored_Account metadata;int explicit_directory;
   Eflmail_Draft_Result result;
};
static int active;
static int identity_valid(const char *id)
{ return id && strlen(id)==32 && strspn(id,"0123456789abcdef")==32; }
static void work(void *data,Ecore_Thread *thread)
{
   Draft_Job *j=data; (void)thread;
   if (atomic_load(&j->cancelled)) { j->result.status=EFLMAIL_STORE_CANCELLED; return; }
   struct stat st;
   if (!j->explicit_directory && g_mkdir_with_parents(j->directory,0700)<0) { j->result.status=EFLMAIL_STORE_IO;return; }
   if (lstat(j->directory,&st) || !S_ISDIR(st.st_mode) || st.st_uid!=getuid() || (st.st_mode&0077)) { j->result.status=EFLMAIL_STORE_IO; return; }
   char *path=g_build_filename(j->directory,"accounts.sqlite",NULL); Eflmail_Store *store=NULL;
   j->result.status=eflmail_store_open(path,&store); g_free(path);
   if (j->result.status) return;
   if (!*j->account) j->result.status=eflmail_store_imap_account(store,j->profile,&j->metadata,j->account);
   memcpy(j->result.account_id,j->account,33);
   if (!j->result.status) switch (j->result.op) {
      case EFLMAIL_DRAFT_RESOLVE: break;
      case EFLMAIL_DRAFT_SAVE: j->result.status=eflmail_draft_save(store,j->account,&j->result.draft,&j->cancelled); break;
      case EFLMAIL_DRAFT_LOAD:
         j->result.status=eflmail_draft_load(store,j->account,j->id,&j->result.draft);
         if (!j->result.status) j->result.status=eflmail_store_submission_get(store,j->account,j->id,&j->result.delivery);
         break;
      case EFLMAIL_DRAFT_SEND_BEGIN:
         j->result.status=eflmail_draft_submission_begin(store,j->account,&j->result.draft,
            j->result.delivery.attempt,&j->result.delivery,&j->cancelled);break;
      case EFLMAIL_DRAFT_SEND_FINISH:
         j->result.status=eflmail_store_submission_finish(store,j->account,j->id,
            j->result.delivery.attempt,j->result.delivery.state,&j->cancelled);break;
      case EFLMAIL_DRAFT_LIST:
         j->result.status=eflmail_draft_list(store,j->account,j->id,&j->result.page);
         for (size_t i=0;!j->result.status && i<j->result.page.count;i++) {
            if (atomic_load(&j->cancelled)) { j->result.status=EFLMAIL_STORE_CANCELLED; break; }
            Eflmail_Draft d={0}; int rc=eflmail_draft_load(store,j->account,j->result.page.ids[i],&d);
            if (rc) j->result.subjects[i]=g_strdup("Unavailable draft (load to see error)");
            else {
               size_t n=strlen(d.subject); if (n>512) { n=512; while (n && (((unsigned char)d.subject[n]&0xc0)==0x80)) n--; }
               j->result.subjects[i]=n ? g_strndup(d.subject,n) : g_strdup("(No subject)");
            }
            eflmail_draft_clear(&d);
         }
         break;
   }
   int status=eflmail_store_close(store); if (!j->result.status) j->result.status=status;
}
static void complete(void *data,Ecore_Thread *thread)
{
   Draft_Job *j=data; (void)thread; Eflmail_Drafts *d=j->owner;
   if (d) { if (*j->result.account_id) memcpy(d->account,j->result.account_id,33);d->job=NULL; if (d->done) d->done(d->data,&j->result); }
   for (size_t i=0;i<EFLMAIL_DRAFT_PAGE_SIZE;i++) g_free((char *)j->result.subjects[i]);
   eflmail_draft_clear(&j->result.draft);eflmail_stored_account_clear(&j->metadata); g_free(j->directory); free(j); active--;
}
static void metadata_copy(Eflmail_Stored_Account *out,const Eflmail_Stored_Account *in)
{
   *out=*in;out->label=g_strdup(in->label);out->username=g_strdup(in->username);out->imap_host=g_strdup(in->imap_host);out->smtp_host=g_strdup(in->smtp_host);
}
static Draft_Job *job_new(Eflmail_Drafts *d,Eflmail_Draft_Operation op)
{
   if (!d || d->job) return NULL;
   Draft_Job *j=calloc(1,sizeof *j); if (!j) return NULL;
   atomic_init(&j->cancelled,0);j->owner=d;j->result.op=op;
   j->directory=g_strdup(d->directory);memcpy(j->account,d->account,33);memcpy(j->profile,d->profile,65);metadata_copy(&j->metadata,&d->metadata);j->explicit_directory=d->explicit_directory;return j;
}
static int launch(Eflmail_Drafts *d,Draft_Job *j)
{
   if (!j) return -1;
   d->job=j;active++;j->thread=ecore_thread_run(work,complete,complete,j);
   if (!j->thread) { j->owner=NULL;d->job=NULL;complete(j,NULL);return -1; }
   return 0;
}
Eflmail_Drafts *eflmail_drafts_new(const char *directory,const char *account,
   void (*done)(void *,const Eflmail_Draft_Result *),void *data)
{
   if (!identity_valid(account)) return NULL;
   Eflmail_Drafts *d=calloc(1,sizeof *d); if (!d) return NULL;
   d->directory=directory ? g_strdup(directory) : g_build_filename(g_get_user_data_dir(),"eflmail",NULL);
   memcpy(d->account,account,33);d->explicit_directory=directory!=NULL;d->done=done;d->data=data;return d;
}
Eflmail_Drafts *eflmail_drafts_new_profile(const char *directory,const char *key,const Eflmail_Stored_Account *metadata,
   void (*done)(void *,const Eflmail_Draft_Result *),void *data)
{
   if (!key || strlen(key)!=64 || strspn(key,"0123456789abcdef")!=64 || !metadata || metadata->provider!=EFLMAIL_PROVIDER_IMAP) return NULL;
   Eflmail_Drafts *d=eflmail_drafts_new(directory,"00000000000000000000000000000000",done,data);if (!d) return NULL;
   d->account[0]=0;memcpy(d->profile,key,65);metadata_copy(&d->metadata,metadata);return d;
}
static int snapshot_request(Eflmail_Drafts *d,const Eflmail_Draft *draft,Eflmail_Draft_Operation op,const char *attempt)
{
   if (!draft || !identity_valid(draft->id) || !eflmail_attachment_list_valid(draft->attachments,draft->attachment_count)) return -1;
   const char *fields[]={draft->from,draft->to,draft->cc,draft->bcc,draft->subject,draft->body,draft->in_reply_to,draft->references};size_t total=0;
   if (draft->body_markup && strnlen(draft->body_markup,EFLMAIL_RICH_TEXT_MAX+1u)>EFLMAIL_RICH_TEXT_MAX) return -1;
   for (unsigned i=0;i<G_N_ELEMENTS(fields);i++) {
      size_t n=fields[i] ? strnlen(fields[i],EFLMAIL_DRAFT_TEXT_MAX+1u) : 0;
      if (n>EFLMAIL_DRAFT_TEXT_MAX-total) return -1;
      total+=n;
   }
   Draft_Job *j=job_new(d,op); if (!j) return -1;
   if (attempt) memcpy(j->result.delivery.attempt,attempt,33);
   Eflmail_Draft *out=&j->result.draft;memcpy(out->id,draft->id,33);
   out->from=g_strdup(draft->from);out->to=g_strdup(draft->to);out->cc=g_strdup(draft->cc);out->bcc=g_strdup(draft->bcc);
   out->subject=g_strdup(draft->subject);out->body=g_strdup(draft->body);out->body_markup=g_strdup(draft->body_markup);
   out->in_reply_to=g_strdup(draft->in_reply_to);out->references=g_strdup(draft->references);
   if (eflmail_signature_copy(&out->signature,&draft->signature) || eflmail_attachment_list_copy(&out->attachments,&out->attachment_count,draft->attachments,draft->attachment_count)) {
      eflmail_draft_clear(out);eflmail_stored_account_clear(&j->metadata);g_free(j->directory);free(j);return -1;
   }
   return launch(d,j);
}
int eflmail_drafts_save(Eflmail_Drafts *d,const Eflmail_Draft *draft)
{ return snapshot_request(d,draft,EFLMAIL_DRAFT_SAVE,NULL); }
int eflmail_drafts_send_begin(Eflmail_Drafts *d,const Eflmail_Draft *draft,const char *attempt)
{
   if (!identity_valid(attempt)) return -1;
   return snapshot_request(d,draft,EFLMAIL_DRAFT_SEND_BEGIN,attempt);
}
int eflmail_drafts_send_finish(Eflmail_Drafts *d,const char *id,const char *attempt,Eflmail_Delivery_State state)
{
   if (!identity_valid(id) || !identity_valid(attempt) || state<EFLMAIL_DELIVERY_REJECTED || state>EFLMAIL_DELIVERY_UNCERTAIN) return -1;
   Draft_Job *j=job_new(d,EFLMAIL_DRAFT_SEND_FINISH);if (!j) return -1;
   memcpy(j->id,id,33);memcpy(j->result.delivery.attempt,attempt,33);j->result.delivery.state=state;return launch(d,j);
}
int eflmail_drafts_load(Eflmail_Drafts *d,const char *id)
{
   if (!identity_valid(id)) return -1;
   Draft_Job *j=job_new(d,EFLMAIL_DRAFT_LOAD);if (!j) return -1;
   memcpy(j->id,id,33);return launch(d,j);
}
int eflmail_drafts_list(Eflmail_Drafts *d,const char *after)
{
   if (after && *after && !identity_valid(after)) return -1;
   Draft_Job *j=job_new(d,EFLMAIL_DRAFT_LIST);if (!j) return -1;
   if (after && *after) memcpy(j->id,after,33);
   return launch(d,j);
}
int eflmail_drafts_resolve(Eflmail_Drafts *d)
{
   Draft_Job *j=job_new(d,EFLMAIL_DRAFT_RESOLVE);return j ? launch(d,j) : -1;
}
int eflmail_drafts_busy(const Eflmail_Drafts *d) { return d && d->job; }
int eflmail_drafts_active(void) { return active; }
void eflmail_drafts_free(Eflmail_Drafts *d)
{
   if (!d) return;
   if (d->job) { d->job->owner=NULL;atomic_store(&d->job->cancelled,1);ecore_thread_cancel(d->job->thread); }
   eflmail_stored_account_clear(&d->metadata);g_free(d->directory);free(d);
}
