/* One child-status owner: Ecore. GSubprocess child watchers race Elementary's
 * SIGCHLD reaper. Spawn/register atomically on the UI loop; all bundle/pipe I/O
 * remains on the worker. pidfd prevents signalling a recycled process ID. */
#include <spawn.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <signal.h>
typedef struct { Html_Job *job; char **argv,**environment; int input,output,errors; } Html_Spawn;
static void html_process_kill(Html_Job *j)
{
   if (j->pidfd>=0 && !j->exited) (void)syscall(SYS_pidfd_send_signal,j->pidfd,SIGKILL,NULL,0);
}
static Eina_Bool html_process_exit(void *data,int type,void *event)
{
   (void)type; Html_Job *j=data; Ecore_Exe_Event_Del *exit=event;
   g_mutex_lock(&j->mutex);
   if (j->pid==exit->pid) {
      j->exited=1; j->success=exit->exited && !exit->exit_code;
      char wake=0; (void)write(j->wake[1],&wake,1);
   }
   g_mutex_unlock(&j->mutex); return ECORE_CALLBACK_RENEW;
}
static void *html_process_spawn(void *data)
{
   Html_Spawn *spawn=data; Html_Job *j=spawn->job;
   g_mutex_lock(&j->mutex);
   if (j->cancelled) { g_mutex_unlock(&j->mutex); return NULL; }
   j->reaper=ecore_event_handler_add(ECORE_EXE_EVENT_DEL,html_process_exit,j);
   if (!j->reaper) { g_mutex_unlock(&j->mutex); return NULL; }
   posix_spawn_file_actions_t actions;
   int error=posix_spawn_file_actions_init(&actions);
   if (!error) {
      error=posix_spawn_file_actions_adddup2(&actions,spawn->input,STDIN_FILENO);
      if (!error) error=posix_spawn_file_actions_adddup2(&actions,spawn->output,STDOUT_FILENO);
      if (!error && spawn->errors>=0) error=posix_spawn_file_actions_adddup2(&actions,spawn->errors,STDERR_FILENO);
      /* Do not inherit IMAP sockets, keyring/DB handles or unrelated UI FDs,
       * including descriptors a dependency opened without CLOEXEC. */
      if (!error) error=posix_spawn_file_actions_addclosefrom_np(&actions,3);
      if (!error) error=posix_spawn(&j->pid,j->helper,&actions,NULL,spawn->argv,spawn->environment);
      posix_spawn_file_actions_destroy(&actions);
   }
   if (error) j->pid=0;
   if (j->pid>0) {
      j->pidfd=(int)syscall(SYS_pidfd_open,j->pid,0);
      if (j->pidfd<0) {
         /* Still on UI loop: Ecore cannot have reaped/reused this PID yet. */
         kill(j->pid,SIGKILL); j->failed=1;
      }
   }
   g_mutex_unlock(&j->mutex); return NULL;
}
static gboolean html_pipe_write(int fd,const char *data,size_t length)
{
   while (length) {
      ssize_t n=send(fd,data,length,MSG_NOSIGNAL);
      if (n<0 && errno==EINTR) continue;
      if (n<=0) return FALSE;
      data+=n; length-=(size_t)n;
   }
   return TRUE;
}
