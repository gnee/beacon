#define _GNU_SOURCE
#include "../attachment_work.h"
#include "../attachment.h"
#include <Ecore.h>
#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <sys/stat.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static pthread_t main_thread;
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t ready=PTHREAD_COND_INITIALIZER;
static atomic_int entered;
static struct stat fixture;
static int paused,beats,cancelled,calls,errors;
static Eflmail_Attachment_Load *job;
static Eflmail_Attachment saved;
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
static void done(void *data,Eflmail_Attachment *a,const char *error)
{
   (void)data;assert(pthread_equal(pthread_self(),main_thread));calls++;job=NULL;
   if (error) { errors++;assert(strstr(error,"regular file")); }
   else { saved=*a;memset(a,0,sizeof *a); }
}
static Eina_Bool heartbeat(void *data)
{
   (void)data;
   if (!atomic_load(&entered)) return ECORE_CALLBACK_RENEW;
   if (++beats==3) {
      if (cancelled) { eflmail_attachment_load_cancel(job);job=NULL; }
      pthread_mutex_lock(&lock);paused=0;pthread_cond_broadcast(&ready);pthread_mutex_unlock(&lock);
   }
   return ECORE_CALLBACK_RENEW;
}
static void drain(void)
{
   double deadline=ecore_time_get()+5;
   while (eflmail_attachment_load_active() && ecore_time_get()<deadline)
      ecore_main_loop_iterate_may_block(EINA_TRUE);
   assert(!eflmail_attachment_load_active());
}
int main(void)
{
   assert(ecore_init());main_thread=pthread_self();
   char path[]="/tmp/eflmail-attachment-worker-XXXXXX";int fd=mkstemp(path);assert(fd>=0);
   assert(write(fd,"binary\0payload",14)==14);assert(!fstat(fd,&fixture));close(fd);
   Ecore_Timer *timer=ecore_timer_add(.001,heartbeat,NULL);
   paused=1;job=eflmail_attachment_load(path,done,NULL);assert(job);drain();
   assert(calls==1 && !errors && beats>=3 && saved.length==14 && !memcmp(saved.data,"binary\0payload",14));
   eflmail_attachment_clear(&saved);
   /* Owner destruction while I/O is blocked detaches all later callbacks. */
   atomic_store(&entered,0);beats=0;paused=cancelled=1;
   job=eflmail_attachment_load(path,done,NULL);assert(job);drain();assert(calls==1 && beats>=3);
   cancelled=0;job=eflmail_attachment_load("/tmp",done,NULL);assert(job);drain();assert(calls==2 && errors==1);
   assert(!eflmail_attachment_load(NULL,done,NULL));
   ecore_timer_del(timer);unlink(path);ecore_shutdown();return 0;
}
