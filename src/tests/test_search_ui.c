/* Local synthetic account, zero IMAP/OAuth/HTTP/SMTP connections. */
#define _GNU_SOURCE
#include "../ui.c"
static int failures,phase,ticks,completed;
static char directory[]="/tmp/eflmail-search-ui-XXXXXX";
static Eflmail_Mailbox_State fixture_state;
#define CHECK(x) do { if (!(x)) { failures++; fprintf(stderr,"Search UI failure %d: %s\n",__LINE__,#x); } } while (0)
#include "ui_capture.h"
static void query(const char *text,int next)
{
   elm_entry_entry_set(app.search_entry,text);
   evas_object_smart_callback_call(app.search_entry,"changed,user",NULL);
   on_search_run(next ? (void *)1 : NULL,NULL,NULL);
   CHECK(app.search_job && elm_object_disabled_get(app.search_submit)); ticks=0;
}
static Eina_Bool finish(void)
{ completed=1; evas_object_del(app.win); return ECORE_CALLBACK_CANCEL; }
static Search_Row *first_result(void)
{ Elm_Object_Item *item=elm_genlist_first_item_get(app.search_list); return item ? elm_object_item_data_get(item) : NULL; }
static Eina_Bool exercise(void *data)
{
   (void)data;
   if (++ticks>500 || failures) { CHECK(ticks<=500); return finish(); }
   if (!phase) {
      clear_live_messages(&app); app.mode=UI_ACCOUNT; app.live=app.account_ready=1; app.offline_mode=1;
      app.history_state=fixture_state; memcpy(app.storage_id,fixture_state.scope.account_id,33);
      app.live_count=1; app.current_folder=0; app.live_folders=calloc(1,sizeof *app.live_folders); app.live_folders[0]=strdup("INBOX");
      for (int i=0;i<50;i++) app.live_messages[app.message_count++]=(Eflmail_FixtureMessage){
         .uid=200-i,.subject=strdup("Common history"),.from=strdup("fixture@example.invalid"),.date=strdup("")};
      populate_messages(); CHECK(app.live_messages[0].uid==200 && app.message_count==50);
      history_controls(); CHECK(!elm_object_disabled_get(app.search_button));
      evas_object_smart_callback_call(app.search_button,"clicked",NULL); CHECK(app.search_window);
      query("ÉTÉ",0); phase=1;
   } else if (phase==1 && !app.search_job && ticks>25) {
      Search_Row *row=first_result(); CHECK(row && row->uid==1 && !row->cached);
      CHECK(elm_genlist_items_count(app.search_list)==1 && elm_genlist_items_count(app.messages)==50);
      const char *status=elm_object_text_get(app.search_status);
      CHECK(status && strstr(status,"Offline") && strstr(status,"200 stored headers") && strstr(status,"not searched"));
      CHECK(!app.conn && !app.google && app.live_messages[0].uid==200);
      snapshot_window(app.search_window,"search-old-uncached"); query("Common",0); phase=2;
   } else if (phase==2 && !app.search_job) {
      Search_Row *row=first_result(); CHECK(row && row->uid==200 && app.search_cursor==151);
      CHECK(elm_genlist_items_count(app.search_list)==50 && !elm_object_disabled_get(app.search_next));
      elm_entry_entry_set(app.search_entry,"changed query"); search_changed(NULL,NULL,NULL);
      CHECK(elm_object_disabled_get(app.search_next));
      query("Common",1); phase=3;
   } else if (phase==3 && !app.search_job) {
      Search_Row *row=first_result(); CHECK(row && row->uid==150 && app.search_cursor==101);
      CHECK(app.live_messages[0].uid==200 && app.message_count==50 && !app.requested_uid);
      query("cancel",0); on_search_cancel(NULL,NULL,NULL); phase=4;
   } else if (phase==4 && !app.search_job) {
      CHECK(strstr(elm_object_text_get(app.search_status),"cancelled"));
      query("Common",0); history_clear(); CHECK(!app.search_window && !app.search_job && elm_object_disabled_get(app.search_button));
      phase=5;
   } else if (phase==5 && !eflmail_search_active()) return finish();
   return ECORE_CALLBACK_RENEW;
}
int main(int argc,char **argv)
{
   (void)argc; CHECK(mkdtemp(directory)); app.history_directory=directory;
   char path[512],account[33]; snprintf(path,sizeof path,"%s/accounts.sqlite",directory);
   Eflmail_Store *store=NULL; CHECK(!eflmail_store_open(path,&store));
   CHECK(!eflmail_store_google_account(store,"fixture@example.invalid","synthetic",account));
   CHECK(!eflmail_store_mailbox_observe(store,account,"INBOX",1,&fixture_state));
   CHECK(!eflmail_store_history_start(store,&fixture_state.scope,&fixture_state.scan_revision));
   for (unsigned first=1;first<=200;first+=100) {
      CHECK(!eflmail_store_history_batch(store,&fixture_state.scope,fixture_state.scan_revision,NULL));
      for (unsigned uid=first;uid<first+100;uid++) {
         Eflmail_Stored_Message m={.uid=uid,.subject=uid==1 ? "Ancien ÉTÉ" : "Common history",.sender="fixture@example.invalid",.date="",.size=100};
         CHECK(!eflmail_store_batch_put(store,&m,NULL));
      }
      CHECK(!eflmail_store_batch_commit(store,first+99,"",0)); /* Deliberately incomplete offline history. */
   }
   CHECK(!eflmail_store_mailbox_get(store,account,fixture_state.scope.mailbox_id,&fixture_state));
   CHECK(!eflmail_store_close(store));
   setenv("ELM_ENGINE","software_x11",1); elm_init(1,argv);
   ecore_timer_add(.02,exercise,NULL); char *args[]={argv[0],"--demo",NULL};
   int result=eflmail_ui_run(2,args); CHECK(!eflmail_search_active()); elm_shutdown();
   unlink(path); rmdir(directory); return result || failures || !completed;
}
