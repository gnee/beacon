#define _GNU_SOURCE
#include "../ui.c"
static int phase,failures,ticks,completed;
static const char *scenario; static uint64_t original_serial;
static Eflmail_Content *original_content;
#define CHECK(x) do { if (!(x)) { failures++; fprintf(stderr,"Seen UI failure %d: %s\n",__LINE__,#x); } } while (0)
#include "ui_capture.h"
static Eina_Bool finish(void) { completed=1; evas_object_del(app.win); return ECORE_CALLBACK_CANCEL; }
static Eina_Bool exercise(void *data)
{
   (void)data;
   if (++ticks>1000 || failures) { CHECK(ticks<=1000); return finish(); }
   if (!phase && app.history_state.headers_complete && app.content && !app.requested_uid &&
       !eflmail_offline_busy(app.body_cache) && eflmail_connection_seen_ready(app.conn)) {
      CHECK(app.message_count==1 && app.selected_uid==400 && !(app.live_flags[0]&EFLMAIL_STORE_FLAG_SEEN));
      CHECK(app.live_flags[0]&EFLMAIL_STORE_FLAG_DRAFT);
      seen_controls(); CHECK(!elm_object_disabled_get(app.seen_button));
      CHECK(app.cache_stats.account_unread==1);
      original_content=app.content; original_serial=app.history_serial;
      evas_object_smart_callback_call(app.seen_button,"clicked",NULL);
      CHECK(app.seen_pending && elm_object_disabled_get(app.seen_button));
      CHECK(!(app.live_flags[0]&EFLMAIL_STORE_FLAG_SEEN)); /* No optimistic change. */
      phase=1; ticks=0;
   } else if (phase==1 && !app.seen_pending) {
      const char *notice=elm_object_text_get(app.content_notice);
      if (!strcmp(scenario,"drop") || !strcmp(scenario,"drop-before")) {
         if (app.history_serial==original_serial) CHECK(app.unread_stale && app.cache_stats.account_unread==1);
         if (app.history_serial>original_serial && app.history_state.headers_complete && app.message_count &&
             !!(app.live_flags[0]&EFLMAIL_STORE_FLAG_SEEN)==!!strcmp(scenario,"drop-before") && !app.requested_uid &&
             !eflmail_offline_busy(app.body_cache) && eflmail_connection_seen_ready(app.conn)) { CHECK(app.cache_stats.account_unread==(!strcmp(scenario,"drop-before") ? 1u : 0u)); return finish(); }
      } else if (!strcmp(scenario,"success")) {
         CHECK(app.live_flags[0]&EFLMAIL_STORE_FLAG_SEEN);
         CHECK(!app.cache_stats.account_unread && strstr(elm_object_text_get(app.unread_label),"0 known"));
         CHECK(notice && strstr(notice,"saved locally"));
         CHECK(app.content==original_content && app.selected_uid==400);
         evas_object_resize(app.win,800,480); phase=2; ticks=0;
      } else {
         CHECK(!(app.live_flags[0]&EFLMAIL_STORE_FLAG_SEEN)); CHECK(app.cache_stats.account_unread==1);
         CHECK(notice && strstr(notice,"not confirmed")); return finish();
      }
   } else if (phase==2 && ticks>35 && eflmail_connection_seen_ready(app.conn)) {
      Evas_Coord x,w,win_w; evas_object_geometry_get(app.seen_button,&x,NULL,&w,NULL); evas_object_geometry_get(app.win,NULL,NULL,&win_w,NULL);
      CHECK(w>0 && x>=0 && x+w<=win_w);
      CHECK(!strcmp(elm_object_text_get(app.seen_button),"Unread"));
      snapshot_window(app.win,"seen-read-compact");
      evas_object_smart_callback_call(app.seen_button,"clicked",NULL); CHECK(app.seen_pending);
      phase=3; ticks=0;
   } else if (phase==3 && !app.seen_pending) {
      CHECK(!(app.live_flags[0]&EFLMAIL_STORE_FLAG_SEEN) && (app.live_flags[0]&EFLMAIL_STORE_FLAG_DRAFT));
      CHECK(app.content==original_content && app.selected_uid==400); CHECK(app.cache_stats.account_unread==1);
      return finish();
   }
   return ECORE_CALLBACK_RENEW;
}
int main(int argc,char **argv)
{
   if (argc!=4) return 2;
   scenario=argv[2]; app.history_directory=argv[3];
   char path[512]; snprintf(path,sizeof path,"%s/account.conf",argv[3]);
   FILE *file=fopen(path,"w"); CHECK(file);
   if (!file) return 1;
   fprintf(file,"name=Synthetic actions\nusername=fixture\npassword=synthetic\nimap_host=127.0.0.1\nimap_port=%d\nimap_tls=false\nsmtp_host=smtp.example.invalid\n",atoi(argv[1])); fclose(file); chmod(path,0600);
   setenv("ELM_ENGINE","software_x11",1); elm_init(1,argv); ecore_timer_add(.01,exercise,NULL);
   char *args[]={argv[0],path,NULL}; int result=eflmail_ui_run(2,args); elm_shutdown();
   /* Reopen the actual disk mirror after UI shutdown; no in-memory-only success. */
   snprintf(path,sizeof path,"%s/accounts.sqlite",argv[3]); Eflmail_Store *store=NULL;
   CHECK(!eflmail_store_open(path,&store));
   Eflmail_Account_Page accounts={0}; Eflmail_Mailbox_State box={0}; Eflmail_Message_Page page={0};
   CHECK(!eflmail_store_accounts_page(store,NULL,1,&accounts) && accounts.count==1);
   CHECK(!eflmail_store_mailbox_find(store,accounts.rows[0].id,"INBOX",&box));
   CHECK(!eflmail_store_messages_page(store,&box.scope,0,50,&page));
   CHECK(page.count==1 && !!(page.rows[0].flags&EFLMAIL_STORE_FLAG_SEEN)==!strcmp(scenario,"drop"));
   CHECK(page.count && (page.rows[0].flags&EFLMAIL_STORE_FLAG_DRAFT));
   eflmail_message_page_clear(&page); eflmail_account_page_clear(&accounts);
   if (store) eflmail_store_close(store);
   return result || failures || !completed;
}
