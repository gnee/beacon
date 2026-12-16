/* Main-loop ownership of one decoded message. Saving runs on a worker; no
 * external application is started until the user explicitly selects Open. */
#include <gio/gio.h>
#include <json-c/json.h>
#include "attachment_preview.h"
static void html_stop(void);
static void attachments_refresh(void);
static int content_has_html_view(const Eflmail_Content *content)
{
   if (!content) return 0;
   if (content->html && *content->html) return 1;
   return eflmail_attachment_preview_available(content);
}
static void content_notice_set(const char *text)
{
   if (!app.content_notice || !app.reader_box) return;
   if (evas_object_visible_get(app.content_notice)) elm_box_unpack(app.reader_box,app.content_notice);
   char *safe=escape_markup(text ? text : ""); elm_object_text_set(app.content_notice,safe ? safe : ""); free(safe);
   if (text && *text) { elm_box_pack_end(app.reader_box,app.content_notice); evas_object_show(app.content_notice); }
   else evas_object_hide(app.content_notice);
}
static void content_set(unsigned long uid,Eflmail_Content *content)
{
   html_stop(); content_notice_set(NULL);
   if (app.attachment_window) { evas_object_del(app.attachment_window); app.attachment_window=NULL; }
   if (app.save_selector) { evas_object_del(app.save_selector); app.save_selector=NULL; }
   Eflmail_Content *next=eflmail_content_ref(content);
   eflmail_content_unref(app.content); app.content=next; app.content_uid=uid;
   if (content && uid) {
      Elm_Object_Item *item=elm_genlist_first_item_get(app.messages);
      for (int i=0;i<app.message_count;i++,item=item ? elm_genlist_item_next_get(item) : NULL)
         if (app.live_messages[i].uid==uid) {
            app.live_attachment_state[i]=content->count ? 1 : 0;
            if (item) elm_genlist_item_update(item);
            break;
         }
   }
   if (app.attachment_button) {
      char label[80]; snprintf(label,sizeof label,"Attachments (%zu)",content ? content->count : 0);
      elm_object_text_set(app.attachment_button,label); elm_object_disabled_set(app.attachment_button,!content || !content->count);
      elm_object_disabled_set(app.html_button,!content_has_html_view(content));
      elm_object_disabled_set(app.large_button,app.mode!=UI_ACCOUNT || app.offline_mode || !app.selected_uid);
      elm_object_disabled_set(app.reader_more,app.mode!=UI_ACCOUNT || !app.selected_uid);
      elm_box_unpack(app.content_bar,app.reader_advanced); evas_object_hide(app.reader_advanced);
   }
   attachments_refresh(); seen_controls();reply_controls();
}
static void conn_on_content(void *data,unsigned long uid,Eflmail_Content *content)
{
   UI_SCOPE((Eflmail_App *)data); (void)data; if (app.selected_uid==uid) content_set(uid,content); }
