/* Explicit Gmail location actions, with no optimistic removal or offline queue. */
static void labels_reset(void)
{
   app.label_pending=app.label_cache_pending=0;
   free(app.label_provider); app.label_provider=NULL;
   free(app.label_removed); app.label_removed=NULL;
   free(app.label_destination); app.label_destination=NULL;
}
static void labels_controls(void)
{
   if (!app.archive_button) return;
   int index=-1;
   for (int i=0;i<app.message_count;i++) if (app.live_messages[i].uid==app.selected_uid) { index=i; break; }
   int disabled=app.mode!=UI_ACCOUNT || app.offline_mode || index<0 || !app.body_cache || !app.history_state.headers_complete ||
      app.history_navigation || app.requested_uid || app.seen_pending || app.label_pending || app.observed_pending || app.observed_count || eflmail_history_busy(app.history) || !eflmail_connection_seen_ready(app.conn);
   if (index>=0 && (!app.live_provider_ids[index] || (app.live_flags[index]&EFLMAIL_STORE_FLAG_DRAFT))) disabled=1;
   elm_object_disabled_set(app.archive_button,disabled || !eflmail_connection_labels_available(app.conn,EFLMAIL_LABEL_ARCHIVE));
   elm_object_disabled_set(app.remove_label_button,disabled || !eflmail_connection_labels_available(app.conn,EFLMAIL_LABEL_REMOVE));
   elm_object_disabled_set(app.trash_button,disabled || !eflmail_connection_labels_available(app.conn,EFLMAIL_LABEL_TRASH));
}
static void label_feedback(const char *text)
{
   free(app.label_feedback); app.label_feedback=strdup(text); unread_status();
}
static void labels_cached(const Eflmail_Offline_Result *r,const char *error)
{
   if (app.label_pending!=2 || r->serial!=app.label_serial) return;
   if (!error) app.cache_stats=r->stats;
   else app.unread_stale=1;
   label_feedback(error ? "Server confirmed location; local save failed. Reloading to reconcile." :
      app.label_command.labels.trash ? "Trash confirmed on server and saved locally. Other cached folders require resynchronization." : "Location confirmed on server and saved locally.");
   labels_reset(); on_history_reload(NULL,NULL,NULL);
}
static void conn_on_labels(void *data,const Eflmail_Label_Result *r)
{
   UI_SCOPE((Eflmail_App *)data);
   (void)data;
   if (r->serial!=app.history_serial || (!r->reconciliation && (app.label_pending!=1 || r->serial!=app.label_serial))) return;
   if (r->result!=EFLMAIL_ACTION_CONFIRMED) {
      labels_reset();
      label_feedback(r->result==EFLMAIL_ACTION_UNCERTAIN ? "Location uncertain; no automatic retry. Reconnect verifies without rewriting." : "Location change not confirmed; no local message removed.");
      if (r->result==EFLMAIL_ACTION_UNCERTAIN) app.unread_stale=1;
      seen_controls(); eflmail_connection_actions_resume(app.conn); return;
   }
   labels_reset(); app.label_pending=2; app.label_cache_pending=1; app.label_serial=r->serial;
   app.label_provider=strdup(r->provider_id);
   app.label_removed=strdup(!strcasecmp(r->removed_folder,"\\Inbox") ? "INBOX" : r->removed_folder);
   app.label_destination=strdup(r->destination);
   app.label_command=(Eflmail_Offline_Request){.op=EFLMAIL_CACHE_LABEL,.scope=app.history_state.scope,.serial=r->serial,.uid=r->uid,
      .labels={.source=app.history_state.scope,.uid=r->uid,.provider_id=app.label_provider,.removed_folder=app.label_removed,
         .destination=app.label_destination,.destination_validity=r->destination_validity,.destination_uid=r->destination_uid,.flags=r->flags,.trash=r->action==EFLMAIL_LABEL_TRASH}};
   label_feedback("Location verified on server; saving locally…"); cache_drive(); seen_controls();
}
static void on_label_clicked(void *data,Evas_Object *obj,void *event)
{
   (void)event; labels_controls(); if (elm_object_disabled_get(obj)) return;
   int index=-1;
   for (int i=0;i<app.message_count;i++) if (app.live_messages[i].uid==app.selected_uid) { index=i; break; }
   if (index<0 || app.selected_uid>UINT32_MAX) return;
   app.label_pending=1; app.label_serial=app.history_serial;
   if (eflmail_connection_labels(app.conn,app.history_serial,app.history_state.scope.uidvalidity,(uint32_t)app.selected_uid,
       app.live_provider_ids[index],(Eflmail_Label_Action)(intptr_t)data)<0) {
      labels_reset(); label_feedback("Location action unavailable; wait for synchronization and retry.");
   } else label_feedback("Waiting for server location confirmation…");
   seen_controls();
}
