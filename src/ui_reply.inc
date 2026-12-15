/* Native reply/forward preparation. Original content and identity are pinned;
 * all incoming-message parsing/HTML text extraction runs on the worker. */
static void reply_controls(void)
{
   if (!app.reply_button) return;
   int disabled=app.mode!=UI_ACCOUNT || !app.account_ready || !app.content || !app.selected_uid ||
      app.content_uid!=app.selected_uid || app.requested_uid || app.compose || app.reply_job || app.reply_popup;
   elm_object_disabled_set(app.reply_button,disabled);elm_object_disabled_set(app.reply_all_button,disabled);elm_object_disabled_set(app.forward_button,disabled);
}
static void reply_popup_deleted(void *data,Evas *evas,Evas_Object *obj,void *event)
{
   (void)data;(void)evas;(void)obj;(void)event;app.reply_popup=app.reply_from_entry=app.reply_from_status=app.reply_from_label=NULL;
   eflmail_content_unref(app.reply_source);app.reply_source=NULL;reply_controls();
}
static void reply_cancel(void)
{
   if (app.reply_job) { eflmail_reply_work_cancel(app.reply_job);app.reply_job=NULL; }
   if (app.reply_popup) evas_object_del(app.reply_popup);
   eflmail_content_unref(app.reply_source);app.reply_source=NULL;
}
static int reply_scope_valid(void)
{
   if (!app.account_ready || app.mode!=UI_ACCOUNT) return 0;
   if (*app.reply_profile && app.profile_key && !strcmp(app.reply_profile,app.profile_key)) return 1;
   return *app.reply_account && !strcmp(app.reply_account,app.storage_id);
}
static int reply_identity_valid(const char *from)
{
   Eflmail_Address_List list={0};char *error=NULL;int valid=!eflmail_address_list_parse(from,&list,&error) && list.count==1;
   eflmail_address_list_clear(&list);free(error);return valid;
}
static void reply_ready(void *data,const Eflmail_Draft *draft,unsigned warnings,const char *error)
{
   UI_SCOPE((Eflmail_App *)data);
   (void)data;app.reply_job=NULL;
   if (!reply_scope_valid()) { reply_controls();return; }
   if (error) content_notice_set(error);
   else if (app.compose) content_notice_set("Reply not applied: another editor is open. Your current text is unchanged.");
   else {
      on_compose_clicked(&app,NULL,NULL);
      if (!app.compose || eflmail_compose_prefill(app.compose,draft)<0) content_notice_set("Could not apply the prepared reply; original message is unchanged.");
      else if (app.reply_mode==EFLMAIL_FORWARD) {
         const char *notice=(warnings&EFLMAIL_REPLY_ATTACHMENTS) ? "Text forward prepared. Original attachments are not included." : "Text forward prepared. Original formatting and images are not included.";
         content_notice_set(notice);elm_object_text_set(app.compose->status,notice);
      }
      else if (warnings&EFLMAIL_REPLY_NO_TARGET) content_notice_set("Draft prepared; choose recipients before sending.");
      else if (warnings&(EFLMAIL_REPLY_BAD_THREAD|EFLMAIL_REPLY_TRIMMED_THREAD)) content_notice_set("Reply prepared; malformed or oversized conversation history was omitted.");
      else content_notice_set("Reply/forward prepared locally. Review account and recipients before sending.");
   }
   reply_controls();
}
static void reply_begin(const char *from)
{
   if (!app.reply_source || app.reply_job || !reply_scope_valid()) { reply_cancel();reply_controls();return; }
   app.reply_job=eflmail_reply_work_start(app.reply_source,from,app.reply_mode,reply_ready,current_app);
   if (!app.reply_job) { reply_cancel();content_notice_set("Could not start reply preparation");reply_controls();return; }
   eflmail_content_unref(app.reply_source);app.reply_source=NULL;
   if (app.reply_popup) evas_object_del(app.reply_popup);
   content_notice_set("Preparing reply/forward locally…");reply_controls();
}
static void reply_from_use(void *data,Evas_Object *obj,void *event)
{
   (void)data;(void)obj;(void)event;char *from=elm_entry_markup_to_utf8(elm_entry_entry_get(app.reply_from_entry));
   if (!reply_identity_valid(from)) { elm_object_text_set(app.reply_from_status,"Enter one valid From address for this selected account.");free(from);return; }
   free(app.reply_identity);app.reply_identity=strdup(from);reply_begin(from);free(from);
}
static void reply_from_cancel(void *data,Evas_Object *obj,void *event)
{ (void)data;(void)obj;(void)event;reply_cancel();reply_controls(); }
static void on_reply_clicked(void *data,Evas_Object *obj,void *event)
{
   (void)obj;(void)event;reply_controls();if (!app.reply_button || elm_object_disabled_get(app.reply_button)) return;
   app.reply_mode=data ? (Eflmail_Reply_Mode)(intptr_t)data : EFLMAIL_REPLY;
   app.reply_source=eflmail_content_ref(app.content);app.reply_account[0]=app.reply_profile[0]=0;
   if (*app.storage_id) memcpy(app.reply_account,app.storage_id,33);
   if (app.profile_key) memcpy(app.reply_profile,app.profile_key,65);
   const char *from=app.reply_identity ? app.reply_identity : app.account.username;
   if (reply_identity_valid(from)) { reply_begin(from);return; }
   app.reply_popup=elm_win_add(app.win,"reply-identity",ELM_WIN_DIALOG_BASIC);elm_win_title_set(app.reply_popup,"Choose sending identity");elm_win_autodel_set(app.reply_popup,EINA_TRUE);
   evas_object_event_callback_add(app.reply_popup,EVAS_CALLBACK_DEL,reply_popup_deleted,NULL);
   Evas_Object *box=elm_box_add(app.reply_popup);evas_object_size_hint_weight_set(box,EVAS_HINT_EXPAND,EVAS_HINT_EXPAND);elm_win_resize_object_add(app.reply_popup,box);evas_object_show(box);
   Evas_Object *label=elm_label_add(box);app.reply_from_label=label;evas_object_size_hint_weight_set(label,EVAS_HINT_EXPAND,0);evas_object_size_hint_align_set(label,EVAS_HINT_FILL,.5);char *text=NULL;asprintf(&text,"Selected account: %s. Enter the From address for this reply to the original message.",app.account.name ? app.account.name : app.account.username);
   char *safe=escape_markup(text ? text : "Choose From for the selected account");elm_object_text_set(label,safe ? safe : "");free(text);free(safe);elm_label_line_wrap_set(label,ELM_WRAP_WORD);elm_box_pack_end(box,label);evas_object_show(label);
   app.reply_from_entry=elm_entry_add(box);elm_entry_single_line_set(app.reply_from_entry,EINA_TRUE);elm_entry_scrollable_set(app.reply_from_entry,EINA_TRUE);elm_object_part_text_set(app.reply_from_entry,"guide","From address");evas_object_smart_callback_add(app.reply_from_entry,"activated",reply_from_use,NULL);evas_object_size_hint_weight_set(app.reply_from_entry,EVAS_HINT_EXPAND,0);evas_object_size_hint_align_set(app.reply_from_entry,EVAS_HINT_FILL,.5);elm_box_pack_end(box,app.reply_from_entry);evas_object_show(app.reply_from_entry);
   app.reply_from_status=elm_label_add(box);elm_label_line_wrap_set(app.reply_from_status,ELM_WRAP_WORD);evas_object_size_hint_weight_set(app.reply_from_status,EVAS_HINT_EXPAND,0);evas_object_size_hint_align_set(app.reply_from_status,EVAS_HINT_FILL,.5);elm_box_pack_end(box,app.reply_from_status);evas_object_show(app.reply_from_status);
   Evas_Object *use=elm_button_add(box);elm_object_text_set(use,"Use this From address");evas_object_smart_callback_add(use,"clicked",reply_from_use,NULL);elm_box_pack_end(box,use);evas_object_show(use);
   Evas_Object *cancel=elm_button_add(box);elm_object_text_set(cancel,"Cancel");evas_object_smart_callback_add(cancel,"clicked",reply_from_cancel,NULL);elm_box_pack_end(box,cancel);evas_object_show(cancel);
   evas_object_resize(app.reply_popup,520,220);evas_object_show(app.reply_popup);reply_controls();
}