static void on_large_body(void *data,Evas_Object *obj,void *event)
{
   (void)data; (void)obj; (void)event;
   if (app.offline_mode || !app.conn || !app.selected_uid) return;
   if (eflmail_connection_fetch_large(app.conn,app.history ? app.history_serial : 0,app.selected_uid)<0)
      elm_entry_entry_set(app.reader,"Message retrieval is busy; retry when the current request finishes");
   else { app.requested_uid=app.selected_uid; elm_entry_entry_set(app.reader,"Explicit retrieval: up to 64 MiB, including attachments. Larger messages remain unavailable; no partial copy is retained."); }
}
#include "ui_html.inc"
static void attachment_closed(void *data,Evas *evas,Evas_Object *obj,void *event)
{ (void)data; (void)evas; (void)obj; (void)event; app.attachment_window=NULL; }
static unsigned attachment_saves;
typedef struct {
   Eflmail_App *owner;
   Eflmail_Content *content; size_t index; char *path,*error;
   unsigned long uid; int open,failed,launch_failed;
} Attachment_Save;
static void attachment_work(void *data,Ecore_Thread *thread)
{
   Attachment_Save *j=data; (void)thread;
   j->failed=eflmail_attachment_save(&j->content->attachments[j->index],j->path,&j->error);
   if (!j->failed && j->open) {
      char *uri=g_filename_to_uri(j->path,NULL,NULL); GError *error=NULL;
      if (!uri || !g_app_info_launch_default_for_uri(uri,NULL,&error)) j->launch_failed=1;
      g_free(uri); g_clear_error(&error);
   }
}
static void attachment_done(void *data,Ecore_Thread *thread)
{
   Attachment_Save *j=data; (void)thread;UI_SCOPE(j->owner);attachment_saves--;
   if (app.reader && app.selected_uid==j->uid && app.content==j->content)
      content_notice_set(j->failed ? "Attachment could not be saved. Existing files are preserved; select a new writable destination." : "Attachment saved privately. Existing files were preserved.");
   if (j->launch_failed && app.reader && app.selected_uid==j->uid && app.content==j->content)
      content_notice_set("Attachment saved; external application could not be opened");
   eflmail_content_unref(j->content); free(j->path); free(j->error); free(j);
}
static void attachment_save_to(const char *path)
{
   if (!app.content || app.attachment_index>=app.content->count) return;
   Attachment_Save *j=calloc(1,sizeof *j); if (!j) return;
   j->owner=current_app;j->content=eflmail_content_ref(app.content); j->index=app.attachment_index;
   j->path=strdup(path); j->open=app.attachment_open; j->uid=app.selected_uid;
   attachment_saves++;
   if (!ecore_thread_run(attachment_work,attachment_done,attachment_done,j)) {
      j->failed=1; attachment_done(j,NULL);
   }
}
static void save_chosen(void *data,Evas_Object *obj,void *event)
{
   (void)data; (void)obj;
   const char *path=event; if (path && *path) attachment_save_to(path);
   if (app.save_selector) { evas_object_del(app.save_selector); app.save_selector=NULL; }
}
static void attachment_choose(void *data,Evas_Object *obj,void *event)
{
   (void)obj; (void)event; size_t action=(size_t)(uintptr_t)data;
   app.attachment_index=action/2; app.attachment_open=action%2;
   if (!app.content || app.attachment_index>=app.content->count) return;
   if (app.save_selector) evas_object_del(app.save_selector);
   Evas_Object *w=elm_win_util_standard_add("attachment-save",app.attachment_open ? "Save and open with external application (outside mail protections)" : "Save attachment (choose a new filename)");
   app.save_selector=w; elm_win_autodel_set(w,EINA_FALSE);
   evas_object_smart_callback_add(w,"delete,request",save_chosen,NULL);
   Evas_Object *fs=elm_fileselector_add(w); fill(fs); elm_fileselector_is_save_set(fs,EINA_TRUE);
   elm_fileselector_current_name_set(fs,app.content->attachments[app.attachment_index].name);
   elm_win_resize_object_add(w,fs); evas_object_smart_callback_add(fs,"done",save_chosen,NULL);
   evas_object_resize(w,650,450); evas_object_show(w);
}
static void on_attachments_window(void *data,Evas_Object *obj,void *event)
{
   (void)data; (void)obj; (void)event;
   if (!app.content || !app.content->count) return;
   if (app.attachment_window) { elm_win_activate(app.attachment_window); return; }
   Evas_Object *w=elm_win_util_standard_add("attachments","Attachments — saved files may contain active content");
   app.attachment_window=w; elm_win_autodel_set(w,EINA_TRUE);
   evas_object_event_callback_add(w,EVAS_CALLBACK_DEL,attachment_closed,NULL);
   Evas_Object *scroll=elm_scroller_add(w); fill(scroll); elm_win_resize_object_add(w,scroll);
   Evas_Object *box=elm_box_add(w); fill(box); elm_object_content_set(scroll,box);
   for (size_t i=0;i<app.content->count;i++) {
      Eflmail_Attachment *a=&app.content->attachments[i];
      Evas_Object *row=elm_box_add(w); elm_box_horizontal_set(row,EINA_TRUE); evas_object_show(row); elm_box_pack_end(box,row);
      char *label=NULL; if (asprintf(&label,"%s (%s, %zu bytes)%s",a->name,a->type,a->length,a->inline_part ? " — embedded" : "")<0) label=NULL;
      char *safe=escape_markup(label ? label : "Attachment"); free(label);
      Evas_Object *l=elm_label_add(w); elm_object_text_set(l,safe); free(safe); evas_object_show(l); elm_box_pack_end(row,l);
      for (size_t action=0;action<2;action++) {
         Evas_Object *b=elm_button_add(w); elm_object_text_set(b,action ? "Save and open…" : "Save…");
         evas_object_smart_callback_add(b,"clicked",attachment_choose,(void *)(uintptr_t)(i*2+action)); evas_object_show(b); elm_box_pack_end(row,b);
      }
   }
   evas_object_resize(w,720,360); evas_object_show(w);
}
/* Indices are scoped to the current model; changing it clears all rows and
 * destroys pending selectors before releasing the model. Save jobs keep refs. */
