typedef struct Html_Job Html_Job;
#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#ifndef _GNU_SOURCE
# define _GNU_SOURCE
#endif

#include "ui.h"
#include "config.h"
#include "connection.h"
#include "google.h"
#include "history.h"
#include "search.h"
#include "offline.h"
#include "accounts.h"
#include "sessions.h"
#include "autoconfig.h"
#include "ui_compose.h"
#include "ui_contacts.h"
#include "reply_work.h"
#include "recipients.h"
#include "imap.h"
#include "ui_calendar.h"
#include "ui_mail_table.h"
#include "ui_preferences.h"
#include "tray.h"
#include <Ecore_File.h>

#include <Elementary.h>
#include <glib.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- Fixture data: explicit --demo mode and UI tests only ---- */

typedef struct
{
   const char *subject;
   const char *from;
   const char *date;
   const char *body;
   unsigned long uid;
} Eflmail_FixtureMessage;

typedef struct
{
   const char *name;
   const Eflmail_FixtureMessage *messages;
   int count;
} Eflmail_FixtureFolder;

#define FIXTURE_COUNT(a) ((int)(sizeof (a) / sizeof ((a)[0])))

static const Eflmail_FixtureMessage fixture_inbox[] = {
   { "Welcome to Beacon", "Mail Team <team@example.org>", "2026-12-10 09:15",
     "This is fixture data: no account and no network are used yet.\n"
     "Select a folder, then a message, to try the offline UI.", 0 },
   { "Weekly report", "Reports <reports@example.org>", "2026-12-09 18:02",
     "All systems nominal.\n\n"
     "- Messages fetched on demand\n"
     "- Caches bounded\n"
     "- IMAP IDLE available", 0 },
};

static const Eflmail_FixtureMessage fixture_drafts[] = {
   { "Draft: hello", "(me)", "2026-12-08 11:40",
     "Unfinished draft body.\nUse Compose to write a message.", 0 },
};

static const Eflmail_FixtureMessage fixture_archive[] = {
   { "Old announcement", "News <news@example.org>", "2026-06-01 08:00",
     "An archived announcement, kept for reference.", 0 },
};

static const Eflmail_FixtureMessage fixture_spam[] = {
   { "Cheap widgets!", "Offers <spam@example.net>", "2026-12-11 03:33",
     "Buy our widgets. Very cheap.", 0 },
};

static const Eflmail_FixtureFolder fixture_folders[] = {
   { "Inbox",   fixture_inbox,   FIXTURE_COUNT(fixture_inbox) },
   { "Drafts",  fixture_drafts,  FIXTURE_COUNT(fixture_drafts) },
   { "Archive", fixture_archive, FIXTURE_COUNT(fixture_archive) },
   { "Spam",    fixture_spam,    FIXTURE_COUNT(fixture_spam) },
};

/* ---- App state ---- */

typedef enum { UI_WELCOME, UI_DEMO, UI_ACCOUNT } Eflmail_Ui_Mode;

typedef struct
{
   Evas_Object *win;
   int managed,view_visible,load_pending,startup_online,retiring,restart_requested,nav_initialized;
   uint64_t transport_generation,token_ticket,load_serial;unsigned successful_logins;
   char connection_status[256],connection_error[256];Elm_Object_Item *account_node;
   Eflmail_Autoconfig *autoconfig;
   Evas_Object *auto_email,*auto_password,*auto_start,*auto_status,*auto_manual,*auto_advanced;
   Evas_Object *auto_imap_host,*auto_imap_port,*auto_smtp_host,*auto_smtp_port;
   Eflmail_Accounts *registry;
   Eflmail_Contacts_UI *contacts;
   int close_after_contacts;
   Evas_Object *saved_control,*saved_popup,*saved_list,*saved_status,*saved_connect,*saved_offline,*saved_startup,*saved_more,*saved_bar;
   Eflmail_Stored_Account saved_rows[32];Eflmail_Account_Preferences saved_preferences[32];size_t saved_count;
   char saved_selected[33],saved_after[33],registry_connect_id[33];
   uint64_t registry_serial;int registry_auto;
   Eflmail_Ui_Mode mode;
   Evas_Object *root, *workspace;
   Evas_Object *welcome, *add_account, *mail_layout, *account_button;
   Evas_Object *setup_path, *setup_connect, *setup_error;
   Evas_Object *google_email_entry,*google_client,*google_secret,*google_signin,*google_saved,*google_revoke;
   Eflmail_Google *google; Eflmail_Google_Options google_options;
   char *google_email,*google_token; time_t google_expiry; int google_refreshing;
   Eflmail_Offline *body_cache;
   Eflmail_Folder_Directory directory;uint64_t directory_revision;int cache_directory_pending;
   Eflmail_Cache_Stats cache_stats;
   Eflmail_Offline_Request cache_command;
   Evas_Object *cache_label,*cache_popup,*cache_popup_status,*cache_spaces,*cache_scroll,*cache_policy_radio,*cache_recent_entry,*cache_budget_entry;
   int cache_bulk_started,cache_bulk_active,cache_bulk_index,cache_bulk_original,cache_bulk_advancing;
   int offline_mode,offline_opening,cache_open_pending,cache_command_pending,cache_page_pending,offline_select_pending;
   int cache_need_stats,cache_paused,cache_failed;
   uint32_t cache_need_uid,cache_network_uid,cache_next_uid;
   unsigned char live_available[50]; uint32_t live_flags[50];
   signed char live_attachment_state[50];
   Evas_Object *unread_label; int unread_stale;
   char *live_provider_ids[50];
   Evas_Object *archive_button,*remove_label_button,*trash_button;
   int label_pending,label_cache_pending; uint64_t label_serial;
   Eflmail_Offline_Request label_command;
   char *label_provider,*label_removed,*label_destination,*label_feedback;
   Evas_Object *seen_button; int seen_pending,seen_cache_pending;
   uint32_t seen_uid; uint64_t seen_serial; Eflmail_Store_Scope seen_scope;
   Eflmail_Offline_Request seen_command;
   struct { uint32_t uid;int seen; } observed[50];
   int observed_count,observed_pending,observed_seen;uint32_t observed_uid;
   char *config_path,**offline_folders; int offline_folder_count; char offline_folder_after[33];
   Eflmail_History *history;
   Eflmail_Mailbox_State history_state;
   char storage_id[33],*profile_key;
   const char *history_directory;
   Evas_Object *history_box,*history_bar,*history_label,*history_older,*history_newer,*history_newest;
   int history_bar_visible,history_ack,history_want_page,history_waiting_page,history_navigation,history_end,history_page_loaded;
   int history_newer_direction;
   uint32_t history_cursor;
   uint64_t history_serial;
   unsigned long history_synced,history_remote;
   Evas_Object *status_label;
   Eflmail_Search *search_job;
   Evas_Object *search_button,*search_window,*search_entry,*search_list,*search_status,*search_submit,*search_next,*search_cancel;
   char *search_query; uint32_t search_cursor; uint64_t search_revision; int search_has_more;
   Evas_Object *messages,*message_panes,*reader_actions,*history_actions,*history_reload;
   double stacked_split,columns_split;
   Elm_Object_Item *pending_message_selection; int realizing_message_selection;
   Evas_Object *reader;
   Eflmail_Content *content;
   Html_Job *html_job;
   struct { unsigned socket,plug,protocol;Ecore_Event_Handler *events[7];int visible; } embed;
   Evas_Object *reader_box,*reader_panes,*attachment_list,*html_area,*content_notice; int attachments_visible;
   Evas_Object *html_banner_text,*html_controls,*html_status,*html_remote,*html_trust,*html_link,*html_link_target,*html_actions;
   Evas_Object *reader_more,*reader_advanced;
   Evas_Object *content_bar,*attachment_button,*html_button,*large_button,*attachment_window,*save_selector;
   size_t attachment_index; int attachment_open;
   unsigned long content_uid;
   Evas_Object *folder_list;
   Evas_Object *account_popup;
   int current_folder;
   int live;            /* 1 = folders come from the connection */
   char **live_folders; /* folder names received from the server */
   int live_count;
   Eflmail_Connection *conn;
   Eflmail_FixtureMessage live_messages[50];
   int message_count;
   int busy;
   unsigned long selected_uid;
   unsigned long requested_uid;
   char *account_summary;
   Eflmail_Account account;
   int account_ready;
   Eflmail_Compose *compose;int close_after_compose;
   Evas_Object *reply_button,*reply_all_button,*forward_button,*reply_popup,*reply_from_entry,*reply_from_status,*reply_from_label;
   Eflmail_Reply_Work *reply_job;Eflmail_Content *reply_source;Eflmail_Reply_Mode reply_mode;
   char reply_account[33],reply_profile[65],*reply_identity;
   Eflmail_Calendar_Ui *calendar;
   Eflmail_Tray *tray;
   Evas_Object *tray_menu;
   int quitting,tray_lost;
} Eflmail_App;

#include "ui_context.inc"
static void multi_update(Eflmail_App *);
static void multi_folder_rows(Eflmail_App *);
static void multi_focus(Eflmail_App *);
static void multi_connect(Eflmail_App *);
static void multi_offline(Eflmail_App *);
static void multi_free(void);
static int multi_google_result(const Eflmail_Google_Result *);
static void multi_token_result(const char *);
static Eflmail_Layout layout_mode=BEACON_LAYOUT_STACKED;
static Eflmail_Ui_Preferences *layout_preferences;
static Evas_Object *layout_selector;
static Evas_Object *settings_menu,*settings_button;
static int layout_closing;
static void layout_apply_view(Eflmail_App *);
static void layout_preference_done(void *,Eflmail_Layout,int,const char *);
static void multi_show_workspace(int);
static int multi_open_loaded(const Eflmail_Account *,const char *,int);
static void account_wizard_open(Eflmail_App *);
static void account_wizard_cancel(Eflmail_App *);
static void wizard_status(Eflmail_App *,const char *);
static void multi_setup_begin(Eflmail_Google_Action,const char *,const char *,const char *);
static void multi_setup_cancel(Eflmail_App *);
static void multi_open_cached_google(const char *);
static int multi_registry_result(const Eflmail_Accounts_Result *);
static void multi_registry_begin(int);
static void multi_manual(void);
static void multi_shutdown_views(void);
static void multi_cleanup(void);
static int multi_close_requested(void);
static void registry_manual(void);
static void registry_remember(const char *,int);
static void registry_register(const char *,const Eflmail_Account *);
static void registry_shutdown(void);
static void registry_failure(const char *);
static void registry_text(const char *);
static void registry_reconnect(void);
static void content_set(unsigned long,Eflmail_Content *);
static void reply_controls(void);
static void reply_cancel(void);
static void html_stop(void);
static void unread_status(void);
static void seen_controls(void);
static void labels_controls(void);
static void labels_reset(void);
static void labels_cached(const Eflmail_Offline_Result *,const char *);
static void on_history_reload(void *,Evas_Object *,void *);
static void seen_cached(const Eflmail_Offline_Result *,const char *);
static void observed_cached(const Eflmail_Offline_Result *,const char *);
static int conn_on_flags(void *,uint64_t,uint32_t,int);
static void cache_drive(void);
static void cache_reset(void);
static void cache_select_folder(void);
static void cache_open(void);
static int cache_create(void);
static void cache_status(const char *);
static void on_cache_settings(void *,Evas_Object *,void *);
static void on_google_offline(void *,Evas_Object *,void *);
static void on_setup_offline(void *,Evas_Object *,void *);
static void history_clear(void);
static void reset_account_view(void);
static void start_connection_mode(const char *,int);


