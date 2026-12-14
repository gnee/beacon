#include "reply_work.h"
#include <Ecore.h>
#include <glib.h>
#include <stdatomic.h>
#include <stdlib.h>
struct Eflmail_Reply_Work {
   Ecore_Thread *thread;atomic_bool cancelled;Eflmail_Content *content;char *from;
   Eflmail_Reply_Mode mode;Eflmail_Draft draft;unsigned warnings;char *error;
   void (*done)(void *,const Eflmail_Draft *,unsigned,const char *);void *data;
};
static int active;
static void work(void *data,Ecore_Thread *thread)
{
   Eflmail_Reply_Work *j=data;(void)thread;
   if (!atomic_load(&j->cancelled)) eflmail_reply_prepare(j->content,j->from,j->mode,&j->draft,&j->warnings,&j->error);
}
static void complete(void *data,Ecore_Thread *thread)
{
   Eflmail_Reply_Work *j=data;(void)thread;
   if (j->done && !atomic_load(&j->cancelled)) j->done(j->data,&j->draft,j->warnings,j->error);
   eflmail_content_unref(j->content);eflmail_draft_clear(&j->draft);g_free(j->from);g_free(j->error);free(j);active--;
}
Eflmail_Reply_Work *eflmail_reply_work_start(Eflmail_Content *content,const char *from,Eflmail_Reply_Mode mode,
   void (*done)(void *,const Eflmail_Draft *,unsigned,const char *),void *data)
{
   if (!content || !from || !done || mode<EFLMAIL_REPLY || mode>EFLMAIL_FORWARD) return NULL;
   Eflmail_Reply_Work *j=calloc(1,sizeof *j);if (!j) return NULL;
   atomic_init(&j->cancelled,0);j->content=eflmail_content_ref(content);j->from=g_strdup(from);j->mode=mode;j->done=done;j->data=data;active++;
   j->thread=ecore_thread_run(work,complete,complete,j);
   if (!j->thread) { j->done=NULL;complete(j,NULL);return NULL; }return j;
}
void eflmail_reply_work_cancel(Eflmail_Reply_Work *j)
{ if (j) { j->done=NULL;atomic_store(&j->cancelled,1);ecore_thread_cancel(j->thread); } }
int eflmail_reply_work_active(void) { return active; }
