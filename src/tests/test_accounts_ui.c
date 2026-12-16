#define EFLMAIL_TESTING
#include "../ui.c"
#include "../secrets.h"
#include <assert.h>
#include <pthread.h>
#include <sys/stat.h>
static const char *directory,*mode;static char a_id[33],b_id[33],profile[512];
static int phase,ticks,failed,finished;
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"Accounts UI %s phase %d line %d: %s\n",mode,phase,__LINE__,#x);failed=1; } } while (0)
static void seed_message(Eflmail_Store *s,const char *id,const char *text)
{
   Eflmail_Mailbox_State box={0};assert(!eflmail_store_mailbox_observe(s,id,"INBOX",123,&box));
   Eflmail_Stored_Message m={.uid=1,.flags=EFLMAIL_STORE_FLAG_SEEN,.size=strlen(text),.subject="Cached fixture",.sender="peer@example.invalid",.date=""};
   assert(!eflmail_store_batch_begin(s,&box.scope,NULL));assert(!eflmail_store_batch_put(s,&m,NULL));assert(!eflmail_store_batch_commit(s,1,"",1));
   assert(!eflmail_store_body_put(s,&box.scope,1,text,strlen(text),NULL));
}
static void *seed_secret(void *data)
{
   (void)data;Eflmail_Secret secret={.email="saved@example.invalid",.subject="saved-subject",.client_id="fixture-desktop",.refresh_token="fixture-refresh"};
   char *error=NULL;assert(!eflmail_secret_put(a_id,&secret,NULL,&error) && !error);return NULL;
}
static void select_account(const char *id)
{
   Elm_Object_Item *item=elm_list_first_item_get(app.saved_list);
   for (size_t i=0;i<app.saved_count;i++,item=elm_list_item_next(item)) if (!strcmp(app.saved_rows[i].id,id)) { elm_list_item_selected_set(item,EINA_TRUE);return; }
   CHECK(0 && "saved account absent");
}
static int offline_ready(const char *id)
{ return app.account_ready && app.offline_mode && !app.offline_opening && !eflmail_offline_busy(app.body_cache) && !strcmp(app.storage_id,id) && app.content; }
static Eina_Bool finish(void)
{ finished=1;if (app.compose) eflmail_compose_request_close(app.compose);if (!app.compose) evas_object_del(app.win);return ECORE_CALLBACK_CANCEL; }
static Eina_Bool exercise(void *data)
{
   (void)data;if (++ticks>1500 || failed) {
      fprintf(stderr,"State: offline=%d account=%d registry=%s status=%s serial=%llu\n",app.offline_mode,app.account_ready,
         app.saved_bar ? elm_object_text_get(app.saved_bar) : "none",elm_object_text_get(app.status_label),(unsigned long long)app.registry_serial);
      fprintf(stderr,"Endpoint: %s:%d tls=%d\n",app.account.imap_host ? app.account.imap_host : "none",app.account.imap_port,app.account.imap_tls);
      CHECK(ticks<=1500);if (app.compose) evas_object_del(app.compose->win);evas_object_del(app.win);return ECORE_CALLBACK_CANCEL;
   }
   if (!strcmp(mode,"opt-out")) { CHECK(!app.registry && app.mode==UI_WELCOME && !app.conn && !app.google);return finish(); }
   if (!strcmp(mode,"list") && !phase && app.saved_list && !eflmail_accounts_busy(app.registry)) {
      CHECK(app.saved_count==2 && !app.google && !app.conn && !eflmail_google_active());select_account(a_id);
      CHECK(elm_check_state_get(app.saved_startup));
      /* Default online; explicitly opt out before testing cached-only restart. */
      elm_check_state_set(app.saved_startup,0);evas_object_smart_callback_call(app.saved_offline,"clicked",NULL);phase=1;
   }
   if (!strcmp(mode,"google-auto") || !strcmp(mode,"generic-auto")) {
      if (app.conn && app.history_state.headers_complete && strstr(elm_object_text_get(app.status_label),"Connected — IDLE") && !eflmail_accounts_busy(app.registry)) {
         CHECK(!app.offline_mode && !strcmp(app.storage_id,!strcmp(mode,"google-auto") ? a_id : b_id));
         CHECK(!strcmp(app.account.username,!strcmp(mode,"google-auto") ? "saved@example.invalid" : "generic@example.invalid"));return finish();
      }
      return ECORE_CALLBACK_RENEW;
   }
   const char *expected=(!strcmp(mode,"changed-profile") || !strcmp(mode,"missing-profile")) ? b_id : a_id;
   if ((!strcmp(mode,"list") ? phase==1 : phase==0) && offline_ready(expected) && !eflmail_accounts_busy(app.registry)) {
      if (!strcmp(mode,"missing-grant") && (!app.saved_bar || !strstr(elm_object_text_get(app.saved_bar),"sign in again"))) return ECORE_CALLBACK_RENEW;
      if ((!strcmp(mode,"changed-profile") || !strcmp(mode,"missing-profile")) && !strstr(elm_object_text_get(app.saved_bar),"Saved profile is unavailable")) return ECORE_CALLBACK_RENEW;
      CHECK(!app.conn && !eflmail_google_active());
      CHECK(app.content->text && strstr(app.content->text,!strcmp(expected,a_id) ? "Account A cached" : "Account B cached"));
      if (!strcmp(mode,"enable-google") || !strcmp(mode,"switch")) { registry_popup(NULL,NULL,NULL);phase=2; }
      else return finish();
   } else if (phase==2 && app.saved_list && !eflmail_accounts_busy(app.registry)) {
      if (!strcmp(mode,"enable-google")) {
         select_account(a_id);elm_check_state_set(app.saved_startup,1);evas_object_smart_callback_call(app.saved_startup,"changed",NULL);phase=3;
      } else {
         on_compose_clicked(&app,NULL,NULL);CHECK(app.compose && !strcmp(app.compose->draft_account,a_id));
         char *text=elm_entry_utf8_to_markup("Keep original account draft");elm_entry_entry_set(app.compose->body,text);free(text);
         select_account(b_id);evas_object_smart_callback_call(app.saved_offline,"clicked",NULL);phase=4;
      }
   } else if (phase==3 && !eflmail_accounts_busy(app.registry)) {
      CHECK(elm_check_state_get(app.saved_startup) && !strcmp(app.saved_selected,a_id));return finish();
   } else if (phase==4 && offline_ready(b_id) && !eflmail_accounts_busy(app.registry)) {
      CHECK(app.compose && !strcmp(app.compose->draft_account,a_id) && !strcmp(app.compose->account.username,"saved@example.invalid") && !app.compose->send_allowed);
      eflmail_compose_request_close(app.compose);phase=5;
   } else if (phase==5 && !app.compose) return finish();
   return ECORE_CALLBACK_RENEW;
}
int main(int argc,char **argv)
{
   if (argc!=5) return 2;
   directory=argv[1];mode=argv[2];int port=atoi(argv[3]);
   char path[512];snprintf(path,sizeof path,"%s/accounts.sqlite",directory);snprintf(profile,sizeof profile,"%s/profile.conf",directory);
   int fresh=access(path,F_OK)!=0;Eflmail_Store *s=NULL;assert(!eflmail_store_open(path,&s));
   if (fresh) {
      assert(!eflmail_store_google_account(s,"saved@example.invalid","saved-subject",a_id));
      Eflmail_Stored_Account account={.provider=EFLMAIL_PROVIDER_IMAP,.label="Generic fixture",.username="generic@example.invalid",
         .imap_host="127.0.0.1",.imap_port=port,.smtp_host="127.0.0.1",.smtp_port=465,.smtp_tls=1};
      char *key=g_compute_checksum_for_string(G_CHECKSUM_SHA256,profile,-1);assert(!eflmail_store_imap_account(s,key,&account,b_id));g_free(key);
      assert(!eflmail_store_account_profile(s,b_id,profile,NULL));
      seed_message(s,a_id,"Subject: Cached A\r\n\r\nAccount A cached");seed_message(s,b_id,"Subject: Cached B\r\n\r\nAccount B cached");
      FILE *file=fopen(profile,"w");assert(file);fprintf(file,"name=Generic fixture\nusername=generic@example.invalid\nimap_host=127.0.0.1\nimap_port=%d\nimap_tls=false\nsmtp_host=127.0.0.1\npassword=synthetic-password\n",port);fclose(file);assert(!chmod(profile,0600));
   } else {
      Eflmail_Account_Page page={0};assert(!eflmail_store_accounts_page(s,NULL,32,&page));
      for (size_t i=0;i<page.count;i++) memcpy(page.rows[i].provider==EFLMAIL_PROVIDER_GMAIL ? a_id : b_id,page.rows[i].id,33);
      eflmail_account_page_clear(&page);
   }
   if (!strcmp(mode,"generic-auto") || !strcmp(mode,"changed-profile") || !strcmp(mode,"missing-profile")) assert(!eflmail_store_account_choose(s,b_id,1,NULL));
   assert(!eflmail_store_close(s));
   if (!strcmp(mode,"changed-profile")) { FILE *file=fopen(profile,"w");assert(file);fputs("name=Changed\nusername=wrong@example.invalid\nimap_host=127.0.0.1\nsmtp_host=127.0.0.1\npassword=should-not-be-used\n",file);fclose(file); }
   if (!strcmp(mode,"missing-profile")) assert(!unlink(profile));
   if (!strcmp(mode,"google-auto")) { pthread_t worker;assert(!pthread_create(&worker,NULL,seed_secret,NULL));assert(!pthread_join(worker,NULL)); }
   setenv("EFLMAIL_RESTORE_ACCOUNTS",!strcmp(mode,"opt-out") ? "0" : "1",1);app.history_directory=directory;
   eflmail_oauth_google_config(&app.google_options.oauth);app.google_options.oauth.token_url=argv[4];app.google_options.directory=directory;
   google_imap_port=port;elm_init(1,argv);ecore_timer_add(.01,exercise,NULL);char *args[]={argv[0],NULL};int rc=eflmail_ui_run(1,args);
   CHECK(finished && !eflmail_accounts_active());elm_shutdown();return rc || failed;
}
