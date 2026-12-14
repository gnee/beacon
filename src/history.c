#define _GNU_SOURCE
#include "history.h"
#include <Ecore.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <stdatomic.h>
#include <sys/stat.h>
#include <unistd.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
typedef struct Job Job;
struct Eflmail_History {
   Job *job,*pending; int explicit_directory; char *directory,*profile_key; char account_id[33];
   Eflmail_Stored_Account metadata;
   Eflmail_Mailbox_State state; uint64_t serial;
   void (*done)(void *,const Eflmail_History_Result *,const char *); void *data;
};
struct Job {
   Eflmail_History *owner; Ecore_Thread *thread; atomic_bool cancelled;
   Eflmail_History_Config config; Eflmail_Stored_Account metadata;
   char *directory,*profile_key,*mailbox; char account_id[33];
   Eflmail_Mailbox_State state;
   Eflmail_Stored_Message rows[50]; int count,read,newer,first,complete;
   unsigned long first_sequence; uint32_t validity,cursor;
   uint64_t serial; Eflmail_Message_Page page; int result;
};
static void copy_metadata(Eflmail_Stored_Account *out,const Eflmail_Stored_Account *in)
{
   *out=*in; out->label=g_strdup(in->label); out->username=g_strdup(in->username);
   out->imap_host=g_strdup(in->imap_host); out->smtp_host=g_strdup(in->smtp_host);
}
static void work(void *data,Ecore_Thread *thread)
{
   Job *j=data; (void)thread;
   if (atomic_load(&j->cancelled)) { j->result=EFLMAIL_STORE_CANCELLED; return; }
   struct stat st;
   if (!j->config.directory && g_mkdir_with_parents(j->directory,0700)<0) { j->result=EFLMAIL_STORE_IO; return; }
   if (lstat(j->directory,&st) || !S_ISDIR(st.st_mode) || st.st_uid!=getuid() || (st.st_mode&0077)) { j->result=EFLMAIL_STORE_IO; return; }
   char *path=g_build_filename(j->directory,"accounts.sqlite",NULL); Eflmail_Store *store=NULL;
   j->result=eflmail_store_open(path,&store); g_free(path); if (j->result) return;
   if (!*j->account_id) {
      j->result=eflmail_store_imap_account(store,j->profile_key,&j->metadata,j->account_id);
      if (j->result) goto done;
   }
   Eflmail_Stored_Account account={0};
   j->result=eflmail_store_account_get(store,j->account_id,&account);
   int gmail=!j->result && account.provider==EFLMAIL_PROVIDER_GMAIL;
   eflmail_stored_account_clear(&account); if (j->result) goto done;
   if (j->read) j->result=eflmail_store_history_page(store,&j->state.scope,j->state.scan_revision,j->cursor,j->newer,50,&j->page);
   else {
      if (j->first) {
         j->result=eflmail_store_mailbox_observe(store,j->account_id,j->mailbox,j->validity,&j->state);
         if (!j->result) j->result=eflmail_store_history_start(store,&j->state.scope,&j->state.scan_revision);
      }
      if (j->result) goto done;
      j->result=eflmail_store_history_batch(store,&j->state.scope,j->state.scan_revision,&j->cancelled);
      for (int i=0;!j->result && i<j->count;i++) {
         Eflmail_Stored_Message row=j->rows[i]; if (!gmail) row.provider_id=NULL;
         j->result=eflmail_store_batch_put(store,&row,NULL);
      }
      if (!j->result) {
         char cursor[32]; snprintf(cursor,sizeof cursor,"sequence:%lu",j->first_sequence);
         uint32_t high=j->state.last_uid;
         for (int i=0;i<j->count;i++) if (j->rows[i].uid>high) high=j->rows[i].uid;
         j->result=eflmail_store_batch_commit(store,high,cursor,j->complete);
      }
      if (!j->result) j->result=eflmail_store_mailbox_get(store,j->account_id,j->state.scope.mailbox_id,&j->state);
   }
done:
   eflmail_store_close(store);
}
static int launch(Eflmail_History *,Job *);
static void complete(void *data,Ecore_Thread *thread)
{
   Job *j=data; (void)thread;
   Eflmail_History *h=j->owner;
   if (h) {
      h->job=NULL;
      if (atomic_load(&j->cancelled)) j->result=EFLMAIL_STORE_CANCELLED;
      if (!j->result) { h->state=j->state; h->serial=j->serial; memcpy(h->account_id,j->account_id,33); }
      if (h->pending) {
         Job *pending=h->pending; h->pending=NULL;
         if (j->result) { pending->owner=NULL; complete(pending,NULL); }
         else { pending->state=h->state; if (launch(h,pending)<0) j->result=EFLMAIL_STORE_ERROR; }
      }
      Eflmail_History_Result result={.read=j->read,.serial=j->serial,.state=j->state,.page=&j->page};
      if (h->done) h->done(h->data,j->result ? NULL : &result,j->result ? eflmail_store_result_string(j->result) : NULL);
   }
   for (int i=0;i<j->count;i++) { g_free(j->rows[i].subject); g_free(j->rows[i].sender); g_free(j->rows[i].date); g_free(j->rows[i].provider_id); }
   eflmail_message_page_clear(&j->page); eflmail_stored_account_clear(&j->metadata);
   g_free(j->directory); g_free(j->profile_key); g_free(j->mailbox); free(j);
}
static Job *new_job(Eflmail_History *h)
{
   if (!h) return NULL;
   Job *j=calloc(1,sizeof *j); if (!j) return NULL;
   j->owner=h; atomic_init(&j->cancelled,0); j->directory=g_strdup(h->directory); j->profile_key=g_strdup(h->profile_key);
   /* Explicit directories must already exist; production default can be created. */
   j->config.directory=h->explicit_directory ? j->directory : NULL;
   copy_metadata(&j->metadata,&h->metadata); memcpy(j->account_id,h->account_id,33);
   j->state=h->state; j->serial=h->serial; return j;
}
static int launch(Eflmail_History *h,Job *j)
{
   h->job=j; j->thread=ecore_thread_run(work,complete,complete,j);
   if (!j->thread) { j->owner=NULL; h->job=NULL; complete(j,NULL); return -1; }
   return 0;
}
Eflmail_History *eflmail_history_new(const Eflmail_History_Config *c,void (*done)(void *,const Eflmail_History_Result *,const char *),void *data)
{
   if (!c || (c->account_id && (strlen(c->account_id)!=32 || strspn(c->account_id,"0123456789abcdef")!=32)) ||
       (!c->account_id && (!c->profile_key || strlen(c->profile_key)!=64))) return NULL;
   Eflmail_History *h=calloc(1,sizeof *h); if (!h) return NULL;
   h->directory=c->directory ? g_strdup(c->directory) : g_build_filename(g_get_user_data_dir(),"eflmail",NULL);
   h->profile_key=g_strdup(c->profile_key); if (c->account_id) memcpy(h->account_id,c->account_id,33);
   copy_metadata(&h->metadata,&c->metadata);
   h->explicit_directory=c->directory!=NULL;
   h->done=done; h->data=data; return h;
}
int eflmail_history_write(Eflmail_History *h,const Eflmail_History_Page *p)
{
   if (!p || p->count<0 || p->count>50 || (p->count && !p->messages) || !p->uidvalidity || !p->serial || !p->mailbox ||
       (!p->first && (!h || h->serial!=p->serial))) return -1;
   if (!h || h->pending || (h->job && !h->job->read)) return -1;
   Job *j=new_job(h); if (!j) return -1;
   j->count=p->count; j->validity=p->uidvalidity; j->serial=p->serial; j->first=p->first; j->complete=p->complete;
   j->first_sequence=p->first_sequence; j->mailbox=g_strdup(p->mailbox);
   for (int i=0;i<p->count;i++) {
      const Eflmail_Message *m=&p->messages[i];
      j->rows[i]=(Eflmail_Stored_Message){.uid=m->uid,.flags=(m->seen ? EFLMAIL_STORE_FLAG_SEEN : 0) | (m->draft ? EFLMAIL_STORE_FLAG_DRAFT : 0),.size=m->size,
         .provider_id=g_strdup(m->provider_id),.subject=g_strdup(m->subject),.sender=g_strdup(m->from),.date=g_strdup(m->date)};
   }
   if (h->job) { h->pending=j; return 0; }
   return launch(h,j);
}
int eflmail_history_read(Eflmail_History *h,uint32_t cursor,int newer)
{
   if (!h || h->job || h->pending || !h->serial || (newer!=0 && newer!=1)) return -1;
   Job *j=new_job(h); if (!j) return -1;
   j->read=1; j->cursor=cursor; j->newer=newer; return launch(h,j);
}
int eflmail_history_busy(const Eflmail_History *h) { return h && h->job; }
void eflmail_history_free(Eflmail_History *h)
{
   if (!h) return;
   if (h->pending) { h->pending->owner=NULL; complete(h->pending,NULL); h->pending=NULL; }
   if (h->job) { h->job->owner=NULL; atomic_store(&h->job->cancelled,1); ecore_thread_cancel(h->job->thread); }
   eflmail_stored_account_clear(&h->metadata); g_free(h->directory); g_free(h->profile_key); free(h);
}
