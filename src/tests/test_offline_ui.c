#include "../ui.c"
static int phase,ticks,completed,failures,wait_ticks,local_seeded;
static const char *scenario;
#define CHECK(x) do { if (!(x)) { failures++; fprintf(stderr,"Offline UI failure phase=%d line=%d: %s\n",phase,__LINE__,#x); } } while (0)
#include "ui_capture.h"
static Eina_Bool finish(void) { completed=1; evas_object_del(app.win); return ECORE_CALLBACK_CANCEL; }
static int ready(void) { return app.body_cache && app.cache_stats.total && !eflmail_offline_busy(app.body_cache) && !app.cache_command_pending; }
static void select_uid(uint32_t uid)
{
   Elm_Object_Item *item=elm_genlist_first_item_get(app.messages);
   for (int i=0;item && i<app.message_count;i++,item=elm_genlist_item_next_get(item)) if (app.live_messages[i].uid==uid) { elm_genlist_item_selected_set(item,EINA_TRUE); return; }
   CHECK(0 && "UID missing from offline fixture");
}
static void clear_now(void) { on_cache_clear(NULL,NULL,NULL); phase=4; }
static void seed_local_storage(void)
{
   char path[512]; snprintf(path,sizeof path,"%s/accounts.sqlite",app.history_directory); Eflmail_Store *store=NULL;
   CHECK(!eflmail_store_open(path,&store));
   char *payload=malloc(18000); CHECK(payload); if (!payload || !store) { free(payload); return; }
   memset(payload,'s',18000);
   CHECK(!eflmail_store_local_put(store,app.storage_id,"11111111111111111111111111111111",EFLMAIL_LOCAL_DRAFT,payload,12000,NULL));
   CHECK(!eflmail_store_local_put(store,app.storage_id,"22222222222222222222222222222222",EFLMAIL_LOCAL_IMPORT,payload,18000,NULL));
   free(payload); CHECK(!eflmail_store_close(store)); local_seeded=1; app.cache_need_stats=1; cache_drive();
}
static Eina_Bool exercise(void *data)
{
   (void)data;
   if (++ticks>2500) { fprintf(stderr,"Offline deadline: %s; %s; requested=%lu network=%u\n",elm_object_text_get(app.cache_label),elm_object_text_get(app.status_label),app.requested_uid,app.cache_network_uid); CHECK(0); return finish(); }
   CHECK(app.message_count<=50);
   if (!strcmp(scenario,"google")) {
      if (!phase) {
         CHECK(!app.account_ready && !app.conn && !elm_genlist_first_item_get(app.messages));
         evas_object_smart_callback_call(app.add_account,"clicked",NULL);
         elm_entry_entry_set(app.google_email_entry,"fixture@example.invalid");
         /* Even an accidental auth path is confined to loopback in this fixture. */
         app.google_options.oauth.authorize_url=app.google_options.oauth.token_url=app.google_options.oauth.userinfo_url=app.google_options.oauth.revoke_url="http://127.0.0.1:9/forbidden";
         on_google_offline(NULL,NULL,NULL); phase=1;
      } else if (ready() && app.message_count==1 && strstr(elm_entry_entry_get(app.reader),"Google synthetic offline body")) {
         CHECK(app.offline_mode && app.google_email && !app.google && !app.conn); return finish();
      }
   } else if (!strcmp(scenario,"offline")) {
      CHECK(!app.conn && !app.google);
      if (!phase && ready() && app.message_count==4 && strstr(elm_entry_entry_get(app.reader),"Offline body 4")) {
         CHECK(app.offline_mode && app.cache_stats.available==3 && app.cache_stats.draft_bytes==12000 && app.cache_stats.local_only_bytes==18000); select_uid(2); phase=1;
      } else if (phase==1 && strstr(elm_entry_entry_get(app.reader),"unavailable offline")) {
         CHECK(!app.cache_network_uid); select_uid(1); phase=2;
      } else if (phase==2 && strstr(elm_entry_entry_get(app.reader),"Offline body 1")) {
         on_compose_clicked(&app,NULL,NULL);CHECK(app.compose && app.compose->drafts);
         CHECK(!strcmp(app.compose->draft_account,app.storage_id) && elm_object_disabled_get(app.compose->send));
         evas_object_smart_callback_call(app.compose->send,"clicked",NULL);CHECK(!app.compose->smtp);
         eflmail_compose_request_close(app.compose);CHECK(!app.compose);return finish();
      }
   } else if (!strcmp(scenario,"error")) {
      if (!phase && ready() && app.history_state.headers_complete && app.cache_stats.blocked==1) {
         on_cache_settings(NULL,NULL,NULL); elm_radio_value_set(app.cache_policy_radio,EFLMAIL_OFFLINE_ALL);
         on_cache_policy(NULL,NULL,NULL); phase=1;
      } else if (phase==1 && ready() && app.cache_stats.wanted==4 && app.cache_stats.available==3 && !app.cache_stats.pending && app.cache_stats.blocked==1) {
         CHECK(app.cache_stats.account_blocked==1 && app.cache_stats.available<app.cache_stats.total);
         CHECK(app.live_available[0]&4); CHECK(strstr(elm_object_text_get(app.cache_label),"1 unavailable")); return finish();
      }
   } else if (!strcmp(scenario,"interrupt")) {
      if (!phase && ready() && app.cache_stats.available==1 && app.history_state.headers_complete) {
         if (!local_seeded) { seed_local_storage(); return ECORE_CALLBACK_RENEW; }
         CHECK(app.cache_stats.draft_bytes==12000 && app.cache_stats.local_only_bytes==18000);
         on_cache_settings(NULL,NULL,NULL); CHECK(app.cache_popup && app.cache_spaces);
         CHECK(strstr(elm_object_text_get(app.cache_spaces),"Evictable cache:") && strstr(elm_object_text_get(app.cache_spaces),"Protected offline copies:"));
         CHECK(!strcmp(elm_entry_entry_get(app.cache_budget_entry),"1000"));
         on_cache_pause((void *)1,NULL,NULL);
         elm_radio_value_set(app.cache_policy_radio,EFLMAIL_OFFLINE_ALL); on_cache_policy(NULL,NULL,NULL); phase=1;
      } else if (phase==1 && ready() && app.cache_stats.wanted==4 && app.cache_stats.available==1) {
         if (++wait_ticks<10) return ECORE_CALLBACK_RENEW;
         CHECK(app.cache_stats.pending==3 && !app.cache_network_uid);
         on_cache_pause(NULL,NULL,NULL); phase=2;
      } else if (phase==2 && app.cache_stats.available>=2 && app.cache_stats.available<4) {
         on_cache_pause((void *)1,NULL,NULL); return finish();
      }
   } else {
      if (!phase && ready() && app.cache_stats.available==4 && !app.cache_stats.pending && !app.cache_network_uid) {
         on_cache_settings(NULL,NULL,NULL); CHECK(app.cache_popup);
         elm_radio_value_set(app.cache_policy_radio,EFLMAIL_OFFLINE_RECENT); elm_entry_entry_set(app.cache_recent_entry,"2");
         on_cache_policy(NULL,NULL,NULL); phase=1;
      } else if (phase==1 && ready() && app.cache_stats.wanted==2) {
         select_uid(1); on_cache_pin((void *)1,NULL,NULL); phase=2;
      } else if (phase==2 && ready() && app.cache_stats.wanted==3 && app.cache_stats.evictable_bytes) {
         CHECK(app.cache_stats.budget==1000000000 && app.cache_stats.pinned_bytes>0);
         CHECK(app.cache_stats.draft_bytes==12000 && app.cache_stats.local_only_bytes==18000);
         CHECK(app.cache_stats.draft_count==1 && app.cache_stats.local_only_count==1);
         CHECK(strstr(elm_object_text_get(app.cache_spaces),"Unsent/retained drafts:") && strstr(elm_object_text_get(app.cache_spaces),"Local-only imports:"));
         if (getenv("EFLMAIL_UI_SCREENSHOTS")) { elm_win_activate(app.cache_popup); elm_win_raise(app.cache_popup); elm_scroller_region_show(app.cache_scroll,0,0,1,1); wait_ticks=0; phase=3; }
         else clear_now();
      } else if (phase==3 && ++wait_ticks>30) {
         snapshot_window(app.cache_popup,"offline-storage-spaces");
         Evas_Coord h=0; evas_object_geometry_get(elm_object_content_get(app.cache_scroll),NULL,NULL,NULL,&h);
         elm_scroller_region_show(app.cache_scroll,0,h-1,1,1); phase=33; wait_ticks=0;
      } else if (phase==33 && ++wait_ticks>30) {
         Evas_Coord y=0; elm_scroller_region_get(app.cache_scroll,NULL,&y,NULL,NULL); CHECK(y>0);
         snapshot_window(app.cache_popup,"offline-storage-controls"); clear_now();
      }
      else if (phase==4 && ready() && app.cache_stats.available==3 && !app.cache_stats.evictable_bytes) {
         CHECK(app.cache_stats.wanted==3 && app.cache_stats.pinned_bytes>0 && !app.cache_stats.pending);
         CHECK(app.cache_stats.draft_bytes==12000 && app.cache_stats.local_only_bytes==18000);
         CHECK((app.live_available[3]&3)==3 && !(app.live_available[2]&1));
         /* Account ALL inherits on Archive; existing INBOX recent override stays. */
         elm_radio_value_set(app.cache_policy_radio,EFLMAIL_OFFLINE_ALL); on_cache_policy((void *)1,NULL,NULL); phase=5;
      } else if (phase==5 && ready() && !app.cache_bulk_active && app.cache_bulk_started && app.current_folder==0 && app.cache_stats.account_policy.mode==EFLMAIL_OFFLINE_ALL && app.cache_stats.total==4 && app.cache_stats.available==3) {
         CHECK(app.cache_stats.pinned_bytes>30000 && !app.cache_stats.evictable_bytes);
         CHECK(app.cache_stats.account_wanted==5 && app.cache_stats.account_available==5 && !app.cache_stats.account_pending);
         on_cache_settings(NULL,NULL,NULL); on_cache_toggle(NULL,NULL,NULL); phase=6;
      } else if (phase==6 && app.offline_mode && ready() && app.message_count==4 && strstr(elm_entry_entry_get(app.reader),"Offline body 4")) {
         CHECK(!app.conn && app.cache_stats.available==3); return finish();
      }
   }
   if (failures) return finish();
   return ECORE_CALLBACK_RENEW;
}
static void google_fixture(const char *dir)
{
   const char raw[]="Subject: Synthetic Google\r\n\r\nGoogle synthetic offline body";
   char path[512],id[33]; snprintf(path,sizeof path,"%s/accounts.sqlite",dir); Eflmail_Store *s=NULL;
   CHECK(!eflmail_store_open(path,&s)); CHECK(!eflmail_store_google_account(s,"fixture@example.invalid","synthetic-subject",id));
   Eflmail_Mailbox_State box={0}; CHECK(!eflmail_store_mailbox_observe(s,id,"INBOX",1,&box));
   Eflmail_Stored_Message m={.uid=99,.size=sizeof raw-1,.subject="Cached Google fixture",.sender="fixture@example.invalid",.date=""};
   CHECK(!eflmail_store_batch_begin(s,&box.scope,NULL)); CHECK(!eflmail_store_batch_put(s,&m,NULL)); CHECK(!eflmail_store_batch_commit(s,99,"",1));
   CHECK(!eflmail_store_body_pin(s,&box.scope,99,1,NULL)); CHECK(!eflmail_store_body_put(s,&box.scope,99,raw,sizeof raw-1,NULL)); CHECK(!eflmail_store_close(s));
}
int main(int argc,char **argv)
{
   if (argc!=4) return 2;
   scenario=argv[3]; app.history_directory=argv[2];
   if (!strcmp(scenario,"google")) google_fixture(argv[2]);
   elm_init(1,argv); ecore_timer_add(.01,exercise,NULL);
   char *online[]={argv[0],argv[1],NULL},*offline[]={argv[0],"--offline",argv[1],NULL};
   int result=eflmail_ui_run(!strcmp(scenario,"google") ? 1 : !strcmp(scenario,"offline") ? 3 : 2,!strcmp(scenario,"offline") ? offline : online);
   elm_shutdown(); return result || failures || !completed;
}
