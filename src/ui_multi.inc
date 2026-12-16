/* Concurrent account views: transport ownership is separate from presentation.
 * Every view has its own existing history/cache workers and bounded message page. */
static struct {
   Eflmail_Sessions *sessions;
   Eflmail_App extra[BEACON_SESSIONS_MAX-1];
   Eflmail_App *views[BEACON_SESSIONS_MAX];size_t count;
   Evas_Object *layout,*tree,*host,*banner,*banner_box,*shown;
   uint64_t next_load,list_serial,register_serial;
   Eflmail_Account pending_profile;char *pending_path;int pending_online;
   Eflmail_Google *setup_google;Eflmail_App *setup_owner;
   int loading,automatic;
   char after[33],selected[33];
} multi;
typedef struct { Eflmail_App *owner;int folder; } Account_Row;
static void multi_account_clear(Eflmail_Account *account)
{ if (account->password) explicit_bzero(account->password,strlen(account->password));eflmail_account_free(account); }
static void multi_folder_rows(Eflmail_App *);
static void multi_connect(Eflmail_App *);
static Eflmail_App *multi_find(const char *id)
{
   if (!id || !*id) return NULL;
   for (size_t i=0;i<multi.count;i++) if (!strcmp(multi.views[i]->storage_id,id)) return multi.views[i];
   return NULL;
}
static int multi_online(const Eflmail_App *a)
{ return !a->offline_mode && eflmail_connection_online(a->conn); }
static void multi_update(Eflmail_App *a)
{
   if (!concurrent_enabled || concurrent_closing) return;
   if (a->account_node) {
      elm_genlist_item_update(a->account_node);
      char *line=g_strdup_printf("%s\n%s\nIMAP: %s:%d\n%s — %s\nCached unread: %llu (partial%s); downloaded: %llu/%llu; pending: %llu; unavailable: %llu%s%s",
         a->account.name ? a->account.name : "Account",a->account.username ? a->account.username : "",
         a->account.imap_host ? a->account.imap_host : "",a->account.imap_port,
         multi_online(a) ? "Online" : "Offline / not connected",
         *a->connection_error ? a->connection_error : a->connection_status,
         (unsigned long long)a->cache_stats.account_unread,a->offline_mode || a->unread_stale ? ", stale" : "",
         (unsigned long long)a->cache_stats.available,(unsigned long long)a->cache_stats.total,
         (unsigned long long)a->cache_stats.pending,(unsigned long long)a->cache_stats.blocked,
         a->label_feedback ? "\nLast action: " : "",a->label_feedback ? a->label_feedback : "");
      char *safe=escape_markup(line);elm_object_item_tooltip_text_set(a->account_node,safe ? safe : "");free(safe);g_free(line);
   }
   /* The focused account's details are already beside its name in the tree. */
   if (multi.count && multi.banner) { elm_box_unpack(multi.banner_box,multi.banner);evas_object_hide(multi.banner); }
}
static char *multi_row_text(void *data,Evas_Object *obj,const char *part)
{
   (void)obj;Account_Row *row=data;Eflmail_App *a=row->owner;
   if (row->folder>=0) return !strcmp(part,"elm.text") ? folder_label(row->folder<a->live_count ? a->live_folders[row->folder] : "Folder unavailable") : NULL;
   char *line;
   if (!strcmp(part,"elm.text")) line=g_strdup_printf("%s (%llu)",a->account.name ? a->account.name : a->account.username,(unsigned long long)a->cache_stats.account_unread);
   else return NULL;
   char *safe=escape_markup(line);g_free(line);return safe;
}
static void multi_connection_clicked(void *data,Evas_Object *obj,void *event)
{
   (void)obj;(void)event;Eflmail_App *a=data;
   if (!a || concurrent_closing) return;
   if (a->conn || a->load_pending || a->restart_requested) multi_offline(a);
   else multi_connect(a);
   multi_update(a);
}
static Evas_Object *multi_row_icon(void *data,Evas_Object *obj,const char *part)
{
   if (strcmp(part,"elm.swallow.icon")) return NULL;
   Account_Row *row=data;
   if (row->folder<0) {
      Evas_Object *state=elm_button_add(obj);
      elm_object_style_set(state,"blank");
      /* Genlist owns keyboard focus for its rows. Registering a focusable
       * swallowed child before that row is registered triggers node_get errors. */
      elm_object_focus_allow_set(state,EINA_FALSE);
      Evas_Object *dot=elm_label_add(state);
      elm_object_text_set(dot,multi_online(row->owner) ? "<color=#38b65c>●</color>" : "<color=#e15b64>●</color>");
      elm_object_content_set(state,dot);evas_object_show(dot);
      elm_object_tooltip_text_set(state,multi_online(row->owner) ? "Online — click to go offline" :
         (row->owner->conn || row->owner->load_pending) ? "Connecting — click to cancel" : "Offline — click to connect");
      evas_object_smart_callback_add(state,"clicked",multi_connection_clicked,row->owner);
      evas_object_size_hint_align_set(state,.5,.5);evas_object_show(state);return state;
   }
   const char *name="folder";
   if (row->folder>=0 && row->folder<row->owner->live_count &&
       !strcasecmp(row->owner->live_folders[row->folder],"INBOX")) name="mail-inbox";
   Evas_Object *icon=eflmail_ui_icon_add(obj,name);
   return icon ? icon : eflmail_ui_icon_add(obj,row->folder<0 ? "network-server" : "folder");
}
static void multi_row_free(void *data,Evas_Object *obj) { (void)obj;free(data); }
static Elm_Genlist_Item_Class *multi_row_class(int account)
{
   Elm_Genlist_Item_Class *klass=elm_genlist_item_class_new();if (!klass) return NULL;
   (void)account;klass->item_style="default";klass->func.text_get=multi_row_text;klass->func.content_get=multi_row_icon;klass->func.del=multi_row_free;return klass;
}
static void multi_focus(Eflmail_App *a)
{
   if (!a || concurrent_closing) return;
   if (focused_app!=a) {
      UI_SCOPE(focused_app);html_stop();focused_app->view_visible=0;
      if (multi.shown) { elm_box_unpack(multi.host,multi.shown);evas_object_hide(multi.shown); }
      focused_app=a;
   }
   current_app=a;a->view_visible=1;
   Evas_Object *target=a->workspace ? a->workspace : a->mail_layout;
   if (multi.shown!=target) {
      if (multi.shown) { elm_box_unpack(multi.host,multi.shown);evas_object_hide(multi.shown); }
      elm_box_pack_end(multi.host,target);evas_object_show(target);multi.shown=target;
   }
   if (*a->storage_id) eflmail_sessions_focus(multi.sessions,a->storage_id);
   multi_update(a);request_selected_body();
}
static void multi_row_selected(void *data,Evas_Object *obj,void *event)
{
   (void)obj;(void)event;Account_Row *row=data;if (concurrent_closing) return;
   Eflmail_App *a=row->owner;multi_focus(a);
   if (row->folder>=0 && row->folder<a->live_count) on_folder_selected((void *)(intptr_t)row->folder,a->folder_list,NULL);
   registry_remember(a->storage_id,-1);
}
static void multi_folder_rows(Eflmail_App *a)
{
   if (!a->account_node || concurrent_closing) return;
   if (!a->nav_initialized && a->live_count) { a->nav_initialized=1;elm_genlist_item_expanded_set(a->account_node,EINA_TRUE);return; }
   if (!elm_genlist_item_expanded_get(a->account_node)) return;
   elm_genlist_item_subitems_clear(a->account_node);
   Elm_Genlist_Item_Class *klass=multi_row_class(0);if (!klass) return;
   for (int i=0;i<a->live_count;i++) {
      Account_Row *row=calloc(1,sizeof *row);if (!row) break;row->owner=a;row->folder=i;
      if (!elm_genlist_item_append(multi.tree,klass,row,a->account_node,ELM_GENLIST_ITEM_NONE,multi_row_selected,row)) free(row);
   }
   elm_genlist_item_class_free(klass);
}
static void multi_expand(void *data,Evas_Object *obj,void *event)
{
   (void)data;(void)obj;Account_Row *row=elm_object_item_data_get(event);if (row && row->folder<0) multi_folder_rows(row->owner);
}
static void multi_contract(void *data,Evas_Object *obj,void *event)
{ (void)data;(void)obj;elm_genlist_item_subitems_clear(event); }
static void multi_expand_request(void *data,Evas_Object *obj,void *event)
{ (void)obj;elm_genlist_item_expanded_set(event,(Eina_Bool)(intptr_t)data); }
static void multi_start_transport(Eflmail_App *a)
{
   UI_SCOPE(a);
   if (concurrent_closing) return;
   Eflmail_Session_Info info;
   if (eflmail_sessions_get(multi.sessions,a->storage_id,&info)) return;
   if (a->retiring) { a->restart_requested=1;return; }
   if (info.running) {
      a->retiring=a->restart_requested=1;eflmail_sessions_offline(multi.sessions,a->storage_id);a->conn=NULL;return;
   }
   history_clear();a->offline_mode=0;a->offline_opening=0;a->transport_generation=0;
   Eflmail_Session_Options options={.oauth=a->google_email!=NULL,.history=1,.retry_initial=1};
#ifdef BEACON_TESTING
   options.ca_file=multi_test_ca;
#endif
   if (eflmail_sessions_start(multi.sessions,a->storage_id,&a->account,&options)) {
      a->offline_mode=1;cache_open();conn_on_status(a,"Connection could not start; cached mail remains available.");
   }
}
static int multi_event(void *data,const Eflmail_Session_Event *e)
{
   (void)data;Eflmail_App *a=multi_find(e->account_id);if (!a || concurrent_closing) return 1;
   UI_SCOPE(a);
   if (e->type==BEACON_SESSION_STOPPED) {
      a->retiring=0;a->conn=NULL;
      if (a->restart_requested) { a->restart_requested=0;multi_start_transport(a); }
      return 0;
   }
   if (e->type==BEACON_SESSION_FOCUSED) return 0;
   if (a->transport_generation!=e->generation) {
      a->transport_generation=e->generation;
      a->conn=eflmail_sessions_connection(multi.sessions,e->account_id,e->generation);

   }
   switch (e->type) {
      case BEACON_SESSION_STATUS:conn_on_status(a,e->text);break;
      case BEACON_SESSION_LOGIN:
         if (e->ok) { a->successful_logins++;a->connection_error[0]=0;conn_on_login(a,1,NULL);if (a->compose) eflmail_compose_send_allowed(a->compose,1); }
         else {
            snprintf(a->connection_error,sizeof a->connection_error,"%s",e->error ? e->error : "Sign in again to this account");
            history_clear();cache_open();conn_on_login(a,0,a->connection_error);
         }
         break;
      case BEACON_SESSION_FOLDERS:
         if (a->offline_mode) { history_clear();a->offline_mode=0;a->offline_opening=0; }
         conn_on_folders(a,e->folders,e->count);
         if (e->count>=0 && e->count<=(int)BEACON_FOLDER_DIRECTORY_MAX) {
            eflmail_folder_directory_clear(&a->directory);
            a->directory.names=calloc((size_t)e->count,sizeof *a->directory.names);
            if (a->directory.names || !e->count) {
               for (int i=0;i<e->count;i++) {
                  char *name=strdup(e->folders[i]);if (!name) break;
                  a->directory.names[a->directory.count++]=name;
               }
               if (a->directory.count==(size_t)e->count) { a->directory_revision++;a->cache_directory_pending=1;if (!a->body_cache) cache_create();cache_drive(); }
            }
         }
         break;
      case BEACON_SESSION_MESSAGES:conn_on_messages(a,e->messages,e->count);break;
      case BEACON_SESSION_CONTENT:conn_on_content(a,e->uid,e->content);break;
      case BEACON_SESSION_BODY:conn_on_body(a,e->uid,e->text,e->error);break;
      case BEACON_SESSION_RAW_BODY:conn_on_raw_body(a,e->serial,e->uid,e->raw,e->length,e->error);break;
      case BEACON_SESSION_MAILBOX_CHANGE:conn_on_change(a,e->total);break;
      case BEACON_SESSION_HISTORY:conn_on_history(a,e->page);break;
      case BEACON_SESSION_SELECTED:conn_on_selected(a,e->mailbox,e->validity);break;
      case BEACON_SESSION_SEEN:conn_on_seen(a,e->serial,(uint32_t)e->uid,e->seen,e->outcome);break;
      case BEACON_SESSION_LABELS:conn_on_labels(a,e->labels);break;
      case BEACON_SESSION_FLAGS:return conn_on_flags(a,e->serial,(uint32_t)e->uid,e->seen);
      case BEACON_SESSION_TOKEN_NEEDED:
         a->token_ticket=e->serial;
         if (a->google_token && a->google_expiry>time(NULL)+30) {
            eflmail_sessions_oauth_token(multi.sessions,a->storage_id,e->generation,e->serial,a->google_token);
            explicit_bzero(a->google_token,strlen(a->google_token));free(a->google_token);a->google_token=NULL;
         } else if (!a->google_refreshing) google_begin(BEACON_GOOGLE_CONNECT,a->google_email,NULL,NULL,1);
         break;
      default:break;
   }
   return 0;
}
static Eflmail_App *multi_admit(const Eflmail_Stored_Account *saved,const Eflmail_Account_Preferences *prefs)
{
   Eflmail_App *a=multi_find(saved->id);if (a) { a->startup_online=prefs->startup_online;return a; }
   if (multi.count==BEACON_SESSIONS_MAX) { registry_failure("Account session limit reached (8); remaining accounts are available in Saved accounts.");return NULL; }
   a=!multi.count ? &primary_app : &multi.extra[multi.count-1];
   if (eflmail_sessions_add(multi.sessions,saved->id,saved->label)) return NULL;
   multi.views[multi.count++]=a;
   UI_SCOPE(a);
   if (a!=&primary_app) {
      a->win=primary_app.win;a->root=multi.host;a->welcome=primary_app.welcome;a->account_button=primary_app.account_button;
      a->history_directory=primary_app.history_directory;a->google_options=primary_app.google_options;
      a->registry=primary_app.registry;a->managed=1;mail_view_create(a->win,0);evas_object_hide(a->mail_layout);
   }
   memcpy(a->storage_id,saved->id,33);a->startup_online=prefs->startup_online;
   eflmail_account_init(&a->account);a->account.name=g_strdup(saved->label);a->account.username=g_strdup(saved->username);
   a->account.imap_host=g_strdup(saved->imap_host);a->account.imap_port=saved->imap_port;a->account.imap_tls=saved->imap_tls;
   a->account.smtp_host=g_strdup(saved->smtp_host);a->account.smtp_port=saved->smtp_port;a->account.smtp_tls=saved->smtp_tls;
   if (saved->provider==BEACON_PROVIDER_GMAIL) a->google_email=g_strdup(saved->username);
   else if (prefs->profile_path) { a->config_path=g_strdup(prefs->profile_path);a->profile_key=g_compute_checksum_for_string(G_CHECKSUM_SHA256,prefs->profile_path,-1); }
   a->account_ready=1;a->mode=UI_ACCOUNT;a->live=1;a->workspace=a->mail_layout;
   Eflmail_Stored_Account printable=*saved;
   char *label=escape_markup(printable.label);asprintf(&a->account_summary,"%s",label);free(label);
   Account_Row *row=calloc(1,sizeof *row);Elm_Genlist_Item_Class *klass=multi_row_class(1);
   if (row && klass) { row->owner=a;row->folder=-1;a->account_node=elm_genlist_item_append(multi.tree,klass,row,NULL,ELM_GENLIST_ITEM_TREE,multi_row_selected,row);if (!a->account_node) free(row); }
   else free(row);
   if (klass) elm_genlist_item_class_free(klass);
   cache_open();conn_on_status(a,"Offline — cached folders are available");
   if (a==focused_app) multi_focus(a);
   return a;
}
static void multi_connect(Eflmail_App *a)
{
   UI_SCOPE(a);
   if (!a || a->load_pending || concurrent_closing) return;
   if (a->google_email) { a->load_pending=1;google_begin(BEACON_GOOGLE_CONNECT,a->google_email,NULL,NULL,0);return; }
   if (++multi.next_load==0) ++multi.next_load;
   a->load_serial=multi.next_load;a->load_pending=1;
   Eflmail_Accounts_Request q={.op=BEACON_ACCOUNTS_PROFILE,.id=a->storage_id,.serial=a->load_serial};
   if (eflmail_accounts_submit(primary_app.registry,&q)) { a->load_pending=0;conn_on_status(a,"Could not load profile; cached mail remains available."); }
}
static int multi_profile_result(const Eflmail_Accounts_Result *r)
{
   if (!concurrent_enabled || r->op!=BEACON_ACCOUNTS_PROFILE) return 0;
   Eflmail_App *a=multi_find(r->id);if (!a || !a->load_pending || a->load_serial!=r->serial) return 1;
   UI_SCOPE(a);a->load_pending=0;
   if (r->status || !r->profile.password) { snprintf(a->connection_error,sizeof a->connection_error,"Saved profile unavailable, unsafe or changed; cached mail remains available.");conn_on_status(a,a->connection_error);return 1; }
   multi_account_clear(&a->account);a->account=r->profile;
   a->account.name=g_strdup(r->profile.name);a->account.username=g_strdup(r->profile.username);
   a->account.imap_host=g_strdup(r->profile.imap_host);a->account.smtp_host=g_strdup(r->profile.smtp_host);a->account.password=g_strdup(r->profile.password);
   multi_start_transport(a);return 1;
}
static int multi_google_result(const Eflmail_Google_Result *r)
{
   if (!concurrent_enabled) return 0;
   Eflmail_App *a=multi_find(r->account_id);
   if (!a) {
      Eflmail_Stored_Account saved={.provider=BEACON_PROVIDER_GMAIL,.label=(char *)r->email,.username=(char *)r->email,
         .imap_host="imap.gmail.com",.imap_port=993,.imap_tls=1,.smtp_host="smtp.gmail.com",.smtp_port=465,.smtp_tls=1};
      memcpy(saved.id,r->account_id,33);Eflmail_Account_Preferences prefs={.startup_online=1};a=multi_admit(&saved,&prefs);
   }
   if (!a) return 1;
   UI_SCOPE(a);
   if (strcmp(r->account_id,app.storage_id) || strcasecmp(r->email,app.account.username)) {
      conn_on_status(&app,"Google identity changed; sign in to this account again.");return 1;
   }
   if (app.google_token) { explicit_bzero(app.google_token,strlen(app.google_token));free(app.google_token); }
   app.google_token=g_strdup(r->access_token);app.google_expiry=r->expires_at;
   free(app.account.imap_host);app.account.imap_host=g_strdup(google_imap_host);app.account.imap_port=google_imap_port;app.account.imap_tls=google_imap_tls;
   multi_start_transport(current_app);return 1;
}
static void multi_token_result(const char *token)
{
   if (concurrent_enabled && app.managed) eflmail_sessions_oauth_token(multi.sessions,app.storage_id,app.transport_generation,app.token_ticket,token);
   else if (app.conn) eflmail_connection_oauth_token(app.conn,token);
}
static void multi_offline(Eflmail_App *a)
{
   UI_SCOPE(a);a->restart_requested=0;a->load_pending=0;eflmail_google_free(a->google);a->google=NULL;a->google_refreshing=0;
   if (a->conn) { a->retiring=1;eflmail_sessions_offline(multi.sessions,a->storage_id);a->conn=NULL; }
   history_clear();clear_live_messages(a);cache_open();if (a->compose) eflmail_compose_send_allowed(a->compose,0);conn_on_status(a,"Offline — cached folders are available");
}
static void multi_init(Evas_Object *root,Evas_Object *banner)
{
   if (!concurrent_enabled) return;
   multi.sessions=eflmail_sessions_new(multi_event,NULL);
   if (!multi.sessions) { concurrent_enabled=0;app.managed=0;return; }
   multi.banner=banner;multi.banner_box=root;
   multi.layout=elm_panes_add(root);fill(multi.layout);elm_panes_content_left_size_set(multi.layout,.24);
   multi.tree=elm_genlist_add(multi.layout);fill(multi.tree);elm_genlist_select_mode_set(multi.tree,ELM_OBJECT_SELECT_MODE_ALWAYS);
   multi.host=elm_box_add(multi.layout);fill(multi.host);
   elm_object_part_content_set(multi.layout,"left",multi.tree);elm_object_part_content_set(multi.layout,"right",multi.host);
   int common=ui_common_callbacks;ui_common_callbacks=1;
   evas_object_smart_callback_add(multi.tree,"expand,request",multi_expand_request,(void *)1);
   evas_object_smart_callback_add(multi.tree,"contract,request",multi_expand_request,NULL);
   evas_object_smart_callback_add(multi.tree,"expanded",multi_expand,NULL);
   evas_object_smart_callback_add(multi.tree,"contracted",multi_contract,NULL);ui_common_callbacks=common;
   app.root=multi.host;elm_box_pack_end(root,multi.layout);
}
static void multi_free(void)
{
   concurrent_closing=1;
   eflmail_google_free(multi.setup_google);multi.setup_google=NULL;multi.setup_owner=NULL;
   eflmail_sessions_free(multi.sessions);multi.sessions=NULL;
   for (size_t i=0;i<multi.count;i++) multi.views[i]->conn=NULL;
}

