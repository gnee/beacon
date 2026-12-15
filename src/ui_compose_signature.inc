/* Native configuration and a separate signature snapshot: body edits are never
 * searched or rewritten when changing a signature or sender identity. */
static const Eflmail_Signature *active_signature(Eflmail_Compose *c)
{
   if (!c->signature_include || !elm_check_state_get(c->signature_include) || !c->signature.identity || !c->signature.html || !*c->signature.html) return NULL;
   char *from=elm_entry_markup_to_utf8(elm_entry_entry_get(c->from)),*identity=eflmail_signature_identity(from);free(from);
   int same=identity && !strcmp(identity,c->signature.identity);free(identity);return same ? &c->signature : NULL;
}
static void signature_display(Eflmail_Compose *c)
{
   if (!c->signature_label) return;
   const Eflmail_Signature *s=active_signature(c);
   char *label=g_strdup_printf("Signature — account %s / From %s%s",c->account.username ? c->account.username : "selected account",c->signature_identity ? c->signature_identity : "enter a valid From address",c->signature_busy ? " (loading)" : "");
   char *safe=elm_entry_utf8_to_markup(label);elm_object_text_set(c->signature_label,safe);if (c->signature_context) elm_object_text_set(c->signature_context,safe);free(safe);free(label);
   if (!c->signature_preview) return;
   safe=elm_entry_utf8_to_markup(s && s->plain && *s->plain ? s->plain : "No signature in this message.");elm_entry_entry_set(c->signature_preview,safe);free(safe);
   if (c->signature_images) {
      elm_box_clear(c->signature_images);
      if (s) for (size_t i=0;i<s->count;i++) {
         Evas_Object *image=elm_image_add(c->signature_images);elm_image_resizable_set(image,1,1);
         elm_image_preload_disabled_set(image,0);
         const Eflmail_Attachment *file=&s->assets[i].file;
         if (!elm_image_memfile_set(image,file->data,file->length,file->type+6,NULL)) { evas_object_del(image);continue; }
         evas_object_size_hint_min_set(image,120,88);elm_box_pack_end(c->signature_images,image);evas_object_show(image);
      }
   }
}
static void signature_controls(Eflmail_Compose *c)
{
   if (!c->signature_directory) return;
   int busy=c->signature_busy || c->signature_timer!=NULL;
   int locked=c->draft_busy || c->loading || c->attachment_load || c->close_after_save || c->signature_close_pending || c->result==1 || c->result==2 || c->result==-2;
   Evas_Object *widgets[]={c->signature_import,c->signature_clear,c->signature_download,c->signature_include,c->signature_settings};
   for (unsigned i=0;i<5;i++) if (widgets[i]) elm_object_disabled_set(widgets[i],busy || locked || !c->signature_identity || !*c->draft_account);
   if (busy) { elm_object_disabled_set(c->save_draft,1);elm_object_disabled_set(c->restore_draft,1);elm_object_disabled_set(c->new_draft,1); }
   if (busy || (c->signature_error && c->signature_include && elm_check_state_get(c->signature_include))) elm_object_disabled_set(c->send,1);
}
static void signature_finished(void *data,const Eflmail_Signature *signature,const char *error)
{
   Eflmail_Compose *c=data;c->signature_work=NULL;c->signature_busy=0;
   if (error) {
      c->signature_error=active_signature(c)==NULL;show_status(c,error);signature_display(c);draft_controls(c);
      if (c->signature_close_pending) { c->signature_close_pending=0;evas_object_smart_callback_call(c->win,"draft,save,error",NULL); }
      return;
   }
   char *from=elm_entry_markup_to_utf8(elm_entry_entry_get(c->from)),*identity=eflmail_signature_identity(from);free(from);
   if (!identity || g_strcmp0(identity,signature->identity)) { free(identity);signature_refresh(c);return; }free(identity);
   int initial=!c->signature_importing && !c->dirty && draft_matches(c,&c->baseline);
   eflmail_signature_clear(&c->signature);eflmail_signature_copy(&c->signature,signature);c->signature_error=0;
   if (initial) { eflmail_signature_clear(&c->baseline.signature);eflmail_signature_copy(&c->baseline.signature,active_signature(c)); }signature_display(c);
   draft_changed(c,NULL,NULL);
   if (c->signature_importing) show_status(c,*signature->html ? "Signature imported and saved for this sender." : "Saved signature cleared for this sender.");
   if (c->signature_close_pending) { c->signature_close_pending=0;eflmail_compose_request_close(c); }
}
static void signature_begin(Eflmail_Compose *c,const char *path,int download)
{
   eflmail_signature_work_free(c->signature_work);c->signature_work=NULL;c->signature_busy=1;c->signature_importing=path!=NULL;c->signature_keep_snapshot=0;
   c->signature_work=eflmail_signature_work_start(c->signature_directory,c->draft_account,c->signature_identity,path,download,signature_finished,c);
   if (!c->signature_work) { c->signature_busy=0;c->signature_error=1;c->signature_close_pending=0;evas_object_smart_callback_call(c->win,"draft,save,error",NULL);show_status(c,"Signature operation could not start; existing text retained."); }
   if (c->signature_work && path) show_status(c,*path ? "Importing signature and saving its images…" : "Clearing saved signature…");
   signature_display(c);draft_controls(c);
}
static Eina_Bool signature_lookup(void *data)
{
   Eflmail_Compose *c=data;c->signature_timer=NULL;
   if (c->signature_identity && *c->draft_account) signature_begin(c,NULL,0);else draft_controls(c);
   return ECORE_CALLBACK_CANCEL;
}
static void signature_refresh(Eflmail_Compose *c)
{
   if (!c->signature_directory || c->loading || !*c->draft_account || !c->signature_include) return;
   char *from=elm_entry_markup_to_utf8(elm_entry_entry_get(c->from)),*identity=eflmail_signature_identity(from);free(from);
   if (!g_strcmp0(identity,c->signature_identity)) { free(identity);return; }
   if (c->signature_timer) { ecore_timer_del(c->signature_timer);c->signature_timer=NULL; }
   eflmail_signature_work_free(c->signature_work);c->signature_work=NULL;c->signature_busy=0;
   free(c->signature_identity);c->signature_identity=identity;c->signature_error=0;
   if (c->signature_keep_snapshot) {
      char *original=eflmail_signature_identity(c->baseline.from);
      int same=!identity || (original && !strcmp(identity,original));free(original);
      if (same) { signature_display(c);draft_controls(c);return; }
   }
   if (identity && elm_check_state_get(c->signature_include)) c->signature_timer=ecore_timer_add(.2,signature_lookup,c);
   signature_display(c);draft_controls(c);
}
static void signature_from_changed(void *data,Evas_Object *obj,void *event)
{ (void)obj;(void)event;signature_refresh(data); }
static void signature_toggled(void *data,Evas_Object *obj,void *event)
{
   (void)obj;(void)event;Eflmail_Compose *c=data;if (c->loading) return;
   if (elm_check_state_get(c->signature_include) && !c->signature_keep_snapshot) {
      free(c->signature_identity);c->signature_identity=NULL;signature_refresh(c);
   } else { c->signature_error=0;signature_display(c); }
   draft_changed(c,NULL,NULL);
}
int eflmail_compose_signature_import(Eflmail_Compose *c,const char *path,int download,char **error)
{
   if (error) *error=NULL;
   if (!c || !c->signature_directory || !path || !*path || !c->signature_identity || c->signature_busy || c->signature_timer || c->loading || c->draft_busy || c->attachment_load || c->result==1 || c->result==2 || c->result==-2) {
      if (error) *error=g_strdup("Finish the current operation and choose a valid From address before importing a signature.");
      return -1;
   }
   char *from=elm_entry_markup_to_utf8(elm_entry_entry_get(c->from)),*identity=eflmail_signature_identity(from);free(from);
   int same=identity && !strcmp(identity,c->signature_identity);free(identity);
   if (!same) { signature_refresh(c);if (error) *error=g_strdup("Sender changed; wait for its signature before importing.");return -1; }
   elm_check_state_set(c->signature_include,1);signature_begin(c,path,download);return c->signature_work ? 0 : -1;
}
static void signature_chosen(void *data,Evas_Object *obj,void *event)
{
   (void)obj;Eflmail_Compose *c=data;if (!event) return;char *error=NULL;
   if (eflmail_compose_signature_import(c,event,elm_check_state_get(c->signature_download),&error)) show_status(c,error ? error : "Signature import could not start.");
   free(error);
}
static void signature_clear_clicked(void *data,Evas_Object *obj,void *event)
{
   (void)obj;(void)event;Eflmail_Compose *c=data;
   if (c->signature_busy || c->signature_timer || c->draft_busy || c->result==1 || c->result==2 || c->result==-2 || !c->signature_identity) return;
   char *from=elm_entry_markup_to_utf8(elm_entry_entry_get(c->from)),*identity=eflmail_signature_identity(from);free(from);
   int same=identity && !strcmp(identity,c->signature_identity);free(identity);
   if (same) signature_begin(c,"",0);else signature_refresh(c);
}
static void signature_ready(Eflmail_Compose *c)
{
   if (!c->signature_directory || !*c->draft_account) return;
   signature_refresh(c);
}
static void signature_dialog_deleted(void *data,Evas *evas,Evas_Object *obj,void *event)
{
   (void)evas;(void)obj;(void)event;Eflmail_Compose *c=data;
   c->signature_dialog=c->signature_context=c->signature_import=c->signature_clear=c->signature_download=c->signature_preview=c->signature_images=NULL;
}
static void signature_settings_clicked(void *data,Evas_Object *obj,void *event)
{
   (void)obj;(void)event;Eflmail_Compose *c=data;
   if (c->signature_dialog) { elm_win_raise(c->signature_dialog);return; }
   c->signature_dialog=elm_win_add(c->win,"signature-settings",ELM_WIN_DIALOG_BASIC);elm_win_title_set(c->signature_dialog,"Signature settings — original account");elm_win_autodel_set(c->signature_dialog,1);
   evas_object_event_callback_add(c->signature_dialog,EVAS_CALLBACK_DEL,signature_dialog_deleted,c);
   Evas_Object *box=elm_box_add(c->signature_dialog);evas_object_size_hint_weight_set(box,EVAS_HINT_EXPAND,EVAS_HINT_EXPAND);elm_win_resize_object_add(c->signature_dialog,box);evas_object_show(box);
   c->signature_context=elm_label_add(box);elm_label_line_wrap_set(c->signature_context,ELM_WRAP_WORD);elm_box_pack_end(box,c->signature_context);evas_object_show(c->signature_context);
   c->signature_import=elm_fileselector_button_add(box);elm_object_text_set(c->signature_import,"Import HTML signature…");elm_fileselector_button_inwin_mode_set(c->signature_import,1);elm_fileselector_button_window_title_set(c->signature_import,"Choose the signature HTML (local images stay inside its directory)");
   evas_object_smart_callback_add(c->signature_import,"file,chosen",signature_chosen,c);elm_box_pack_end(box,c->signature_import);evas_object_show(c->signature_import);
   c->signature_download=elm_check_add(box);elm_object_text_set(c->signature_download,"Download HTTPS images once during this import");elm_box_pack_end(box,c->signature_download);evas_object_show(c->signature_download);
   c->signature_clear=elm_button_add(box);elm_object_text_set(c->signature_clear,"Clear saved signature for this identity");evas_object_smart_callback_add(c->signature_clear,"clicked",signature_clear_clicked,c);elm_box_pack_end(box,c->signature_clear);evas_object_show(c->signature_clear);
   Evas_Object *caption=elm_label_add(box);elm_object_text_set(caption,"Text and embedded images preview (HTML table layout is preserved for sending)");elm_label_line_wrap_set(caption,ELM_WRAP_WORD);elm_box_pack_end(box,caption);evas_object_show(caption);
   c->signature_preview=elm_entry_add(box);elm_entry_editable_set(c->signature_preview,0);elm_entry_scrollable_set(c->signature_preview,1);evas_object_size_hint_min_set(c->signature_preview,0,45);evas_object_size_hint_align_set(c->signature_preview,EVAS_HINT_FILL,.5);elm_box_pack_end(box,c->signature_preview);evas_object_show(c->signature_preview);
   c->signature_images=elm_box_add(box);elm_box_horizontal_set(c->signature_images,1);elm_box_pack_end(box,c->signature_images);evas_object_show(c->signature_images);
   signature_display(c);signature_controls(c);evas_object_resize(c->signature_dialog,600,400);evas_object_show(c->signature_dialog);
}
int eflmail_compose_signatures_set(Eflmail_Compose *c,const char *directory)
{
   if (!c || !c->drafts || !directory || *directory!='/' || c->signature_directory) return -1;
   c->signature_directory=g_strdup(directory);Evas_Object *box=c->signature_box;evas_object_show(box);
   c->signature_label=elm_label_add(box);elm_label_line_wrap_set(c->signature_label,ELM_WRAP_WORD);elm_box_pack_end(box,c->signature_label);evas_object_show(c->signature_label);
   c->signature_include=elm_check_add(box);elm_object_text_set(c->signature_include,"Include signature for this From identity");elm_check_state_set(c->signature_include,1);elm_box_pack_end(box,c->signature_include);evas_object_show(c->signature_include);
   evas_object_smart_callback_add(c->signature_include,"changed",signature_toggled,c);
   c->signature_settings=elm_button_add(box);elm_object_text_set(c->signature_settings,"Signature settings…");evas_object_smart_callback_add(c->signature_settings,"clicked",signature_settings_clicked,c);elm_box_pack_end(box,c->signature_settings);evas_object_show(c->signature_settings);
   evas_object_smart_callback_add(c->from,"changed",signature_from_changed,c);
   signature_ready(c);
   if (!*c->draft_account && !c->draft_busy) { c->draft_busy=1;c->draft_operation=EFLMAIL_DRAFT_RESOLVE;if (eflmail_drafts_resolve(c->drafts)) c->draft_busy=0; }
   signature_display(c);draft_controls(c);return 0;
}
