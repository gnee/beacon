#define _GNU_SOURCE
#include "../ui_compose.h"
#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <sys/stat.h>
#include <unistd.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
static Eflmail_Compose *composer;
static Evas_Object *parent;
static char directory[]="/tmp/eflmail-attachment-close-XXXXXX",path[512],identity[33];
static char first[33],last[33];
static struct stat fixture;
static pthread_t main_thread;
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t ready=PTHREAD_COND_INITIALIZER;
static atomic_int entered;
static int paused,phase,beats,finished;
static double deadline;
ssize_t __real_read(int,void *,size_t);
ssize_t __wrap_read(int fd,void *buffer,size_t size)
{
   struct stat st;
   if (!fstat(fd,&st) && st.st_dev==fixture.st_dev && st.st_ino==fixture.st_ino) {
      assert(!pthread_equal(pthread_self(),main_thread));
      pthread_mutex_lock(&lock);atomic_store(&entered,1);
      while (paused) pthread_cond_wait(&ready,&lock);
      pthread_mutex_unlock(&lock);
   }
   return __real_read(fd,buffer,size);
}
static void release_read(void)
{ pthread_mutex_lock(&lock);paused=0;pthread_cond_broadcast(&ready);pthread_mutex_unlock(&lock); }
static void closed(void *data) { (void)data;composer=NULL; }
static void open_editor(void)
{
   composer=eflmail_compose_open(parent,NULL,closed,NULL);assert(composer);
   assert(!eflmail_compose_drafts_set(composer,directory,identity));
   elm_entry_entry_set(composer->body,"Keep text and attachment");
}
static void check_saved(const char *id,int attachments)
{
   char database[512];snprintf(database,sizeof database,"%s/accounts.sqlite",directory);
   Eflmail_Store *store=NULL;assert(!eflmail_store_open(database,&store));
   Eflmail_Draft d={0};assert(!eflmail_draft_load(store,identity,id,&d));
   assert(!strcmp(d.body,"Keep text and attachment") && d.attachment_count==(size_t)attachments);
   if (attachments) assert(d.attachments[0].length==7 && !memcmp(d.attachments[0].data,"abc\0xyz",7));
   eflmail_draft_clear(&d);assert(!eflmail_store_close(store));
}
static Eina_Bool exercise(void *data)
{
   (void)data;assert(ecore_time_get()<deadline);
   if (!phase) {
      open_editor();memcpy(first,composer->draft_id,33);paused=1;
      assert(!eflmail_compose_attachment_add(composer,path,NULL));
      assert(composer->attachment_load && elm_object_disabled_get(composer->save_draft));phase=1;
   } else if (phase==1 && atomic_load(&entered) && ++beats>=3) {
      eflmail_compose_request_close(composer);
      assert(composer && composer->attachment_close_pending && !composer->smtp);
      release_read();phase=2;
   } else if (phase==2 && !composer && !eflmail_drafts_active() && !eflmail_attachment_load_active()) {
      check_saved(first,1);open_editor();paused=1;beats=0;atomic_store(&entered,0);
      assert(!eflmail_compose_attachment_add(composer,path,NULL));phase=3;
   } else if (phase==3 && atomic_load(&entered) && ++beats>=3) {
      evas_object_del(composer->win);assert(!composer);release_read();phase=4;
   } else if (phase==4 && !eflmail_drafts_active() && !eflmail_attachment_load_active()) {
      open_editor();memcpy(last,composer->draft_id,33);
      assert(!eflmail_compose_attachment_add(composer,directory,NULL));
      eflmail_compose_request_close(composer);assert(composer->attachment_close_pending);phase=5;
   } else if (phase==5 && composer && !composer->attachment_load) {
      assert(composer->attachment_status==-1 && !composer->attachment_close_pending && !composer->attachment_count);
      assert(strstr(elm_object_text_get(composer->status),"regular file"));
      eflmail_compose_request_close(composer);phase=6;
   } else if (phase==6 && !composer && !eflmail_drafts_active()) {
      check_saved(last,0);finished=1;evas_object_del(parent);elm_exit();return ECORE_CALLBACK_CANCEL;
   }
   return ECORE_CALLBACK_RENEW;
}
int main(int argc,char **argv)
{
   assert(mkdtemp(directory));char database[512];snprintf(database,sizeof database,"%s/accounts.sqlite",directory);
   Eflmail_Store *store=NULL;assert(!eflmail_store_open(database,&store));
   assert(!eflmail_store_google_account(store,"attachment@example.invalid","synthetic",identity));assert(!eflmail_store_close(store));
   snprintf(path,sizeof path,"%s/notes.txt",directory);FILE *file=fopen(path,"wb");assert(file);
   assert(fwrite("abc\0xyz",1,7,file)==7);assert(!fstat(fileno(file),&fixture));assert(!fclose(file));
   main_thread=pthread_self();elm_init(argc,argv);parent=elm_win_util_standard_add("attachment-test","Attachment close");evas_object_show(parent);
   deadline=ecore_time_get()+8;ecore_timer_add(.005,exercise,NULL);elm_run();assert(finished && !eflmail_attachment_load_active());
   elm_shutdown();unlink(path);unlink(database);rmdir(directory);return 0;
}
