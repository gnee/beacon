/* One helper per selected message. Bundle serialization and pipe I/O run on an
 * Ecore worker; a mutex closes the cancellation/launch race. */
#ifndef EFLMAIL_HTML_HELPER_NAME
#define EFLMAIL_HTML_HELPER_NAME "eflmail-html-view"
#endif
#include <poll.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
static unsigned html_workers;
#include "ui_html_embed.inc"
struct Html_Job {
   Eflmail_App *owner;
   Eflmail_Content *content; char *sender,*directory,*helper; char account[33];
   GMutex mutex; pid_t pid; int pidfd,exited,success; Ecore_Event_Handler *reaper;
   int cancelled,failed,offline;
   unsigned long uid; unsigned socket_id;
   int wake[2]; GQueue commands; char *link; unsigned feedback_pending;
};
#include "ui_html_process.inc"
static void html_stop(void)
{
   Html_Job *j=app.html_job; app.html_job=NULL;
   if (j) {
      g_mutex_lock(&j->mutex); j->cancelled=1;
      html_process_kill(j);
      if (j->wake[1]>=0) { char wake=0; (void)write(j->wake[1],&wake,1); }
      g_mutex_unlock(&j->mutex);
   }
   html_embed_end();
   if (app.html_controls) { elm_box_unpack(app.reader_box,app.html_controls); evas_object_hide(app.html_controls); }
}
static json_object *html_image(Eflmail_Attachment *attachment,const char *cid)
{
   char *base64=g_base64_encode(attachment->data,attachment->length);
   json_object *image=json_object_new_object();
   json_object_object_add(image,"cid",json_object_new_string(cid));
   json_object_object_add(image,"type",json_object_new_string(attachment->type));
   json_object_object_add(image,"data",json_object_new_string(base64));
   g_free(base64); return image;
}
static void html_work(void *data,Ecore_Thread *thread)
{
   (void)thread; Html_Job *j=data;
   const char *base=j->content->html; char *wrapper=NULL;
   if ((!base || !*base) && eflmail_attachment_preview_available(j->content)) {
      /* Plain-text (or attachment-only) mail gets a minimal escaped document
       * only when it has viewable images; ordinary text keeps the EFL reader. */
      const char *text=j->content->text ? j->content->text : "";
      char *escaped=g_markup_escape_text(text,-1);
      if (escaped && strlen(escaped)<=6*1024*1024)
         wrapper=g_strdup_printf("<div style=\"white-space:pre-wrap;font-family:monospace\">%s</div>",escaped);
      g_free(escaped); base=wrapper;
   }
   Eflmail_Preview preview={0}; char *preview_error=NULL;
   if (base && *base) eflmail_attachment_preview_build(j->content,base,&preview,&preview_error);
   g_free(preview_error);
   char *html_text=NULL;
   if (base && *base) {
      if (preview.html && strlen(base)+strlen(preview.html)<=8*1024*1024)
         html_text=g_strconcat(base,preview.html,NULL);
      else {
         if (preview.html) eflmail_attachment_preview_clear(&preview);
         html_text=g_strdup(base);
      }
   }
   if (!html_text) {
      eflmail_attachment_preview_clear(&preview); g_free(wrapper);
      j->failed=1; return;
   }
   json_object *root=json_object_new_object(),*images=json_object_new_array();
   json_object_object_add(root,"html",json_object_new_string(html_text));
   json_object_object_add(root,"sender",json_object_new_string(j->sender));
   json_object_object_add(root,"account",json_object_new_string(j->account));
   json_object_object_add(root,"offline",json_object_new_boolean(j->offline));
   for (size_t n=0;n<preview.count;n++) {
      Eflmail_Preview_Image *p=&preview.images[n];
      json_object_array_add(images,html_image(&j->content->attachments[p->attachment],p->cid));
   }
   for (size_t n=0;n<j->content->count;n++) {
      Eflmail_Attachment *a=&j->content->attachments[n];
      if (!a->cid || !eflmail_attachment_image_supported(a)) continue;
      if (eflmail_attachment_preview_find(&preview,n)) continue;
      json_object_array_add(images,html_image(a,a->cid));
   }
   json_object_object_add(root,"images",images); size_t length=0;
   const char *json=json_object_to_json_string_length(root,JSON_C_TO_STRING_PLAIN,&length);
   if (!json || length>96*1024*1024) {
      j->failed=1; json_object_put(root);
      g_free(html_text); g_free(wrapper); eflmail_attachment_preview_clear(&preview);
      return;
   }
   char *input=g_strconcat(json,"\n",NULL); json_object_put(root);
   g_free(html_text); g_free(wrapper); eflmail_attachment_preview_clear(&preview);
   char socket_id[32]; snprintf(socket_id,sizeof socket_id,"%u",j->socket_id);
   char *args[]={j->helper,j->directory,j->socket_id ? "--surface" : NULL,socket_id,NULL};
   int output[2]={-1,-1},input_pair[2]={-1,-1};
   if (pipe2(output,O_CLOEXEC) || socketpair(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0,input_pair)) {
      if (output[0]>=0) { close(output[0]); close(output[1]); }
      g_free(input); j->failed=1; return;
   }
   int errors=-1;
#ifndef EFLMAIL_TEST_HTML_HOST
   errors=open("/dev/null",O_WRONLY|O_CLOEXEC);
   if (errors<0) {
      close(output[0]); close(output[1]); close(input_pair[0]); close(input_pair[1]);
      g_free(input); j->failed=1; return;
   }
#endif
   char **environment=g_get_environ(),**names=g_listenv();
   for (size_t n=0;names[n];n++) if (g_str_has_prefix(names[n],"EFLMAIL_")) environment=g_environ_unsetenv(environment,names[n]);
   g_strfreev(names);
   Html_Spawn spawn={j,args,environment,input_pair[0],output[1],errors};
   ecore_main_loop_thread_safe_call_sync(html_process_spawn,&spawn);
   close(input_pair[0]); close(output[1]); if (errors>=0) close(errors); g_strfreev(environment);
   if (!j->pid) { close(input_pair[1]); close(output[0]); g_free(input); j->failed=1; return; }
   int sink=input_pair[1];
   if (!j->failed && !html_pipe_write(sink,input,length+(j->socket_id ? 1 : 0))) j->failed=1;
   if (!j->socket_id) shutdown(sink,SHUT_WR); /* Legacy standalone fixture. */
   g_free(input);
   GString *pending=g_string_new(NULL);
   while (!j->failed && j->socket_id) {
      struct pollfd fds[]={{output[0],POLLIN,0},{j->wake[0],POLLIN,0}};
      int result=poll(fds,2,-1);
      if (result<0 && errno==EINTR) continue;
      if (result<0) { j->failed=1; break; }
      if (fds[1].revents) {
         char bytes[128]; while (read(j->wake[0],bytes,sizeof bytes)>0) {}
         g_mutex_lock(&j->mutex);
         int cancelled=j->cancelled;
         GQueue commands=j->commands; g_queue_init(&j->commands);
         g_mutex_unlock(&j->mutex);
         char *command;
         while ((command=g_queue_pop_head(&commands))) {
            if (!cancelled && !j->failed && !html_pipe_write(sink,command,strlen(command))) j->failed=1;
            g_free(command);
         }
         if (cancelled) break;
      }
      if (fds[0].revents) {
         char bytes[4096]; ssize_t n=read(output[0],bytes,sizeof bytes);
         if (n<0 && errno==EINTR) continue;
         if (n<0) { j->failed=1; break; }
         if (!n) break;
         g_string_append_len(pending,bytes,n); char *end;
         while ((end=memchr(pending->str,'\n',pending->len))) {
            size_t count=end-pending->str;
            if (count>65536) { j->failed=1; break; }
            g_mutex_lock(&j->mutex);
            int accepted=j->feedback_pending<16;
            if (accepted) j->feedback_pending++;
            g_mutex_unlock(&j->mutex);
            if (!accepted) { j->failed=1; break; }
            char *line=g_strndup(pending->str,count);
            if (!ecore_thread_feedback(thread,line)) {
               g_free(line); g_mutex_lock(&j->mutex); j->feedback_pending--; g_mutex_unlock(&j->mutex);
            }
            g_string_erase(pending,0,count+1);
         }
         if (pending->len>65536) j->failed=1;
      }
   }
   if (pending->len) j->failed=1;
   g_string_free(pending,TRUE); close(output[0]); close(sink);
   g_mutex_lock(&j->mutex);
   if (j->failed || j->cancelled) html_process_kill(j);
   int exited=j->exited;
   g_mutex_unlock(&j->mutex);
   while (!exited) {
      struct pollfd wake={j->wake[0],POLLIN,0};
      if (poll(&wake,1,-1)<0 && errno==EINTR) continue;
      char bytes[128]; while (read(j->wake[0],bytes,sizeof bytes)>0) {}
      g_mutex_lock(&j->mutex); exited=j->exited;
      if (j->cancelled) html_process_kill(j);
      g_mutex_unlock(&j->mutex);
   }
   if (!j->success) j->failed=1;
}

