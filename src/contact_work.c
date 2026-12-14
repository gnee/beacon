#define _GNU_SOURCE
#include "contact_work.h"
#include <Ecore.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

typedef struct Contact_Job Contact_Job;
struct Eflmail_Contact_Work {
   char *directory;
   char book_id[33];
   Contact_Job *job,*head,*tail;
   unsigned queued,refs;
   int closing;
   void (*done)(void *,const Eflmail_Contact_Result *);
   void *data;
};
struct Contact_Job {
   Eflmail_Contact_Work *owner;
   Contact_Job *next;
   Ecore_Thread *thread;
   atomic_bool cancel;
   int suppressed;
   char *directory,*query;
   char after[33];
   Eflmail_Contact_Request request;
   Eflmail_Contact_Result result;
};
static int active;
static int valid_id(const char *id)
{ return id && strnlen(id,33)==32 && strspn(id,"0123456789abcdef")==32; }
static int valid_text(const char *text,size_t max)
{
   if (!text) return 1;
   size_t n=strnlen(text,max+1);
   return n<=max && g_utf8_validate(text,(gssize)n,NULL);
}
static gboolean cancelled(void *data)
{ Contact_Job *j=data;return atomic_load(&j->cancel); }
static void work(void *data,Ecore_Thread *thread)
{
   (void)thread;Contact_Job *j=data;
   Eflmail_Contact_Result *r=&j->result;
   if (cancelled(j)) { r->status=EFLMAIL_CONTACT_BOOK_CANCELLED;return; }
   Eflmail_Contact_Book *book=NULL;
   r->status=eflmail_contact_book_open(j->directory,r->book_id,&book);
   if (r->status) return;
   if (cancelled(j)) r->status=EFLMAIL_CONTACT_BOOK_CANCELLED;
   else switch (r->op) {
      case EFLMAIL_CONTACT_PAGE:
         r->status=eflmail_contact_book_page(book,*j->after ? j->after : NULL,
            j->request.limit,j->query,cancelled,j,&r->page);break;
      case EFLMAIL_CONTACT_LOAD:
         r->status=eflmail_contact_book_load(book,r->id,&r->contact);break;
      case EFLMAIL_CONTACT_SAVE:
         r->status=eflmail_contact_book_save(book,&j->request.contact,cancelled,j);break;
      case EFLMAIL_CONTACT_DELETE:
         r->status=eflmail_contact_book_delete(book,r->id,cancelled,j);break;
   }
   eflmail_contact_book_close(book);
}
static void job_free(Contact_Job *j)
{
   eflmail_contact_book_contact_free(&j->request.contact);
   eflmail_contact_book_contact_free(&j->result.contact);
   eflmail_contact_book_page_free(&j->result.page);
   free(j->directory);free(j->query);free(j);
}
static void launch(Eflmail_Contact_Work *);
static void release(Eflmail_Contact_Work *w)
{ if (!--w->refs) { free(w->directory);free(w); } }
static void complete(void *data,Ecore_Thread *thread)
{
   (void)thread;Contact_Job *j=data;Eflmail_Contact_Work *w=j->owner;
   if (w) {
      w->refs++;w->job=NULL;
      if (!j->suppressed) w->done(w->data,&j->result);
      if (!w->closing) launch(w);
      release(w);
   }
   job_free(j);active--;
}
static void launch(Eflmail_Contact_Work *w)
{
   if (w->job || !w->head) return;
   Contact_Job *j=w->head;w->head=j->next;if (!w->head) w->tail=NULL;
   w->queued--;w->job=j;active++;
   j->thread=ecore_thread_run(work,complete,complete,j);
   if (!j->thread) { j->result.status=EFLMAIL_CONTACT_BOOK_IO;complete(j,NULL); }
}
Eflmail_Contact_Work *eflmail_contact_work_new(const char *directory,const char *book,
   void (*done)(void *,const Eflmail_Contact_Result *),void *data)
{
   if (!directory || directory[0]!='/' || strnlen(directory,4097)>4096 || !valid_id(book) || !done) return NULL;
   Eflmail_Contact_Work *w=calloc(1,sizeof *w);if (!w) return NULL;
   w->directory=strdup(directory);if (!w->directory) { free(w);return NULL; }
   memcpy(w->book_id,book,33);w->refs=1;w->done=done;w->data=data;return w;
}
void eflmail_contact_work_cancel_pages(Eflmail_Contact_Work *w)
{
   if (!w || w->closing) return;
   if (w->job && w->job->result.op==EFLMAIL_CONTACT_PAGE) {
      w->job->suppressed=1;atomic_store(&w->job->cancel,1);
   }
   Contact_Job **link=&w->head;w->tail=NULL;
   while (*link) {
      Contact_Job *j=*link;
      if (j->result.op==EFLMAIL_CONTACT_PAGE) { *link=j->next;w->queued--;job_free(j); }
      else { w->tail=j;link=&j->next; }
   }
}
int eflmail_contact_work_submit(Eflmail_Contact_Work *w,const Eflmail_Contact_Request *q)
{
   if (!w || w->closing || !q || q->op<EFLMAIL_CONTACT_PAGE || q->op>EFLMAIL_CONTACT_DELETE) return -1;
   if ((q->op==EFLMAIL_CONTACT_PAGE && ((q->after && *q->after && !valid_id(q->after)) ||
        !valid_text(q->query,EFLMAIL_CONTACT_BOOK_MAX_QUERY_BYTES) || !q->limit || q->limit>EFLMAIL_CONTACT_BOOK_PAGE_LIMIT_MAX)) ||
       ((q->op==EFLMAIL_CONTACT_LOAD || q->op==EFLMAIL_CONTACT_DELETE) && !valid_id(q->id)) ||
       (q->op==EFLMAIL_CONTACT_SAVE && (!valid_id(q->contact.id) || !q->contact.email ||
        !valid_text(q->contact.display_name,EFLMAIL_CONTACT_BOOK_MAX_NAME_BYTES) ||
        !valid_text(q->contact.email,EFLMAIL_CONTACT_BOOK_MAX_EMAIL_BYTES)))) return -1;
   unsigned retained=w->queued;
   if (q->op==EFLMAIL_CONTACT_PAGE)
      for (Contact_Job *j=w->head;j;j=j->next) if (j->result.op==EFLMAIL_CONTACT_PAGE) retained--;
   if (retained>=8) return -1;
   Contact_Job *j=calloc(1,sizeof *j);if (!j) return -1;
   atomic_init(&j->cancel,0);j->owner=w;j->result.op=q->op;j->result.serial=q->serial;
   memcpy(j->result.book_id,w->book_id,33);j->directory=strdup(w->directory);
   if (!j->directory) { job_free(j);return -1; }
   if (q->op==EFLMAIL_CONTACT_SAVE) {
      memcpy(j->request.contact.id,q->contact.id,33);memcpy(j->result.id,q->contact.id,33);
      j->request.contact.display_name=strdup(q->contact.display_name ? q->contact.display_name : "");
      j->request.contact.email=strdup(q->contact.email);
      if (!j->request.contact.display_name || !j->request.contact.email) { job_free(j);return -1; }
   } else if (q->op!=EFLMAIL_CONTACT_PAGE) memcpy(j->result.id,q->id,33);
   else {
      j->request.limit=q->limit;
      if (q->after && *q->after) memcpy(j->after,q->after,33);
      if (q->query && !(j->query=strdup(q->query))) { job_free(j);return -1; }
      eflmail_contact_work_cancel_pages(w);
   }
   if (w->tail) w->tail->next=j;else w->head=j;
   w->tail=j;w->queued++;launch(w);return 0;
}
int eflmail_contact_work_busy(const Eflmail_Contact_Work *w)
{ return w && (w->job || w->head); }
int eflmail_contact_work_active(void) { return active; }
void eflmail_contact_work_free(Eflmail_Contact_Work *w)
{
   if (!w) return;
   w->closing=1;
   if (w->job) {
      w->job->owner=NULL;atomic_store(&w->job->cancel,1);
      ecore_thread_cancel(w->job->thread);
   }
   while (w->head) { Contact_Job *j=w->head;w->head=j->next;job_free(j); }
   release(w);
}