/* ---- Helpers ---- */

static void
fill(Evas_Object *o)
{
   evas_object_size_hint_weight_set(o, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
   evas_object_size_hint_align_set(o, EVAS_HINT_FILL, EVAS_HINT_FILL);
   evas_object_show(o);
}

static void
show_workspace(int mail)
{
   if (concurrent_enabled) { multi_show_workspace(mail);return; }
   Evas_Object *target = mail ? app.mail_layout : app.welcome;
   if (app.workspace == target) return;
   if (app.workspace) elm_box_unpack(app.root,app.workspace);
   evas_object_hide(app.welcome);
   evas_object_hide(app.mail_layout);
   elm_box_pack_end(app.root,target);
   evas_object_show(target);
   app.workspace = target;
}

/* Escape &, <, > and convert newlines for elm_entry markup. */
static char *
escape_markup(const char *s)
{
   size_t cap = strlen(s) * 5 + 1;
   char *out = malloc(cap);
   char *d = out;

   if (!out) return NULL;
   for (; *s; s++)
   {
      switch (*s)
      {
         case '&': memcpy(d, "&amp;", 5); d += 5; break;
         case '<': memcpy(d, "&lt;", 4); d += 4; break;
         case '>': memcpy(d, "&gt;", 4); d += 4; break;
         case '\n': memcpy(d, "<br/>", 5); d += 5; break;
         default: *d++ = *s; break;
      }
   }
   *d = '\0';
   return out;
}

/* Decode only at the UI boundary, then escape Elementary markup. */
static char *folder_label(const char *name)
{
   char *decoded=eflmail_imap_mailbox_label(name);
   char *safe=escape_markup(decoded ? decoded : name);free(decoded);return safe;
}

/* ---- Callbacks ---- */

static void message_tooltip(Elm_Object_Item *item,const Eflmail_FixtureMessage *m,int index)
{
   if (!item) return;
   const char *availability="Demo message";
   if (index>=0) {
      unsigned char state=app.live_available[index];
      availability=(state&1) ? (state&2) ? "Available offline (protected copy)" : "Downloaded (evictable cache)" :
         (state&4) ? "Body unavailable" : (state&2) ? "Offline copy pending" : "Body not downloaded";
   }
   char *tip=NULL;
   if (asprintf(&tip,"%s\n%s\n%s\n%s",m->subject ? m->subject : "",m->from ? m->from : "",m->date ? m->date : "",availability)>=0) {
      char *safe=escape_markup(tip);elm_object_item_tooltip_text_set(item,safe ? safe : "");free(safe);free(tip);
   }
}
static Evas_Object *row_content(void *data,Evas_Object *obj,const char *part)
{
   UI_WIDGET_SCOPE(obj);
   const Eflmail_FixtureMessage *m=data;
   if (!m || strcmp(part,"elm.swallow.content")) return NULL;
   int index=-1;
   if (app.live) for (int i=0;i<app.message_count;i++) if (m==&app.live_messages[i]) { index=i;break; }
   Eflmail_Mail_Row row={.subject=m->subject,.correspondent=m->from,.date=m->date,
      .seen=index<0 || (app.live_flags[index]&BEACON_STORE_FLAG_SEEN),.attachment_state=index>=0 ? app.live_attachment_state[index] : -1};
   if (index>=0) {
      Elm_Object_Item *item=elm_genlist_first_item_get(obj);
      for (int i=0;item && i<index;i++) item=elm_genlist_item_next_get(item);
      message_tooltip(item,m,index);
   }
   return eflmail_mail_row_add(obj,&row);
}

static void
render_message(const Eflmail_FixtureMessage *m, const char *text)
{
   char *subj, *from, *date, *body, *buf = NULL;

   subj = escape_markup(m->subject);
   from = escape_markup(m->from);
   date = escape_markup(m->date);
   body = escape_markup(text);
   if (subj && from && date && body &&
       asprintf(&buf, "<b>%s</b><br/><i>%s — %s</i><br/><br/>%s",
                subj, from, date, body) >= 0)
      elm_entry_entry_set(app.reader, buf);
   else
      elm_entry_entry_set(app.reader, "(could not render message)");
   free(buf); free(subj); free(from); free(date); free(body);
}

#include "ui_message.inc"

static void
request_selected_body(void)
{
   if ((app.managed && !app.view_visible) || app.requested_uid || !app.selected_uid) return;
   app.requested_uid = app.selected_uid;
   if (app.body_cache) { app.cache_need_uid=(uint32_t)app.selected_uid; cache_drive(); return; }
   int result=app.history ? eflmail_connection_fetch_scoped_body(app.conn,app.history_serial,app.selected_uid) :
      eflmail_connection_fetch_body(app.conn,app.selected_uid);
   if (result < 0)
   {
      app.requested_uid = 0;
      elm_entry_entry_set(app.reader, "Could not load message body");
   }
}

static void message_list_clear(void)
{
   app.pending_message_selection=NULL;
   elm_genlist_clear(app.messages);
}
static void select_message_content(const Eflmail_FixtureMessage *m)
{
   if (app.mode == UI_DEMO) { render_message(m, m->body); return; }
   if (app.mode != UI_ACCOUNT) return;
   content_set(0,NULL);
   app.selected_uid = m->uid;
   seen_controls();
   elm_object_disabled_set(app.large_button,app.offline_mode);
   elm_object_disabled_set(app.reader_more,app.offline_mode);
   render_message(m, "Loading message…");
   request_selected_body();
}
static void on_message_selected(void *data,Evas_Object *obj,void *event)
{
   UI_WIDGET_SCOPE(obj);
   (void)obj; (void)event;
   if (app.realizing_message_selection) return;
   app.pending_message_selection=NULL;
   select_message_content(data);
}
static void on_message_realized(void *data,Evas_Object *obj,void *event)
{
   (void)data; (void)obj;
   if (event!=app.pending_message_selection) return;
   app.pending_message_selection=NULL;
   app.realizing_message_selection=1;
   elm_genlist_item_selected_set(event,EINA_TRUE);
   app.realizing_message_selection=0;
}

static void
populate_messages(void)
{
   if (app.mode == UI_WELCOME) {
      message_list_clear();
      elm_entry_entry_set(app.reader,"Ajoutez un compte pour afficher vos messages.");
      return;
   }
   const Eflmail_FixtureFolder *folder;
   Elm_Genlist_Item_Class *klass;
   int i;

   const Eflmail_FixtureMessage *messages;
   int count;
   if (app.live)
   {
      messages = app.live_messages;
      count = app.message_count;
   }
   else
   {
      folder = &fixture_folders[app.current_folder];
      messages = folder->messages;
      count = folder->count;
   }
   klass = elm_genlist_item_class_new();
   if (!klass) return;
   klass->item_style = "full";
   klass->func.content_get = row_content;

   message_list_clear();
   for (i = 0; i < count; i++) {
      Elm_Object_Item *item=elm_genlist_item_append(app.messages, klass,
                              (void *)&messages[i], NULL,
                              ELM_GENLIST_ITEM_NONE,
                              on_message_selected,
                              (void *)&messages[i]);
      message_tooltip(item,&messages[i],app.live ? i : -1);
   }
   elm_genlist_item_class_free(klass);

   if (count > 0)
   {
      Elm_Object_Item *item = elm_genlist_first_item_get(app.messages);
      if (app.live && app.selected_uid)
      {
         Elm_Object_Item *candidate = item;
         for (int j = 0; j < count; j++)
         {
            if (messages[j].uid == app.selected_uid) { item = candidate; break; }
            candidate = elm_genlist_item_next_get(candidate);
         }
      }
      /* Load immediately, but select visually only once the row has a focus
       * node. No focus request is valid for a not-yet-realized row. */
      app.pending_message_selection=item;
      select_message_content(elm_object_item_data_get(item));
   }
   else
      elm_entry_entry_set(app.reader, "(no messages in this folder)");
}

static void history_clear(void);
static void clear_live_messages(Eflmail_App *);

static void
on_folder_selected(void *data, Evas_Object *obj, void *sig)
{
   UI_WIDGET_SCOPE(obj);
   (void)obj; (void)sig;
   if ((app.busy && !app.history && !app.offline_mode) || app.mode == UI_WELCOME) return;
   if (!app.cache_bulk_advancing) { app.cache_bulk_active=0; app.cache_bulk_started=1; }
   app.current_folder = (int)(intptr_t)data;
   if (app.live)
   {
      history_clear();
      clear_live_messages(&app);
      elm_entry_entry_set(app.reader, "Loading message list…");
      if (app.offline_mode) { cache_select_folder(); return; }
      if (eflmail_connection_select(app.conn, app.live_folders[app.current_folder]) < 0)
         elm_entry_entry_set(app.reader, "Could not open folder");
   }
   else populate_messages();
}

static void
on_popup_dismissed(void *data, Evas_Object *obj, void *sig)
{
   (void)data; (void)sig;
   evas_object_del(obj);
}

static void
on_popup_close_clicked(void *data, Evas_Object *obj, void *sig)
{
   (void)obj; (void)sig;
   evas_object_del(data);
}

static void conn_on_status(void *,const char *);
static void reset_account_view(void);
static void start_google_connection(const Eflmail_Google_Result *);
static void google_busy(int busy)
{
   Evas_Object *widgets[]={app.google_signin,app.google_saved,app.google_revoke,app.google_email_entry,app.google_client,app.google_secret,app.setup_connect,app.auto_start,app.auto_password,app.auto_manual};
   for (size_t i=0;i<sizeof widgets/sizeof widgets[0];i++) if (widgets[i]) elm_object_disabled_set(widgets[i],busy);
}
static void google_done(void *data,const Eflmail_Google_Result *r,const char *error)
{
   UI_SCOPE((Eflmail_App *)data);
   (void)data; google_busy(0);
   if (app.managed && !app.google_refreshing) app.load_pending=0;
   if (error) {
      if (app.managed) snprintf(app.connection_error,sizeof app.connection_error,"%s",error);
      if (*app.registry_connect_id) { registry_failure(error);app.registry_connect_id[0]=0; }
      conn_on_status(&app,error);
      if (app.google_refreshing && app.conn) multi_token_result(NULL);
      app.google_refreshing=0; return;
   }
   if (app.google_refreshing) {
      app.google_refreshing=0;
      multi_token_result(r->access_token);
   } else if (r->revoked) {
      conn_on_status(&app,"Google authorization revoked. Local cached data is retained.");
   } else start_google_connection(r);
}
static void google_begin(Eflmail_Google_Action action,const char *email,const char *client,const char *secret,int refresh)
{
   eflmail_google_free(app.google); app.google=NULL;
   Eflmail_Google_Options options=app.google_options;
   options.oauth.login_hint=email; options.oauth.client_id=client; options.oauth.client_secret=secret;
   /* First-time sign-in needs no user-supplied ID: the registered public
    * Desktop client is used when no saved registration was selected. */
   if (action==BEACON_GOOGLE_AUTHORIZE && (!client || !*client)) options.oauth.client_id=eflmail_google_client_id();
   app.google_refreshing=refresh;
   char *error=NULL; google_busy(1);
   conn_on_status(&app,action==BEACON_GOOGLE_AUTHORIZE ? "Complete authorization in your browser. Close cancels." : "Accessing protected Google authorization…");
   app.google=eflmail_google_start(&options,action,google_done,current_app,&error);
   if (!app.google) {
      if (app.managed && !refresh) app.load_pending=0;
      google_busy(0);conn_on_status(&app,error ? error : "Could not start Google setup");free(error);
      if (refresh && app.conn) multi_token_result(NULL);
      app.google_refreshing=0;
   }
}
static void on_google_action(void *data,Evas_Object *obj,void *event)
{
   registry_manual();
   (void)obj; (void)event;
   Eflmail_Google_Action action=(Eflmail_Google_Action)(intptr_t)data;
   char *email=elm_entry_markup_to_utf8(elm_entry_entry_get(app.google_email_entry));
   char *client=elm_entry_markup_to_utf8(elm_entry_entry_get(app.google_client));
   char *secret=elm_entry_markup_to_utf8(elm_entry_entry_get(app.google_secret));
   if (concurrent_enabled) {
      multi_setup_begin(action,email,client,secret);
      free(email);free(client);if (secret) explicit_bzero(secret,strlen(secret));free(secret);return;
   }
   eflmail_google_free(app.google); app.google=NULL;
   reset_account_view();
   google_begin(action,email,client,secret,0);
   free(email); free(client); if (secret) explicit_bzero(secret,strlen(secret)); free(secret);
}
static Evas_Object *google_entry(Evas_Object *box,const char *guide,const char *initial,int password)
{
   Evas_Object *entry=elm_entry_add(box);
   elm_entry_single_line_set(entry,EINA_TRUE); elm_entry_scrollable_set(entry,EINA_TRUE);
   elm_entry_password_set(entry,password); elm_object_part_text_set(entry,"guide",guide);
   if (initial) { char *markup=elm_entry_utf8_to_markup(initial); elm_entry_entry_set(entry,markup); free(markup); }
   evas_object_size_hint_min_set(entry,440,34); evas_object_size_hint_weight_set(entry,EVAS_HINT_EXPAND,0);
   evas_object_size_hint_align_set(entry,EVAS_HINT_FILL,EVAS_HINT_FILL);
   evas_object_show(entry); elm_box_pack_end(box,entry); return entry;
}
static Evas_Object *google_button(Evas_Object *box,const char *text,Eflmail_Google_Action action)
{
   Evas_Object *button=elm_button_add(box); elm_object_text_set(button,text);
   evas_object_smart_callback_add(button,"clicked",on_google_action,(void *)(intptr_t)action);
   evas_object_show(button); elm_box_pack_end(box,button); return button;
}

static void
on_account_popup_deleted(void *data, Evas *evas, Evas_Object *obj, void *event)
{
   (void)evas; (void)obj; (void)event;
   Eflmail_App *a = data;
   if (concurrent_enabled) { account_wizard_cancel(a);multi_setup_cancel(a); }
   if (!concurrent_enabled && a->offline_opening) { cache_reset(); a->offline_opening=0; }
   if (!concurrent_enabled && !a->google_refreshing) { eflmail_google_free(a->google); a->google=NULL; }
   a->google_email_entry=a->google_client=a->google_secret=NULL;
   a->google_signin=a->google_saved=a->google_revoke=NULL;
   a->account_popup = NULL;
   a->setup_path = a->setup_connect = a->setup_error = NULL;
}

static void start_connection_mode(const char *config_path,int offline);
static void start_connection(const char *config_path);

static void
on_setup_connect(void *data, Evas_Object *obj, void *event)
{
   UI_SCOPE((Eflmail_App *)data);
   registry_manual();
   Eflmail_App *a = data;
   (void)obj; (void)event;
   char *path = elm_entry_markup_to_utf8(elm_entry_entry_get(a->setup_path));
   if (!path || !*path) {
      elm_object_text_set(a->setup_error,"Choose an account configuration file");
      free(path);
      return;
   }
   if (concurrent_enabled) {
      if (!multi_open_loaded(NULL,path,0)) { if (a->account_popup) evas_object_del(a->account_popup); }
      else wizard_status(a,"Could not open this configuration. Check the file and try again.");
      free(path);return;
   }
   start_connection(path);
   free(path);
   if (a->account_ready && a->account_popup) evas_object_del(a->account_popup);
}

static void
on_account_clicked(void *data, Evas_Object *obj, void *sig)
{
   UI_SCOPE((Eflmail_App *)data);
   registry_manual();
   html_stop();
   Eflmail_App *a = data;
   if (concurrent_enabled) { account_wizard_open(a);return; }
   Evas_Object *popup, *label, *close;

   (void)obj; (void)sig;
   if (a->account_popup) return;
   popup = elm_popup_add(a->win);
   a->account_popup = popup;
   evas_object_event_callback_add(popup, EVAS_CALLBACK_DEL, on_account_popup_deleted, a);
   label = elm_label_add(popup);
   if (a->account_ready && a->mode == UI_ACCOUNT && !a->google_email) {
      elm_object_part_text_set(popup,"title,text","Account");
      elm_object_text_set(label,a->account_summary ? a->account_summary : "Account details unavailable");
      elm_object_content_set(popup,label);
   } else {
      elm_object_part_text_set(popup,"title,text","Ajouter un compte");
      Evas_Object *box = elm_box_add(popup);
      elm_object_text_set(label,
         "<b>Google account</b><br/>"
         "Browser sign-in requires your registered Desktop client.<br/>"
         "Grant Gmail access; secrets are kept in the desktop keyring.<br/>"
         "See docs/google-oauth.md for registration and scopes.");
      elm_box_pack_end(box,label);
      a->google_email_entry=google_entry(box,"Google account email",a->google_email,0);
      a->google_client=google_entry(box,"Desktop client ID",getenv("BEACON_GOOGLE_CLIENT_ID"),0);
      a->google_secret=google_entry(box,"Desktop client secret (if issued)",NULL,1);
      Evas_Object *buttons=elm_box_add(box); elm_box_horizontal_set(buttons,EINA_TRUE);
      a->google_signin=google_button(buttons,"Sign in in browser",BEACON_GOOGLE_AUTHORIZE);
      a->google_saved=google_button(buttons,"Connect saved account",BEACON_GOOGLE_CONNECT);
      evas_object_show(buttons); elm_box_pack_end(box,buttons);
      Evas_Object *offline_google=elm_button_add(box); elm_object_text_set(offline_google,"Open cached Google account (offline)");
      evas_object_smart_callback_add(offline_google,"clicked",on_google_offline,NULL); evas_object_show(offline_google); elm_box_pack_end(box,offline_google);
      a->google_revoke=google_button(box,"Revoke saved authorization",BEACON_GOOGLE_REVOKE);
      Evas_Object *legacy=elm_label_add(box); elm_object_text_set(legacy,"<br/><b>Other IMAP account</b> — existing configuration file");
      evas_object_show(legacy); elm_box_pack_end(box,legacy);
      a->setup_path = elm_entry_add(box);
      elm_entry_single_line_set(a->setup_path,EINA_TRUE);
      elm_entry_scrollable_set(a->setup_path,EINA_TRUE);
      elm_object_part_text_set(a->setup_path,"guide","Configuration file path");
      evas_object_size_hint_min_set(a->setup_path,440,36);
      evas_object_size_hint_weight_set(a->setup_path,EVAS_HINT_EXPAND,0);
      evas_object_size_hint_align_set(a->setup_path,EVAS_HINT_FILL,EVAS_HINT_FILL);
      evas_object_show(a->setup_path); elm_box_pack_end(box,a->setup_path);
      Evas_Object *offline_config=elm_button_add(box); elm_object_text_set(offline_config,"Open configuration offline");
      evas_object_smart_callback_add(offline_config,"clicked",on_setup_offline,NULL); evas_object_show(offline_config); elm_box_pack_end(box,offline_config);
      a->setup_error = elm_label_add(box);
      elm_label_line_wrap_set(a->setup_error,ELM_WRAP_WORD);
      evas_object_size_hint_min_set(a->setup_error,440,40);
      evas_object_show(a->setup_error); elm_box_pack_end(box,a->setup_error);
      elm_object_content_set(popup,box); evas_object_show(box);
      a->setup_connect = elm_button_add(popup);
      elm_object_text_set(a->setup_connect,"Open configuration");
      evas_object_smart_callback_add(a->setup_connect,"clicked",on_setup_connect,a);
      elm_object_part_content_set(popup,"button2",a->setup_connect);
   }
   close = elm_button_add(popup);
   elm_object_text_set(close, "Close");
   evas_object_smart_callback_add(close, "clicked", on_popup_close_clicked, popup);
   elm_object_part_content_set(popup, "button1", close);
   evas_object_show(label);
   evas_object_smart_callback_add(popup, "dismiss", on_popup_dismissed, NULL);
   evas_object_show(popup);
}

#include "ui_contacts_app.inc"
static void compose_closed(void *data)
{ UI_SCOPE((Eflmail_App *)data); Eflmail_App *a=data;a->compose=NULL;if (a->close_after_compose) { a->close_after_compose=0;main_close_requested(a,NULL,NULL); } else reply_controls(); }
static void compose_save_failed(void *data,Evas_Object *obj,void *event)
{ UI_SCOPE((Eflmail_App *)data); Eflmail_App *a=data;(void)obj;(void)event;
  /* A refused save keeps the application alive: revoke root quitting even
   * when the composer belongs to a hidden account. */
  a->close_after_compose=0;primary_app.quitting=0;conn_on_status(a,"Draft save failed; window kept open with your text"); }
static void compose_view_sent(void *data,Evas_Object *obj,void *event)
{ UI_SCOPE((Eflmail_App *)data);
   Eflmail_App *a=data;(void)obj;(void)event;
   if (!a->compose || !a->compose->google_enabled || a->offline_mode || !a->conn || !a->google_email ||
       strcmp(a->storage_id,a->compose->draft_account) || strcasecmp(a->google_email,a->compose->account.username)) {
      conn_on_status(a,"Reconnect the draft's original Google account before checking Sent.");return;
   }
   int found=-1;
   for (int i=0;i<a->live_count;i++) if (eflmail_connection_folder_role(a->conn,a->live_folders[i])&BEACON_FOLDER_SENT) {
      if (found>=0) { conn_on_status(a,"More than one Sent folder was reported. Choose it explicitly in the folder list.");return; }
      found=i;
   }
   if (found<0) { conn_on_status(a,"No unique Sent folder was reported. Check the provider's folder list; nothing will be appended or resent.");return; }
   Elm_Object_Item *item=eina_list_nth(elm_list_items_get(a->folder_list),(unsigned)found);
   if (item && item!=elm_list_selected_item_get(a->folder_list)) elm_list_item_selected_set(item,EINA_TRUE);
   else on_folder_selected((void *)(intptr_t)found,NULL,NULL);
}
static void on_compose_clicked(void *data, Evas_Object *obj, void *event)
{
   UI_SCOPE((Eflmail_App *)data);
   Eflmail_App *a = data;
   (void)obj; (void)event;
   if (a->compose) { elm_win_raise(a->compose->win); return; }
   if (!a->account_ready) { conn_on_status(a,"Select an account before composing a durable draft");return; }
   a->compose = eflmail_compose_open(a->win, a->account_ready ? &a->account : NULL,
                                    compose_closed, a);
   if (a->compose) {
      evas_object_smart_callback_add(a->compose->win,"draft,save,error",compose_save_failed,a);
      const char *directory=a->history_directory ? a->history_directory : a->google_options.directory;
      int rc=0;
      if (*a->storage_id) rc=eflmail_compose_drafts_set(a->compose,directory,a->storage_id);
      else if (a->profile_key) {
         Eflmail_Stored_Account metadata={.label=a->account.name,.username=a->account.username,.imap_host=a->account.imap_host,.imap_port=a->account.imap_port,.imap_tls=a->account.imap_tls,
            .smtp_host=a->account.smtp_host,.smtp_port=a->account.smtp_port,.smtp_tls=a->account.smtp_tls,.provider=BEACON_PROVIDER_IMAP};
         rc=eflmail_compose_profile_drafts_set(a->compose,directory,a->profile_key,&metadata);
      }
      if (rc<0) conn_on_status(a,"Could not attach durable draft storage");
      evas_object_smart_callback_add(a->compose->win,"contacts,manage",compose_contacts_manage,a);
      if (!rc && contacts_enabled()) {
         char *contacts_path=contacts_directory(a);
         if (eflmail_compose_contacts_set(a->compose,contacts_path,*a->storage_id ? a->storage_id : NULL)) conn_on_status(a,"Contact suggestions are unavailable; you can type addresses.");
         free(contacts_path);
      }
      const char *signatures=getenv("BEACON_SIGNATURES");
      if (!rc && (!signatures || strcmp(signatures,"0"))) {
         char *signature_path=contacts_directory(a);
         if (eflmail_compose_signatures_set(a->compose,signature_path)) conn_on_status(a,"Signature configuration is unavailable.");
         free(signature_path);
      }
      if (!rc && a->google_email) {
         Eflmail_Google_Options options=a->google_options;options.directory=directory;
         rc=eflmail_compose_google_set(a->compose,&options);
         if (rc<0) conn_on_status(a,"Could not bind Google sending to the draft account");
      }
      evas_object_smart_callback_add(a->compose->win,"submission,view,sent",compose_view_sent,a);
      eflmail_compose_send_allowed(a->compose,!rc && !a->offline_mode);
   }
}
#include "ui_reply.inc"

static void main_close_requested(void *data,Evas_Object *obj,void *event)
{
   UI_SCOPE((Eflmail_App *)data);
   Eflmail_App *a=data;(void)obj;(void)event;
   /* Root lifecycle decision first: with a tray icon, closing hides the
    * primary window and reception continues; without one, close means quit. */
   if (!a->quitting && a->tray && !a->tray_lost) { evas_object_hide(a->win); return; }
   /* Final shutdown walks every account-owned contact and compose window
    * through the existing save barriers. */
   if (concurrent_enabled && multi_close_requested()) return;
   if (a->contacts) { a->close_after_contacts=1;eflmail_contacts_ui_request_close(a->contacts);return; }
   if (a->compose) { a->close_after_compose=1;eflmail_compose_request_close(a->compose);return; }
   if (a->tray) { eflmail_tray_free(a->tray); a->tray=NULL; }
   evas_object_del(a->win);
}

void eflmail_ui_activate(void)
{
   /* Raw single-instance callback: always the primary window, independent of
    * whatever account context a pending callback had left current. */
   if (!primary_app.win || primary_app.quitting) return;
   evas_object_show(primary_app.win);
   elm_win_iconified_set(primary_app.win,EINA_FALSE);
   elm_win_raise(primary_app.win);
   elm_win_activate(primary_app.win);
}

#include "ui_tray.inc"

static void calendar_closed(void *data)
{ UI_SCOPE((Eflmail_App *)data); ((Eflmail_App *)data)->calendar = NULL; }
static void on_calendar_clicked(void *data, Evas_Object *obj, void *event)
{
   /* The local calendar is shared by the application, not by an email account. */
   UI_SCOPE(&primary_app);
   Eflmail_App *a = &primary_app; (void)data; (void)obj; (void)event;
   if (a->calendar) { elm_win_raise(a->calendar->win); return; }
   const char *configured = getenv("BEACON_CALENDAR_FILE");
   char *path = NULL, *directory = NULL;
   if (configured) path = strdup(configured);
   else {
      const char *base = getenv("XDG_DATA_HOME"), *home = getenv("HOME");
      if (base && *base) asprintf(&directory,"%s/beacon",base);
      else if (home) asprintf(&directory,"%s/.local/share/beacon",home);
      if (directory && ecore_file_mkpath(directory)) asprintf(&path,"%s/calendar.ics",directory);
   }
   if (path) a->calendar = eflmail_calendar_open(a->win,path,calendar_closed,a);
   else elm_object_text_set(a->status_label,"Could not open calendar data directory");
   free(path); free(directory);
}

static void window_deleted(void *data, Evas *evas, Evas_Object *obj, void *event)
{
   Eflmail_App *a = data;
   (void)evas; (void)obj; (void)event;
   /* Nothing may show or raise the primary window after this point: quitting
    * and tray state live on primary_app only, whichever view is closing. */
   primary_app.quitting=1;layout_closing=1;layout_selector=NULL;settings_menu=NULL;settings_button=NULL;
   tray_menu_close();
   if (concurrent_enabled && !concurrent_closing) { multi_shutdown_views();return; }
   a->close_after_compose=0;
   a->close_after_contacts=0;
   if (a->contacts) evas_object_del(a->contacts->win);
   if (a->account_popup) evas_object_del(a->account_popup);
   registry_shutdown();
   a->reply_button=a->reply_all_button=a->forward_button=NULL;reply_cancel();free(a->reply_identity);a->reply_identity=NULL;
   if (a->compose) evas_object_del(a->compose->win);
   if (a->calendar) evas_object_del(a->calendar->win);
   history_clear(); a->html_banner_text=a->html_controls=a->html_status=a->html_remote=a->html_trust=a->html_link=a->html_link_target=a->html_actions=NULL; a->reader_more=a->reader_advanced=NULL; a->pending_message_selection=NULL; a->attachment_list=a->reader_box=a->reader_panes=a->html_area=a->content_notice=NULL; a->reader=NULL; a->archive_button=a->remove_label_button=a->trash_button=NULL; free(a->label_feedback); a->label_feedback=NULL; a->attachment_button=a->html_button=a->large_button=a->seen_button=a->unread_label=NULL;
   eflmail_google_free(a->google); a->google=NULL;
   eflmail_connection_free(a->conn); a->conn = NULL;
}

/* ---- Connection integration (Milestone 4) ---- */

static void
conn_on_status(void *data, const char *status)
{
   UI_SCOPE((Eflmail_App *)data);
   Eflmail_App *a = data;
   if (a->managed) { snprintf(a->connection_status,sizeof a->connection_status,"%s",status);multi_update(a); }
   char *escaped = escape_markup(status);
   elm_object_text_set(a->status_label, escaped ? escaped : "Status unavailable");
   if (a->setup_error && !a->auto_status) elm_object_text_set(a->setup_error,escaped ? escaped : "Account setup failed");
   if (a->mode == UI_ACCOUNT && !a->message_count)
      elm_entry_entry_set(a->reader,escaped ? escaped : "Account unavailable");
   free(escaped);
   if (!strncmp(status,"Disconnected",12)) a->unread_stale=1;
   seen_controls();
   a->busy = !strncmp(status, "Loading ", 8) || !strncmp(status, "Decoding ", 9);
   elm_object_disabled_set(a->folder_list, a->busy && !a->history);
}

static void
conn_on_login(void *data, int ok, const char *error)
{
   UI_SCOPE((Eflmail_App *)data);
   Eflmail_App *a = data;
   conn_on_status(a, ok ? "Logged in" : (error ? error : "Login failed"));
}

static void clear_live_messages(Eflmail_App *a);

static void
conn_on_folders(void *data, const char **names, int count)
{
   UI_SCOPE((Eflmail_App *)data);
   Eflmail_App *a = data;
   int i;
   unsigned long previous_uid = a->selected_uid;
   char *previous = a->current_folder < a->live_count ?
      strdup(a->live_folders[a->current_folder]) : NULL;

   for (i = 0; i < a->live_count; i++)
      free(a->live_folders[i]);
   free(a->live_folders);
   a->live_folders = NULL;
   a->live_count = 0;

   if (count > 0)
   {
      a->live_folders = calloc(count + 1, sizeof *a->live_folders);
      if (a->live_folders)
      {
         for (i = 0; i < count; i++)
            a->live_folders[i] = strdup(names[i]);
         a->live_count = count;
      }
   }

   elm_list_clear(a->folder_list);
   for (i = 0; i < a->live_count; i++)
   {
      char *name = folder_label(a->live_folders[i]);
      elm_list_item_append(a->folder_list, name ? name : "(folder)", eflmail_ui_icon_add(a->folder_list,"folder"), NULL,
                           on_folder_selected, (void *)(intptr_t)i);
      free(name);
   }
   elm_list_go(a->folder_list);

   a->live = 1;
   a->current_folder = 0;
   Elm_Object_Item *selected = elm_list_first_item_get(a->folder_list);
   if (previous)
      for (i = 0; i < a->live_count; i++)
         if (!strcmp(previous, a->live_folders[i]))
         {
            selected = eina_list_nth(elm_list_items_get(a->folder_list), i);
            a->current_folder = i;
            break;
         }
   free(previous);
   if (selected)
   {
      a->cache_bulk_advancing=1;
      if (a->managed) on_folder_selected((void *)(intptr_t)a->current_folder,a->folder_list,NULL);
      else elm_list_item_selected_set(selected,EINA_TRUE);
      a->cache_bulk_advancing=0;
      a->selected_uid = previous_uid;
   }
   else {
      clear_live_messages(a);
      elm_entry_entry_set(a->reader,"No folders returned by this account");
   }
   if (a->managed) multi_folder_rows(a);
}

static void
clear_live_messages(Eflmail_App *a)
{
   message_list_clear();
   for (int i = 0; i < a->message_count; i++)
   {
      free((char *)a->live_messages[i].subject);
      free((char *)a->live_messages[i].from);
      free((char *)a->live_messages[i].date);
      free(a->live_provider_ids[i]); a->live_provider_ids[i]=NULL;
   }
   a->message_count = 0; memset(a->live_attachment_state,-1,sizeof a->live_attachment_state); memset(a->live_available,0,sizeof a->live_available); memset(a->live_flags,0,sizeof a->live_flags);
   a->selected_uid = a->requested_uid = 0;
}

static void
conn_on_messages(void *data, const Eflmail_Message *messages, int count)
{
   UI_SCOPE((Eflmail_App *)data);
   Eflmail_App *a = data;
   unsigned long previous = a->selected_uid;
   clear_live_messages(a);
   for (int i = 0; i < count && i < 50; i++)
   {
      Eflmail_FixtureMessage *m = &a->live_messages[a->message_count++];
      m->uid = messages[i].uid;
      a->live_flags[i]=(messages[i].seen ? BEACON_STORE_FLAG_SEEN : 0)|(messages[i].draft ? BEACON_STORE_FLAG_DRAFT : 0);
      m->subject = strdup(messages[i].subject);
      m->from = strdup(messages[i].from);
      m->date = strdup(messages[i].date);
      m->body = "Select a message to load its body.";
   }
   a->selected_uid = previous;
   populate_messages();
}

#include "ui_offline.inc"
#include "ui_seen.inc"
#include "ui_labels.inc"
#include "ui_search.inc"

static void history_controls(void)
{
   if (app.search_button) elm_object_disabled_set(app.search_button,!app.history_state.scope.generation);
   seen_controls();
   if (!app.history_bar) return;
   int enabled=(app.history || app.offline_mode) && app.history_state.scope.generation && !app.history_navigation;
   elm_object_disabled_set(app.history_older,!enabled || app.history_end || !app.message_count);
   elm_object_disabled_set(app.history_newer,!enabled || !app.message_count || app.live_messages[0].uid==app.history_state.last_uid);
   elm_object_disabled_set(app.history_newest,!enabled);
   char line[160];
   snprintf(line,sizeof line,"%lu headers synchronized%s",app.history_synced,app.history_state.headers_complete ? " — complete" : " — loading…");
   if (!app.offline_mode) { elm_object_text_set(app.history_label,line);elm_object_tooltip_text_set(app.history_label,line); }
}
static void history_drive(void)
{
   if (!app.history || eflmail_history_busy(app.history)) return;
   if (app.history_want_page) {
      app.history_want_page=0;
      if (eflmail_history_read(app.history,app.history_cursor,app.history_newer_direction)<0)
         elm_object_text_set(app.history_label,"Could not read persistent history");
   } else if (app.history_ack) {
      app.history_ack=0; eflmail_connection_history_next(app.conn);
   }
}
static void history_stored(void *data,const Eflmail_History_Result *r,const char *error)
{
   UI_SCOPE((Eflmail_App *)data);
   (void)data;
   if (error) {
      app.unread_stale=1;unread_status();
      eflmail_connection_history_stop(app.conn); app.history_navigation=app.history_ack=0;
      char *safe=escape_markup(error); elm_object_text_set(app.history_label,safe ? safe : "History storage failed");elm_object_tooltip_text_set(app.history_label,safe ? safe : "History storage failed"); free(safe);
      elm_object_disabled_set(app.history_older,EINA_TRUE); elm_object_disabled_set(app.history_newer,EINA_TRUE);
      elm_object_disabled_set(app.history_newest,EINA_TRUE); return;
   }
   if (r->serial!=app.history_serial) return;
   app.history_state=r->state; memcpy(app.storage_id,r->state.scope.account_id,33);
   if (!app.body_cache) cache_create();
   app.cache_need_stats=1;
   if (!r->read) {
      if (r->state.headers_complete) app.unread_stale=0;
      app.history_ack=1;
      if (!app.history_page_loaded || app.history_waiting_page) app.history_want_page=1;
   } else {
      app.history_navigation=0;
      if (r->page->count || (!app.history_page_loaded && r->state.headers_complete)) {
         clear_live_messages(&app);
         for (size_t i=0;i<r->page->count;i++) {
            const Eflmail_Stored_Message *row=&r->page->rows[i];
            Eflmail_FixtureMessage *m=&app.live_messages[app.message_count++];
            *m=(Eflmail_FixtureMessage){.uid=row->uid,.subject=strdup(row->subject),.from=strdup(row->sender),
               .date=strdup(row->date),.body="Select a message to load its body."};
            app.live_flags[i]=row->flags;
            app.live_provider_ids[i]=row->provider_id ? strdup(row->provider_id) : NULL;
            app.live_available[i]=(row->body_cached ? 1 : 0)|(row->body_pinned ? 2 : 0)|(row->body_blocked ? 4 : 0);
         }
         app.history_page_loaded=1; app.history_waiting_page=0;
         app.history_end=r->state.headers_complete && r->page->count<50;
         populate_messages();
      } else if (!r->page->count && !r->state.headers_complete) {
         app.history_waiting_page=1; app.history_navigation=1;
      } else if (!app.history_newer_direction) app.history_end=1;
   }
   history_controls(); history_drive(); cache_drive();
}
static void history_clear(void)
{
   app.unread_stale=1;
   search_close();
   labels_reset();
   app.seen_pending=app.seen_cache_pending=0;
   content_set(0,NULL);
   cache_reset();
   eflmail_history_free(app.history); app.history=NULL;
   memset(&app.history_state,0,sizeof app.history_state);
   if (app.search_button) elm_object_disabled_set(app.search_button,EINA_TRUE);
   app.history_serial=0; app.history_ack=app.history_want_page=app.history_waiting_page=0;
   app.history_navigation=app.history_end=app.history_page_loaded=0;
   app.history_cursor=0; app.history_newer_direction=0; app.history_synced=0;
   if (app.history_bar && app.history_bar_visible) {
      elm_box_unpack(app.history_box,app.history_bar); evas_object_hide(app.history_bar); app.history_bar_visible=0;
   }
}
static void conn_on_selected(void *data,const char *mailbox,uint32_t validity)
{
   UI_SCOPE((Eflmail_App *)data);
   (void)data; (void)mailbox;
   history_clear();
   if (validity) clear_live_messages(&app);
   else {
      elm_box_pack_end(app.history_box,app.history_bar); evas_object_show(app.history_bar); app.history_bar_visible=1;
      elm_object_text_set(app.history_label,"UIDVALIDITY missing — history unavailable");
      elm_object_disabled_set(app.history_newest,EINA_TRUE); elm_object_disabled_set(app.history_newer,EINA_TRUE);
      elm_object_disabled_set(app.history_older,EINA_TRUE);
   }
}
static void conn_on_history(void *data,const Eflmail_History_Page *page)
{
   UI_SCOPE((Eflmail_App *)data);
   (void)data;
   if (page->first) {
      history_clear(); clear_live_messages(&app);
      Eflmail_History_Config config={.directory=app.history_directory ? app.history_directory : app.google_options.directory,
         .account_id=*app.storage_id ? app.storage_id : NULL,.profile_key=app.profile_key,
         .metadata={.label=app.account.name,.username=app.account.username,.imap_host=app.account.imap_host,
            .imap_port=app.account.imap_port,.imap_tls=app.account.imap_tls,.smtp_host=app.account.smtp_host,
            .smtp_port=app.account.smtp_port,.smtp_tls=app.account.smtp_tls,.provider=BEACON_PROVIDER_IMAP}};
      app.history=eflmail_history_new(&config,history_stored,current_app);
      app.history_serial=page->serial; app.history_cursor=0;
      elm_box_pack_end(app.history_box,app.history_bar); evas_object_show(app.history_bar); app.history_bar_visible=1;
   }
   app.history_remote=page->total;
   app.history_synced=page->total ? page->total-page->first_sequence+1 : 0;
   if (!app.history || eflmail_history_write(app.history,page)<0) {
      eflmail_connection_history_stop(app.conn); elm_object_text_set(app.history_label,"Could not queue persistent history"); return;
   }
   elm_object_disabled_set(app.folder_list,EINA_FALSE); history_controls();
}
static void conn_on_change(void *data,unsigned long count)
{
   UI_SCOPE((Eflmail_App *)data);
   (void)data;
   app.unread_stale=1;app.observed_count=0;unread_status();
   if (app.history && count<app.history_remote) {
      history_clear(); clear_live_messages(&app); elm_entry_entry_set(app.reader,"Mailbox changed — reloading history…");
   }
   app.history_remote=count;
}
static void on_history_page(void *data,Evas_Object *obj,void *event)
{
   (void)obj; (void)event;
   if ((!app.history && !app.offline_mode) || app.history_navigation) return;
   int direction=(int)(intptr_t)data;
   app.history_cursor=direction==0 ? 0 : !app.message_count ? 0 :
      (uint32_t)app.live_messages[direction>0 ? 0 : app.message_count-1].uid;
   app.history_newer_direction=direction>0;
   app.history_navigation=1; app.history_want_page=1; app.history_waiting_page=0;
   history_controls();
   if (app.offline_mode) { app.cache_page_pending=1; cache_drive(); } else history_drive();
}
static void on_history_reload(void *data,Evas_Object *obj,void *event)
{
   (void)data; (void)obj; (void)event;
   if (app.offline_mode && app.current_folder<app.live_count) { history_clear(); cache_select_folder(); return; }
   if (app.conn && app.current_folder<app.live_count) {
      history_clear(); clear_live_messages(&app);
      eflmail_connection_select(app.conn,app.live_folders[app.current_folder]);
   }
}

static void
conn_on_body(void *data, unsigned long uid, const char *body, const char *error)
{
   UI_SCOPE((Eflmail_App *)data);
   Eflmail_App *a = data;
   int requested=a->requested_uid==uid;
   if (a->cache_network_uid==uid) a->cache_network_uid=0;
   if (requested) a->requested_uid=0;
   if (a->selected_uid != uid) {
      if (!a->body_cache || requested) request_selected_body();
      cache_drive();reply_controls(); return;
   }
   for (int i = 0; i < a->message_count; i++)
      if (a->live_messages[i].uid == uid)
         render_message(&a->live_messages[i], body ? body :
                        (error ? error : "Message body unavailable"));
   cache_drive();reply_controls();
}

static void
reset_account_view(void)
{
   app.close_after_compose=0;reply_cancel();free(app.reply_identity);app.reply_identity=NULL;
   if (app.compose) eflmail_compose_send_allowed(app.compose,0);
   /* An open composer retains its original account and durable draft context. */
   history_clear(); app.cache_bulk_started=app.cache_bulk_active=app.cache_failed=app.cache_paused=0; app.offline_mode=app.offline_opening=0; free(app.config_path); app.config_path=NULL; app.storage_id[0]=0; free(app.profile_key); app.profile_key=NULL;
   free(app.google_email); app.google_email=NULL;
   if (app.google_token) explicit_bzero(app.google_token,strlen(app.google_token));
   free(app.google_token); app.google_token=NULL;
   /* Detach the old session before clearing account-owned rows. */
   eflmail_connection_free(app.conn); app.conn = NULL;
   clear_live_messages(&app);
   elm_list_clear(app.folder_list);
   for (int i = 0; i < app.live_count; i++) free(app.live_folders[i]);
   free(app.live_folders); app.live_folders = NULL; app.live_count = 0;
   if (app.account_ready) eflmail_account_free(&app.account);
   app.account_ready = 0;
   free(app.account_summary); app.account_summary = NULL;
   app.mode = UI_ACCOUNT; app.live = 1; app.current_folder = 0;
   elm_object_text_set(app.account_button,"Ajouter un compte");
   elm_entry_entry_set(app.reader,"Connecting…");
   show_workspace(0);

}

static void
start_loaded_account(const Eflmail_Account *loaded,const char *config_path,int offline,int saved)
{
   if (concurrent_enabled) { multi_open_loaded(loaded,config_path,offline);return; }
   Eflmail_Account acc;
   Eflmail_Connection_Cbs cbs = {0};
   Eflmail_Connection *conn;
   char *err = NULL;
   const char *password;

   eflmail_google_free(app.google); app.google=NULL;
   reset_account_view();

   eflmail_account_init(&acc);
   if (loaded) {
      acc=*loaded;acc.name=g_strdup(loaded->name);acc.username=g_strdup(loaded->username);
      acc.imap_host=g_strdup(loaded->imap_host);acc.smtp_host=g_strdup(loaded->smtp_host);acc.password=g_strdup(loaded->password);
   } else if (eflmail_config_parse_file(config_path, &acc, &err) != 0)
   {
      conn_on_status(&app,err ? err : "Configuration parse error");
      free(err);
      eflmail_account_free(&acc);
      return;
   }

   char *host = escape_markup(acc.imap_host);
   char *user = escape_markup(acc.username);
   if (host && user)
      asprintf(&app.account_summary, "IMAP: %s:%d (%s)<br/>User: %s",
               host, acc.imap_port, acc.imap_tls ? "TLS" : "plain TCP", user);
   free(host);
   free(user);
   password = acc.password;
   if (!saved && !offline && !password) password = getenv("BEACON_PASSWORD");
   if (!acc.password && password) acc.password = strdup(password);

   cbs.user_data = &app;
   cbs.on_status = conn_on_status;
   cbs.on_seen = conn_on_seen; cbs.on_labels=conn_on_labels;cbs.on_flags=conn_on_flags;
   cbs.on_login = conn_on_login;
   cbs.on_folders = conn_on_folders;
   cbs.on_messages = conn_on_messages;
   cbs.on_content=conn_on_content; cbs.on_body = conn_on_body; cbs.on_raw_body=conn_on_raw_body;
   cbs.on_history=conn_on_history; cbs.on_mailbox_selected=conn_on_selected; cbs.on_mailbox_change=conn_on_change;

   conn = offline ? NULL : eflmail_connection_new(acc.imap_host, acc.imap_port, acc.imap_tls,
                                 acc.username, password, &cbs);
   char *canonical=g_canonicalize_filename(config_path,NULL);
   app.profile_key=g_compute_checksum_for_string(G_CHECKSUM_SHA256,canonical,-1); g_free(canonical);
   app.config_path=strdup(config_path);
   app.account = acc;
   app.account_ready = 1;
   if (!saved) registry_register(config_path,&app.account);
   elm_object_text_set(app.account_button,"Account…");
   show_workspace(1);
   if (offline) { cache_open(); return; }
   if (!conn)
   {
      elm_object_text_set(app.status_label, "Could not create connection");
      return;
   }
   app.conn = conn;
   eflmail_connection_history_set(conn,1);
   eflmail_connection_start(conn);
}

static void start_connection_mode(const char *path,int offline) { start_loaded_account(NULL,path,offline,0); }
static void start_connection(const char *path) { start_connection_mode(path,0); }

static void google_token_needed(void *data)
{
   (void)data;
   if (app.google_token && app.google_expiry>time(NULL)+30) {
      eflmail_connection_oauth_token(app.conn,app.google_token);
      explicit_bzero(app.google_token,strlen(app.google_token)); free(app.google_token); app.google_token=NULL;
   } else google_begin(BEACON_GOOGLE_CONNECT,app.google_email,NULL,NULL,1);
}
#ifdef BEACON_TESTING
static const char *google_imap_host="127.0.0.1";
static int google_imap_port,google_imap_tls;
#else
static const char *const google_imap_host="imap.gmail.com";
static const int google_imap_port=993,google_imap_tls=1;
#endif
static void start_google_connection(const Eflmail_Google_Result *r)
{
   if (multi_google_result(r)) return;
   /* Copy borrowed credentials before closing the setup popup. */
   char *email=strdup(r->email),*token=strdup(r->access_token); time_t expiry=r->expires_at;
   char stored_id[33]; memcpy(stored_id,r->account_id,33);
   reset_account_view(); memcpy(app.storage_id,stored_id,33); app.google_email=email; app.google_token=token; app.google_expiry=expiry;
   app.registry_connect_id[0]=0;registry_remember(stored_id,-1);
   eflmail_account_init(&app.account);
   app.account.name=strdup(email); app.account.username=strdup(email); app.account.imap_host=strdup(google_imap_host); app.account.imap_port=google_imap_port; app.account.imap_tls=google_imap_tls;
   app.account.smtp_host=strdup("smtp.gmail.com"); app.account_ready=1;
   char *safe=escape_markup(email); asprintf(&app.account_summary,"Google: %s (OAuth, TLS)",safe ? safe : "account"); free(safe);
   Eflmail_Connection_Cbs cbs={.user_data=&app,.on_status=conn_on_status,.on_login=conn_on_login,
      .on_folders=conn_on_folders,.on_messages=conn_on_messages,.on_body=conn_on_body,.on_content=conn_on_content,.on_raw_body=conn_on_raw_body,
      .on_history=conn_on_history,.on_mailbox_selected=conn_on_selected,.on_mailbox_change=conn_on_change,.on_seen=conn_on_seen,.on_labels=conn_on_labels,.on_flags=conn_on_flags};
   app.conn=eflmail_connection_new(app.account.imap_host,app.account.imap_port,app.account.imap_tls,email,NULL,&cbs);
   if (!app.conn || eflmail_connection_oauth_set(app.conn,google_token_needed,NULL)) {
      conn_on_status(&app,"Could not create Google IMAP session"); return;
   }
   elm_object_text_set(app.account_button,"Account…"); show_workspace(1);
   if (app.account_popup) evas_object_del(app.account_popup);
   eflmail_connection_history_set(app.conn,1);
   eflmail_connection_start(app.conn);
}

static void mail_view_create(Evas_Object *win,int demo)
{
   Evas_Object *panes,*inner,*folders;int i;
   int common=ui_common_callbacks;ui_common_callbacks=0;
   /* Managed accounts already navigate through the shared account tree.
    * An empty split ratio cannot hide a list whose theme enforces a minimum. */
   panes = app.managed ? elm_box_add(win) : elm_panes_add(win);
   app.mail_layout = panes;
   fill(panes);
   if (!app.managed) elm_panes_content_left_size_set(panes,.20);

   folders = elm_list_add(win);
   fill(folders);
   app.folder_list = folders;evas_object_data_set(folders,"beacon-context",current_app);
   if (demo) /* Fixtures are opt-in and never an account fallback. */
      for (i = 0; i < FIXTURE_COUNT(fixture_folders); i++)
         elm_list_item_append(folders, fixture_folders[i].name, NULL, NULL,
                              on_folder_selected, (void *)(intptr_t)i);
   elm_list_go(folders);
   if (app.managed) evas_object_hide(folders);
   else elm_object_part_content_set(panes,"left",folders);

   inner = elm_panes_add(win);app.message_panes=inner;
   fill(inner);layout_apply_view(current_app);
   if (app.managed) elm_box_pack_end(panes,inner);
   else elm_object_part_content_set(panes,"right",inner);

   app.messages = elm_genlist_add(win);evas_object_data_set(app.messages,"beacon-context",current_app);
   evas_object_smart_callback_add(app.messages,"realized",on_message_realized,NULL);
   elm_genlist_mode_set(app.messages,ELM_LIST_COMPRESS);
   elm_genlist_homogeneous_set(app.messages,EINA_TRUE);
   fill(app.messages);
   app.history_box=elm_box_add(win); fill(app.history_box);
   if (app.managed) {
      app.status_label=elm_label_add(app.history_box);elm_label_line_wrap_set(app.status_label,ELM_WRAP_WORD);
      evas_object_size_hint_align_set(app.status_label,EVAS_HINT_FILL,.5);
      /* Status lives in the account tree; keep this label for controllers. */
   }
   Evas_Object *table_header=eflmail_mail_header_add(app.history_box);
   if (table_header) elm_box_pack_end(app.history_box,table_header);
   elm_box_pack_end(app.history_box,app.messages);
   app.history_bar=elm_box_add(win);
   evas_object_size_hint_weight_set(app.history_bar,EVAS_HINT_EXPAND,0);
   evas_object_size_hint_align_set(app.history_bar,EVAS_HINT_FILL,EVAS_HINT_FILL);
   Evas_Object *details=elm_box_add(win);elm_box_horizontal_set(details,EINA_TRUE);
   evas_object_size_hint_weight_set(details,EVAS_HINT_EXPAND,0);evas_object_size_hint_align_set(details,EVAS_HINT_FILL,.5);
   elm_box_padding_set(details,12,0);evas_object_show(details);elm_box_pack_end(app.history_bar,details);
   app.history_label=elm_label_add(win);elm_label_ellipsis_set(app.history_label,EINA_TRUE);
   evas_object_size_hint_weight_set(app.history_label,EVAS_HINT_EXPAND,0);evas_object_size_hint_align_set(app.history_label,EVAS_HINT_FILL,.5);
   evas_object_show(app.history_label);elm_box_pack_end(details,app.history_label);
   app.unread_label=elm_label_add(win); elm_label_ellipsis_set(app.unread_label,EINA_TRUE);
   elm_object_tooltip_text_set(app.unread_label,"Cached unread messages across all stored folders, including Trash/Junk. Copies in Gmail labels count once. Unvisited folders are outside this partial count; offline or stale values are not a live server total.");
   evas_object_size_hint_weight_set(app.unread_label,EVAS_HINT_EXPAND,0);
   evas_object_size_hint_align_set(app.unread_label,EVAS_HINT_FILL,0.5); evas_object_show(app.unread_label); elm_box_pack_end(details,app.unread_label);
   app.cache_label=elm_label_add(win); elm_label_ellipsis_set(app.cache_label,EINA_TRUE);
   evas_object_size_hint_weight_set(app.cache_label,EVAS_HINT_EXPAND,0); evas_object_size_hint_align_set(app.cache_label,EVAS_HINT_FILL,EVAS_HINT_FILL);
   evas_object_show(app.cache_label); elm_box_pack_end(details,app.cache_label);
   Evas_Object *page_buttons=elm_table_add(win);app.history_actions=page_buttons;elm_table_padding_set(page_buttons,4,2);evas_object_show(page_buttons);
   const char *names[]={"Newest","Newer","Older"}; Evas_Object **targets[]={&app.history_newest,&app.history_newer,&app.history_older};
   const int directions[]={0,1,-1};
   for (int page=0;page<3;page++) {
      Evas_Object *button=elm_button_add(win); *targets[page]=button; elm_object_text_set(button,names[page]);
      evas_object_smart_callback_add(button,"clicked",on_history_page,(void *)(intptr_t)directions[page]);
      evas_object_show(button); elm_table_pack(page_buttons,button,page,0,1,1);
   }
   Evas_Object *reload=elm_button_add(win);app.history_reload=reload; elm_object_text_set(reload,"Reload");eflmail_action_icon_set(reload,"view-refresh");
   evas_object_smart_callback_add(reload,"clicked",on_history_reload,NULL); evas_object_show(reload); elm_table_pack(page_buttons,reload,3,0,1,1);
   elm_box_pack_end(app.history_bar,page_buttons);
   elm_object_part_content_set(inner, "left", app.history_box);

   app.reader = elm_entry_add(win);
   fill(app.reader);
   elm_entry_editable_set(app.reader, EINA_FALSE);
   elm_entry_scrollable_set(app.reader, EINA_TRUE);
   Evas_Object *reader_box=elm_box_add(win); app.reader_box=reader_box; fill(reader_box);
   app.content_bar=elm_box_add(win);
   /* Primary actions fit a narrow pane; advanced retrieval expands on demand. */
   elm_box_horizontal_set(app.content_bar,EINA_FALSE);
   evas_object_size_hint_align_set(app.content_bar,EVAS_HINT_FILL,EVAS_HINT_FILL); evas_object_show(app.content_bar);
   elm_box_pack_end(reader_box,app.content_bar);
   app.attachment_button=content_button("Attachments",on_attachments);
   app.html_button=content_button("View HTML",on_html);
   app.large_button=content_button("Retrieve larger message",on_large_body);
   app.reader_more=content_button("More…",on_reader_more);
   app.seen_button=content_button("Read",on_seen_clicked);
   app.reply_button=content_button("Reply",on_reply_clicked);
   Evas_Object *primary_actions=elm_table_add(win);app.reader_actions=primary_actions;elm_table_padding_set(primary_actions,4,2);
   evas_object_size_hint_align_set(primary_actions,EVAS_HINT_FILL,0.5);
   elm_box_unpack(app.content_bar,app.attachment_button); elm_box_unpack(app.content_bar,app.html_button);
   elm_box_unpack(app.content_bar,app.reader_more);
   elm_box_unpack(app.content_bar,app.seen_button);elm_box_unpack(app.content_bar,app.reply_button);
   elm_table_pack(primary_actions,app.attachment_button,0,0,1,1); elm_table_pack(primary_actions,app.html_button,1,0,1,1);
   elm_table_pack(primary_actions,app.reader_more,2,0,1,1);
   elm_table_pack(primary_actions,app.seen_button,3,0,1,1);elm_table_pack(primary_actions,app.reply_button,4,0,1,1);
   app.reader_advanced=elm_box_add(win);
   evas_object_size_hint_align_set(app.reader_advanced,EVAS_HINT_FILL,0.5);
   elm_box_unpack(app.content_bar,app.large_button); elm_box_pack_end(app.reader_advanced,app.large_button);
   Evas_Object *reply_actions=elm_box_add(win);elm_box_horizontal_set(reply_actions,EINA_TRUE);evas_object_size_hint_align_set(reply_actions,EVAS_HINT_FILL,.5);elm_box_pack_end(app.reader_advanced,reply_actions);evas_object_show(reply_actions);
   app.reply_all_button=elm_button_add(win);elm_object_text_set(app.reply_all_button,"Reply all");evas_object_smart_callback_add(app.reply_all_button,"clicked",on_reply_clicked,(void *)(intptr_t)BEACON_REPLY_ALL);elm_box_pack_end(reply_actions,app.reply_all_button);evas_object_show(app.reply_all_button);
   app.forward_button=elm_button_add(win);elm_object_text_set(app.forward_button,"Forward");elm_object_tooltip_text_set(app.forward_button,"Prepare a text-only forward. Original formatting, images and attachments are not included.");evas_object_smart_callback_add(app.forward_button,"clicked",on_reply_clicked,(void *)(intptr_t)BEACON_FORWARD);elm_box_pack_end(reply_actions,app.forward_button);evas_object_show(app.forward_button);
   app.archive_button=elm_button_add(win); elm_object_text_set(app.archive_button,"Archive (remove Inbox)");
   evas_object_smart_callback_add(app.archive_button,"clicked",on_label_clicked,(void *)(intptr_t)BEACON_LABEL_ARCHIVE);
   app.remove_label_button=elm_button_add(win); elm_object_text_set(app.remove_label_button,"Remove this label");
   evas_object_smart_callback_add(app.remove_label_button,"clicked",on_label_clicked,(void *)(intptr_t)BEACON_LABEL_REMOVE);
   app.trash_button=elm_button_add(win);elm_object_text_set(app.trash_button,"Move to Trash");
   evas_object_smart_callback_add(app.trash_button,"clicked",on_label_clicked,(void *)(intptr_t)BEACON_LABEL_TRASH);
   Evas_Object *label_buttons[]={app.archive_button,app.remove_label_button,app.trash_button};
   for (unsigned i=0;i<3;i++) { evas_object_size_hint_align_set(label_buttons[i],EVAS_HINT_FILL,.5); elm_box_pack_end(app.reader_advanced,label_buttons[i]); evas_object_show(label_buttons[i]); }
   elm_object_tooltip_text_set(app.archive_button,"Gmail: remove only Inbox; keep other labels and the message in All Mail.");
   elm_object_tooltip_text_set(app.remove_label_button,"Gmail: remove only the selected custom label; keep Inbox and all other labels.");
   elm_object_tooltip_text_set(app.trash_button,"Gmail: move this message to the discovered Trash folder. Gmail normally permanently deletes Trash after 30 days. Archive keeps mail instead.");
   eflmail_action_icon_set(app.attachment_button,"mail-attachment");
   eflmail_action_icon_set(app.html_button,"text-html");
   eflmail_action_icon_set(app.large_button,"go-down");
   eflmail_action_icon_set(app.reader_more,"view-more");
   eflmail_action_icon_set(app.reply_button,"mail-reply-sender");
   eflmail_action_icon_set(app.reply_all_button,"mail-reply-all");
   eflmail_action_icon_set(app.forward_button,"mail-forward");
   eflmail_action_icon_set(app.archive_button,"mail-archive");
   eflmail_action_icon_set(app.trash_button,"user-trash");
   eflmail_action_icon_set(app.remove_label_button,"list-remove");
   elm_box_pack_start(app.content_bar,primary_actions); evas_object_show(primary_actions);
   app.reader_panes=elm_panes_add(win); fill(app.reader_panes);
   elm_panes_horizontal_set(app.reader_panes,EINA_TRUE);
   elm_object_part_content_set(app.reader_panes,"left",app.reader);
   elm_box_pack_end(reader_box,app.reader_panes);
   attachments_create();
   app.content_notice=elm_label_add(win); elm_label_line_wrap_set(app.content_notice,ELM_WRAP_WORD);
   evas_object_size_hint_weight_set(app.content_notice,EVAS_HINT_EXPAND,0);
   evas_object_size_hint_align_set(app.content_notice,EVAS_HINT_FILL,EVAS_HINT_FILL);
   elm_object_part_content_set(inner, "right", reader_box);
   content_set(0,NULL);

   layout_apply_view(current_app);
   ui_common_callbacks=common;
}

#include "ui_multi.inc"
#include "ui_layout.inc"
#include "ui_accounts.inc"
#include "ui_settings.inc"
#include "ui_account_wizard.inc"

/* ---- UI entry point ---- */

int
eflmail_ui_run(int argc, char **argv)
{
   Evas_Object *win, *root, *topbar;
   Evas_Object *status, *btn;
   int i;
   int offline_start=argc==3 && !strcmp(argv[1],"--offline");
   if ((!offline_start && argc > 2) || (argc == 2 && !strcmp(argv[1],"--demo") && app.account_ready)) {
      fprintf(stderr,"Usage: beacon [--demo | configuration-file | --offline configuration-file]\n");
      return 2;
   }
   int demo = argc == 2 && !strcmp(argv[1],"--demo");
   const char *restore=getenv("BEACON_RESTORE_ACCOUNTS"),*concurrent=getenv("BEACON_CONCURRENT_ACCOUNTS");
   int saved_accounts=!demo && (!restore || strcmp(restore,"0"));
   concurrent_enabled=saved_accounts && (!concurrent || strcmp(concurrent,"0"));
   app.managed=concurrent_enabled;app.view_visible=1;
   app.mode = demo ? UI_DEMO : UI_WELCOME;
   app.live = 0;
   if (!app.google_options.oauth.authorize_url) eflmail_oauth_google_config(&app.google_options.oauth);
   app.google_options.open_browser=1;

   elm_policy_set(ELM_POLICY_QUIT, ELM_POLICY_QUIT_LAST_WINDOW_CLOSED);
   ecore_con_init(); /* Ecore_Con needs its own init (also inits Ecore) */

   ui_common_callbacks=1;
   win = elm_win_util_standard_add("beacon", "Beacon");
   elm_win_autodel_set(win, EINA_FALSE);
   evas_object_smart_callback_add(win,"delete,request",main_close_requested,&app);
   app.win = win;
   evas_object_event_callback_add(win, EVAS_CALLBACK_DEL, window_deleted, &app);

   topbar = elm_box_add(win);
   elm_box_horizontal_set(topbar, EINA_TRUE);
   evas_object_size_hint_weight_set(topbar, EVAS_HINT_EXPAND, 0.0);
   evas_object_size_hint_align_set(topbar, EVAS_HINT_FILL, EVAS_HINT_FILL);
   evas_object_show(topbar);

   status = elm_label_add(win);
   elm_object_text_set(status,demo ? "DEMO — synthetic data (no account or connection)" : "Aucun compte configuré");
   app.status_label = status;
   evas_object_size_hint_weight_set(status, EVAS_HINT_EXPAND, 0.0);
   evas_object_size_hint_align_set(status, EVAS_HINT_FILL, EVAS_HINT_FILL);
   evas_object_show(status);
   /* A separate status line leaves room for the named toolbar actions. */

   btn = elm_button_add(win);
   elm_object_text_set(btn, "Ajouter un compte");eflmail_action_icon_set(btn,"contact-new");
   app.account_button = btn;
   evas_object_show(btn);
   evas_object_smart_callback_add(btn, "clicked", on_account_clicked, &app);
   /* Account configuration is packed into the settings menu below. */

   btn = elm_button_add(win);
   elm_object_text_set(btn, "Compose…");eflmail_action_icon_set(btn,"mail-message-new");
   evas_object_show(btn);
   evas_object_smart_callback_add(btn, "clicked", on_compose_clicked, &app);
   elm_box_pack_end(topbar, btn);

   btn = elm_button_add(win);
   elm_object_text_set(btn,"Calendar…");eflmail_action_icon_set(btn,"x-office-calendar"); evas_object_show(btn);
   evas_object_smart_callback_add(btn,"clicked",on_calendar_clicked,&app); elm_box_pack_end(topbar,btn);

   if (contacts_enabled()) {
      btn=elm_button_add(win);elm_object_text_set(btn,"Contacts…");eflmail_action_icon_set(btn,"address-book-new");evas_object_show(btn);
      evas_object_smart_callback_add(btn,"clicked",on_contacts_clicked,&app);elm_box_pack_end(topbar,btn);
   }

   btn=elm_button_add(win); app.search_button=btn; elm_object_text_set(btn,"Search…");eflmail_action_icon_set(btn,"system-search"); evas_object_show(btn);
   elm_object_disabled_set(btn,EINA_TRUE);
   elm_object_tooltip_text_set(btn,"Search local sender/subject history after opening a connected or cached folder. Bodies and server-only mail are not searched yet.");
   evas_object_smart_callback_add(btn,"clicked",on_search_clicked,NULL); elm_box_pack_end(topbar,btn);

   root = elm_box_add(win);
   app.root = root;
   fill(root);
   elm_win_resize_object_add(win, root);
   elm_box_pack_end(root, topbar);
   elm_box_pack_end(root, status);
   settings_widgets(topbar,saved_accounts);

   app.welcome = elm_box_add(win);
   fill(app.welcome);
   elm_box_align_set(app.welcome,0.5,0.5);
   elm_box_padding_set(app.welcome,0,18);
   Evas_Object *intro = elm_label_add(win);
   elm_object_text_set(intro,"<b>Bienvenue dans Beacon</b><br/>Ajoutez un compte pour afficher vos messages.");
   evas_object_show(intro); elm_box_pack_end(app.welcome,intro);
   app.add_account = elm_button_add(win);
   elm_object_text_set(app.add_account,"Ajouter un compte");eflmail_action_icon_set(app.add_account,"contact-new");
   evas_object_smart_callback_add(app.add_account,"clicked",on_account_clicked,&app);
   evas_object_show(app.add_account); elm_box_pack_end(app.welcome,app.add_account);

   mail_view_create(win,demo);ui_common_callbacks=0;
   multi_init(root,status);
   layout_start();
   if (saved_accounts) registry_start(argc==1 && !app.account_ready);
   if (demo) {
      show_workspace(1);
      populate_messages();
   } else {
      show_workspace(0);
      populate_messages();
      if (offline_start) start_connection_mode(argv[2],1);
      else if (argc == 2) start_connection(argv[1]);
   }

   evas_object_resize(win, 1000, 600);
   evas_object_show(win);
   {
      char *tray_error=NULL;
      primary_app.tray=eflmail_tray_new(tray_activated,tray_toggle,tray_quit_cb,tray_lost,&primary_app,&tray_error);
      /* Never write into the status bar: onboarding and demo scenarios own
       * it. The reason goes to stderr, where launchers and journals see it. */
      if (!primary_app.tray && tray_error && *tray_error)
         fprintf(stderr,"tray: %s\n",tray_error);
      free(tray_error);
   }

   elm_run();
   eflmail_tray_free(primary_app.tray); primary_app.tray=NULL;
   tray_menu_close();
   /* Finish cancelled renderer workers while Ecore still owns child events. */
   while (html_workers || eflmail_search_active() || eflmail_drafts_active() || eflmail_reply_work_active() || eflmail_google_active() || eflmail_accounts_active() || eflmail_attachment_load_active() || eflmail_contact_work_active() || eflmail_signature_work_active() || eflmail_sessions_pending() || attachment_saves || eflmail_autoconfig_active() || eflmail_ui_preferences_active()) ecore_main_loop_iterate_may_block(EINA_TRUE);
   eflmail_ui_preferences_free(layout_preferences);layout_preferences=NULL;
   if (concurrent_enabled) { multi_cleanup();ecore_con_shutdown();return 0; }
   eflmail_content_unref(app.content); app.content=NULL;
   eflmail_history_free(app.history); app.history=NULL;
   eflmail_connection_free(app.conn);
   /* Widgets are already deleted when the last window closes. */
   for (i = 0; i < app.message_count; i++)
   {
      free((char *)app.live_messages[i].subject);
      free((char *)app.live_messages[i].from);
      free((char *)app.live_messages[i].date);
   }
   for (i = 0; i < app.live_count; i++) free(app.live_folders[i]);
   free(app.live_folders);
   free(app.account_summary);
   eflmail_google_free(app.google); app.google=NULL;
   free(app.google_email); free(app.profile_key); free(app.config_path);
   if (app.google_token) explicit_bzero(app.google_token,strlen(app.google_token));
   free(app.google_token);
   if (app.account_ready) eflmail_account_free(&app.account);
   ecore_con_shutdown();
   return 0;
}
