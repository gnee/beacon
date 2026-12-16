/* Persistent registry controls, independent of the currently displayed mailbox. */
static void registry_list(const char *);
static void registry_popup(void *,Evas_Object *,void *);
static void registry_text(const char *text)
{ if (primary_app.saved_bar) { char *safe=escape_markup(text);elm_object_text_set(primary_app.saved_bar,safe);if (primary_app.saved_control) { elm_object_text_set(primary_app.saved_control,"Saved accounts…");elm_object_tooltip_text_set(primary_app.saved_control,safe ? safe : ""); }free(safe); } }
static void registry_failure(const char *text)
{ registry_text(text);if (primary_app.saved_control) elm_object_text_set(primary_app.saved_control,"Saved accounts (!)"); }
static void registry_manual(void)
{
   multi_manual();
   primary_app.registry_auto=0;primary_app.registry_serial++;
   if (*primary_app.registry_connect_id) { eflmail_google_free(app.google);app.google=NULL;primary_app.registry_connect_id[0]=0;google_busy(0); }
}
static void registry_rows_clear(void)
{
   if (primary_app.saved_list) elm_list_clear(primary_app.saved_list);
   for (size_t i=0;i<32;i++) { eflmail_stored_account_clear(&primary_app.saved_rows[i]);eflmail_account_preferences_clear(&primary_app.saved_preferences[i]); }
   primary_app.saved_count=0;primary_app.saved_selected[0]=0;
}
static void registry_copy(Eflmail_Stored_Account *out,const Eflmail_Stored_Account *in)
{
   *out=*in;out->label=g_strdup(in->label);out->username=g_strdup(in->username);out->imap_host=g_strdup(in->imap_host);out->smtp_host=g_strdup(in->smtp_host);
}
static void registry_offline(const Eflmail_Stored_Account *a,const Eflmail_Account_Preferences *p)
{
   eflmail_google_free(app.google);app.google=NULL;reset_account_view();memcpy(app.storage_id,a->id,33);
   eflmail_account_init(&app.account);app.account.name=g_strdup(a->label);app.account.username=g_strdup(a->username);
   app.account.imap_host=g_strdup(a->imap_host);app.account.imap_port=a->imap_port;app.account.imap_tls=a->imap_tls;
   app.account.smtp_host=g_strdup(a->smtp_host);app.account.smtp_port=a->smtp_port;app.account.smtp_tls=a->smtp_tls;
   if (a->provider==EFLMAIL_PROVIDER_GMAIL) app.google_email=g_strdup(a->username);
   else if (p->profile_path) {
      app.config_path=g_strdup(p->profile_path);app.profile_key=g_compute_checksum_for_string(G_CHECKSUM_SHA256,p->profile_path,-1);
   }
   app.account_ready=1;app.mode=UI_ACCOUNT;show_workspace(1);elm_object_text_set(app.account_button,"Account…");cache_open();
   char *label=escape_markup(a->label),*user=escape_markup(a->username),*host=escape_markup(a->imap_host);
   asprintf(&app.account_summary,"%s<br/>User: %s<br/>IMAP: %s:%u",label,user,host,a->imap_port);free(label);free(user);free(host);
   conn_on_status(&app,"Opening saved account offline…");
}
static void registry_open(const Eflmail_Stored_Account *a,const Eflmail_Account_Preferences *p,int online)
{
   if (concurrent_enabled) {
      Eflmail_App *view=multi_admit(a,p);if (!view) return;
      multi_focus(view);if (online) multi_connect(view);else multi_offline(view);return;
   }
   registry_offline(a,p);
   if (!online) return;
   if (a->provider==EFLMAIL_PROVIDER_GMAIL) {
      memcpy(primary_app.registry_connect_id,a->id,33);registry_text("Connecting saved Google account…");
      google_begin(EFLMAIL_GOOGLE_CONNECT,a->username,NULL,NULL,0);
   } else {
      Eflmail_Accounts_Request q={.op=EFLMAIL_ACCOUNTS_PROFILE,.id=a->id,.serial=primary_app.registry_serial};
      if (eflmail_accounts_submit(primary_app.registry,&q)) registry_failure("Could not load the saved account profile; offline data remains available.");
   }
}
static void registry_reconnect(void)
{
   if (concurrent_enabled) { multi_connect(current_app);return; }
   registry_manual();
   Eflmail_Accounts_Request q={.op=EFLMAIL_ACCOUNTS_PROFILE,.id=app.storage_id,.serial=primary_app.registry_serial};
   if (eflmail_accounts_submit(primary_app.registry,&q)) registry_failure("Could not load the saved account profile.");
}
static void registry_render(void);
static void registry_done(void *data,const Eflmail_Accounts_Result *r)
{
   (void)data;
   if (multi_registry_result(r)) return;
   if (r->serial!=primary_app.registry_serial) return;
   if (r->status) {
      primary_app.registry_auto=0;
      registry_failure(r->op==EFLMAIL_ACCOUNTS_PROFILE ?
         "Saved profile is unavailable, unsafe or changed identity. Cached mail remains available; choose its configuration explicitly to reconnect." :
         "Could not read or save account preferences. Existing mail and accounts are retained.");return;
   }
   if (r->op==EFLMAIL_ACCOUNTS_LIST) {
      registry_rows_clear();primary_app.saved_count=r->page.count;
      for (size_t i=0;i<primary_app.saved_count;i++) {
         registry_copy(&primary_app.saved_rows[i],&r->page.rows[i]);primary_app.saved_preferences[i]=r->preferences[i];
         primary_app.saved_preferences[i].profile_path=g_strdup(r->preferences[i].profile_path);
      }
      registry_render();registry_text(primary_app.saved_count ? "Saved accounts available" : "No saved accounts on this page");
      if (primary_app.registry_auto) {
         primary_app.registry_auto=0;
         if (*r->selected.id) registry_open(&r->selected,&r->selected_preferences,r->selected_preferences.startup_online);
         else if (primary_app.saved_count) registry_popup(NULL,NULL,NULL);
      }
   } else if (r->op==EFLMAIL_ACCOUNTS_PROFILE) {
      if (!r->profile.password) { registry_failure("Saved profile has no password. Open its configuration explicitly to reconnect.");return; }
      start_loaded_account(&r->profile,r->selected_preferences.profile_path,0,1);memcpy(app.storage_id,r->id,33);
      registry_text("Connecting saved account from its registered profile…");
   } else if (r->op==EFLMAIL_ACCOUNTS_CHOOSE) {
      int found=0;
      for (size_t i=0;i<primary_app.saved_count;i++) if (!strcmp(primary_app.saved_rows[i].id,r->id)) {
         primary_app.saved_preferences[i].startup_online=r->selected_preferences.startup_online;found=1;
      }
      /* Background selection persistence must not replace a profile/grant error. */
      if (!found) registry_list(NULL);
   } else { registry_text("Account configuration remembered");registry_list(NULL); }
}
static void registry_list(const char *after)
{
   if (!primary_app.registry) return;
   Eflmail_Accounts_Request q={.op=EFLMAIL_ACCOUNTS_LIST,.after=after,.serial=primary_app.registry_serial};
   if (eflmail_accounts_submit(primary_app.registry,&q)) registry_failure("Account registry is busy; try again shortly.");
}
static void registry_remember(const char *id,int online)
{
   if (!primary_app.registry || !id || !*id) return;
   if (concurrent_enabled && online<0 && (multi.loading || current_app!=focused_app)) return;
   Eflmail_Accounts_Request q={.op=EFLMAIL_ACCOUNTS_CHOOSE,.id=id,.online=online,.serial=primary_app.registry_serial};
   if (eflmail_accounts_submit(primary_app.registry,&q)) registry_failure("Could not save this account choice.");
}
static void registry_register(const char *path,const Eflmail_Account *a)
{
   if (!primary_app.registry) return;
   char *canonical=g_canonicalize_filename(path,NULL);
   Eflmail_Accounts_Request q={.op=EFLMAIL_ACCOUNTS_REGISTER,.path=canonical,.serial=primary_app.registry_serial,
      .metadata={.provider=EFLMAIL_PROVIDER_IMAP,.label=a->name,.username=a->username,.imap_host=a->imap_host,.imap_port=a->imap_port,
      .imap_tls=a->imap_tls,.smtp_host=a->smtp_host,.smtp_port=a->smtp_port,.smtp_tls=a->smtp_tls}};
   if (eflmail_accounts_submit(primary_app.registry,&q)) registry_failure("Could not remember the account configuration.");
   g_free(canonical);
}
static void registry_chosen(void *data,Evas_Object *obj,void *event)
{
   (void)obj;(void)event;size_t i=(size_t)(uintptr_t)data;if (i>=primary_app.saved_count) return;
   registry_manual();memcpy(primary_app.saved_selected,primary_app.saved_rows[i].id,33);
   elm_check_state_set(primary_app.saved_startup,primary_app.saved_preferences[i].startup_online);
   elm_object_disabled_set(primary_app.saved_connect,EINA_FALSE);elm_object_disabled_set(primary_app.saved_offline,EINA_FALSE);
   elm_object_text_set(primary_app.saved_status,"Connect explicitly or open cached mail. The startup option applies to the selected account.");
}
static void registry_render(void)
{
   if (!primary_app.saved_list) return;
   elm_list_clear(primary_app.saved_list);
   for (size_t i=0;i<primary_app.saved_count;i++) {
      char *text=NULL;asprintf(&text,"%s — %s (%s)",primary_app.saved_rows[i].label,primary_app.saved_rows[i].username,
         primary_app.saved_rows[i].provider==EFLMAIL_PROVIDER_GMAIL ? "Google" : "IMAP");
      char *safe=escape_markup(text);elm_list_item_append(primary_app.saved_list,safe,NULL,NULL,registry_chosen,(void *)(uintptr_t)i);free(text);free(safe);
   }
   elm_list_go(primary_app.saved_list);elm_object_disabled_set(primary_app.saved_connect,EINA_TRUE);elm_object_disabled_set(primary_app.saved_offline,EINA_TRUE);
   elm_object_disabled_set(primary_app.saved_more,primary_app.saved_count<EFLMAIL_STORE_ACCOUNT_PAGE);
   if (primary_app.saved_count) memcpy(primary_app.saved_after,primary_app.saved_rows[primary_app.saved_count-1].id,33);
}
static void registry_open_clicked(void *data,Evas_Object *obj,void *event)
{
   (void)obj;(void)event;
   size_t i=0;while (i<primary_app.saved_count && strcmp(primary_app.saved_rows[i].id,primary_app.saved_selected)) i++;
   if (i==primary_app.saved_count) return;
   registry_manual();int online=elm_check_state_get(primary_app.saved_startup);
   registry_remember(primary_app.saved_selected,online);
   registry_open(&primary_app.saved_rows[i],&primary_app.saved_preferences[i],(int)(intptr_t)data);
   if (primary_app.saved_popup) evas_object_del(primary_app.saved_popup);
}
static void registry_page_clicked(void *data,Evas_Object *obj,void *event)
{ (void)obj;(void)event;registry_manual();registry_list(data ? primary_app.saved_after : NULL); }
static void registry_option_changed(void *data,Evas_Object *obj,void *event)
{
   (void)data;(void)obj;(void)event;if (!*primary_app.saved_selected) return;
   registry_remember(primary_app.saved_selected,elm_check_state_get(primary_app.saved_startup));
}
static void registry_popup_deleted(void *data,Evas *evas,Evas_Object *obj,void *event)
{
   (void)data;(void)evas;(void)obj;(void)event;primary_app.registry_auto=0;
   primary_app.saved_popup=primary_app.saved_list=primary_app.saved_status=primary_app.saved_connect=primary_app.saved_offline=primary_app.saved_startup=primary_app.saved_more=NULL;
}
static void registry_popup_close(void *data,Evas_Object *obj,void *event)
{ (void)data;(void)obj;(void)event;if (primary_app.saved_popup) evas_object_del(primary_app.saved_popup); }
static void registry_add(void *data,Evas_Object *obj,void *event)
{
   (void)data;(void)obj;(void)event;registry_manual();
   if (!concurrent_enabled) { eflmail_google_free(app.google);app.google=NULL;reset_account_view(); }
   if (primary_app.saved_popup) evas_object_del(primary_app.saved_popup);
   on_account_clicked(&app,NULL,NULL);
}
static void registry_popup(void *data,Evas_Object *obj,void *event)
{
   (void)data;(void)obj;(void)event;registry_manual();
   if (primary_app.saved_popup) { elm_win_raise(primary_app.saved_popup);return; }
   primary_app.saved_selected[0]=0;
   Evas_Object *win=elm_win_add(app.win,"saved-accounts",ELM_WIN_DIALOG_BASIC);primary_app.saved_popup=win;
   elm_win_title_set(win,"Saved accounts");elm_win_autodel_set(win,EINA_TRUE);
   evas_object_event_callback_add(win,EVAS_CALLBACK_DEL,registry_popup_deleted,NULL);
   Evas_Object *box=elm_box_add(win);fill(box);elm_win_resize_object_add(win,box);
   primary_app.saved_status=elm_label_add(box);elm_label_line_wrap_set(primary_app.saved_status,ELM_WRAP_WORD);
   elm_object_text_set(primary_app.saved_status,"Select a saved account to connect or read its cached mail.");
   evas_object_show(primary_app.saved_status);elm_box_pack_end(box,primary_app.saved_status);
   primary_app.saved_list=elm_list_add(box);fill(primary_app.saved_list);elm_box_pack_end(box,primary_app.saved_list);
   primary_app.saved_startup=elm_check_add(box);elm_object_text_set(primary_app.saved_startup,"Reconnect selected account at startup");
   evas_object_smart_callback_add(primary_app.saved_startup,"changed",registry_option_changed,NULL);evas_object_show(primary_app.saved_startup);elm_box_pack_end(box,primary_app.saved_startup);
   Evas_Object *buttons=elm_box_add(box);elm_box_horizontal_set(buttons,EINA_TRUE);evas_object_show(buttons);elm_box_pack_end(box,buttons);
   const char *labels[]={"Connect","Open offline","First","More","Add/configure…","Close"};
   Evas_Smart_Cb callbacks[]={registry_open_clicked,registry_open_clicked,registry_page_clicked,registry_page_clicked,registry_add,registry_popup_close};
   void *values[]={(void *)1,NULL,NULL,(void *)1,NULL,NULL};
   for (int i=0;i<6;i++) {
      Evas_Object *b=elm_button_add(buttons);elm_object_text_set(b,labels[i]);evas_object_smart_callback_add(b,"clicked",callbacks[i],values[i]);
      evas_object_show(b);elm_box_pack_end(buttons,b);
      if (!i) primary_app.saved_connect=b;else if (i==1) primary_app.saved_offline=b;else if (i==3) primary_app.saved_more=b;
   }
   registry_render();registry_list(NULL);evas_object_resize(win,600,420);evas_object_show(win);
}
static void registry_widgets(Evas_Object *root)
{
   Evas_Object *box=elm_box_add(app.win);elm_box_horizontal_set(box,EINA_TRUE);evas_object_size_hint_align_set(box,EVAS_HINT_FILL,.5);
   evas_object_show(box);elm_box_pack_end(root,box);
   Evas_Object *button=elm_button_add(box);primary_app.saved_control=button;elm_object_text_set(button,"Saved accounts…");eflmail_action_icon_set(button,"mail-send-receive");
   evas_object_smart_callback_add(button,"clicked",registry_popup,NULL);evas_object_show(button);elm_box_pack_end(box,button);
   primary_app.saved_bar=elm_label_add(box);elm_label_line_wrap_set(primary_app.saved_bar,ELM_WRAP_WORD);if (!concurrent_enabled) { evas_object_show(primary_app.saved_bar);elm_box_pack_end(box,primary_app.saved_bar); }
   registry_text("Loading saved accounts…");
}
static void registry_start(int automatic)
{
   const char *directory=app.history_directory ? app.history_directory : app.google_options.directory;
   primary_app.registry=eflmail_accounts_new(directory,registry_done,NULL);primary_app.registry_auto=automatic;
   if (!primary_app.registry) { registry_failure("Could not open the saved-account registry.");return; }
   if (app.account_ready && app.config_path) registry_register(app.config_path,&app.account);
   multi_registry_begin(automatic);registry_list(NULL);
}
static void registry_shutdown(void)
{
   primary_app.registry_auto=0;primary_app.registry_serial++;eflmail_accounts_free(primary_app.registry);primary_app.registry=NULL;
   if (primary_app.saved_popup) evas_object_del(primary_app.saved_popup);
   registry_rows_clear();primary_app.saved_bar=NULL;
}
