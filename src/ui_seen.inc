static void unread_status(void)
{
   if (app.managed) multi_update(current_app);
   if (!app.unread_label) return;
   char line[768];
   snprintf(line,sizeof line,"Account unread: %llu known; %llu uncertain — cached headers, all stored folders — partial coverage%s — %llu/%llu stored folders incomplete; %llu headers unconfirmed",
      (unsigned long long)app.cache_stats.account_unread,(unsigned long long)app.cache_stats.account_flag_conflicts,
      app.offline_mode ? " — offline/stale" : app.seen_pending || app.observed_pending || app.observed_count ? " — updating" :
      app.unread_stale || !app.history_state.headers_complete || !eflmail_connection_seen_ready(app.conn) ? " — stale/reconciling" : "",
      (unsigned long long)app.cache_stats.account_incomplete_mailboxes,(unsigned long long)app.cache_stats.account_mailboxes,
      (unsigned long long)app.cache_stats.account_unconfirmed_headers);
   if (app.label_feedback) { size_t n=strlen(line); snprintf(line+n,sizeof line-n," — Last action: %s",app.label_feedback); }
   char *safe=escape_markup(line); elm_object_text_set(app.unread_label,safe ? safe : "");elm_object_tooltip_text_set(app.unread_label,safe ? safe : ""); free(safe);
}
/* One explicit server action; its local mirror is queued only after verified
 * server completion. No offline network action queue. */