static void html_done(void *data,Ecore_Thread *thread)
{
   (void)thread; Html_Job *j=data;UI_SCOPE(j->owner);
   html_workers--;
   if (app.html_job==j) {
      app.html_job=NULL; html_embed_end();
      if (app.html_controls) { elm_box_unpack(app.reader_box,app.html_controls); evas_object_hide(app.html_controls); }
      if (j->failed && !j->cancelled && app.reader) content_notice_set("HTML reader unavailable or closed unexpectedly. Plain text and attachments remain accessible.");
   }
   if (j->reaper) ecore_event_handler_del(j->reaper);
   if (j->pidfd>=0) close(j->pidfd);
   if (j->wake[0]>=0) close(j->wake[0]);
   if (j->wake[1]>=0) close(j->wake[1]);
   g_queue_clear_full(&j->commands,g_free); g_free(j->link);
   g_mutex_clear(&j->mutex); eflmail_content_unref(j->content);
   g_free(j->sender); g_free(j->directory); g_free(j->helper); free(j);
}
#include "ui_html_controls.inc"
static void on_html(void *data,Evas_Object *obj,void *event)
{
   (void)data; (void)obj; (void)event;
   if ((app.managed && !app.view_visible) || !content_has_html_view(app.content)) return;
   if (app.html_job && app.html_job->socket_id) { html_stop(); return; }
   html_stop(); Html_Job *j=calloc(1,sizeof *j); if (!j) return;
   j->owner=current_app;j->wake[0]=j->wake[1]=j->pidfd=-1;
   g_mutex_init(&j->mutex); j->content=eflmail_content_ref(app.content); j->uid=app.selected_uid; j->offline=app.offline_mode;
   j->sender=g_strdup("");
   for (int i=0;i<app.message_count;i++) if (app.live_messages[i].uid==app.selected_uid) { g_free(j->sender); j->sender=g_strdup(app.live_messages[i].from); break; }
   memcpy(j->account,app.storage_id,33);
   j->directory=app.history_directory ? g_strdup(app.history_directory) : g_build_filename(g_get_user_data_dir(),"eflmail",NULL);
   char *exe=g_file_read_link("/proc/self/exe",NULL),*dir=exe ? g_path_get_dirname(exe) : NULL; g_free(exe);
   j->helper=dir ? g_build_filename(dir,EFLMAIL_HTML_HELPER_NAME,NULL) : NULL; g_free(dir);
   if (!j->helper || !g_file_test(j->helper,G_FILE_TEST_IS_EXECUTABLE)) { g_free(j->helper); j->helper=g_find_program_in_path(EFLMAIL_HTML_HELPER_NAME); }
   j->socket_id=html_embed_begin();
   app.html_job=j; html_workers++;
   if (j->socket_id) html_controls_show();
   if (!j->socket_id || !j->helper || pipe2(j->wake,O_CLOEXEC|O_NONBLOCK)) { j->failed=1; html_done(j,NULL); return; }
   if (!ecore_thread_feedback_run(html_work,html_feedback,html_done,html_done,j,EINA_FALSE)) { j->failed=1; html_done(j,NULL); }
}
