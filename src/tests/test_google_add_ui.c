#define EFLMAIL_TESTING
#include "../ui.c"
#include "../secrets.h"
#include <pthread.h>
static const char *directory,*mode,*endpoint;static char first_id[33],second_id[33];
static int phase,ticks,finished,printed;static Eflmail_App *dialog_owner;
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"Google add %s phase%d line%d: %s\n",mode,phase,__LINE__,#x);abort(); } } while (0)
static int missing_source(void) { return !strcmp(mode,"missing") || !strcmp(mode,"explicit"); }
static int successful(void) { return !strcmp(mode,"success") || !strcmp(mode,"explicit") || !strcmp(mode,"reauthorize"); }
static void input(Evas_Object *entry,const char *text)
{ char *markup=elm_entry_utf8_to_markup(text);elm_entry_entry_set(entry,markup);free(markup); }
static void *seed(void *data)
{
   (void)data;char *path=g_build_filename(directory,"accounts.sqlite",NULL),*subject=g_strconcat("source-",mode,NULL);
   Eflmail_Store *store=NULL;CHECK(!eflmail_store_open(path,&store));
   CHECK(!eflmail_store_google_account(store,"first@gmail.com",subject,first_id));
   /* Keep the source account offline: this fixture isolates second-account
    * authorization, independently of the default startup connection policy. */
   CHECK(!eflmail_store_account_choose(store,first_id,0,NULL));
   if (!strcmp(mode,"reauthorize")) {
      CHECK(!eflmail_store_google_account(store,"second@gmail.com","second-reauthorize",second_id));
      CHECK(!eflmail_store_account_choose(store,second_id,0,NULL));
   }
   CHECK(!eflmail_store_close(store));g_free(path);
   if (!missing_source()) {
      Eflmail_Secret secret={.email="first@gmail.com",.subject=subject,.client_id="fixture-desktop",.client_secret="fixture-client-secret",.refresh_token="refresh-first"};char *error=NULL;
      if (!strcmp(mode,"bad-source")) secret.subject="mismatched-source-subject";
      CHECK(!eflmail_secret_put(first_id,&secret,NULL,&error) && !error);
   }
   g_free(subject);return NULL;
}
static void *verify(void *data)
{
   (void)data;Eflmail_Secret secret={0};char *error=NULL;
   int result=eflmail_secret_get(first_id,&secret,NULL,&error);
   if (missing_source()) CHECK(result && error);
   else CHECK(!result && !strcmp(secret.email,"first@gmail.com") && !strcmp(secret.refresh_token,"refresh-first") && !strcmp(secret.client_id,"fixture-desktop"));
   eflmail_secret_clear(&secret);free(error);error=NULL;
   if (*second_id) {
      CHECK(!eflmail_secret_get(second_id,&secret,NULL,&error) && !error);
      CHECK(!strcmp(secret.email,"second@gmail.com") && !strcmp(secret.refresh_token,"refresh-second") && !strcmp(secret.client_id,"fixture-desktop"));eflmail_secret_clear(&secret);
   }
   return NULL;
}
static Eina_Bool exercise(void *data)
{
   (void)data;CHECK(++ticks<1500);Eflmail_App *first=multi_find(first_id);
   if (!phase && first && !multi.loading && !first->offline_opening) {
      CHECK(multi.count==(!strcmp(mode,"reauthorize") ? 2u : 1u) && !first->conn);
      dialog_owner=!strcmp(mode,"reauthorize") ? multi_find(second_id) : first;CHECK(dialog_owner);
      dialog_owner->google_options.open_browser=0;on_account_clicked(dialog_owner,NULL,NULL);
      CHECK(dialog_owner->account_popup && !elm_check_state_get(dialog_owner->auto_manual));
      input(dialog_owner->auto_email,"second@example.invalid");input(dialog_owner->auto_password,"never-send-this");
      input(dialog_owner->auto_email,"second@gmail.com");phase=10;
   } else if (phase==10 && !evas_object_visible_get(dialog_owner->auto_password)) {
      CHECK(!*elm_entry_entry_get(dialog_owner->auto_password));
      CHECK(!strcmp(elm_object_text_get(dialog_owner->auto_start),"Continue with Google"));
      CHECK(!*elm_entry_entry_get(dialog_owner->google_client));
      if (!strcmp(mode,"explicit")) { input(dialog_owner->google_client,"fixture-desktop");input(dialog_owner->google_secret,"fixture-client-secret"); }
      evas_object_smart_callback_call(dialog_owner->auto_start,"clicked",NULL);
      CHECK(multi.setup_google && elm_object_disabled_get(dialog_owner->auto_start));
      if (!strcmp(mode,"cancel")) { evas_object_del(dialog_owner->account_popup);phase=9; }
      else phase=1;
   } else if (phase==1 && multi.setup_google) {
      const char *url=eflmail_google_authorization_url(multi.setup_google);
      if (url && !printed) {
         int width=0,height=0;evas_object_geometry_get(dialog_owner->auto_status,NULL,NULL,&width,&height);
         if (width>200 && height>8) { printf("URL %s\n",url);fflush(stdout);printed=1; }
      }
      if ((!strcmp(mode,"missing") || !strcmp(mode,"wrong") || !strcmp(mode,"bad-source")) && !elm_object_disabled_get(dialog_owner->auto_start)) {
         const char *message=elm_object_text_get(dialog_owner->auto_status);
         CHECK(message && strstr(message,!strcmp(mode,"missing") ? "sign in again" : !strcmp(mode,"bad-source") ? "does not match" : "different Google account"));
         CHECK(multi.count==1 && !first->conn);evas_object_del(dialog_owner->account_popup);phase=9;
      }
   } else if (phase==1 && multi.count==2) {
      Eflmail_App *second=NULL;
      for (size_t i=0;i<multi.count;i++) if (multi.views[i]!=first) second=multi.views[i];
      if (second && second->conn && strstr(second->connection_status,"IDLE")) {
         CHECK(!strcmp(second->google_email,"second@gmail.com") && !first->conn && !second->account.password);
         CHECK(successful() && printed && !dialog_owner->account_popup);
         if (*second_id) CHECK(!strcmp(second_id,second->storage_id));
         memcpy(second_id,second->storage_id,33);
         CHECK(strcmp(first_id,second_id));finished=1;main_close_requested(&primary_app,NULL,NULL);return ECORE_CALLBACK_CANCEL;
      }
   } else if (phase==9 && !eflmail_google_active()) {
      CHECK(multi.count==1 && !first->conn);finished=1;main_close_requested(&primary_app,NULL,NULL);return ECORE_CALLBACK_CANCEL;
   }
   return ECORE_CALLBACK_RENEW;
}
int main(int argc,char **argv)
{
   if (argc!=6) return 2;
   endpoint=argv[1];directory=argv[2];mode=argv[5];multi_test_ca=argv[4];google_imap_host="localhost";google_imap_port=atoi(argv[3]);google_imap_tls=1;
   pthread_t thread;CHECK(!pthread_create(&thread,NULL,seed,NULL) && !pthread_join(thread,NULL));
   app.history_directory=directory;eflmail_oauth_google_config(&app.google_options.oauth);
   char *token=g_strconcat(endpoint,"/token",NULL),*user=g_strconcat(endpoint,"/user",NULL);
   app.google_options.oauth.authorize_url=endpoint;app.google_options.oauth.token_url=token;app.google_options.oauth.userinfo_url=user;
   app.google_options.directory=directory;app.google_options.oauth.authorization_timeout=6;app.google_options.oauth.request_timeout=2;
   setenv("EFLMAIL_RESTORE_ACCOUNTS","1",1);setenv("EFLMAIL_CONCURRENT_ACCOUNTS","1",1);unsetenv("EFLMAIL_GOOGLE_CLIENT_ID");
   elm_init(1,argv);app.google_options.open_browser=0;
   ecore_timer_add(.01,exercise,NULL);char *args[]={argv[0],NULL};int result=eflmail_ui_run(1,args);
   CHECK(finished && !eflmail_google_active() && !eflmail_accounts_active());elm_shutdown();
   CHECK(!pthread_create(&thread,NULL,verify,NULL) && !pthread_join(thread,NULL));free(token);free(user);return result;
}
