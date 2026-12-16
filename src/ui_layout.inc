/* Global presentation preference; account sessions and message contents stay put. */
static void layout_apply_view(Eflmail_App *a)
{
   if (!a->message_panes) return;
   if (a->reader_actions) {
      Evas_Object *buttons[]={a->attachment_button,a->html_button,a->reader_more,a->seen_button,a->reply_button};
      unsigned columns=layout_mode==EFLMAIL_LAYOUT_COLUMNS ? 3 : 5;
      for (unsigned i=0;i<5;i++) { elm_table_unpack(a->reader_actions,buttons[i]);elm_table_pack(a->reader_actions,buttons[i],i%columns,i/columns,1,1); }
   }
   if (a->history_actions) {
      Evas_Object *buttons[]={a->history_newest,a->history_newer,a->history_older,a->history_reload};
      unsigned columns=layout_mode==EFLMAIL_LAYOUT_COLUMNS ? 2 : 4;
      for (unsigned i=0;i<4;i++) { elm_table_unpack(a->history_actions,buttons[i]);elm_table_pack(a->history_actions,buttons[i],i%columns,i/columns,1,1); }
   }
   elm_panes_horizontal_set(a->message_panes,layout_mode==EFLMAIL_LAYOUT_STACKED);
   double ratio=layout_mode==EFLMAIL_LAYOUT_STACKED ? a->stacked_split : a->columns_split;
   elm_panes_content_left_size_set(a->message_panes,ratio>0 ? ratio : .45);
}
static void layout_set(Eflmail_Layout mode,int persist)
{
   if (mode!=EFLMAIL_LAYOUT_STACKED && mode!=EFLMAIL_LAYOUT_COLUMNS) return;
   if (mode!=layout_mode) {
      Eflmail_App *views[EFLMAIL_SESSIONS_MAX];size_t count=0;
      if (concurrent_enabled && multi.count) { count=multi.count;memcpy(views,multi.views,count*sizeof *views); }
      else views[count++]=&primary_app;
      for (size_t i=0;i<count;i++) if (views[i]->message_panes) {
         double ratio=elm_panes_content_left_size_get(views[i]->message_panes);
         if (layout_mode==EFLMAIL_LAYOUT_STACKED) views[i]->stacked_split=ratio;else views[i]->columns_split=ratio;
      }
      layout_mode=mode;
      for (size_t i=0;i<count;i++) layout_apply_view(views[i]);
   }
   if (layout_selector) {
      elm_object_text_set(layout_selector,"Layout");
      elm_object_tooltip_text_set(layout_selector,mode==EFLMAIL_LAYOUT_COLUMNS ? "Three columns: accounts, messages, reader." : "Accounts on the left; messages above the reader on the right.");
   }
   if (persist && layout_preferences && eflmail_ui_preferences_save(layout_preferences,mode)) layout_preference_done(NULL,mode,1,"Could not queue view settings.");
}
static void layout_chosen(void *data,Evas_Object *obj,void *event)
{ (void)obj;(void)event;layout_set((Eflmail_Layout)(intptr_t)data,1); }
static void layout_preference_done(void *data,Eflmail_Layout mode,int saving,const char *error)
{
   (void)data;
   if (layout_closing) return;
   if (!error && !saving) layout_set(mode,0);
   if (layout_selector && error) {
      elm_object_text_set(layout_selector,"Layout (!)");
      elm_object_tooltip_text_set(layout_selector,error);
   } else if (layout_selector && saving) elm_object_text_set(layout_selector,"Layout");
}
static void layout_widgets(Evas_Object *bar)
{
   layout_selector=elm_hoversel_add(bar);elm_hoversel_hover_parent_set(layout_selector,primary_app.win);
   elm_object_text_set(layout_selector,"Layout");eflmail_action_icon_set(layout_selector,"view-grid");
   elm_hoversel_item_add(layout_selector,"Three columns",NULL,ELM_ICON_NONE,layout_chosen,(void *)(intptr_t)EFLMAIL_LAYOUT_COLUMNS);
   elm_hoversel_item_add(layout_selector,"List above reader",NULL,ELM_ICON_NONE,layout_chosen,(void *)(intptr_t)EFLMAIL_LAYOUT_STACKED);
   elm_box_pack_end(bar,layout_selector);evas_object_show(layout_selector);layout_set(layout_mode,0);
}
static void layout_start(void)
{
   const char *enabled=getenv("EFLMAIL_UI_PREFERENCES");if (enabled && !strcmp(enabled,"0")) return;
   const char *directory=primary_app.history_directory ? primary_app.history_directory : primary_app.google_options.directory;
   layout_preferences=eflmail_ui_preferences_new(directory,layout_preference_done,NULL);
   if (!layout_preferences) layout_preference_done(NULL,layout_mode,0,"Could not load view settings.");
}