static void multi_show_workspace(int mail)
{
   Evas_Object *target=mail ? app.mail_layout : app.welcome;app.workspace=target;
   if (current_app!=focused_app || !multi.host) return;
   if (multi.shown==target) return;
   if (multi.shown) { elm_box_unpack(multi.host,multi.shown);evas_object_hide(multi.shown); }
   elm_box_pack_end(multi.host,target);evas_object_show(target);multi.shown=target;
}
static void multi_manual(void) { if (concurrent_enabled) multi.automatic=0; }
static void multi_registry_begin(int automatic)
{
   if (!concurrent_enabled) return;
   multi.automatic=automatic;multi.loading=1;multi.list_serial=primary_app.registry_serial;primary_app.registry_auto=0;
}
static Eflmail_Stored_Account multi_metadata(const Eflmail_Account *a)
{
   return (Eflmail_Stored_Account){.provider=BEACON_PROVIDER_IMAP,.label=a->name,.username=a->username,
      .imap_host=a->imap_host,.imap_port=a->imap_port,.imap_tls=a->imap_tls,
      .smtp_host=a->smtp_host,.smtp_port=a->smtp_port,.smtp_tls=a->smtp_tls};
}
static void multi_pending_clear(void)
{
   /* Registration can report an error after the profile reference committed.
    * Once queued, retain the private file for recovery even on later failure. */
   multi_account_clear(&multi.pending_profile);free(multi.pending_path);multi.pending_path=NULL;
}
static int multi_open_loaded(const Eflmail_Account *loaded,const char *path,int offline)
{
   if (!primary_app.registry || multi.pending_path) { conn_on_status(current_app,"Wait for the current account registration.");return -1; }
   Eflmail_Account account;eflmail_account_init(&account);char *error=NULL;
   if (loaded) {
      account=*loaded;account.name=g_strdup(loaded->name);account.username=g_strdup(loaded->username);
      account.imap_host=g_strdup(loaded->imap_host);account.smtp_host=g_strdup(loaded->smtp_host);account.password=g_strdup(loaded->password);
   } else if (eflmail_config_parse_file(path,&account,&error)) {
      conn_on_status(current_app,error ? error : "Configuration could not be opened.");free(error);eflmail_account_free(&account);return -1;
   }
   if (!offline && !account.password && getenv("BEACON_PASSWORD")) account.password=g_strdup(getenv("BEACON_PASSWORD"));
   multi.pending_profile=account;multi.pending_path=g_canonicalize_filename(path,NULL);multi.pending_online=!offline;
   multi.register_serial=++multi.next_load;
   Eflmail_Accounts_Request q={.op=BEACON_ACCOUNTS_REGISTER,.path=multi.pending_path,.serial=multi.register_serial,.metadata=multi_metadata(&account)};
   if (eflmail_accounts_submit(primary_app.registry,&q)) { multi_pending_clear();conn_on_status(current_app,"Could not queue account registration.");return -1; }
   return 0;
}
static int multi_registry_result(const Eflmail_Accounts_Result *r)
{
   if (!concurrent_enabled) return 0;
   if (r->op==BEACON_ACCOUNTS_PROFILE) return multi_profile_result(r);
   if (r->op==BEACON_ACCOUNTS_REGISTER && multi.pending_path && r->serial==multi.register_serial) {
      if (r->status) { multi_pending_clear();registry_failure("Account identity could not be registered; existing accounts remain available.");return 1; }
      Eflmail_Stored_Account saved=multi_metadata(&multi.pending_profile);memcpy(saved.id,r->id,33);
      Eflmail_Account_Preferences prefs={.profile_path=multi.pending_path,.startup_online=multi.pending_online};
      Eflmail_App *a=multi_admit(&saved,&prefs);
      if (a) {
         UI_SCOPE(a);multi_account_clear(&a->account);a->account=multi.pending_profile;memset(&multi.pending_profile,0,sizeof multi.pending_profile);
         multi.automatic=0;multi_focus(a);registry_remember(a->storage_id,multi.pending_online);
         if (multi.pending_online) multi_start_transport(a);
      }
      multi_pending_clear();return 1;
   }
   if (r->op!=BEACON_ACCOUNTS_LIST || !multi.loading || r->serial!=multi.list_serial) return 0;
   if (r->status) { multi.loading=0;registry_failure("Could not list saved accounts; existing views are retained.");return 1; }
   if (*r->selected.id) memcpy(multi.selected,r->selected.id,33);
   for (size_t i=0;i<r->page.count;i++) {
      Eflmail_App *a=multi_admit(&r->page.rows[i],&r->preferences[i]);
      if (a && r->preferences[i].startup_online) multi_connect(a);
   }
   if (r->page.count==BEACON_STORE_ACCOUNT_PAGE && multi.count<BEACON_SESSIONS_MAX) {
      memcpy(multi.after,r->page.rows[r->page.count-1].id,33);
      Eflmail_Accounts_Request q={.op=BEACON_ACCOUNTS_LIST,.after=multi.after,.serial=multi.list_serial};
      if (!eflmail_accounts_submit(primary_app.registry,&q)) return 1;
   }
   multi.loading=0;
   Eflmail_App *selected=multi_find(multi.selected);
   if (multi.automatic && selected) multi_focus(selected);
   else if (focused_app && focused_app->account_ready) multi_focus(focused_app);
   registry_text(multi.count ? "Accounts restored — expand their folders in the sidebar" : "No saved accounts; add an account to begin");
   return 1;
}
static void multi_setup_done(void *data,const Eflmail_Google_Result *r,const char *error)
{
   Eflmail_App *origin=data;UI_SCOPE(origin);google_busy(0);
   if (concurrent_closing) return;
   if (error) { conn_on_status(origin,error);wizard_status(origin,error);return; }
   if (r->revoked) {
      Eflmail_App *a=multi_find(r->account_id);if (a) multi_offline(a);
      conn_on_status(origin,"Authorization revoked. Cached mail is retained.");return;
   }
   if (multi_google_result(r)) {
      Eflmail_App *a=multi_find(r->account_id);
      if (a) { multi.automatic=0;multi_focus(a);registry_remember(a->storage_id,1); }
   }
   if (origin->account_popup) evas_object_del(origin->account_popup);
}
static void multi_setup_begin(Eflmail_Google_Action action,const char *email,const char *client,const char *secret)
{
   eflmail_google_free(multi.setup_google);multi.setup_google=NULL;multi.setup_owner=current_app;
   Eflmail_Google_Options options=app.google_options;options.oauth.login_hint=email;
   if (client && *client) { options.oauth.client_id=client;options.oauth.client_secret=secret; }
   else if (secret && *secret) options.oauth.client_secret=secret;
   if (action==BEACON_GOOGLE_AUTHORIZE && (!options.oauth.client_id || !*options.oauth.client_id)) {
      if (app.google_email && strcasecmp(app.google_email,email)) options.client_source_id=app.storage_id;
      else {
         for (size_t i=0;i<multi.count;i++) if (multi.views[i]->google_email && strcasecmp(multi.views[i]->google_email,email)) { options.client_source_id=multi.views[i]->storage_id;break; }
         if (!options.client_source_id && app.google_email) options.client_source_id=app.storage_id;
      }
      /* Without a saved registration to reuse, use Beacon's public Desktop
       * client so a new user never has to enter an ID by hand. */
      if (!options.client_source_id) options.oauth.client_id=eflmail_google_client_id();
   }
   char *error=NULL;google_busy(1);
   multi.setup_google=eflmail_google_start(&options,action,multi_setup_done,current_app,&error);
   if (!multi.setup_google) { google_busy(0);conn_on_status(current_app,error ? error : "Could not start Google setup.");wizard_status(current_app,error ? error : "Could not start Google setup.");free(error); }
}
static void multi_setup_cancel(Eflmail_App *a)
{
   if (multi.setup_owner==a) { eflmail_google_free(multi.setup_google);multi.setup_google=NULL;multi.setup_owner=NULL; }
}
static int multi_close_requested(void)
{
   if (concurrent_closing) return 0;
   for (size_t i=0;i<multi.count;i++) {
      Eflmail_App *a=multi.views[i];
      if (a->contacts) { a->close_after_contacts=1;eflmail_contacts_ui_request_close(a->contacts);return 1; }
      if (a->compose) { a->close_after_compose=1;eflmail_compose_request_close(a->compose);return 1; }
   }
   evas_object_del(primary_app.win);return 1;
}
static void multi_shutdown_views(void)
{
   multi_free();
   if (!multi.count) { UI_SCOPE(&primary_app);window_deleted(&primary_app,NULL,NULL,NULL); }
   for (size_t i=0;i<multi.count;i++) { UI_SCOPE(multi.views[i]);window_deleted(multi.views[i],NULL,NULL,NULL); }
}
static void multi_cleanup(void)
{
   for (size_t slot=0;slot<multi.count;slot++) {
      Eflmail_App *a=multi.views[slot];
      for (int i=0;i<a->message_count;i++) {
         free((char *)a->live_messages[i].subject);free((char *)a->live_messages[i].from);free((char *)a->live_messages[i].date);free(a->live_provider_ids[i]);
      }
      for (int i=0;i<a->live_count;i++) free(a->live_folders[i]);
      eflmail_folder_directory_clear(&a->directory);
      free(a->live_folders);free(a->account_summary);free(a->google_email);free(a->profile_key);free(a->config_path);
      if (a->google_token) explicit_bzero(a->google_token,strlen(a->google_token));
      free(a->google_token);
      if (a->account_ready) multi_account_clear(&a->account);
   }
   multi_pending_clear();memset(&multi,0,sizeof multi);memset(&primary_app,0,sizeof primary_app);current_app=focused_app=&primary_app;
}

static void multi_open_cached_google(const char *email)
{
   for (size_t i=0;i<multi.count;i++) {
      Eflmail_App *a=multi.views[i];
      if (a->google_email && !strcasecmp(email,a->google_email)) { multi_focus(a);multi_offline(a);return; }
   }
   conn_on_status(current_app,"No restored Google account matches this address. Sign in or choose a saved account.");
}
