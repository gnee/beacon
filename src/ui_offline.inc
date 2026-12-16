/* Cache/offline UI controller, included after the mail-list helpers. */
static void history_controls(void);
static void conn_on_folders(void *,const char **,int);
static void conn_on_status(void *,const char *);
static void start_connection(const char *);
static void google_begin(Eflmail_Google_Action,const char *,const char *,const char *,int);
static void cache_drive(void);
static int cache_bulk_step(void);
static void cache_bulk_select(int);
static void cache_reset(void)
{
   app.observed_count=app.observed_pending=0;app.unread_stale=1;
   if (app.cache_popup) evas_object_del(app.cache_popup);
   eflmail_offline_free(app.body_cache); app.body_cache=NULL;
   for (int i=0;i<app.offline_folder_count;i++) free(app.offline_folders[i]);
   free(app.offline_folders); app.offline_folders=NULL; app.offline_folder_count=0; app.offline_folder_after[0]=0;
   app.cache_open_pending=0;
   app.cache_need_uid=app.cache_network_uid=app.cache_next_uid=0;
   app.cache_need_stats=app.cache_command_pending=app.cache_page_pending=0;
   memset(&app.cache_stats,0,sizeof app.cache_stats);
}
static void cache_status(const char *error)
{
   char line[512];
   if (error) snprintf(line,sizeof line,"%s",error);
   else snprintf(line,sizeof line,"%s%llu/%llu downloaded; %llu pending, %llu unavailable%s",
      app.offline_mode ? "Offline — " : "",(unsigned long long)app.cache_stats.available,(unsigned long long)app.cache_stats.total,
      (unsigned long long)app.cache_stats.pending,(unsigned long long)app.cache_stats.blocked,app.cache_paused ? " — paused" : app.cache_failed ? " — retry needed" : "");
   size_t used=strlen(line);
   if (app.cache_stats.account_wanted && used<sizeof line)
      snprintf(line+used,sizeof line-used," — Account offline selection: %llu/%llu ready; %llu pending, %llu unavailable",
         (unsigned long long)app.cache_stats.account_available,(unsigned long long)app.cache_stats.account_wanted,
         (unsigned long long)app.cache_stats.account_pending,(unsigned long long)app.cache_stats.account_blocked);
   char *safe=escape_markup(line);
   if (app.cache_label) { elm_object_text_set(app.cache_label,safe ? safe : "Cache unavailable");elm_object_tooltip_text_set(app.cache_label,safe ? safe : "Cache unavailable"); }
   if (app.cache_popup_status) elm_object_text_set(app.cache_popup_status,safe ? safe : "Cache unavailable");
   free(safe);
   if (app.cache_spaces) {
      snprintf(line,sizeof line,"Evictable cache: %.2f / %.0f MB<br/>Protected offline copies: %.2f MB<br/>"
         "Unsent/retained drafts: %.2f MB (%llu bytes; %llu records)<br/>Local-only imports: %.2f MB (%llu bytes; %llu records)<br/>"
         "Message and draft data total: %.2f MB (not limited to 1 GB)",
         app.cache_stats.evictable_bytes/1000000.0,app.cache_stats.budget/1000000.0,
         app.cache_stats.pinned_bytes/1000000.0,app.cache_stats.draft_bytes/1000000.0,(unsigned long long)app.cache_stats.draft_bytes,(unsigned long long)app.cache_stats.draft_count,
         app.cache_stats.local_only_bytes/1000000.0,(unsigned long long)app.cache_stats.local_only_bytes,(unsigned long long)app.cache_stats.local_only_count,
         (app.cache_stats.evictable_bytes+app.cache_stats.pinned_bytes+app.cache_stats.draft_bytes+app.cache_stats.local_only_bytes)/1000000.0);
      elm_object_text_set(app.cache_spaces,line);
   }
}
static void cache_show_page(const Eflmail_Message_Page *page)
{
   clear_live_messages(&app);
   for (size_t i=0;i<page->count;i++) {
      const Eflmail_Stored_Message *row=&page->rows[i]; Eflmail_FixtureMessage *m=&app.live_messages[app.message_count++];
      *m=(Eflmail_FixtureMessage){.uid=row->uid,.subject=strdup(row->subject),.from=strdup(row->sender),.date=strdup(row->date),.body=""};
      app.live_flags[i]=row->flags;
      app.live_provider_ids[i]=row->provider_id ? strdup(row->provider_id) : NULL;
      app.live_available[i]=(row->body_cached ? 1 : 0)|(row->body_pinned ? 2 : 0)|(row->body_blocked ? 4 : 0);
   }
   app.history_page_loaded=1; app.history_end=page->count<50; populate_messages();
}
static int cache_submit(Eflmail_Offline_Request *q)
{
   q->scope=app.history_state.scope; q->serial=app.history_serial;
   if (q->op!=EFLMAIL_CACHE_OPEN && q->op!=EFLMAIL_CACHE_SELECT && q->op!=EFLMAIL_CACHE_PAGE && app.message_count)
      q->cursor=(uint32_t)(app.live_messages[0].uid+1);
   return app.body_cache ? eflmail_offline_submit(app.body_cache,q) : -1;
}
static int cached_folder_compare(const void *a,const void *b)
{
   const char *x=*(const char *const *)a,*y=*(const char *const *)b;
   int xi=!strcasecmp(x,"INBOX"),yi=!strcasecmp(y,"INBOX");
   return xi!=yi ? yi-xi : strcasecmp(x,y);
}
static void cache_done(void *data,const Eflmail_Offline_Result *r,const char *error)
{
   UI_SCOPE((Eflmail_App *)data);
   (void)data;
   if (r->op==EFLMAIL_CACHE_DIRECTORY) {
      if (r->directory_revision==app.directory_revision) app.cache_directory_pending=0;
      if (error) cache_status("Folder names could not be saved; existing cached messages are retained.");
      cache_drive();return;
   }
   if (r->serial!=app.history_serial) { cache_drive();return; }
   if (r->op==EFLMAIL_CACHE_OBSERVED_SEEN) { observed_cached(r,error);cache_drive();return; }
   if (r->op==EFLMAIL_CACHE_LABEL) { labels_cached(r,error); cache_drive(); return; }
   if (r->op==EFLMAIL_CACHE_SEEN) { seen_cached(r,error); cache_drive(); return; }
   if (error) {
      app.unread_stale=1;unread_status();
      app.cache_failed=1; app.requested_uid=0; app.history_navigation=0;
      if (r->op==EFLMAIL_CACHE_SELECT && r->status==EFLMAIL_STORE_NOT_FOUND) elm_entry_entry_set(app.reader,"Folder known, but messages are not downloaded. Connect to load this folder.");
      cache_status(r->op==EFLMAIL_CACHE_PUT && r->status==EFLMAIL_STORE_INVALID ? "Body incomplete or exceeds the current retrieval limit; not saved offline" : error);
      if (app.offline_opening) { app.offline_opening=0; app.cache_open_pending=0; conn_on_status(&app,"No cached account is available; configure or connect the account first"); }
      cache_drive(); return;
   }
   if (*r->account.id) memcpy(app.storage_id,r->account.id,33);
   if (r->op==EFLMAIL_CACHE_OPEN) {
      if (!*app.offline_folder_after && (!app.managed || app.view_visible)) registry_remember(r->account.id,-1);
      if (!app.account_ready) {
         eflmail_account_init(&app.account);
         app.account.name=strdup(r->account.label); app.account.username=strdup(r->account.username);
         app.account.imap_host=strdup(r->account.imap_host); app.account.imap_port=(int)r->account.imap_port; app.account.imap_tls=r->account.imap_tls;
         app.account.smtp_host=strdup(r->account.smtp_host); app.account.smtp_port=(int)r->account.smtp_port; app.account.smtp_tls=r->account.smtp_tls;
         app.account_ready=1; elm_object_text_set(app.account_button,"Account…");
      }
      for (size_t i=0;i<r->folders.count && app.offline_folder_count<1024;i++) {
         char **next=realloc(app.offline_folders,(size_t)(app.offline_folder_count+1)*sizeof *next);
         if (!next) { cache_status("Could not load cached folders"); return; }
         app.offline_folders=next; app.offline_folders[app.offline_folder_count++]=strdup(r->folders.rows[i].name);
      }
      if (r->folders.count==32 && app.offline_folder_count<1024) {
         memcpy(app.offline_folder_after,r->folders.rows[31].state.scope.mailbox_id,33);
         app.cache_open_pending=1; cache_drive(); return;
      }
      for (size_t i=0;i<r->directory.count && app.offline_folder_count<1024;i++) {
         int found=0;
         for (int j=0;j<app.offline_folder_count;j++) if (!strcmp(r->directory.names[i],app.offline_folders[j]) || (!strcasecmp(r->directory.names[i],"INBOX") && !strcasecmp(app.offline_folders[j],"INBOX"))) { found=1;break; }
         if (found) continue;
         char **next=realloc(app.offline_folders,(size_t)(app.offline_folder_count+1)*sizeof *next);
         if (!next) { cache_status("Could not load known folder names");return; }
         app.offline_folders=next;app.offline_folders[app.offline_folder_count++]=strdup(r->directory.names[i]);
      }
      app.offline_opening=0; app.cache_open_pending=0;
      char **names=app.offline_folders; int count=app.offline_folder_count;
      app.offline_folders=NULL; app.offline_folder_count=0; app.offline_folder_after[0]=0;
      /* A background cache load does not own the concurrent setup wizard.
       * It may finish after the user has begun correcting a rejected password. */
      if (!concurrent_enabled && app.account_popup) evas_object_del(app.account_popup);
      if (count>1) qsort(names,(size_t)count,sizeof *names,cached_folder_compare);
      show_workspace(1); conn_on_folders(&app,(const char **)names,count);
      for (int i=0;i<count;i++) free(names[i]);
      free(names);
      if (!count) conn_on_status(&app,"Offline — no cached folders or messages");
      return;
   }
   app.cache_stats=r->stats;
   unread_status();
   if (r->op==EFLMAIL_CACHE_SELECT || r->op==EFLMAIL_CACHE_PAGE) {
      app.history_state=r->state; app.history_navigation=0;
      if (r->page.count || !app.history_page_loaded) cache_show_page(&r->page);
      else app.history_end=!app.history_newer_direction;
      if (!app.history_bar_visible) { elm_box_pack_end(app.history_box,app.history_bar); evas_object_show(app.history_bar); app.history_bar_visible=1; }
      elm_object_text_set(app.history_label,r->state.headers_complete ? "Cached header history" : "Cached headers — synchronization incomplete");
      history_controls();
   } else if (r->op==EFLMAIL_CACHE_GET) {
      if (app.requested_uid==r->uid) app.requested_uid=0;
      if (app.selected_uid==r->uid) {
         if (r->missing && !app.offline_mode) {
            app.requested_uid=r->uid; app.cache_network_uid=r->uid;
            if (eflmail_connection_fetch_raw_body(app.conn,app.history_serial,r->uid)<0) {
               app.requested_uid=app.cache_network_uid=0; elm_entry_entry_set(app.reader,"Message not downloaded; reconnect to retrieve it");
            }
         } else {
            for (int i=0;i<app.message_count;i++) if (app.live_messages[i].uid==r->uid) {
               if (!r->missing) app.live_available[i]|=1;
               content_set(r->uid,r->content);
               render_message(&app.live_messages[i],r->missing ? "Not downloaded — unavailable offline. Reconnect to retrieve this message." : r->text ? r->text : "Downloaded message cannot be decoded");
            }
         }
      } else request_selected_body();
   } else if (r->op==EFLMAIL_CACHE_PUT) {
      for (int i=0;i<app.message_count;i++) if (app.live_messages[i].uid==r->uid) app.live_available[i]|=1;
   }
   if (r->op!=EFLMAIL_CACHE_SELECT && r->op!=EFLMAIL_CACHE_PAGE) for (int i=0;i<app.message_count;i++)
      for (size_t j=0;j<r->page.count;j++) if (app.live_messages[i].uid==r->page.rows[j].uid)
         { app.live_available[i]=(r->page.rows[j].body_cached ? 1 : 0)|(r->page.rows[j].body_pinned ? 2 : 0)|(r->page.rows[j].body_blocked ? 4 : 0); app.live_flags[i]=r->page.rows[j].flags; }
   Elm_Object_Item *item=elm_genlist_first_item_get(app.messages);
   for (int i=0;item && i<app.message_count;i++,item=elm_genlist_item_next_get(item)) elm_genlist_item_update(item);
   app.cache_next_uid=r->next_uid;
   cache_status(NULL); cache_drive();
}
static int cache_create(void)
{
   if (app.body_cache) return 0;
   Eflmail_Offline_Config c={.directory=app.history_directory ? app.history_directory : app.google_options.directory,
      .account_id=*app.storage_id ? app.storage_id : NULL,.profile_key=app.profile_key,.google_email=app.google_email,
      .metadata={.label=app.account.name,.username=app.account.username,.imap_host=app.account.imap_host,
         .imap_port=app.account.imap_port,.imap_tls=app.account.imap_tls,.smtp_host=app.account.smtp_host,
         .smtp_port=app.account.smtp_port,.smtp_tls=app.account.smtp_tls,.provider=EFLMAIL_PROVIDER_IMAP}};
   app.body_cache=eflmail_offline_new(&c,cache_done,current_app); return app.body_cache ? 0 : -1;
}
static void cache_drive(void)
{
   if (!app.body_cache || app.observed_pending || eflmail_offline_busy(app.body_cache)) return;
   Eflmail_Offline_Request q={.serial=app.history_serial,.scope=app.history_state.scope};
   if (app.cache_directory_pending) {
      q.op=EFLMAIL_CACHE_DIRECTORY;q.directory_names=(const char *const *)app.directory.names;
      q.directory_count=app.directory.count;q.directory_revision=app.directory_revision;
      if (eflmail_offline_submit(app.body_cache,&q)<0) { app.cache_directory_pending=0;cache_status("Could not queue folder-name persistence"); }
      return;
   }
   if (app.cache_open_pending) {
      q.op=EFLMAIL_CACHE_OPEN; q.after_folder=*app.offline_folder_after ? app.offline_folder_after : NULL;
      app.cache_open_pending=0; if (eflmail_offline_submit(app.body_cache,&q)<0) cache_status("Could not open cached account"); return;
   }
   if (app.label_cache_pending) {
      app.label_cache_pending=0; q=app.label_command;
   } else if (app.seen_cache_pending) {
      app.seen_cache_pending=0; q=app.seen_command;
   } else if (app.observed_count && !app.offline_mode) {
      q.op=EFLMAIL_CACHE_OBSERVED_SEEN;q.uid=app.observed[0].uid;q.seen=app.observed[0].seen;q.scan_revision=app.history_state.scan_revision;
      memmove(app.observed,app.observed+1,(size_t)(--app.observed_count)*sizeof app.observed[0]);
      app.observed_pending=1;app.observed_uid=q.uid;app.observed_seen=q.seen;
   } else if (app.cache_command_pending) {
      app.cache_command_pending=0; q=app.cache_command;
   } else if (app.cache_page_pending) {
      app.cache_page_pending=0; q.op=app.offline_select_pending ? EFLMAIL_CACHE_SELECT : EFLMAIL_CACHE_PAGE;
      app.offline_select_pending=0; q.mailbox=app.live_folders[app.current_folder]; q.cursor=app.history_cursor; q.newer=app.history_newer_direction;
   } else if (app.cache_need_uid) {
      q.op=EFLMAIL_CACHE_GET; q.uid=app.cache_need_uid; app.cache_need_uid=0;
   } else if (app.cache_need_stats) { app.cache_need_stats=0; q.op=EFLMAIL_CACHE_STATS; }
   else {
      if (app.seen_pending || app.label_pending || app.offline_mode || app.cache_paused || app.cache_failed || app.requested_uid || app.cache_network_uid || !app.history_state.headers_complete) return;
      if (!app.cache_bulk_started && app.cache_stats.account_policy.mode!=EFLMAIL_OFFLINE_DEMAND && app.live_count) {
         app.cache_bulk_started=app.cache_bulk_active=1; app.cache_bulk_index=0; app.cache_bulk_original=app.current_folder;
         if (app.current_folder) { cache_bulk_select(0); return; }
      }
      if (app.cache_next_uid) {
         app.cache_network_uid=app.cache_next_uid;
         if (eflmail_connection_fetch_raw_body(app.conn,app.history_serial,app.cache_next_uid)<0) {
            app.cache_network_uid=0; app.cache_need_stats=1;
         }
      } else cache_bulk_step();
      return;
   }
   if (cache_submit(&q)<0) {
      if (q.op==EFLMAIL_CACHE_OBSERVED_SEEN) { app.observed_pending=app.observed_count=0;app.unread_stale=1;seen_controls(); }
      app.requested_uid=0;
      if (q.op==EFLMAIL_CACHE_LABEL) { labels_reset(); content_notice_set("Location confirmed on server; local save could not start. Reload to reconcile."); eflmail_connection_actions_resume(app.conn); }
      if (q.op==EFLMAIL_CACHE_SEEN) {
         app.seen_pending=0; content_notice_set("Server confirmed the read state, but local refresh could not start. Reload to reconcile."); seen_controls();
      }
      cache_status("Could not queue cache operation");
   }
}
static void cache_open(void)
{
   app.observed_count=app.observed_pending=0;app.unread_stale=1;
   if (app.compose) eflmail_compose_send_allowed(app.compose,0);
   app.offline_mode=1; app.offline_opening=1; app.cache_failed=0; app.history_serial++;
   if (cache_create()<0) { cache_status("Could not open offline account"); return; }
   app.cache_open_pending=1; cache_drive();
}
static void cache_select_folder(void)
{
   app.observed_count=app.observed_pending=0;app.unread_stale=1;
   app.history_serial++; app.history_navigation=1;
   if (cache_create()<0) { cache_status("Could not open cached folder"); return; }
   app.offline_select_pending=app.cache_page_pending=1; cache_drive();
}
static void conn_on_raw_body(void *data,uint64_t serial,unsigned long uid,const void *raw,size_t length,const char *error)
{
   UI_SCOPE((Eflmail_App *)data);
   (void)data;
   if (!app.body_cache || app.offline_mode || serial!=app.history_serial) return;
   Eflmail_Offline_Request q={.op=error ? EFLMAIL_CACHE_ERROR : EFLMAIL_CACHE_PUT,.scope=app.history_state.scope,
      .serial=serial,.uid=(uint32_t)uid,.raw=raw,.length=length,.error=error ? "Message could not be downloaded completely; retry after reconnecting" : NULL};
   if (eflmail_offline_submit(app.body_cache,&q)<0) cache_status("Body was read online but could not be saved to the cache");
}
static void cache_queue_command(Eflmail_Offline_Request q)
{
   if (!app.body_cache || !app.history_state.scope.generation) { cache_status("Open a cached or connected folder first"); return; }
   if (app.cache_command_pending) { cache_status("Wait for the current settings change"); return; }
   q.scope=app.history_state.scope; q.serial=app.history_serial;
   app.cache_command=q; app.cache_command_pending=1; cache_drive();
}
static void on_cache_pause(void *data,Evas_Object *obj,void *event)
{
   (void)obj; (void)event; app.cache_paused=(int)(intptr_t)data;
   if (!app.cache_paused) { app.cache_failed=0; cache_queue_command((Eflmail_Offline_Request){.op=EFLMAIL_CACHE_RETRY}); }
   cache_status(NULL);
}
static void on_cache_clear(void *data,Evas_Object *obj,void *event)
{
   (void)data; (void)obj; (void)event;
   cache_queue_command((Eflmail_Offline_Request){.op=EFLMAIL_CACHE_CLEAR});
}
static void on_cache_pin(void *data,Evas_Object *obj,void *event)
{
   (void)obj; (void)event;
   if (!app.selected_uid) { cache_status("Select a message first"); return; }
   app.cache_failed=0;
   cache_queue_command((Eflmail_Offline_Request){.op=EFLMAIL_CACHE_PIN,.uid=(uint32_t)app.selected_uid,.pin=(int)(intptr_t)data});
}
static void on_cache_policy(void *data,Evas_Object *obj,void *event)
{
   (void)obj; (void)event;
   int account=(int)(intptr_t)data,mode=elm_radio_value_get(app.cache_policy_radio);
   char *n=elm_entry_markup_to_utf8(elm_entry_entry_get(app.cache_recent_entry)),*end=NULL;
   unsigned long recent=strtoul(n ? n : "",&end,10);
   if (!n || !*n || !end || *end || recent<1 || recent>1000000 || (account && mode==EFLMAIL_OFFLINE_INHERIT)) {
      free(n); cache_status("Choose a retention mode and a count from 1 to 1000000; account settings cannot inherit"); return;
   }
   free(n); app.cache_failed=0;
   if (account) { app.cache_bulk_started=0; app.cache_bulk_active=0; }
   cache_queue_command((Eflmail_Offline_Request){.op=EFLMAIL_CACHE_POLICY,.account_policy=account,.policy={mode,(unsigned)recent}});
}
static void on_cache_budget(void *data,Evas_Object *obj,void *event)
{
   (void)data; (void)obj; (void)event;
   char *n=elm_entry_markup_to_utf8(elm_entry_entry_get(app.cache_budget_entry)),*end=NULL;
   unsigned long long mb=strtoull(n ? n : "",&end,10);
   if (!n || !*n || !end || *end || *n=='-' || mb>1000000) { free(n); cache_status("Enter a cache budget from 0 to 1000000 MB"); return; }
   free(n); app.cache_failed=0; cache_queue_command((Eflmail_Offline_Request){.op=EFLMAIL_CACHE_BUDGET,.budget=mb*1000000});
}
static void cache_popup_deleted(void *data,Evas *evas,Evas_Object *obj,void *event)
{
   (void)data; (void)evas; (void)obj; (void)event;
   app.cache_popup=app.cache_popup_status=app.cache_spaces=app.cache_scroll=app.cache_policy_radio=app.cache_recent_entry=app.cache_budget_entry=NULL;
}
static Evas_Object *cache_button(Evas_Object *box,const char *label,Evas_Smart_Cb callback,void *data)
{
   Evas_Object *button=elm_button_add(box); elm_object_text_set(button,label);
   evas_object_smart_callback_add(button,"clicked",callback,data); evas_object_show(button); elm_box_pack_end(box,button); return button;
}
static void cache_bulk_select(int index)
{
   app.cache_bulk_advancing=1;
   Elm_Object_Item *item=eina_list_nth(elm_list_items_get(app.folder_list),index);
   if (item) elm_list_item_selected_set(item,EINA_TRUE);
   app.cache_bulk_advancing=0;
}
static int cache_bulk_step(void)
{
   if (!app.cache_bulk_active) return 0;
   if (++app.cache_bulk_index<app.live_count) { cache_bulk_select(app.cache_bulk_index); return 1; }
   app.cache_bulk_active=0;
   if (app.current_folder!=app.cache_bulk_original) { cache_bulk_select(app.cache_bulk_original); return 1; }
   return 0;
}
static void on_cache_download_account(void *data,Evas_Object *obj,void *event)
{
   (void)data; (void)obj; (void)event;
   if (app.offline_mode || !app.conn || !app.live_count) { cache_status("Reconnect to download configured folders"); return; }
   app.cache_paused=app.cache_failed=0; app.cache_bulk_started=app.cache_bulk_active=1;
   app.cache_bulk_index=0; app.cache_bulk_original=app.current_folder;
   if (app.cache_popup) evas_object_del(app.cache_popup);
   if (app.current_folder) cache_bulk_select(0); else { app.cache_need_stats=1; cache_drive(); }
}
static void on_cache_toggle(void *data,Evas_Object *obj,void *event)
{
   (void)data; (void)obj; (void)event;
   if (!app.account_ready) { conn_on_status(&app,"Configure an account first"); return; }
   if (concurrent_enabled) { if (app.offline_mode) multi_connect(current_app);else multi_offline(current_app);return; }
   if (app.cache_popup) evas_object_del(app.cache_popup);
   if (app.offline_mode) {
      if (app.google_email) { char *email=strdup(app.google_email); google_begin(EFLMAIL_GOOGLE_CONNECT,email,NULL,NULL,0); free(email); }
      else if (app.registry && *app.storage_id) registry_reconnect();
      else if (app.config_path) { char *path=strdup(app.config_path); start_connection(path); free(path); }
      return;
   }
   eflmail_connection_free(app.conn); app.conn=NULL;
   history_clear(); clear_live_messages(&app); app.cache_bulk_active=0;
   cache_open(); conn_on_status(&app,"Opening cached account — offline");
}
static void on_cache_settings(void *data,Evas_Object *obj,void *event)
{
   (void)data; (void)obj; (void)event;
   if (!app.account_ready) { conn_on_status(&app,"Add an account before configuring offline storage"); return; }
   if (app.cache_popup) { elm_win_raise(app.cache_popup); return; }
   Evas_Object *win=elm_win_util_standard_add("eflmail-offline","Offline storage"); app.cache_popup=win;
   elm_win_autodel_set(win,EINA_TRUE); evas_object_event_callback_add(win,EVAS_CALLBACK_DEL,cache_popup_deleted,NULL);
   Evas_Object *scroll=elm_scroller_add(win); app.cache_scroll=scroll; fill(scroll); elm_win_resize_object_add(win,scroll);
   Evas_Object *box=elm_box_add(win); evas_object_size_hint_weight_set(box,EVAS_HINT_EXPAND,0); evas_object_size_hint_align_set(box,EVAS_HINT_FILL,EVAS_HINT_FILL);
   evas_object_show(box); elm_object_content_set(scroll,box);
   Evas_Object *info=elm_label_add(box); elm_object_text_set(info,
      "<b>Account storage</b><br/>"
      "Default: 1,000,000,000 evictable bytes per account (configurable).<br/>"
      "The default 1 GB cache budget is <b>not a total limit</b>.<br/>"
      "Protected content is counted separately and may exceed it.<br/>"
      "Clear cache removes only local unprotected copies.<br/>"
      "Offline copies, drafts, local-only imports and server mail are preserved.<br/>"
      "Drafts and local-only imports are never evictable cache.<br/>"
      "Sizes count payloads; SQLite metadata/free pages also use disk space.<br/>"
      "Draft autosave and the import workflow are not available yet.");
   evas_object_show(info); elm_box_pack_end(box,info);
   app.cache_spaces=elm_label_add(box); evas_object_show(app.cache_spaces); elm_box_pack_end(box,app.cache_spaces);
   app.cache_popup_status=elm_label_add(box); elm_label_line_wrap_set(app.cache_popup_status,ELM_WRAP_WORD);
   evas_object_size_hint_min_set(app.cache_popup_status,460,40); evas_object_show(app.cache_popup_status); elm_box_pack_end(box,app.cache_popup_status);
   cache_button(box,app.offline_mode ? "Reconnect" : "Work offline",on_cache_toggle,NULL);
   const char *names[]={"Use account policy (folder only)","On demand","Keep latest N messages","Keep all messages"};
   for (int i=0;i<4;i++) {
      Evas_Object *radio=elm_radio_add(box); elm_radio_state_value_set(radio,i-1);
      if (app.cache_policy_radio) elm_radio_group_add(radio,app.cache_policy_radio); else app.cache_policy_radio=radio;
      elm_object_text_set(radio,names[i]); evas_object_show(radio); elm_box_pack_end(box,radio);
   }
   elm_radio_value_set(app.cache_policy_radio,app.cache_stats.policy.mode);
   char n[32]; snprintf(n,sizeof n,"%u",app.cache_stats.policy.recent ? app.cache_stats.policy.recent : 1000);
   Evas_Object *caption=elm_label_add(box); elm_object_text_set(caption,"Recent message count (N)"); evas_object_show(caption); elm_box_pack_end(box,caption);
   app.cache_recent_entry=google_entry(box,"N recent messages",n,0);
   Evas_Object *row=elm_box_add(box); elm_box_horizontal_set(row,EINA_TRUE); evas_object_show(row); elm_box_pack_end(box,row);
   cache_button(row,"Apply to folder",on_cache_policy,NULL); cache_button(row,"Apply account default",on_cache_policy,(void *)1);
   snprintf(n,sizeof n,"%llu",(unsigned long long)((app.cache_stats.policy.recent ? app.cache_stats.budget : EFLMAIL_CACHE_DEFAULT_BUDGET)/1000000));
   caption=elm_label_add(box); elm_object_text_set(caption,"Cache budget in MB (1000 MB = 1 GB)"); evas_object_show(caption); elm_box_pack_end(box,caption);
   app.cache_budget_entry=google_entry(box,"Evictable cache budget in MB (1000 MB = 1 GB)",n,0);
   cache_button(box,"Set cache budget",on_cache_budget,NULL);
   row=elm_box_add(box); elm_box_horizontal_set(row,EINA_TRUE); evas_object_show(row); elm_box_pack_end(box,row);
   cache_button(row,"Keep selected offline",on_cache_pin,(void *)1); cache_button(row,"Release manual pin",on_cache_pin,NULL);
   row=elm_box_add(box); elm_box_horizontal_set(row,EINA_TRUE); evas_object_show(row); elm_box_pack_end(box,row);
   cache_button(row,"Pause downloads",on_cache_pause,(void *)1); cache_button(row,"Resume / retry",on_cache_pause,NULL);
   cache_button(box,"Download configured folders",on_cache_download_account,NULL);
   cache_button(box,"Clear unprotected cache",on_cache_clear,NULL);
   cache_status(NULL); evas_object_resize(win,540,650); evas_object_show(win);
}
static void on_google_offline(void *data,Evas_Object *obj,void *event)
{
   (void)data; (void)obj; (void)event;
   char *email=elm_entry_markup_to_utf8(elm_entry_entry_get(app.google_email_entry));
   if (!email || !strchr(email,'@')) { free(email); elm_object_text_set(app.setup_error,"Enter the cached Google account email"); return; }
   if (concurrent_enabled) { multi_open_cached_google(email);free(email);return; }
   eflmail_google_free(app.google); app.google=NULL; reset_account_view(); app.google_email=email; cache_open();
}
static void on_setup_offline(void *data,Evas_Object *obj,void *event)
{
   (void)data; (void)obj; (void)event;
   char *path=elm_entry_markup_to_utf8(elm_entry_entry_get(app.setup_path));
   if (path && *path) start_connection_mode(path,1); else elm_object_text_set(app.setup_error,"Choose an account configuration file");
   free(path);
}
