#define _GNU_SOURCE
#include "../ui.c"
#include <sys/stat.h>
#include <unistd.h>
static int failures,phase,ticks,completed,focus_errors,post_idle_exercised;
static void focus_log(const Eina_Log_Domain *domain,Eina_Log_Level level,const char *file,
                      const char *function,int line,const char *format,void *data,va_list args)
{
   char message[1024]; va_list copy; va_copy(copy,args);
   vsnprintf(message,sizeof message,format,copy); va_end(copy);
   if (level<=EINA_LOG_LEVEL_ERR && strstr(message,"not registered in manager")) {
      focus_errors++;
      Elm_Object_Item *mail=app.reader && app.messages ? elm_genlist_first_item_get(app.messages) : NULL;
      Elm_Object_Item *attachment=app.reader && app.attachment_list ? elm_genlist_first_item_get(app.attachment_list) : NULL;
      fprintf(stderr,"FOCUS_ORIGIN phase=%d first_message=%p first_attachment=%p\n",phase,(void *)mail,(void *)attachment);
   }
   eina_log_print_cb_stderr(domain,level,file,function,line,format,data,args);
}
#define CHECK(x) do { if (!(x)) { failures++; fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); } } while (0)
#include "ui_capture.h"
static char directory[]="/tmp/eflmail-mime-ui-XXXXXX",destination[512],opened_destination[512];
static Eina_Bool finish(void)
{ completed=1; evas_object_del(app.win); return ECORE_CALLBACK_CANCEL; }
static void attachment_stress_begin(void);
static void html_begin(void)
{
   char *executable=g_file_read_link("/proc/self/exe",NULL),*bindir=g_path_get_dirname(executable),*helper=g_build_filename(bindir,"eflmail-html-view",NULL);
   int available=g_file_test(helper,G_FILE_TEST_IS_EXECUTABLE); g_free(executable); g_free(bindir); g_free(helper);
   if (available) { on_html(NULL,NULL,NULL); CHECK(app.html_job); phase=5; ticks=0; }
   else attachment_stress_begin();
}
static void attachment_stress_begin(void)
{
   GString *raw=g_string_new("Content-Type: multipart/mixed; boundary=stress\r\n\r\n--stress\r\nContent-Type: text/plain\r\n\r\nStress body\r\n");
   for (unsigned i=0;i<64;i++) g_string_append_printf(raw,"--stress\r\nContent-Type: application/octet-stream\r\nContent-Disposition: attachment; filename=sample-%02u.bin\r\n\r\npayload\r\n",i);
   g_string_append(raw,"--stress--\r\n"); char *error=NULL;
   Eflmail_Content *content=eflmail_message_parse(raw->str,raw->len,&error);
   CHECK(content && content->count==64 && !error); g_string_free(raw,TRUE); free(error);
   if (!content) return;
   /* Model/account switch while an old save completion is queued; equal UID
    * must not make its old status overwrite the newly selected message. */
   Attachment_Save *old=calloc(1,sizeof *old); old->owner=current_app;
   old->content=eflmail_content_ref(app.content); old->uid=app.selected_uid;
   /* Model a real queued save: completion also releases its shutdown barrier. */
   unsigned pending_saves=attachment_saves;attachment_saves++;
   char account[33]; memcpy(account,app.storage_id,33);
   content_set(app.selected_uid,content); eflmail_content_unref(content);
   memset(app.storage_id,'b',32); app.storage_id[32]=0;
   elm_entry_entry_set(app.reader,"New account body remains visible");
   content_notice_set("New selection notice remains");
   attachment_done(old,NULL);CHECK(attachment_saves==pending_saves);
   CHECK(strstr(elm_entry_entry_get(app.reader),"New account body remains visible"));
   CHECK(strstr(elm_object_text_get(app.content_notice),"New selection notice remains"));
   memcpy(app.storage_id,account,33);
   CHECK(elm_genlist_items_count(app.attachment_list)==64);
   attachment_choose((void *)126,NULL,NULL); CHECK(app.save_selector && app.attachment_index==63);
   content_set(app.selected_uid,app.content); CHECK(!app.save_selector);
   evas_object_resize(app.win,1200,720);
   phase=8; ticks=0;
}
static Eina_Bool exercise(void *data);
static Eina_Bool measurement_resume(void *data)
{
   (void)data;
   if (getenv("EFLMAIL_POST_IDLE_ATTACHMENTS")) {
      post_idle_exercised=1;
      CHECK(app.html_job);
      attachment_stress_begin();
      CHECK(!app.html_job && elm_genlist_items_count(app.attachment_list)==64);
   } else { content_set(0,NULL); phase=6; ticks=0; }
   ecore_timer_add(.01,exercise,NULL); return ECORE_CALLBACK_CANCEL;
}
static Eina_Bool exercise(void *data)
{
   (void)data;
   const char *notice=app.content_notice ? elm_object_text_get(app.content_notice) : NULL;
   if (phase==5 && ticks==350 && (getenv("EFLMAIL_MEASURE_RENDERER") || getenv("EFLMAIL_POST_IDLE_ATTACHMENTS"))) {
      printf("HTML_READY\n"); fflush(stdout);
      /* Do not count this fixture's 100 Hz polling timer as application idle. */
      ecore_timer_add(7.0,measurement_resume,NULL); return ECORE_CALLBACK_CANCEL;
   }
   if (++ticks>1500) { CHECK(0); return finish(); }
   if (!phase) {
      on_account_clicked(&app,NULL,NULL); elm_entry_entry_set(app.google_email_entry,"fixture@example.invalid");
      on_google_offline(NULL,NULL,NULL); phase=1;
   } else if (phase==1 && app.content && app.content->count==3 && !app.requested_uid) {
      CHECK(app.offline_mode && !app.conn && !app.google);
      CHECK(app.content->html && strstr(app.content->html,"<table>"));
      CHECK(!strcmp(app.content->attachments[1].name,"binary.bin"));
      CHECK(!strcmp(app.content->attachments[2].name,"preview.png") &&
         !app.content->attachments[2].cid && !strcmp(app.content->attachments[2].type,"image/png"));
      Eflmail_Preview preview={0};
      CHECK(!eflmail_attachment_preview_build(app.content,app.content->html,&preview,NULL));
      CHECK(preview.count==1 && preview.images[0].attachment==2 && preview.html &&
         strstr(preview.html,"cid:eflmail-preview-"));
      eflmail_attachment_preview_clear(&preview);
      CHECK(app.attachment_list && app.attachments_visible && !app.attachment_window);
      CHECK(elm_genlist_items_count(app.attachment_list)==3);
      on_attachments(NULL,NULL,NULL); CHECK(!app.attachments_visible && elm_panes_fixed_get(app.reader_panes));
      on_attachments(NULL,NULL,NULL); CHECK(app.attachments_visible && !elm_panes_fixed_get(app.reader_panes));
      CHECK(!evas_object_visible_get(app.reader_advanced));
      on_reader_more(NULL,NULL,NULL); CHECK(evas_object_visible_get(app.reader_advanced));
      on_reader_more(NULL,NULL,NULL); CHECK(!evas_object_visible_get(app.reader_advanced));
      phase=2; ticks=0;
   } else if (phase==2 && ticks>35) {
      Evas_Coord x,y,w,h;
      Evas_Object *layout[]={app.win,app.root,app.workspace,app.mail_layout,app.reader_box,app.reader_panes,app.reader};
      for (size_t i=0;i<sizeof layout/sizeof layout[0];i++) { evas_object_geometry_get(layout[i],&x,&y,&w,&h); fprintf(stderr,"LAYOUT %zu %d %d %d %d visible=%d\n",i,x,y,w,h,evas_object_visible_get(layout[i])); }
      fprintf(stderr,"WITHDRAWN=%d ICONIFIED=%d\n",elm_win_withdrawn_get(app.win),elm_win_iconified_get(app.win));
      evas_object_geometry_get(app.attachment_list,&x,&y,&w,&h);
      CHECK(w>0 && h>0 && !elm_win_withdrawn_get(app.win));
      fprintf(stderr,"INLINE_ATTACHMENT_GEOMETRY %d %d %d %d visible=%d ratio=%f\n",x,y,w,h,evas_object_visible_get(app.attachment_list),elm_panes_content_left_size_get(app.reader_panes));
      Eina_List *realized=elm_genlist_realized_items_get(app.attachment_list); fprintf(stderr,"REALIZED_ATTACHMENTS %u\n",eina_list_count(realized)); eina_list_free(realized);
      CHECK(elm_genlist_selected_item_get(app.messages)==elm_genlist_first_item_get(app.messages));
      CHECK(app.content_uid==app.selected_uid);
      snapshot_window(app.win,"mime-attachments-inline");
      Elm_Object_Item *item=elm_genlist_item_next_get(elm_genlist_first_item_get(app.attachment_list));
      Evas_Object *actions=elm_object_item_part_content_get(item,"elm.swallow.end"); CHECK(actions);
      Eina_List *buttons=actions ? elm_box_children_get(actions) : NULL; CHECK(eina_list_count(buttons)==2);
      if (buttons) evas_object_smart_callback_call(eina_list_data_get(buttons),"clicked",NULL);
      eina_list_free(buttons); CHECK(app.save_selector && !app.attachment_open);
      snprintf(destination,sizeof destination,"%s/saved.bin",directory);
      save_chosen(NULL,NULL,destination); phase=3;
   } else if (phase==3 && notice && strstr(notice,"Attachment saved privately")) {
      CHECK(strstr(elm_entry_entry_get(app.reader),"Synthetic MIME text"));
      struct stat st; CHECK(!stat(destination,&st) && st.st_size==4 && (st.st_mode&0777)==0600);
      FILE *f=fopen(destination,"rb"); unsigned char b[4]; CHECK(f && fread(b,1,4,f)==4 && !memcmp(b,"\x00\x01\x02\xff",4)); if (f) fclose(f);
      attachment_save_to(destination); phase=4;
   } else if (phase==4 && notice && strstr(notice,"Existing files are preserved")) {
      struct stat st; CHECK(!stat(destination,&st) && st.st_size==4);
      attachment_choose((void *)3,NULL,NULL); CHECK(app.save_selector && app.attachment_open);
      if (getenv("EFLMAIL_HANDLER_RECORD")) {
         CHECK(!g_file_test(getenv("EFLMAIL_HANDLER_RECORD"),G_FILE_TEST_EXISTS));
         snprintf(opened_destination,sizeof opened_destination,"%s/opened.bin",directory);
         save_chosen(NULL,NULL,opened_destination); phase=7; ticks=0;
      } else { save_chosen(NULL,NULL,NULL); html_begin(); }
   } else if (phase==7) {
      char *uri=NULL;
      if (g_file_get_contents(getenv("EFLMAIL_HANDLER_RECORD"),&uri,NULL,NULL)) {
         g_strchomp(uri); CHECK(!strchr(uri,'\n'));
         GFile *received=g_file_new_for_commandline_arg(uri),*wanted=g_file_new_for_path(opened_destination);
         CHECK(g_file_equal(received,wanted)); g_object_unref(received); g_object_unref(wanted); g_free(uri);
         struct stat st; CHECK(!stat(opened_destination,&st) && st.st_size==4 && (st.st_mode&0777)==0600);
         html_begin();
      }
   } else if (phase==5 && ticks>((getenv("EFLMAIL_MEASURE_RENDERER") || getenv("EFLMAIL_POST_IDLE_ATTACHMENTS")) ? 1000 : 200)) {
      CHECK(app.html_job);
      if (app.html_job) { g_mutex_lock(&app.html_job->mutex); CHECK(app.html_job->pid>0 && !app.html_job->exited); g_mutex_unlock(&app.html_job->mutex); }
#ifdef EFLMAIL_HAVE_X11_EMBED
      CHECK(app.html_job && app.html_job->socket_id && html_embed.plug);
      CHECK(ecore_x_window_parent_get(html_embed.plug)==html_embed.socket);
      int sw,sh,pw,ph; ecore_x_window_size_get(html_embed.socket,&sw,&sh); ecore_x_window_size_get(html_embed.plug,&pw,&ph);
      CHECK(sw>1 && sh>1 && sw==pw && sh==ph);
      snapshot_window(app.win,"mime-html-embedded");
#endif
      attachment_stress_begin();
      CHECK(!app.attachment_window && !app.html_job);
   } else if (phase==8 && ticks>35) {
      Eina_List *items=elm_genlist_realized_items_get(app.attachment_list);
      CHECK(eina_list_count(items)>0 && eina_list_count(items)<64); eina_list_free(items);
      evas_object_resize(app.win,800,480); phase=9; ticks=0;
   } else if (phase==9 && ticks>35) {
      elm_genlist_item_show(elm_genlist_last_item_get(app.attachment_list),ELM_GENLIST_ITEM_SCROLLTO_IN);
      phase=10; ticks=0;
   } else if (phase==10 && ticks>55) {
      Elm_Object_Item *last=elm_genlist_last_item_get(app.attachment_list);
      Evas_Object *actions=elm_object_item_part_content_get(last,"elm.swallow.end"); CHECK(actions);
      Evas_Coord win_w=0; evas_object_geometry_get(app.win,NULL,NULL,&win_w,NULL);
      Eina_List *buttons=actions ? elm_box_children_get(actions) : NULL;
      for (Eina_List *node=buttons;node;node=eina_list_next(node)) {
         Evas_Coord x,w; evas_object_geometry_get(eina_list_data_get(node),&x,NULL,&w,NULL);
         CHECK(w>0 && x>=0 && x+w<=win_w);
      }
      if (buttons) { evas_object_smart_callback_call(eina_list_data_get(buttons),"clicked",NULL); CHECK(app.attachment_index==63 && app.save_selector); save_chosen(NULL,NULL,NULL); }
      eina_list_free(buttons);
      snapshot_window(app.win,"mime-attachments-many");
      content_set(0,NULL); CHECK(!app.attachments_visible && !elm_genlist_items_count(app.attachment_list));
      phase=6; ticks=0;
   } else if (phase==6 && !html_workers) {
      CHECK(elm_panes_fixed_get(app.reader_panes) && elm_panes_content_left_size_get(app.reader_panes)==1.0);
      CHECK(!evas_object_visible_get(app.attachment_list));
      phase=11; ticks=0;
   } else if (phase==11 && ticks>35) {
      snapshot_window(app.win,"mime-empty-attachments"); return finish();
   }
   if (failures) return finish();
   return ECORE_CALLBACK_RENEW;
}
int main(int argc,char **argv)
{
   (void)argc; CHECK(mkdtemp(directory)); app.history_directory=directory;
   const char raw[]="Content-Type: multipart/mixed; boundary=x\r\n\r\n"
      "--x\r\nContent-Type: multipart/alternative; boundary=y\r\n\r\n"
      "--y\r\nContent-Type: text/plain\r\n\r\nSynthetic MIME text\r\n"
      "--y\r\nContent-Type: text/html\r\n\r\n<table><tr><td>Synthetic HTML</td><td><img src='cid:image'></td></tr></table>\r\n--y--\r\n"
      "--x\r\nContent-Type: image/png\r\nContent-ID: <image>\r\nContent-Transfer-Encoding: base64\r\n\r\nAAEC/w==\r\n"
      "--x\r\nContent-Type: application/octet-stream\r\nContent-Disposition: attachment; filename=../../binary.bin\r\nContent-Transfer-Encoding: base64\r\n\r\nAAEC/w==\r\n"
      "--x\r\nContent-Type: image/png\r\nContent-Disposition: attachment; filename=preview.png\r\nContent-Transfer-Encoding: base64\r\n\r\nAAEC/w==\r\n--x--";
   char path[512],id[33]; snprintf(path,sizeof path,"%s/accounts.sqlite",directory); Eflmail_Store *store=NULL;
   CHECK(!eflmail_store_open(path,&store)); CHECK(!eflmail_store_google_account(store,"fixture@example.invalid","synthetic-mime",id));
   Eflmail_Mailbox_State box={0}; CHECK(!eflmail_store_mailbox_observe(store,id,"INBOX",1,&box));
   Eflmail_Stored_Message m={.uid=99,.size=sizeof raw-1,.subject="Synthetic MIME",.sender="fixture@example.invalid",.date=""};
   CHECK(!eflmail_store_batch_begin(store,&box.scope,NULL)); CHECK(!eflmail_store_batch_put(store,&m,NULL)); CHECK(!eflmail_store_batch_commit(store,99,"",1));
   CHECK(!eflmail_store_body_pin(store,&box.scope,99,1,NULL)); CHECK(!eflmail_store_body_put(store,&box.scope,99,raw,sizeof raw-1,NULL)); CHECK(!eflmail_store_close(store));
   /* Same software X11 backend for headless and desktop captures. The Xvfb
    * runner also supplies a WM so EFL can render a managed window. */
   setenv("ELM_ENGINE","software_x11",1);
   elm_init(1,argv); eina_log_print_cb_set(focus_log,NULL); ecore_timer_add(.01,exercise,NULL); char *args[]={argv[0],NULL}; int result=eflmail_ui_run(1,args); elm_shutdown(); CHECK(!focus_errors);
   if (getenv("EFLMAIL_POST_IDLE_ATTACHMENTS")) CHECK(post_idle_exercised);
   unlink(destination); if (*opened_destination) unlink(opened_destination); unlink(path); snprintf(path,sizeof path,"%s/accounts.sqlite-wal",directory); unlink(path); snprintf(path,sizeof path,"%s/accounts.sqlite-shm",directory); unlink(path); rmdir(directory);
   return result || failures || !completed;
}