static char *attachment_row_text(void *data,Evas_Object *obj,const char *part)
{
   UI_WIDGET_SCOPE(obj);
   (void)obj; size_t i=(size_t)(uintptr_t)data-1;
   if (!app.content || i>=app.content->count) return NULL;
   Eflmail_Attachment *a=&app.content->attachments[i];
   if (!strcmp(part,"elm.text")) return escape_markup(a->name);
   if (!strcmp(part,"elm.text.sub")) {
      char *label=NULL;
      if (asprintf(&label,"%s — %zu bytes — loaded locally%s",a->type,a->length,a->inline_part ? " — embedded" : "")<0) return NULL;
      char *safe=escape_markup(label); free(label); return safe;
   }
   return NULL;
}
static Evas_Object *attachment_row_actions(void *data,Evas_Object *obj,const char *part)
{
   UI_WIDGET_SCOPE(obj);
   if (strcmp(part,"elm.swallow.end")) return NULL;
   size_t i=(size_t)(uintptr_t)data-1;
   Evas_Object *box=elm_box_add(obj); elm_box_horizontal_set(box,EINA_TRUE);
   for (size_t action=0;action<2;action++) {
      Evas_Object *button=elm_button_add(box);
      elm_object_text_set(button,action ? "Save and open…" : "Save…");
      evas_object_smart_callback_add(button,"clicked",attachment_choose,(void *)(uintptr_t)(i*2+action));
      evas_object_show(button); elm_box_pack_end(box,button);
   }
   return box;
}
static void attachments_visibility(int visible)
{
   if (!app.attachment_list || !app.reader_panes) return;
   if (app.attachments_visible) elm_object_part_content_unset(app.reader_panes,"right");
   app.attachments_visible=!!visible;
   /* A collapsed empty pane must not be draggable back into blank space. */
   elm_panes_fixed_set(app.reader_panes,!visible);
   if (visible) {
      elm_object_part_content_set(app.reader_panes,"right",app.attachment_list);
      evas_object_show(app.attachment_list); elm_panes_content_left_size_set(app.reader_panes,0.72);
   } else {
      evas_object_hide(app.attachment_list); elm_panes_content_left_size_set(app.reader_panes,1.0);
   }
}
static void attachments_refresh(void)
{
   if (!app.attachment_list) return;
   elm_genlist_clear(app.attachment_list);
   if (!app.content || !app.content->count) { attachments_visibility(0); return; }
   Elm_Genlist_Item_Class *klass=elm_genlist_item_class_new();
   klass->item_style="double_label"; klass->func.text_get=attachment_row_text; klass->func.content_get=attachment_row_actions;
   for (size_t i=0;i<app.content->count;i++)
      elm_genlist_item_append(app.attachment_list,klass,(void *)(uintptr_t)(i+1),NULL,ELM_GENLIST_ITEM_NONE,NULL,NULL);
   elm_genlist_item_class_free(klass); attachments_visibility(1);
}
static void attachments_create(void)
{
   app.attachment_list=elm_genlist_add(app.win);
   evas_object_data_set(app.attachment_list,"eflmail-context",current_app);
   elm_genlist_mode_set(app.attachment_list,ELM_LIST_COMPRESS);
   evas_object_size_hint_weight_set(app.attachment_list,EVAS_HINT_EXPAND,0);
   evas_object_size_hint_align_set(app.attachment_list,EVAS_HINT_FILL,EVAS_HINT_FILL);
   evas_object_size_hint_min_set(app.attachment_list,0,150);
}
static void on_attachments(void *data,Evas_Object *obj,void *event)
{
   if (!app.attachment_list) { on_attachments_window(data,obj,event); return; }
   if (app.content && app.content->count) attachments_visibility(!app.attachments_visible);
}
static Evas_Object *content_button(const char *label,Evas_Smart_Cb cb)
{
   Evas_Object *b=elm_button_add(app.win); elm_object_text_set(b,label);
   evas_object_smart_callback_add(b,"clicked",cb,NULL); evas_object_show(b); elm_box_pack_end(app.content_bar,b); return b;
}
static void on_reader_more(void *data,Evas_Object *obj,void *event)
{
   (void)data; (void)obj; (void)event;
   if (evas_object_visible_get(app.reader_advanced)) {
      elm_box_unpack(app.content_bar,app.reader_advanced); evas_object_hide(app.reader_advanced);
   } else {
      elm_box_pack_end(app.content_bar,app.reader_advanced); evas_object_show(app.reader_advanced);
   }
}
