#include "signature_work.h"
#include <Ecore.h>
#include <glib.h>
#include <stdlib.h>
#include <string.h>
struct Eflmail_Signature_Work {
   char *directory,*account,*identity,*path,*error;
   int download;atomic_bool cancel;Eflmail_Signature result;
   void (*done)(void *,const Eflmail_Signature *,const char *);void *data;
};
static int active;
static void run(void *data,Ecore_Thread *thread)
{
   (void)thread;Eflmail_Signature_Work *w=data;
   if (atomic_load(&w->cancel)) return;
   if (!w->path) eflmail_signature_profile_load(w->directory,w->account,w->identity,&w->result,&w->error);
   else {
      if (!*w->path) { w->result.identity=g_strdup(w->identity);w->result.html=g_strdup("");w->result.plain=g_strdup(""); }
      else if (eflmail_signature_import(w->path,w->identity,w->download,&w->cancel,&w->result,&w->error)) return;
      if (!atomic_load(&w->cancel)) eflmail_signature_profile_save(w->directory,w->account,&w->result,&w->cancel,&w->error);
   }
}
static void finished(void *data,Ecore_Thread *thread)
{
   (void)thread;Eflmail_Signature_Work *w=data;
   if (!atomic_load(&w->cancel) && w->done) w->done(w->data,&w->result,w->error);
   eflmail_signature_clear(&w->result);free(w->directory);free(w->account);free(w->identity);free(w->path);free(w->error);free(w);active--;
}
Eflmail_Signature_Work *eflmail_signature_work_start(const char *dir,const char *account,const char *identity,const char *path,int download,
   void (*done)(void *,const Eflmail_Signature *,const char *),void *data)
{
   if (!dir || *dir!='/' || !account || strlen(account)!=32 || strspn(account,"0123456789abcdef")!=32 || !identity || !done) return NULL;
   Eflmail_Signature_Work *w=calloc(1,sizeof *w);if (!w) return NULL;
   w->directory=g_strdup(dir);w->account=g_strdup(account);w->identity=g_strdup(identity);w->path=g_strdup(path);w->download=download;w->done=done;w->data=data;atomic_init(&w->cancel,0);
   active++;
   if (!ecore_thread_run(run,finished,finished,w)) { w->done=NULL;finished(w,NULL);return NULL; }
   return w;
}
void eflmail_signature_work_free(Eflmail_Signature_Work *w)
{ if (w) { w->done=NULL;atomic_store(&w->cancel,1); } }
int eflmail_signature_work_active(void) { return active; }
