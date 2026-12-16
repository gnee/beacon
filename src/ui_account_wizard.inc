/* Address/password is the primary setup flow. Advanced fields remain optional. */
static Eflmail_App *wizard_owner;
#ifdef EFLMAIL_TESTING
static const char *wizard_test_tb_root,*wizard_test_ispdb;
static int wizard_test_network;
#endif
static Evas_Object *wizard_label(Evas_Object *box)
{
   Evas_Object *label=elm_label_add(box);elm_label_line_wrap_set(label,ELM_WRAP_WORD);
   elm_label_wrap_width_set(label,440);
   evas_object_size_hint_weight_set(label,EVAS_HINT_EXPAND,0);
   evas_object_size_hint_align_set(label,EVAS_HINT_FILL,.5);
   elm_box_pack_end(box,label);evas_object_show(label);return label;
}
static void wizard_status(Eflmail_App *a,const char *text)
{
   if (!a->auto_status) return;
   char *safe=escape_markup(text);elm_object_text_set(a->auto_status,safe);free(safe);
}
static void wizard_busy(Eflmail_App *a,int busy)
{
   Evas_Object *widgets[]={a->auto_start,a->auto_email,a->auto_password,a->auto_manual,a->google_signin,a->google_saved,a->google_revoke,a->setup_connect};
   for (size_t i=0;i<sizeof widgets/sizeof widgets[0];i++) if (widgets[i]) elm_object_disabled_set(widgets[i],busy);
}
static void wizard_email_changed(void *data,Evas_Object *obj,void *event)
{
   Eflmail_App *a=data;(void)obj;(void)event;
   if (!a->auto_start || elm_object_disabled_get(a->auto_start)) return;
   char *email=elm_entry_markup_to_utf8(elm_entry_entry_get(a->auto_email));
   if (email) g_strstrip(email);
   const char *domain=email ? strrchr(email,'@') : NULL;
   int google=domain && (!strcasecmp(domain+1,"gmail.com") || !strcasecmp(domain+1,"googlemail.com"));
   Evas_Object *box=evas_object_data_get(a->auto_advanced,"wizard-root");
   if (google && evas_object_visible_get(a->auto_password)) {
      elm_box_unpack(box,a->auto_password);evas_object_hide(a->auto_password);elm_entry_entry_set(a->auto_password,"");
      if (!elm_check_state_get(a->auto_manual)) evas_object_resize(a->account_popup,580,290);
   } else if (!google && !evas_object_visible_get(a->auto_password)) {
      elm_box_pack_after(box,a->auto_password,a->auto_email);evas_object_show(a->auto_password);
      if (!elm_check_state_get(a->auto_manual)) evas_object_resize(a->account_popup,580,330);
   }
   elm_object_text_set(a->auto_start,google ? "Continue with Google" : "Connect and save account");
   wizard_status(a,"");free(email);
}
static void wizard_google(Eflmail_App *a)
{
   elm_entry_entry_set(a->auto_password,"");
   wizard_status(a,"Opening Google sign-in in your browser…");
   on_google_action((void *)(intptr_t)EFLMAIL_GOOGLE_AUTHORIZE,NULL,NULL);
}
static void wizard_ready(void *data,const Eflmail_Autoconfig_Result *result,const char *error)
{
   Eflmail_App *a=data;UI_SCOPE(a);Eflmail_Autoconfig *job=a->autoconfig;a->autoconfig=NULL;eflmail_autoconfig_free(job);
   wizard_busy(a,0);if (!a->account_popup || concurrent_closing) return;
   if (error) { wizard_status(a,error);return; }
   if (result->oauth) { wizard_google(a);return; }
   if (!multi_open_loaded(&result->account,result->profile_path,0)) {
      evas_object_del(a->account_popup);
   } else {
      if (!result->updated) unlink(result->profile_path);
      wizard_status(a,"Account registration is busy. Wait briefly, then try again.");
   }
}
static int wizard_port(Evas_Object *entry)
{
   char *text=elm_entry_markup_to_utf8(elm_entry_entry_get(entry));char *end=NULL;
   long value=text ? strtol(text,&end,10) : 0;int valid=end && !*end && value>0 && value<=65535;free(text);return valid ? (int)value : 0;
}
static void wizard_connect(void *data,Evas_Object *obj,void *event)
{
   Eflmail_App *a=data;UI_SCOPE(a);(void)obj;(void)event;if (a->autoconfig) return;
   char *email=elm_entry_markup_to_utf8(elm_entry_entry_get(a->auto_email)),*password=elm_entry_markup_to_utf8(elm_entry_entry_get(a->auto_password));
   if (email) g_strstrip(email);
   if (!eflmail_autoconfig_email_valid(email)) { wizard_status(a,"Enter a complete email address.");goto done; }
   Eflmail_App *existing=NULL;
   for (size_t i=0;i<multi.count;i++) if (!strcasecmp(multi.views[i]->account.username,email)) { existing=multi.views[i];break; }
   const char *domain=strchr(email,'@')+1;
   if ((existing && existing->google_email) || !strcasecmp(domain,"gmail.com") || !strcasecmp(domain,"googlemail.com")) {
      elm_entry_entry_set(a->auto_password,"");
      wizard_google(a);
      goto done;
   }
   if (!existing && multi.count==EFLMAIL_SESSIONS_MAX) { wizard_status(a,"Eight accounts are already open. Use Saved accounts to manage them.");goto done; }
   Eflmail_Autoconfig_Options options={.directory=a->history_directory ? a->history_directory : a->google_options.directory,.allow_network=1};
#ifdef EFLMAIL_TESTING
   options.thunderbird_root=wizard_test_tb_root;options.ispdb_base=wizard_test_ispdb;options.allow_network=wizard_test_network;
#endif
   Eflmail_Account manual;eflmail_account_init(&manual);
   char *imap=NULL,*smtp=NULL;
   if (elm_check_state_get(a->auto_manual)) {
      imap=elm_entry_markup_to_utf8(elm_entry_entry_get(a->auto_imap_host));smtp=elm_entry_markup_to_utf8(elm_entry_entry_get(a->auto_smtp_host));
      if (imap) g_strstrip(imap);
      if (smtp) g_strstrip(smtp);
      manual.name=email;manual.username=email;manual.imap_host=imap;manual.smtp_host=smtp;manual.imap_port=wizard_port(a->auto_imap_port);manual.smtp_port=wizard_port(a->auto_smtp_port);
      if (!eflmail_autoconfig_account_valid(&manual,email)) { wizard_status(a,"Enter IMAP/SMTP hostnames and ports for verified implicit TLS.");free(imap);free(smtp);goto done; }
      options.manual=&manual;
   } else if (existing) options.manual=&existing->account;
   if (existing) {
      if (!existing->config_path) { wizard_status(a,"This older account needs its configuration opened once from Advanced settings.");free(imap);free(smtp);goto done; }
      options.profile_path=existing->config_path;
   }
   wizard_busy(a,1);wizard_status(a,"Looking up server settings…");
   a->autoconfig=eflmail_autoconfig_start(&options,email,password,wizard_ready,a);
   free(imap);free(smtp);
   if (!a->autoconfig) { wizard_busy(a,0);wizard_status(a,"Could not start account setup. Check the address and password."); }
done:
   free(email);if (password) explicit_bzero(password,strlen(password));free(password);
}
static void wizard_advanced(void *data,Evas_Object *obj,void *event)
{
   Eflmail_App *a=data;(void)obj;(void)event;
   Evas_Object *box=evas_object_data_get(a->auto_advanced,"wizard-root");
   if (elm_check_state_get(a->auto_manual)) { elm_box_pack_end(box,a->auto_advanced);evas_object_show(a->auto_advanced);evas_object_resize(a->account_popup,580,680); }
   else { elm_box_unpack(box,a->auto_advanced);evas_object_hide(a->auto_advanced);evas_object_resize(a->account_popup,580,evas_object_visible_get(a->auto_password) ? 330 : 290); }
}
static void wizard_close(void *data,Evas_Object *obj,void *event)
{ Eflmail_App *a=data;(void)obj;(void)event;if (a->account_popup) evas_object_del(a->account_popup); }
static Evas_Object *wizard_button(Evas_Object *box,const char *text,Evas_Smart_Cb callback,void *data)
{
   Evas_Object *button=elm_button_add(box);elm_object_text_set(button,text);evas_object_smart_callback_add(button,"clicked",callback,data);elm_box_pack_end(box,button);evas_object_show(button);return button;
}
static void account_wizard_open(Eflmail_App *a)
{
   if (wizard_owner && wizard_owner->account_popup) { elm_win_raise(wizard_owner->account_popup);return; }
   wizard_owner=a;Evas_Object *win=elm_win_add(a->win,"account-setup",ELM_WIN_DIALOG_BASIC);a->account_popup=win;
   elm_win_title_set(win,"Add or reconnect an account");elm_win_autodel_set(win,EINA_FALSE);
   evas_object_smart_callback_add(win,"delete,request",wizard_close,a);evas_object_event_callback_add(win,EVAS_CALLBACK_DEL,on_account_popup_deleted,a);
   Evas_Object *background=elm_bg_add(win);elm_win_resize_object_add(win,background);evas_object_show(background);
   Evas_Object *scroller=elm_scroller_add(win);fill(scroller);elm_win_resize_object_add(win,scroller);
   Evas_Object *box=elm_box_add(scroller);elm_box_padding_set(box,0,8);evas_object_size_hint_weight_set(box,EVAS_HINT_EXPAND,0);evas_object_size_hint_align_set(box,EVAS_HINT_FILL,0);evas_object_show(box);elm_object_content_set(scroller,box);
   Evas_Object *label=wizard_label(box);elm_object_text_set(label,"<b>Add an email account</b><br/>Enter your email address. Server settings are detected automatically.");
   a->auto_email=google_entry(box,"Email address",NULL,0);a->google_email_entry=a->auto_email;
   a->auto_password=google_entry(box,"Password",NULL,1);
   a->auto_status=wizard_label(box);
   a->auto_start=wizard_button(box,"Connect and save account",wizard_connect,a);
   a->auto_manual=elm_check_add(box);elm_object_text_set(a->auto_manual,"Advanced server settings");evas_object_smart_callback_add(a->auto_manual,"changed",wizard_advanced,a);elm_box_pack_end(box,a->auto_manual);evas_object_show(a->auto_manual);
   a->auto_advanced=elm_box_add(box);evas_object_size_hint_weight_set(a->auto_advanced,EVAS_HINT_EXPAND,0);evas_object_size_hint_align_set(a->auto_advanced,EVAS_HINT_FILL,0);evas_object_data_set(a->auto_advanced,"wizard-root",box);
   label=wizard_label(a->auto_advanced);elm_object_text_set(label,"Verified implicit TLS (SSL/TLS) is required for IMAP and SMTP.");
   a->auto_imap_host=google_entry(a->auto_advanced,"IMAP server",NULL,0);a->auto_imap_port=google_entry(a->auto_advanced,"IMAP port","993",0);
   a->auto_smtp_host=google_entry(a->auto_advanced,"SMTP server",NULL,0);a->auto_smtp_port=google_entry(a->auto_advanced,"SMTP port","465",0);
   a->google_client=google_entry(a->auto_advanced,"Google desktop client ID (if needed)",getenv("EFLMAIL_GOOGLE_CLIENT_ID"),0);
   a->google_secret=google_entry(a->auto_advanced,"Google client secret (if issued)",NULL,1);
   a->google_signin=google_button(a->auto_advanced,"Sign in with Google",EFLMAIL_GOOGLE_AUTHORIZE);
   a->google_saved=google_button(a->auto_advanced,"Connect saved Google authorization",EFLMAIL_GOOGLE_CONNECT);
   a->google_revoke=google_button(a->auto_advanced,"Revoke Google authorization",EFLMAIL_GOOGLE_REVOKE);
   a->setup_path=google_entry(a->auto_advanced,"Existing configuration file (optional)",NULL,0);
   a->setup_connect=wizard_button(a->auto_advanced,"Open existing configuration",on_setup_connect,a);
   a->setup_error=a->auto_status;
   wizard_button(box,"Close",wizard_close,a);
   evas_object_smart_callback_add(a->auto_email,"changed",wizard_email_changed,a);
   wizard_email_changed(a,NULL,NULL);
   evas_object_resize(win,580,330);evas_object_show(win);elm_object_focus_set(a->auto_email,EINA_TRUE);
}
static void account_wizard_cancel(Eflmail_App *a)
{
   eflmail_autoconfig_free(a->autoconfig);a->autoconfig=NULL;
   if (wizard_owner==a) wizard_owner=NULL;
   a->auto_email=a->auto_password=a->auto_start=a->auto_status=a->auto_manual=a->auto_advanced=NULL;
   a->auto_imap_host=a->auto_imap_port=a->auto_smtp_host=a->auto_smtp_port=NULL;
}
