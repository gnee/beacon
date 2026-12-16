#define _GNU_SOURCE
#include "accounts.h"
#include <Ecore.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
typedef struct Account_Job Account_Job;
struct Eflmail_Accounts {
   char *directory;int explicit_directory,queued,refs,closing;
   Account_Job *job,*head,*tail;
   void (*done)(void *,const Eflmail_Accounts_Result *);void *data;
};
struct Account_Job {
   Eflmail_Accounts *owner;Account_Job *next;Ecore_Thread *thread;atomic_bool cancel;
   Eflmail_Accounts_Request request;Eflmail_Accounts_Result result;
   char *directory,*path;int explicit_directory;char id[33],after[33];
};
static int active;
static int valid_id(const char *id) { return id && strlen(id)==32 && strspn(id,"0123456789abcdef")==32; }
static void metadata_copy(Eflmail_Stored_Account *out,const Eflmail_Stored_Account *in)
{
   *out=*in;out->label=g_strdup(in->label);out->username=g_strdup(in->username);out->imap_host=g_strdup(in->imap_host);out->smtp_host=g_strdup(in->smtp_host);
}
static int load_profile(Account_Job *j,const Eflmail_Stored_Account *saved,const char *path)
{
   if (!path || saved->provider!=EFLMAIL_PROVIDER_IMAP) return EFLMAIL_STORE_NOT_FOUND;
   int fd=open(path,O_RDONLY|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK);if (fd<0) return EFLMAIL_STORE_IO;
   struct stat st;int safe=!fstat(fd,&st) && S_ISREG(st.st_mode) && st.st_uid==getuid() && !(st.st_mode&0077) && st.st_size<=1024*1024;
   if (!safe) { close(fd);return EFLMAIL_STORE_IO; }
   GString *text=g_string_sized_new(4096);char buffer[4096];ssize_t n;int result=0;
   while ((n=read(fd,buffer,sizeof buffer))!=0) {
      if (n<0) { if (errno==EINTR) continue;result=EFLMAIL_STORE_IO;break; }
      if (text->len+(size_t)n>1024*1024 || memchr(buffer,0,(size_t)n)) { result=EFLMAIL_STORE_INVALID;break; }
      g_string_append_len(text,buffer,n);
   }
   close(fd);char *error=NULL;eflmail_account_init(&j->result.profile);
   if (!result && eflmail_config_parse_text(text->str,&j->result.profile,&error)) result=EFLMAIL_STORE_INVALID;
   explicit_bzero(text->str,text->len);g_string_free(text,TRUE);free(error);
   Eflmail_Account *a=&j->result.profile;
   if (!result && (strcmp(a->username,saved->username) || strcmp(a->imap_host,saved->imap_host) ||
       strcmp(a->smtp_host,saved->smtp_host) || a->imap_port!=(int)saved->imap_port || a->smtp_port!=(int)saved->smtp_port ||
       a->imap_tls!=saved->imap_tls || a->smtp_tls!=saved->smtp_tls)) result=EFLMAIL_STORE_STALE;
   return result;
}
static void work(void *data,Ecore_Thread *thread)
{
   (void)thread;Account_Job *j=data;
   if (atomic_load(&j->cancel)) { j->result.status=EFLMAIL_STORE_CANCELLED;return; }
   struct stat st;
   if (lstat(j->directory,&st)) {
      if (errno==ENOENT && j->request.op==EFLMAIL_ACCOUNTS_LIST) return;
      if (j->explicit_directory || g_mkdir_with_parents(j->directory,0700) || lstat(j->directory,&st)) { j->result.status=EFLMAIL_STORE_IO;return; }
   }
   if (!S_ISDIR(st.st_mode) || st.st_uid!=getuid() || (st.st_mode&0077)) { j->result.status=EFLMAIL_STORE_IO;return; }
   char *path=g_build_filename(j->directory,"accounts.sqlite",NULL);
   if (j->request.op==EFLMAIL_ACCOUNTS_LIST && lstat(path,&st) && errno==ENOENT) { g_free(path);return; }
   Eflmail_Store *store=NULL;j->result.status=eflmail_store_open(path,&store);g_free(path);if (j->result.status) return;
   switch (j->request.op) {
      case EFLMAIL_ACCOUNTS_LIST:
         j->result.status=eflmail_store_accounts_page(store,*j->after ? j->after : NULL,EFLMAIL_STORE_ACCOUNT_PAGE,&j->result.page);
         for (size_t i=0;!j->result.status && i<j->result.page.count;i++)
            j->result.status=eflmail_store_account_preferences(store,j->result.page.rows[i].id,&j->result.preferences[i]);
         if (!j->result.status) j->result.status=eflmail_store_account_selected(store,j->result.id);
         if (!j->result.status && *j->result.id) j->result.status=eflmail_store_account_get(store,j->result.id,&j->result.selected);
         if (!j->result.status && *j->result.id) j->result.status=eflmail_store_account_preferences(store,j->result.id,&j->result.selected_preferences);
         break;
      case EFLMAIL_ACCOUNTS_REGISTER: {
         char *key=g_compute_checksum_for_string(G_CHECKSUM_SHA256,j->path,-1);
         j->result.status=eflmail_store_imap_account(store,key,&j->request.metadata,j->result.id);g_free(key);
         /* Keep a partially registered profile offline until selection commits.
          * Capture the prior choice first: absence means the new online default. */
         Eflmail_Account_Preferences previous={0};
         if (!j->result.status) j->result.status=eflmail_store_account_preferences(store,j->result.id,&previous);
         if (!j->result.status) j->result.status=eflmail_store_account_profile(store,j->result.id,j->path,&j->cancel);
         if (!j->result.status) j->result.status=eflmail_store_account_choose(store,j->result.id,previous.startup_online,&j->cancel);
         eflmail_account_preferences_clear(&previous);
         break;
      }
      case EFLMAIL_ACCOUNTS_CHOOSE:
         j->result.status=eflmail_store_account_choose(store,j->id,j->request.online,&j->cancel);
         if (!j->result.status) j->result.status=eflmail_store_account_preferences(store,j->id,&j->result.selected_preferences);
         memcpy(j->result.id,j->id,33);break;
      case EFLMAIL_ACCOUNTS_PROFILE:
         j->result.status=eflmail_store_account_get(store,j->id,&j->result.selected);
         if (!j->result.status) j->result.status=eflmail_store_account_preferences(store,j->id,&j->result.selected_preferences);
         if (!j->result.status) j->result.status=load_profile(j,&j->result.selected,j->result.selected_preferences.profile_path);
         memcpy(j->result.id,j->id,33);break;
   }
   if (atomic_load(&j->cancel) && !j->result.status) j->result.status=EFLMAIL_STORE_CANCELLED;
   int rc=eflmail_store_close(store);if (!j->result.status) j->result.status=rc;
   if (j->result.status && j->request.op==EFLMAIL_ACCOUNTS_PROFILE) {
      if (j->result.profile.password) explicit_bzero(j->result.profile.password,strlen(j->result.profile.password));
      eflmail_account_free(&j->result.profile);
   }
}
static void job_free(Account_Job *j)
{
   if (j->result.profile.password) explicit_bzero(j->result.profile.password,strlen(j->result.profile.password));
   eflmail_account_free(&j->result.profile);eflmail_account_page_clear(&j->result.page);
   for (size_t i=0;i<EFLMAIL_STORE_ACCOUNT_PAGE;i++) eflmail_account_preferences_clear(&j->result.preferences[i]);
   eflmail_stored_account_clear(&j->result.selected);eflmail_account_preferences_clear(&j->result.selected_preferences);
   eflmail_stored_account_clear(&j->request.metadata);g_free(j->directory);g_free(j->path);free(j);
}
static void launch(Eflmail_Accounts *);
static void release(Eflmail_Accounts *a) { if (!--a->refs) { g_free(a->directory);free(a); } }
static void complete(void *data,Ecore_Thread *thread)
{
   (void)thread;Account_Job *j=data;Eflmail_Accounts *a=j->owner;
   if (a) { a->refs++;a->job=NULL;if (a->done) a->done(a->data,&j->result);if (!a->closing) launch(a);release(a); }
   job_free(j);active--;
}
static void launch(Eflmail_Accounts *a)
{
   if (a->job || !a->head) return;
   Account_Job *j=a->head;a->head=j->next;if (!a->head) a->tail=NULL;a->queued--;a->job=j;active++;
   j->thread=ecore_thread_run(work,complete,complete,j);
   if (!j->thread) { j->result.status=EFLMAIL_STORE_ERROR;complete(j,NULL); }
}
Eflmail_Accounts *eflmail_accounts_new(const char *directory,void (*done)(void *,const Eflmail_Accounts_Result *),void *data)
{
   Eflmail_Accounts *a=calloc(1,sizeof *a);if (!a) return NULL;
   a->directory=directory ? g_strdup(directory) : g_build_filename(g_get_user_data_dir(),"eflmail",NULL);
   a->refs=1;a->explicit_directory=directory!=NULL;a->done=done;a->data=data;return a;
}
int eflmail_accounts_submit(Eflmail_Accounts *a,const Eflmail_Accounts_Request *r)
{
   if (!a || a->closing || !r || a->queued>=8 || r->op<EFLMAIL_ACCOUNTS_LIST || r->op>EFLMAIL_ACCOUNTS_PROFILE ||
       (r->id && *r->id && !valid_id(r->id)) ||
       (r->after && *r->after && !valid_id(r->after)) ||
       ((r->op==EFLMAIL_ACCOUNTS_CHOOSE || r->op==EFLMAIL_ACCOUNTS_PROFILE) && !valid_id(r->id)) ||
       (r->op==EFLMAIL_ACCOUNTS_CHOOSE && (r->online < -1 || r->online>1)) ||
       (r->op==EFLMAIL_ACCOUNTS_REGISTER && (!r->path || r->path[0]!='/' || strlen(r->path)>4096))) return -1;
   Account_Job *j=calloc(1,sizeof *j);if (!j) return -1;
   atomic_init(&j->cancel,0);j->owner=a;j->directory=g_strdup(a->directory);j->explicit_directory=a->explicit_directory;
   j->request=*r;metadata_copy(&j->request.metadata,&r->metadata);
   j->path=r->op==EFLMAIL_ACCOUNTS_REGISTER ? g_canonicalize_filename(r->path,NULL) : g_strdup(r->path);
   if (r->id && *r->id) memcpy(j->id,r->id,33);
   if (r->after && *r->after) memcpy(j->after,r->after,33);
   j->result.op=r->op;j->result.serial=r->serial;
   if (a->tail) a->tail->next=j;else a->head=j;a->tail=j;a->queued++;launch(a);return 0;
}
int eflmail_accounts_busy(const Eflmail_Accounts *a) { return a && (a->job || a->head); }
int eflmail_accounts_active(void) { return active; }
void eflmail_accounts_free(Eflmail_Accounts *a)
{
   if (!a) return;
   a->closing=1;
   if (a->job) { a->job->owner=NULL;atomic_store(&a->job->cancel,1);ecore_thread_cancel(a->job->thread); }
   while (a->head) { Account_Job *j=a->head;a->head=j->next;job_free(j); }
   release(a);
}
