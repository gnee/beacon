#define EFLMAIL_TESTING
#include "../ui.c"
static int phase,failures,ticks,completed,paint_ticks;
static const char *endpoint,*directory;
#define CHECK(x) do { if (!(x)) { failures++; fprintf(stderr,"Google UI failure: %s\n",#x); } } while (0)
#include "ui_capture.h"
static Eina_Bool finish(void) { completed=1; evas_object_del(app.win); return ECORE_CALLBACK_CANCEL; }
static Eina_Bool exercise(void *data)
{
   (void)data;
   if (++ticks>120) { CHECK(0 && "deadline"); return finish(); }
   if (phase==0) {
      CHECK(app.mode==UI_WELCOME && !app.conn && !elm_genlist_first_item_get(app.messages));
      evas_object_smart_callback_call(app.add_account,"clicked",NULL);
      CHECK(app.google_signin && app.google_saved && app.google_revoke);
      elm_win_activate(app.win); elm_win_raise(app.win); phase=10; return ECORE_CALLBACK_RENEW;
   } else if (phase==10 && ++paint_ticks>=4) {
      snapshot_window(app.win,"google-setup");
      evas_object_smart_callback_call(app.google_signin,"clicked",NULL);
      CHECK(!app.google && !app.conn && strstr(elm_object_text_get(app.setup_error),"registered"));
      elm_entry_entry_set(app.google_email_entry,"fixture@example.invalid");
      elm_entry_entry_set(app.google_client,"fixture-desktop");
      static char token[512],user[512],revoke[512];
      snprintf(token,sizeof token,"%s/token/auth-ok",endpoint); snprintf(user,sizeof user,"%s/user/auth-ok",endpoint); snprintf(revoke,sizeof revoke,"%s/revoke",endpoint);
      app.google_options.oauth.authorize_url=endpoint; app.google_options.oauth.token_url=token; app.google_options.oauth.userinfo_url=user; app.google_options.oauth.revoke_url=revoke;
      app.google_options.directory=directory; app.google_options.open_browser=0;
      evas_object_smart_callback_call(app.google_signin,"clicked",NULL);
      CHECK(app.google && elm_object_disabled_get(app.google_signin));
      printf("URL %s\n",eflmail_google_authorization_url(app.google)); fflush(stdout);
      phase=1;
   } else if (phase==1 && app.account_ready && app.live_count==1) {
      CHECK(app.google_email && !app.account.password);
      CHECK(!elm_genlist_first_item_get(app.messages));
      CHECK(!strstr(elm_entry_entry_get(app.reader),"Welcome to eflmail"));
      elm_win_activate(app.win); elm_win_raise(app.win); paint_ticks=0; phase=13; return ECORE_CALLBACK_RENEW;
   } else if (phase==13 && ++paint_ticks>=4) {
      snapshot_window(app.win,"google-connected");
      on_compose_clicked(&app,NULL,NULL);CHECK(app.compose && app.compose->drafts);
      CHECK(!strcmp(app.compose->draft_account,app.storage_id) && app.compose->google_enabled && !elm_object_disabled_get(app.compose->send));
      evas_object_smart_callback_call(app.compose->send,"clicked",NULL);CHECK(!app.compose->smtp);
      eflmail_compose_request_close(app.compose);CHECK(!app.compose);
      evas_object_smart_callback_call(app.account_button,"clicked",NULL);
      CHECK(!strcmp(elm_entry_entry_get(app.google_email_entry),"fixture@example.invalid"));
      elm_win_activate(app.win); elm_win_raise(app.win); paint_ticks=0; phase=11; return ECORE_CALLBACK_RENEW;
   } else if (phase==11 && ++paint_ticks>=4) {
      snapshot_window(app.win,"google-account");
      evas_object_smart_callback_call(app.google_revoke,"clicked",NULL); phase=2;
   } else if (phase==2 && strstr(elm_object_text_get(app.status_label),"revoked")) {
      CHECK(!app.conn && !app.account_ready && !elm_list_items_get(app.folder_list));
      CHECK(!elm_genlist_first_item_get(app.messages) && evas_object_visible_get(app.welcome));
      elm_win_activate(app.win); elm_win_raise(app.win); paint_ticks=0; phase=12; return ECORE_CALLBACK_RENEW;
   } else if (phase==12 && ++paint_ticks>=4) {
      snapshot_window(app.win,"google-revoked");
      evas_object_smart_callback_call(app.google_saved,"clicked",NULL); phase=3;
   } else if (phase==3 && !elm_object_disabled_get(app.google_saved)) {
      CHECK(strstr(elm_object_text_get(app.setup_error),"sign in again"));
      CHECK(!app.conn && !elm_genlist_first_item_get(app.messages));
      /* Pending browser work must cancel immediately on Close. */
      elm_entry_entry_set(app.google_client,"fixture-desktop");
      evas_object_smart_callback_call(app.google_signin,"clicked",NULL);
      CHECK(app.google);
      evas_object_smart_callback_call(elm_object_part_content_get(app.account_popup,"button1"),"clicked",NULL);
      CHECK(!app.account_popup && !app.google && !app.conn); phase=4;
   } else if (phase==4) {
      CHECK(!app.account_ready && !app.google && !elm_genlist_first_item_get(app.messages));
      return finish();
   }
   return ECORE_CALLBACK_RENEW;
}
int main(int argc,char **argv)
{
   if (argc!=4) return 2;
   endpoint=argv[1]; directory=argv[2]; google_imap_port=atoi(argv[3]);
   elm_init(1,argv); ecore_timer_add(.1,exercise,NULL);
   int result=eflmail_ui_run(1,argv); elm_shutdown(); return result || failures || !completed;
}
