#include "../ui.c"
#include <sys/resource.h>
static int phase,failures,ticks,completed;
static uint32_t expected=30000,last_top;
static unsigned char seen[10001];
static uint64_t generation;
static long baseline_rss;
static const char *scenario;
#define CHECK(x) do { if (!(x)) { failures++; fprintf(stderr,"History UI failure %d: %s\n",__LINE__,#x); } } while (0)
#include "ui_capture.h"
static Eina_Bool finish(void) { completed=1; evas_object_del(app.win); return ECORE_CALLBACK_CANCEL; }
static Eina_Bool exercise(void *data)
{
   (void)data;
   if (ticks%1000==999) { fprintf(stderr,"ack=%d want=%d waiting=%d worker=%d synced=%lu cursor=%u\n",app.history_ack,app.history_want_page,app.history_waiting_page,eflmail_history_busy(app.history),app.history_synced,app.history_cursor); fprintf(stderr,"phase=%d expected=%u top=%lu count=%d navigation=%d busy=%d request=%lu serial=%llu complete=%d status=%s\n",phase,expected,app.message_count ? app.live_messages[0].uid : 0,app.message_count,app.history_navigation,app.busy,app.requested_uid,(unsigned long long)app.history_serial,app.history_state.headers_complete,elm_object_text_get(app.status_label)); }
   if (++ticks>4000) { CHECK(0 && "deadline"); return finish(); }
   CHECK(app.message_count<=50 && elm_genlist_items_count(app.messages)<=50);
   if (!strcmp(scenario,"switch")) {
      if (app.history && !eflmail_history_busy(app.history) && !app.history_state.scan_revision && app.history_synced) {
         fprintf(stderr,"Switch storage result: %s\n",elm_object_text_get(app.history_label)); CHECK(0 && "switch storage failed"); return finish();
      }
      if (phase==0 && app.history && eflmail_history_busy(app.history)) {
         elm_list_item_selected_set(elm_list_last_item_get(app.folder_list),EINA_TRUE); phase=1;
      } else if (phase==1 && app.history_page_loaded && app.message_count && strstr(app.live_messages[0].subject,"Archive")) {
         for (int i=0;i<app.message_count;i++) CHECK(strstr(app.live_messages[i].subject,"Archive"));
         elm_list_item_selected_set(elm_list_first_item_get(app.folder_list),EINA_TRUE); phase=2;
      } else if (phase==2 && app.history_page_loaded && app.message_count && strstr(app.live_messages[0].subject,"INBOX")) {
         for (int i=0;i<app.message_count;i++) CHECK(strstr(app.live_messages[i].subject,"INBOX"));
         CHECK(app.live_messages[0].uid==30000); return finish();
      }
      if (failures) return finish();
      return ECORE_CALLBACK_RENEW;
   }
   if (!strcmp(scenario,"cancel")) {
      if (app.history && eflmail_history_busy(app.history)) return finish();
      return ECORE_CALLBACK_RENEW;
   }
   if (phase<=1 && app.history_page_loaded && app.message_count && !app.history_navigation && (phase==0 || app.live_messages[0].uid!=last_top)) {
      struct rusage usage; getrusage(RUSAGE_SELF,&usage);
      if (!baseline_rss) baseline_rss=usage.ru_maxrss;
      last_top=(uint32_t)app.live_messages[0].uid;
      for (int i=0;i<app.message_count;i++) {
         uint32_t uid=(uint32_t)app.live_messages[i].uid;
         CHECK(uid==expected && uid%3==0 && !seen[uid/3]); seen[uid/3]=1; expected-=3;
         CHECK(strstr(app.live_messages[i].subject,"INBOX") && !strstr(app.live_messages[i].subject,"Welcome"));
      }
      if (!expected) {
         getrusage(RUSAGE_SELF,&usage); fprintf(stdout,"RSS baseline=%ld KiB peak=%ld KiB, visible rows<=50\n",baseline_rss,usage.ru_maxrss);
#ifndef __SANITIZE_ADDRESS__
         CHECK(usage.ru_maxrss-baseline_rss<32768);
#endif
         CHECK(app.history_state.headers_complete); evas_object_smart_callback_call(app.history_newer,"clicked",NULL); phase=2; }
      else { CHECK(!elm_object_disabled_get(app.history_older)); evas_object_smart_callback_call(app.history_older,"clicked",NULL); phase=1; }
   } else if (phase==2 && !app.history_navigation && app.message_count && app.live_messages[0].uid==300) {
      evas_object_smart_callback_call(app.history_newest,"clicked",NULL); phase=3;
   } else if (phase==3 && !app.history_navigation && app.message_count && app.live_messages[0].uid==30000 && strstr(elm_entry_entry_get(app.reader),"Body 30000 in INBOX")) {
      CHECK(app.history_synced==10000);
      if (getenv("EFLMAIL_UI_SCREENSHOTS")) { elm_win_activate(app.win); elm_win_raise(app.win); phase=30; return ECORE_CALLBACK_RENEW; }
      phase=4;
   } else if (phase==30) {
      static int wait; if (++wait<30) return ECORE_CALLBACK_RENEW;
      snapshot_window(app.win,"history-inbox"); phase=4;
   } else if (phase==4) {
      Elm_Object_Item *folder=elm_list_last_item_get(app.folder_list); elm_list_item_selected_set(folder,EINA_TRUE); phase=5;
   } else if (phase==5 && app.history_state.headers_complete && !app.history_navigation && app.message_count && strstr(app.live_messages[0].subject,"Archive")) {
      CHECK(app.message_count==50 && app.live_messages[0].uid==420);
      for (int i=0;i<app.message_count;i++) CHECK(strstr(app.live_messages[i].subject,"Archive"));
      generation=app.history_state.scope.generation;
      on_history_reload(NULL,NULL,NULL); phase=6;
   } else if (phase==6 && app.history_state.headers_complete && !app.history_navigation && app.message_count && strstr(app.live_messages[0].subject,"Reused") &&
      !app.requested_uid && !app.cache_network_uid && !app.cache_need_uid && !eflmail_offline_busy(app.body_cache) &&
      strstr(elm_entry_entry_get(app.reader),"Body 420 in Archive")) {
      /* The browse scenario accepts the final body's display before normal
       * close. Mid-fetch cancellation remains covered by cancel/switch. */
      CHECK(app.history_state.scope.generation>generation);
      for (int i=0;i<app.message_count;i++) CHECK(strstr(app.live_messages[i].subject,"Reused") && !strstr(app.live_messages[i].subject,"INBOX"));
      for (int i=1;i<=10000;i++) CHECK(seen[i]);
      return finish();
   }
   if (failures) return finish();
   return ECORE_CALLBACK_RENEW;
}
int main(int argc,char **argv)
{
   if (argc!=4) return 2;
   scenario=argv[3]; app.history_directory=argv[2];
   elm_init(1,argv); ecore_timer_add(.01,exercise,NULL);
   char *args[]={argv[0],argv[1],NULL}; int result=eflmail_ui_run(2,args); elm_shutdown();
   return result || failures || !completed;
}
