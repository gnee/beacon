#define _GNU_SOURCE
#include "../ui.c"
#include <assert.h>
#include <sys/stat.h>
#include <unistd.h>
#ifndef EFLMAIL_TEST_PYTHON
#define EFLMAIL_TEST_PYTHON "/usr/bin/python3"
#endif
static void worker_done(void *data,Ecore_Thread *thread)
{ (void)data; (void)thread; ecore_main_loop_quit(); }
int main(void)
{
   char directory[]="/tmp/eflmail-renderer-env-XXXXXX"; assert(mkdtemp(directory));
   char helper[512]; snprintf(helper,sizeof helper,"%s/helper.py",directory);
   const char script[]="#!" EFLMAIL_TEST_PYTHON "\n"
      "import json,os,sys\n"
      "data=json.load(sys.stdin)\n"
      "assert data['html']=='<p>Synthetic renderer</p>'\n"
      "assert not any(k.startswith('EFLMAIL_') for k in os.environ)\n"
      "assert os.environ.get('DISPLAY')=='synthetic-display'\n"
      "try:\n os.fstat(198)\n raise AssertionError('inherited descriptor')\n"
      "except OSError as error:\n assert error.errno==9\n";
   assert(g_file_set_contents(helper,script,-1,NULL)); assert(!chmod(helper,0700));
   /* No actual values are queried or printed: only fixture sentinels. */
   assert(!setenv("EFLMAIL_PASSWORD","synthetic-renderer-secret",1));
   assert(!setenv("EFLMAIL_GOOGLE_CLIENT_ID","synthetic-client",1));
   assert(!setenv("EFLMAIL_CALENDAR_FILE","/synthetic/calendar.ics",1));
   assert(!setenv("EFLMAIL_FUTURE_OVERRIDE","synthetic",1)); assert(!setenv("DISPLAY","synthetic-display",1));
   const char raw[]="Content-Type: text/html\r\n\r\n<p>Synthetic renderer</p>";
   char *error=NULL; Eflmail_Content *content=eflmail_message_parse(raw,sizeof raw-1,&error); assert(content && !error);
   Html_Job job={.content=content,.sender="fixture@example.invalid",.directory=directory,.helper=helper};
   job.pidfd=-1; assert(!pipe2(job.wake,O_CLOEXEC|O_NONBLOCK));
   memset(job.account,'a',32); job.account[32]=0; g_mutex_init(&job.mutex);
   /* Exercise the actual worker launch boundary using an immediate-exit helper. */
   assert(fcntl(198,F_GETFD)==-1 && errno==EBADF);
   int sentinel=open("/dev/null",O_RDONLY); assert(sentinel>=0 && dup2(sentinel,198)==198); close(sentinel);
   ecore_init(); assert(ecore_thread_run(html_work,worker_done,worker_done,&job)); ecore_main_loop_begin();
   close(198);
   assert(!job.failed && job.pid>0 && job.exited && job.success);
   ecore_event_handler_del(job.reaper); close(job.pidfd); close(job.wake[0]); close(job.wake[1]); ecore_shutdown(); g_mutex_clear(&job.mutex); eflmail_content_unref(content);
   assert(!unlink(helper)); assert(!rmdir(directory)); return 0;
}
