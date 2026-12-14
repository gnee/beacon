#define _GNU_SOURCE
#include "attachment_work.h"
#include "attachment.h"
#include <Ecore.h>
#include <stdlib.h>
#include <string.h>
struct Eflmail_Attachment_Load {
   Ecore_Thread *thread;
   char *path,*error;
   Eflmail_Attachment attachment;
   int status;
   void (*done)(void *,Eflmail_Attachment *,const char *);
   void *data;
};
static int active;
static void work(void *data,Ecore_Thread *thread)
{
   Eflmail_Attachment_Load *j=data;
   if (!ecore_thread_check(thread))
      j->status=eflmail_attachment_file_read(j->path,&j->attachment,&j->error);
}
static void complete(void *data,Ecore_Thread *thread)
{
   (void)thread;Eflmail_Attachment_Load *j=data;
   if (j->done) j->done(j->data,&j->attachment,j->status ?
      (j->error ? j->error : "Could not read attachment") : NULL);
   eflmail_attachment_clear(&j->attachment);free(j->error);free(j->path);free(j);active--;
}
Eflmail_Attachment_Load *eflmail_attachment_load(const char *path,
   void (*done)(void *,Eflmail_Attachment *,const char *),void *data)
{
   if (!path || !done) return NULL;
   Eflmail_Attachment_Load *j=calloc(1,sizeof *j);if (!j) return NULL;
   j->path=strdup(path);j->done=done;j->data=data;
   if (!j->path) { free(j);return NULL; }
   j->thread=ecore_thread_run(work,complete,complete,j);
   if (!j->thread) { free(j->path);free(j);return NULL; }
   active++;return j;
}
void eflmail_attachment_load_cancel(Eflmail_Attachment_Load *j)
{
   if (!j) return;
   j->done=NULL;j->data=NULL;ecore_thread_cancel(j->thread);
}
int eflmail_attachment_load_active(void) { return active; }