static void seen_controls(void)
{
   unread_status();
   labels_controls();
   if (!app.seen_button) return;
   int index=-1;
   for (int i=0;i<app.message_count;i++) if (app.live_messages[i].uid==app.selected_uid) { index=i; break; }
   int seen=index>=0 && (app.live_flags[index]&EFLMAIL_STORE_FLAG_SEEN);
   elm_object_text_set(app.seen_button,seen ? "Unread" : "Read");
   eflmail_action_icon_set(app.seen_button,seen ? "mail-mark-unread" : "mail-mark-read");
   elm_object_tooltip_text_set(app.seen_button,seen ? "Mark this message as unread on the server." : "Mark this message as read on the server. Opening a message does not mark it automatically.");
   elm_object_disabled_set(app.seen_button,app.mode!=UI_ACCOUNT || app.offline_mode || index<0 || !app.body_cache ||
      !app.history_state.headers_complete || app.history_navigation || app.requested_uid || app.seen_pending || app.label_pending ||
      eflmail_history_busy(app.history) || app.observed_pending || app.observed_count || !eflmail_connection_seen_ready(app.conn));
}
static void seen_cached(const Eflmail_Offline_Result *r,const char *error)
{
   if (app.seen_pending!=2 || r->uid!=app.seen_uid || r->serial!=app.seen_serial) return;
   app.seen_pending=app.seen_cache_pending=0;
   if (error) { app.unread_stale=1;content_notice_set("Server confirmed the read state, but local refresh failed. Reload to reconcile."); }
   else {
      app.cache_stats=r->stats; app.unread_stale=0;
      for (int i=0;i<app.message_count;i++) if (app.live_messages[i].uid==r->uid)
         app.live_flags[i]=(app.live_flags[i]&~EFLMAIL_STORE_FLAG_SEEN)|(r->seen ? EFLMAIL_STORE_FLAG_SEEN : 0);
      Elm_Object_Item *item=elm_genlist_first_item_get(app.messages);
      for (;item;item=elm_genlist_item_next_get(item)) elm_genlist_item_update(item);
      content_notice_set(app.selected_uid!=r->uid ? "Previous message's read state confirmed on server and saved locally." :
         r->seen ? "Marked read — confirmed on server and saved locally." : "Marked unread — confirmed on server and saved locally.");
   }
   seen_controls();
}
static void conn_on_seen(void *data,uint64_t serial,uint32_t uid,int seen,Eflmail_Action_Result result)
{
   UI_SCOPE((Eflmail_App *)data);
   (void)data;
   if (app.seen_pending!=1 || serial!=app.seen_serial || serial!=app.history_serial || uid!=app.seen_uid) return;
   if (result!=EFLMAIL_ACTION_CONFIRMED) {
      app.seen_pending=0;
      if (result==EFLMAIL_ACTION_UNCERTAIN) app.unread_stale=1;
      content_notice_set(result==EFLMAIL_ACTION_UNCERTAIN ? "Read-state outcome is uncertain. It will not be retried automatically; reload or reconnect to reconcile." :
         result==EFLMAIL_ACTION_CANCELLED ? "Read-state action cancelled before writing." : "Read state was not confirmed. Reload before retrying.");
      seen_controls(); return;
   }
   app.seen_pending=2; app.seen_cache_pending=1;
   app.seen_command=(Eflmail_Offline_Request){.op=EFLMAIL_CACHE_SEEN,.scope=app.seen_scope,.serial=serial,.scan_revision=app.history_state.scan_revision,.uid=uid,.seen=seen};
   content_notice_set("Read state verified on server; saving locally…"); cache_drive(); seen_controls();
}
static int conn_on_flags(void *data,uint64_t serial,uint32_t uid,int seen)
{
   UI_SCOPE((Eflmail_App *)data);
   (void)data;
   if (app.offline_mode || serial!=app.history_serial || !app.history_state.headers_complete ||
       !app.body_cache || app.seen_pending || app.label_pending || !uid || (seen!=0 && seen!=1)) return -1;
   for (int i=0;i<app.observed_count;i++) if (app.observed[i].uid==uid) {
      app.observed[i].seen=seen;seen_controls();return 0;
   }
   if (app.observed_pending && app.observed_uid==uid && app.observed_seen==seen) return 0;
   if (app.observed_count==50) { app.observed_count=0;app.unread_stale=1;return -1; }
   app.observed[app.observed_count].uid=uid;app.observed[app.observed_count++].seen=seen;
   seen_controls();cache_drive();return 0;
}
static void observed_cached(const Eflmail_Offline_Result *r,const char *error)
{
   if (!app.observed_pending || r->uid!=app.observed_uid) return;
   app.observed_pending=0;
   if (error) {
      app.observed_count=0;app.unread_stale=1;
      content_notice_set("Server read-state update could not be saved locally; reload to reconcile.");
      if (r->status==EFLMAIL_STORE_NOT_FOUND || r->status==EFLMAIL_STORE_STALE) { on_history_reload(NULL,NULL,NULL);return; }
   } else {
      app.cache_stats=r->stats;
      for (int i=0;i<app.message_count;i++) if (app.live_messages[i].uid==r->uid)
         app.live_flags[i]=(app.live_flags[i]&~EFLMAIL_STORE_FLAG_SEEN)|(r->seen ? EFLMAIL_STORE_FLAG_SEEN : 0);
      for (Elm_Object_Item *item=elm_genlist_first_item_get(app.messages);item;item=elm_genlist_item_next_get(item)) elm_genlist_item_update(item);
   }
   seen_controls();
}
static void on_seen_clicked(void *data,Evas_Object *obj,void *event)
{
   (void)data; (void)obj; (void)event;
   seen_controls();
   if (elm_object_disabled_get(app.seen_button)) return;
   int index=-1;
   for (int i=0;i<app.message_count;i++) if (app.live_messages[i].uid==app.selected_uid) { index=i; break; }
   if (index<0 || app.selected_uid>UINT32_MAX) return;
   app.seen_pending=1; app.seen_uid=(uint32_t)app.selected_uid; app.seen_serial=app.history_serial; app.seen_scope=app.history_state.scope;
   int seen=!(app.live_flags[index]&EFLMAIL_STORE_FLAG_SEEN);
   if (eflmail_connection_set_seen(app.conn,app.seen_serial,app.seen_scope.uidvalidity,app.seen_uid,seen)<0) {
      app.seen_pending=0; content_notice_set("Read-state action is busy or disconnected; wait and retry.");
   } else content_notice_set("Waiting for server read-state confirmation…");
   seen_controls();
}
