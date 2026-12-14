#define _GNU_SOURCE
#include "../contact_work.h"
#include <Ecore.h>
#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <sqlite3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define BOOK_A "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"
#define BOOK_B "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb"
#define FIRST "11111111111111111111111111111111"
#define THIRD "33333333333333333333333333333333"
static pthread_t main_thread;
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t ready=PTHREAD_COND_INITIALIZER;
static atomic_int entered;
static atomic_int page_finished;
static int paused,beats,action;
static Eflmail_Contact_Work *controller;
typedef struct { uint64_t serial;Eflmail_ContactBookStatus status;guint count;int more; } Event;
static Event events[256];static size_t count;
static char *name,*email,last_id[33],page_last[33];

Eflmail_ContactBookStatus __real_eflmail_contact_book_open(const char *,const char *,Eflmail_Contact_Book **);
Eflmail_ContactBookStatus __wrap_eflmail_contact_book_open(const char *dir,const char *book,Eflmail_Contact_Book **out)
{
   /* Every open from the adapter must occur off the main loop, including
    * schema creation/validation. Hold it to exercise real UI-loop progress. */
   assert(!pthread_equal(pthread_self(),main_thread));
   pthread_mutex_lock(&lock);atomic_store(&entered,1);
   while (paused) pthread_cond_wait(&ready,&lock);
   pthread_mutex_unlock(&lock);
   return __real_eflmail_contact_book_open(dir,book,out);
}
Eflmail_ContactBookStatus __real_eflmail_contact_book_page(Eflmail_Contact_Book *,const char *,guint,const char *,Eflmail_ContactBookCancelFn,void *,Eflmail_ContactPage *);
Eflmail_ContactBookStatus __wrap_eflmail_contact_book_page(Eflmail_Contact_Book *book,const char *after,guint limit,const char *query,Eflmail_ContactBookCancelFn cancel,void *data,Eflmail_ContactPage *out)
{
   assert(!pthread_equal(pthread_self(),main_thread));
   Eflmail_ContactBookStatus status=__real_eflmail_contact_book_page(book,after,limit,query,cancel,data,out);
   atomic_fetch_add(&page_finished,1);return status;
}
static Eina_Bool heartbeat(void *data)
{ (void)data;beats++;return ECORE_CALLBACK_RENEW; }
static void pump(void)
{ ecore_main_loop_iterate_may_block(EINA_FALSE);usleep(1000); }
static void drain(void)
{
   double deadline=ecore_time_get()+5;
   while (eflmail_contact_work_active() && ecore_time_get()<deadline) pump();
   assert(!eflmail_contact_work_active());
}
static void hold(void)
{ atomic_store(&entered,0);beats=0;paused=1; }
static void entered_and_responsive(void)
{
   double deadline=ecore_time_get()+5;
   while ((!atomic_load(&entered) || beats<3) && ecore_time_get()<deadline) pump();
   assert(atomic_load(&entered) && beats>=3);
}
static void release_read(void)
{ pthread_mutex_lock(&lock);paused=0;pthread_cond_broadcast(&ready);pthread_mutex_unlock(&lock); }
static void done(void *data,const Eflmail_Contact_Result *r)
{
   assert(pthread_equal(pthread_self(),main_thread));assert(!strcmp(r->book_id,data));assert(count<256);
   events[count++]=(Event){r->serial,r->status,r->page.count,r->page.has_more};
   free(name);free(email);name=g_strdup(r->contact.display_name);email=g_strdup(r->contact.email);
   memcpy(last_id,r->id,33);
   if (r->page.count) {
      assert(r->page.count<=50);memcpy(page_last,r->page.items[r->page.count-1].id,33);
      for (guint i=1;i<r->page.count;i++) assert(strcmp(r->page.items[i-1].id,r->page.items[i].id)<0);
   }
   if (action==1 && r->serial==500) {
      action=0;Eflmail_Contact_Request q={.op=EFLMAIL_CONTACT_LOAD,.serial=501,.id=FIRST};
      assert(!eflmail_contact_work_submit(controller,&q));
   } else if (action==2) { action=0;eflmail_contact_work_free(controller);controller=NULL; }
}
static void submit(Eflmail_Contact_Work *w,Eflmail_Contact_Operation op,uint64_t serial,const char *id)
{ Eflmail_Contact_Request q={.op=op,.serial=serial,.id=id};assert(!eflmail_contact_work_submit(w,&q)); }
static void save(Eflmail_Contact_Work *w,uint64_t serial,const char *id,const char *display,const char *address)
{
   Eflmail_Contact_Request q={.op=EFLMAIL_CONTACT_SAVE,.serial=serial,.contact={.display_name=(char *)display,.email=(char *)address}};
   memcpy(q.contact.id,id,33);assert(!eflmail_contact_work_submit(w,&q));
}
static void page(Eflmail_Contact_Work *w,uint64_t serial,const char *query,const char *after,guint limit)
{ Eflmail_Contact_Request q={.op=EFLMAIL_CONTACT_PAGE,.serial=serial,.query=query,.after=after,.limit=limit};assert(!eflmail_contact_work_submit(w,&q)); }
static void expect(size_t i,uint64_t serial,Eflmail_ContactBookStatus status)
{ assert(i<count && events[i].serial==serial && events[i].status==status); }
int main(void)
{
   assert(ecore_init());main_thread=pthread_self();Ecore_Timer *timer=ecore_timer_add(.001,heartbeat,NULL);
   char dir[]="/tmp/eflmail-contact-worker-XXXXXX",database[512];assert(mkdtemp(dir));snprintf(database,sizeof database,"%s/contacts.db",dir);
   assert(!eflmail_contact_work_new(NULL,BOOK_A,done,(void *)BOOK_A));
   assert(!eflmail_contact_work_new(dir,"bad",done,(void *)BOOK_A));
   assert(!eflmail_contact_work_new(dir,BOOK_A,NULL,NULL));
   char *directory=strdup(dir),selected_book[]=BOOK_A;controller=eflmail_contact_work_new(directory,selected_book,done,(void *)BOOK_A);
   memset(selected_book,'b',32);
   memset(directory,'x',strlen(directory));free(directory);assert(controller && access(database,F_OK));
   Eflmail_Contact_Request invalid={.op=EFLMAIL_CONTACT_PAGE,.limit=51};assert(eflmail_contact_work_submit(controller,&invalid)<0);
   invalid.limit=10;invalid.query="\xff";assert(eflmail_contact_work_submit(controller,&invalid)<0);
   invalid.query=NULL;invalid.after="bad";assert(eflmail_contact_work_submit(controller,&invalid)<0);

   /* Queued strings are owned snapshots, and no UI-loop SQLite calls occur. */
   hold();char display[]="Élodie",address[]="Original@Example.invalid";
   save(controller,1,FIRST,display,address);entered_and_responsive();submit(controller,EFLMAIL_CONTACT_LOAD,2,FIRST);
   memset(display,'x',strlen(display));memset(address,'x',strlen(address));assert(!count);
   release_read();drain();assert(count==2);expect(0,1,0);expect(1,2,0);
   assert(!strcmp(name,"Élodie") && !strcmp(email,"Original@Example.invalid") && !strcmp(last_id,FIRST));
   save(controller,3,FIRST,"Élodie New","new@example.invalid");drain();
   eflmail_contact_work_free(controller);controller=eflmail_contact_work_new(dir,BOOK_A,done,(void *)BOOK_A);
   submit(controller,EFLMAIL_CONTACT_LOAD,4,FIRST);drain();assert(!strcmp(name,"Élodie New"));
   Eflmail_Contact_Work *other=eflmail_contact_work_new(dir,BOOK_B,done,(void *)BOOK_B);
   submit(other,EFLMAIL_CONTACT_LOAD,5,FIRST);drain();expect(count-1,5,EFLMAIL_CONTACT_BOOK_NOT_FOUND);
   save(other,6,FIRST,"Other book","other@example.invalid");drain();
   submit(controller,EFLMAIL_CONTACT_DELETE,7,FIRST);submit(controller,EFLMAIL_CONTACT_LOAD,8,FIRST);drain();
   expect(count-1,8,EFLMAIL_CONTACT_BOOK_NOT_FOUND);submit(other,EFLMAIL_CONTACT_LOAD,9,FIRST);drain();assert(!strcmp(name,"Other book"));
   eflmail_contact_work_free(other);

   Eflmail_Contact_Book *book=NULL;assert(!__real_eflmail_contact_book_open(dir,BOOK_A,&book));
   for (unsigned i=100;i<155;i++) {
      Eflmail_Contact c={.display_name="Élodie",.email="KeepCase@example.invalid"};snprintf(c.id,sizeof c.id,"%032x",i);
      assert(!eflmail_contact_book_save(book,&c,NULL,NULL));
   }
   eflmail_contact_book_close(book);
   page(controller,10,NULL,"",50);drain();assert(events[count-1].count==50 && events[count-1].more);
   char cursor[33];memcpy(cursor,page_last,33);page(controller,11,NULL,cursor,50);drain();assert(events[count-1].count==5 && !events[count-1].more);
   page(controller,12,"E\xcc\x81LODIE",NULL,50);drain();assert(events[count-1].count==50 && events[count-1].more);
   page(controller,13,"",NULL,50);drain();assert(!events[count-1].count);

   /* A completed page whose callback is still queued is stale too. Its
    * allocated rows must be released without ever reaching the consumer. */
   size_t start=count;atomic_store(&page_finished,0);page(controller,14,NULL,NULL,50);
   double deadline=ecore_time_get()+5;
   while (!atomic_load(&page_finished) && ecore_time_get()<deadline) usleep(1000);
   assert(atomic_load(&page_finished) && count==start);
   page(controller,15,"no matching contact",NULL,50);drain();
   assert(count==start+1);expect(start,15,0);assert(!events[count-1].count);

   start=count;hold();page(controller,100,"old",NULL,10);entered_and_responsive();
   save(controller,101,THIRD,"Fresh result","fresh@example.invalid");page(controller,102,"stale",NULL,10);
   submit(controller,EFLMAIL_CONTACT_LOAD,103,THIRD);page(controller,104,"fresh",NULL,10);
   release_read();drain();assert(count==start+3);expect(start,101,0);expect(start+1,103,0);expect(start+2,104,0);assert(events[count-1].count==1);

   /* Full queues reject before touching accepted requests, including searches. */
   start=count;hold();save(controller,200,THIRD,"Fresh result","fresh@example.invalid");entered_and_responsive();
   for (unsigned i=0;i<8;i++) submit(controller,EFLMAIL_CONTACT_LOAD,201+i,THIRD);
   Eflmail_Contact_Request q={.op=EFLMAIL_CONTACT_DELETE,.id=THIRD,.serial=209};assert(eflmail_contact_work_submit(controller,&q)<0);
   q=(Eflmail_Contact_Request){.op=EFLMAIL_CONTACT_PAGE,.limit=10};assert(eflmail_contact_work_submit(controller,&q)<0);
   release_read();drain();assert(count==start+9);
   start=count;hold();save(controller,250,THIRD,"Fresh result","fresh@example.invalid");entered_and_responsive();
   for (unsigned i=0;i<7;i++) submit(controller,EFLMAIL_CONTACT_LOAD,251+i,THIRD);
   page(controller,258,"old",NULL,10);page(controller,259,"fresh",NULL,10);
   release_read();drain();assert(count==start+9);expect(count-1,259,0);assert(events[count-1].count==1);
   start=count;hold();page(controller,300,NULL,NULL,10);entered_and_responsive();page(controller,301,NULL,NULL,10);
   submit(controller,EFLMAIL_CONTACT_DELETE,302,THIRD);eflmail_contact_work_cancel_pages(controller);submit(controller,EFLMAIL_CONTACT_LOAD,303,THIRD);
   release_read();drain();assert(count==start+2);expect(start,302,0);expect(start+1,303,EFLMAIL_CONTACT_BOOK_NOT_FOUND);

   sqlite3 *db=NULL;assert(sqlite3_open(database,&db)==SQLITE_OK);assert(sqlite3_exec(db,"BEGIN IMMEDIATE",NULL,NULL,NULL)==SQLITE_OK);
   save(controller,400,FIRST,"Must not commit","busy@example.invalid");drain();expect(count-1,400,EFLMAIL_CONTACT_BOOK_BUSY);
   assert(sqlite3_exec(db,"ROLLBACK",NULL,NULL,NULL)==SQLITE_OK);sqlite3_close(db);
   submit(controller,EFLMAIL_CONTACT_LOAD,401,FIRST);drain();expect(count-1,401,EFLMAIL_CONTACT_BOOK_NOT_FOUND);
   save(controller,402,FIRST,"Invalid","bad\naddress@example.invalid");drain();expect(count-1,402,EFLMAIL_CONTACT_BOOK_INVALID);

   action=1;start=count;save(controller,500,FIRST,"Callback submit","callback@example.invalid");drain();assert(count==start+2);expect(start+1,501,0);
   action=2;submit(controller,EFLMAIL_CONTACT_LOAD,502,FIRST);
   save(controller,503,FIRST,"Discarded by callback close","discarded@example.invalid");drain();assert(!controller);
   controller=eflmail_contact_work_new(dir,BOOK_A,done,(void *)BOOK_A);
   start=count;hold();page(controller,600,NULL,NULL,10);entered_and_responsive();save(controller,601,FIRST,"Discarded queue","discarded@example.invalid");
   eflmail_contact_work_free(controller);controller=NULL;release_read();drain();assert(count==start);
   controller=eflmail_contact_work_new(dir,BOOK_A,done,(void *)BOOK_A);submit(controller,EFLMAIL_CONTACT_LOAD,602,FIRST);drain();assert(!strcmp(name,"Callback submit"));
   start=count;hold();save(controller,603,FIRST,"Cancelled active","cancelled@example.invalid");entered_and_responsive();
   eflmail_contact_work_free(controller);controller=NULL;release_read();drain();assert(count==start);
   controller=eflmail_contact_work_new(dir,BOOK_A,done,(void *)BOOK_A);submit(controller,EFLMAIL_CONTACT_LOAD,604,FIRST);drain();assert(!strcmp(name,"Callback submit"));
   eflmail_contact_work_free(controller);controller=NULL;

   /* Unsafe paths and unknown schemas stay errors, never implicit fallback. */
   assert(!chmod(dir,0755));controller=eflmail_contact_work_new(dir,BOOK_A,done,(void *)BOOK_A);
   page(controller,700,NULL,NULL,10);drain();expect(count-1,700,EFLMAIL_CONTACT_BOOK_IO);eflmail_contact_work_free(controller);assert(!chmod(dir,0700));
   assert(sqlite3_open(database,&db)==SQLITE_OK);assert(sqlite3_exec(db,"CREATE TABLE unexpected(value TEXT)",NULL,NULL,NULL)==SQLITE_OK);sqlite3_close(db);
   char *raw=NULL;gsize size=0;assert(g_file_get_contents(database,&raw,&size,NULL));char *digest=g_compute_checksum_for_data(G_CHECKSUM_SHA256,(guchar *)raw,size);g_free(raw);
   controller=eflmail_contact_work_new(dir,BOOK_A,done,(void *)BOOK_A);page(controller,701,NULL,NULL,10);drain();expect(count-1,701,EFLMAIL_CONTACT_BOOK_SCHEMA);eflmail_contact_work_free(controller);
   assert(g_file_get_contents(database,&raw,&size,NULL));char *after=g_compute_checksum_for_data(G_CHECKSUM_SHA256,(guchar *)raw,size);assert(!strcmp(after,digest));g_free(raw);g_free(after);g_free(digest);
   free(name);free(email);ecore_timer_del(timer);ecore_shutdown();unlink(database);assert(!rmdir(dir));
   printf("Contact worker: CRUD, isolation, restart, paging, Unicode, latest search, queue, busy, cancellation and lifecycle passed\n");return 0;
}
