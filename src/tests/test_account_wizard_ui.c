#define EFLMAIL_TESTING
#include "../ui.c"
#include <assert.h>
#include <sys/stat.h>
#include <sqlite3.h>
static const char *directory,*mode;static int phase,ticks,finished;static char first_id[33],*first_path;
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"Wizard %s phase%d line%d: %s\n",mode,phase,__LINE__,#x);abort(); } } while (0)
static void input(Evas_Object *entry,const char *text)
{ char *markup=elm_entry_utf8_to_markup(text);elm_entry_entry_set(entry,markup);free(markup); }
static Eflmail_App *configured(void) { return multi.count ? multi.views[0] : NULL; }
static void fill_wizard(Eflmail_App *origin,const char *password)
{
   on_account_clicked(origin,NULL,NULL);CHECK(origin->account_popup && origin->auto_email && origin->auto_password);
   CHECK(!elm_check_state_get(origin->auto_manual) && !evas_object_visible_get(origin->auto_advanced));
   input(origin->auto_email,"wizard@example.invalid");input(origin->auto_password,password);
   evas_object_smart_callback_call(origin->auto_start,"clicked",NULL);CHECK(origin->autoconfig);
}
static Eina_Bool exercise(void *data)
{
   (void)data;
   if (++ticks>=1500) {
      Eflmail_App *a=configured();fprintf(stderr,"State count=%zu status=%s error=%s auto=%s\n",multi.count,a ? a->connection_status : "none",a ? a->connection_error : "none",wizard_owner && wizard_owner->auto_status ? elm_object_text_get(wizard_owner->auto_status) : "none");
   }
   CHECK(ticks<1500);Eflmail_App *a=configured();
   if (!phase && !multi.loading) {
      if (!strcmp(mode,"restart")) { CHECK(multi.count==1 && !eflmail_autoconfig_active());phase=3; }
      else {
         CHECK(!multi.count);fill_wizard(&primary_app,!strcmp(mode,"retry") ? "wrong-password" : "wizard-secret");
         if (!strcmp(mode,"cancel")) { evas_object_del(primary_app.account_popup);phase=10; }else phase=1;
      }
   } else if (phase==1 && !strcmp(mode,"register-failure") &&
              strstr(elm_object_text_get(primary_app.saved_bar),"could not be registered")) {
      CHECK(!multi.count && !multi.pending_path && !eflmail_autoconfig_active());
      finished=1;main_close_requested(&primary_app,NULL,NULL);return ECORE_CALLBACK_CANCEL;
   } else if (phase==1 && a && !strcmp(mode,"retry") &&
              strstr(a->connection_error,"Invalid credentials") && a->offline_mode) {
      memcpy(first_id,a->storage_id,33);first_path=strdup(a->config_path);fill_wizard(a,"wizard-secret");phase=2;
   } else if ((phase==1 || phase==2 || phase==3) && a && a->conn && a->history_state.headers_complete && a->content && strstr(a->connection_status,"IDLE")) {
      CHECK(!strcmp(a->account.username,"wizard@example.invalid") && !a->google_email && multi.count==1);
      CHECK(a->account.imap_tls && a->account.smtp_tls && a->startup_online);
      CHECK(a->content->text && strstr(a->content->text,"Wizard account body"));
      CHECK(a->config_path && strstr(a->config_path,"/profiles/") && !strstr(a->config_path,"/tb/"));
      if (!strcmp(mode,"retry")) CHECK(*first_id && !strcmp(first_id,a->storage_id) && !strcmp(first_path,a->config_path));
      CHECK(!a->account_popup && !eflmail_autoconfig_active());finished=1;main_close_requested(a,NULL,NULL);return ECORE_CALLBACK_CANCEL;
   } else if (phase==10 && !eflmail_autoconfig_active()) {
      CHECK(!multi.count && !multi.pending_path);finished=1;main_close_requested(&primary_app,NULL,NULL);return ECORE_CALLBACK_CANCEL;
   }
   return ECORE_CALLBACK_RENEW;
}
int main(int argc,char **argv)
{
   CHECK(argc==6);directory=argv[1];mode=argv[2];wizard_test_tb_root=argv[3];multi_test_ca=argv[4];(void)argv[5];
   if (!strcmp(mode,"register-failure")) {
      char *dbpath=g_build_filename(directory,"accounts.sqlite",NULL);Eflmail_Store *bootstrap=NULL;
      CHECK(!eflmail_store_open(dbpath,&bootstrap) && !eflmail_store_close(bootstrap));
      sqlite3 *db=NULL;CHECK(sqlite3_open(dbpath,&db)==SQLITE_OK);
      CHECK(sqlite3_exec(db,"CREATE TRIGGER reject_selection BEFORE INSERT ON startup_selection BEGIN SELECT RAISE(FAIL,'fixture selection failure'); END",NULL,NULL,NULL)==SQLITE_OK);
      CHECK(sqlite3_close(db)==SQLITE_OK);g_free(dbpath);
   }
   setenv("EFLMAIL_RESTORE_ACCOUNTS","1",1);setenv("EFLMAIL_CONCURRENT_ACCOUNTS","1",1);app.history_directory=directory;
   elm_init(1,argv);ecore_timer_add(.01,exercise,NULL);char *args[]={argv[0],NULL};int result=eflmail_ui_run(1,args);
   CHECK(finished && !eflmail_autoconfig_active() && !eflmail_accounts_active());elm_shutdown();
   char *path=g_build_filename(directory,"accounts.sqlite",NULL);Eflmail_Store *store=NULL;CHECK(!eflmail_store_open(path,&store));g_free(path);
   Eflmail_Account_Page page={0};CHECK(!eflmail_store_accounts_page(store,NULL,32,&page));CHECK(page.count==(!strcmp(mode,"cancel") ? 0u : 1u));
   if (page.count) {
      Eflmail_Account_Preferences prefs={0};CHECK(!eflmail_store_account_preferences(store,page.rows[0].id,&prefs) && prefs.startup_online==!!strcmp(mode,"register-failure"));
      Eflmail_Account account;char *error=NULL;CHECK(!eflmail_config_parse_file(prefs.profile_path,&account,&error) && !error && !strcmp(account.password,"wizard-secret"));
      eflmail_account_free(&account);eflmail_account_preferences_clear(&prefs);
   }
   eflmail_account_page_clear(&page);CHECK(!eflmail_store_close(store));free(first_path);return result;
}
