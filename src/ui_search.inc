/* First B1 slice: read-only local folder header results, no server operation. */
typedef struct { char *subject,*sender; uint32_t uid; int cached; } Search_Row;
static void search_status(const char *text)
{
   char *safe=escape_markup(text); elm_object_text_set(app.search_status,safe ? safe : ""); free(safe);
}
static void search_window_deleted(void *data,Evas *evas,Evas_Object *obj,void *event)
{
   (void)data; (void)evas; (void)obj; (void)event;
   eflmail_search_detach(app.search_job); app.search_job=NULL;
   app.search_window=app.search_entry=app.search_list=app.search_status=app.search_submit=app.search_next=app.search_cancel=NULL;
   free(app.search_query); app.search_query=NULL; app.search_cursor=0; app.search_has_more=0;
}
static void search_close(void)
{ if (app.search_window) evas_object_del(app.search_window); }
static char *search_row_text(void *data,Evas_Object *obj,const char *part)
{
   (void)obj; Search_Row *row=data;
   if (!strcmp(part,"elm.text")) return escape_markup(row->subject);
   char *line=g_strdup_printf("UID %u · %s · %s",row->uid,row->sender,row->cached ? "body stored" : "body unavailable offline");
   char *safe=escape_markup(line); g_free(line); return safe;
}
static void search_row_deleted(void *data,Evas_Object *obj)
{ (void)obj; Search_Row *row=data; free(row->subject); free(row->sender); free(row); }
static void search_changed(void *data,Evas_Object *obj,void *event)
{
   (void)data; (void)obj; (void)event;
   char *term=elm_entry_markup_to_utf8(elm_entry_entry_get(app.search_entry));
   if (term) g_strstrip(term);
   elm_object_disabled_set(app.search_next,app.search_job || !app.search_has_more || !term || !app.search_query || strcmp(term,app.search_query));
   free(term);
}
static void search_finished(void *data,const Eflmail_Header_Search *result,int error)
{
   UI_SCOPE((Eflmail_App *)data);
   (void)data; app.search_job=NULL;
   if (!app.search_window) return;
   elm_object_disabled_set(app.search_submit,EINA_FALSE); elm_object_disabled_set(app.search_cancel,EINA_TRUE);
   app.search_has_more=0;
   if (error) {
      search_status(error==EFLMAIL_STORE_STALE ? "Folder history changed. Search again from the beginning." :
         error==EFLMAIL_STORE_CANCELLED ? "Search cancelled. Local results only; bodies and server-only mail are not searched." : eflmail_store_result_string(error));
      search_changed(NULL,NULL,NULL); return;
   }
   elm_genlist_clear(app.search_list);
   Elm_Genlist_Item_Class *klass=elm_genlist_item_class_new(); klass->item_style="double_label";
   klass->func.text_get=search_row_text; klass->func.del=search_row_deleted;
   for (size_t i=0;i<result->page.count;i++) {
      const Eflmail_Stored_Message *m=&result->page.rows[i]; Search_Row *row=calloc(1,sizeof *row);
      if (!row) continue;
      row->subject=strdup(m->subject); row->sender=strdup(m->sender); row->uid=m->uid; row->cached=m->body_cached;
      elm_genlist_item_append(app.search_list,klass,row,NULL,ELM_GENLIST_ITEM_NONE,NULL,NULL);
   }
   elm_genlist_item_class_free(klass);
   app.search_has_more=result->has_more; app.search_revision=result->state.scan_revision;
   if (result->page.count) app.search_cursor=result->page.rows[result->page.count-1].uid;
   char status[1024]; snprintf(status,sizeof status,
      "%s · Current folder · Sender and subject only\n"
      "%zu results on this page%s · %llu stored headers (%llu in last scan)\n"
      "Last header sync %s. %llu bodies stored but not searched.\n"
      "Partial local search: server-only mail is not searched. Results are read-only.",
      app.offline_mode ? "Offline" : "Local search",result->page.count,result->has_more ? "; older matches available" : "; end of local matches",
      (unsigned long long)result->stored_headers,(unsigned long long)result->confirmed_headers,
      result->state.headers_complete ? "complete" : "incomplete",
      (unsigned long long)result->cached_bodies);
   search_status(status); search_changed(NULL,NULL,NULL);
}
static void on_search_run(void *data,Evas_Object *obj,void *event)
{
   (void)obj; (void)event;
   if (app.search_job || !app.search_window || !app.history_state.scope.generation) return;
   int next=!!data;
   char *term=elm_entry_markup_to_utf8(elm_entry_entry_get(app.search_entry)); if (term) g_strstrip(term);
   if (!term || !*term || strlen(term)>512) { free(term); search_status("Enter 1 to 512 UTF-8 bytes for subject or sender."); return; }
   if (next && (!app.search_has_more || !app.search_query || strcmp(term,app.search_query))) { free(term); return; }
   if (!next) {
      free(app.search_query); app.search_query=strdup(term); app.search_cursor=0; app.search_has_more=0;
      elm_genlist_clear(app.search_list);
   }
   app.search_job=eflmail_search_start(app.history_directory ? app.history_directory : app.google_options.directory,
      &app.history_state.scope,term,next ? app.search_cursor : 0,app.search_revision,search_finished,current_app); free(term);
   if (!app.search_job) { search_status("Could not start local search."); return; }
   elm_object_disabled_set(app.search_submit,EINA_TRUE); elm_object_disabled_set(app.search_next,EINA_TRUE);
   elm_object_disabled_set(app.search_cancel,EINA_FALSE);
   search_status("Searching all stored header pages in this folder… Bodies and server-only mail are not searched.");
}
static void on_search_cancel(void *data,Evas_Object *obj,void *event)
{
   (void)data; (void)obj; (void)event;
   eflmail_search_cancel(app.search_job); elm_object_disabled_set(app.search_cancel,EINA_TRUE);
}
static void on_search_clicked(void *data,Evas_Object *obj,void *event)
{
   (void)data; (void)obj; (void)event;
   if (app.search_window) { evas_object_show(app.search_window); elm_win_activate(app.search_window); return; }
   if (!app.history_state.scope.generation) { content_notice_set("Open a stored account folder before searching local history."); return; }
   Evas_Object *win=elm_win_util_standard_add("eflmail-search","Eflmail — local folder search"); app.search_window=win;
   elm_win_autodel_set(win,EINA_TRUE); evas_object_event_callback_add(win,EVAS_CALLBACK_DEL,search_window_deleted,NULL);
   Evas_Object *box=elm_box_add(win); fill(box); elm_win_resize_object_add(win,box);
   Evas_Object *scope=elm_label_add(win); elm_label_line_wrap_set(scope,ELM_WRAP_MIXED);
   evas_object_size_hint_align_set(scope,EVAS_HINT_FILL,0.5);
   const char *folder=app.current_folder>=0 && app.current_folder<app.live_count ? app.live_folders[app.current_folder] : "Current folder";
   char *safe=escape_markup(folder); elm_object_text_set(scope,safe ? safe : "Current folder"); free(safe);
   elm_box_pack_end(box,scope); evas_object_show(scope);
   app.search_entry=elm_entry_add(win); elm_entry_single_line_set(app.search_entry,EINA_TRUE); elm_entry_scrollable_set(app.search_entry,EINA_TRUE);
   elm_object_part_text_set(app.search_entry,"guide","Subject or sender in local history");
   evas_object_size_hint_weight_set(app.search_entry,EVAS_HINT_EXPAND,0); evas_object_size_hint_align_set(app.search_entry,EVAS_HINT_FILL,0.5);
   elm_box_pack_end(box,app.search_entry); evas_object_show(app.search_entry);
   Evas_Object *buttons=elm_box_add(win); elm_box_horizontal_set(buttons,EINA_TRUE); elm_box_pack_end(box,buttons); evas_object_show(buttons);
   const char *labels[]={"Search","Older matches","Cancel"}; Evas_Object **targets[]={&app.search_submit,&app.search_next,&app.search_cancel};
   Evas_Smart_Cb callbacks[]={on_search_run,on_search_run,on_search_cancel};
   for (size_t i=0;i<3;i++) {
      Evas_Object *button=elm_button_add(win); *targets[i]=button; elm_object_text_set(button,labels[i]);
      evas_object_smart_callback_add(button,"clicked",callbacks[i],i==1 ? (void *)1 : NULL);
      elm_box_pack_end(buttons,button); evas_object_show(button); elm_object_disabled_set(button,i!=0);
   }
   app.search_list=elm_genlist_add(win); fill(app.search_list); elm_genlist_mode_set(app.search_list,ELM_LIST_COMPRESS); elm_box_pack_end(box,app.search_list);
   app.search_status=elm_label_add(win); elm_label_line_wrap_set(app.search_status,ELM_WRAP_MIXED);
   evas_object_size_hint_weight_set(app.search_status,EVAS_HINT_EXPAND,0); evas_object_size_hint_align_set(app.search_status,EVAS_HINT_FILL,0.5);
   elm_box_pack_end(box,app.search_status); evas_object_show(app.search_status);
   search_status(app.offline_mode ?
      "Offline · Current folder · Sender and subject only, across all stored pages.\nPartial local search: bodies and server-only mail are not searched. Results are read-only." :
      "Local search · Current folder · Sender and subject only, across all stored pages.\nPartial local search: bodies and server-only mail are not searched. Results are read-only.");
   evas_object_smart_callback_add(app.search_entry,"activated",on_search_run,NULL);
   evas_object_smart_callback_add(app.search_entry,"changed,user",search_changed,NULL);
   evas_object_resize(win,620,460); evas_object_show(win); elm_object_focus_set(app.search_entry,EINA_TRUE);
}
