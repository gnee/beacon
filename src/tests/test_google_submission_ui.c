/* Entire receive/reply/OAuth/SMTP/Sent route against private synthetic peers. */
#define EFLMAIL_TESTING
#include "../ui.c"
#include "../secrets.h"
#include "../encoding.h"
#include <assert.h>
#include <fcntl.h>
#include <pthread.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include "compose_attachment_fixture.h"
static const char *directory,*mode,*endpoint,*ca;
static char identity[33],other_id[33],attempt[33],token_url[512];
static int phase,ticks,failed,finished,seed_ok;
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"Google submission %s phase %d line %d: %s\n",mode,phase,__LINE__,#x);failed=1; } } while (0)
static void *seed(void *data)
{
   (void)data;Eflmail_Secret value={.client_id="fixture-desktop",.client_secret="synthetic-client-secret",
      .refresh_token="fixture-refresh",.subject="fixture-subject",.email="fixture@example.invalid"};char *error=NULL;
   seed_ok=!eflmail_secret_put(identity,&value,NULL,&error);free(error);return NULL;
}
static void input(Evas_Object *entry,const char *text)
{ char *markup=elm_entry_utf8_to_markup(text);elm_entry_entry_set(entry,markup);free(markup); }
static int text_has(Evas_Object *entry,const char *text)
{ char *plain=elm_entry_markup_to_utf8(elm_entry_entry_get(entry));int yes=plain && strstr(plain,text);free(plain);return yes; }
static int idle_acknowledged(void)
{
   const char *status=elm_object_text_get(app.status_label);
   /* seen_ready includes IDLE_START. Closing before its unread continuation can
    * reset the fixture socket; wait for the real acknowledgement instead. */
   return status && strstr(status,"Connected — IDLE") && !app.requested_uid && eflmail_connection_seen_ready(app.conn);
}
static Eina_Bool control(void *data,Ecore_Fd_Handler *handler)
{
   (void)data;char byte=0;int fd=ecore_main_fd_handler_fd_get(handler);assert(read(fd,&byte,1)==1);
   CHECK(app.compose && app.compose->google_pending);
   if (byte=='O') cache_open();
   else if (byte=='S') reset_account_view();
   else if (byte=='C') eflmail_compose_request_close(app.compose);
   else if (byte=='E') input(app.compose->body,"Newer edits during authorization");
   else CHECK(0 && "unknown control");
   assert(write(fd,"K",1)==1);return ECORE_CALLBACK_RENEW;
}
static Eina_Bool exercise(void *data)
{
   if (test_attachment_waiting) return ECORE_CALLBACK_RENEW;
   (void)data;
   if (++ticks>1800 || failed) { CHECK(ticks<=1800);if (app.compose) evas_object_del(app.compose->win);evas_object_del(app.win);return ECORE_CALLBACK_CANCEL; }
   Eflmail_Compose *c=app.compose;
   if (!phase) {
      app.history_directory=directory;app.google_options.directory=directory;app.google_options.open_browser=0;
      snprintf(token_url,sizeof token_url,"%s/token",endpoint);app.google_options.oauth.token_url=token_url;
      app.google_options.oauth.request_timeout=2;app.google_options.oauth.ca_file=ca;
      Eflmail_Google_Result initial={.email="fixture@example.invalid",.access_token="fixture-initial",.expires_at=time(NULL)+3600};
      memcpy(initial.account_id,identity,33);start_google_connection(&initial);
      free(app.account.smtp_host);app.account.smtp_host=strdup("localhost");
      app.account.smtp_port=atoi(getenv("EFLMAIL_FIXTURE_SMTP_PORT"));app.account.smtp_tls=1;
      phase=1;
   } else if (phase==1 && app.content && app.content_uid==400 && app.history_state.headers_complete && idle_acknowledged() && !elm_object_disabled_get(app.reply_button)) {
      CHECK(!elm_object_disabled_get(app.reply_button));evas_object_smart_callback_call(app.reply_button,"clicked",NULL);phase=2;
   } else if (phase==2 && c && c->dirty) {
      CHECK(c->google_enabled && c->send_allowed && !strcmp(c->draft_account,identity));
      CHECK(c->in_reply_to && !strcmp(c->in_reply_to,"<parent@fixture.invalid>"));
      CHECK(text_has(c->to,"peer@example.invalid") && text_has(c->body,"> Original synthetic message"));
      if (!strcmp(mode,"wrong-binding")) {
         /* Bind a complete worker/controller to the wrong local account rather
          * than mutating a field the save result correctly restores. */
         evas_object_del(c->win);memcpy(app.storage_id,other_id,33);on_compose_clicked(&app,NULL,NULL);c=app.compose;
         CHECK(c && c->google_enabled && !strcmp(c->draft_account,other_id));
         Eflmail_Draft wrong={.from="fixture@example.invalid",.to="peer@example.invalid",.subject="Re: Controlled message",
            .body="Original synthetic reply",.in_reply_to="<parent@fixture.invalid>",.references="<root@fixture.invalid> <parent@fixture.invalid>"};
         CHECK(!eflmail_compose_prefill(c,&wrong));
      }
      input(c->bcc,"hidden@example.invalid");input(c->body,"Synthetic Gmail reply\n.dot");
      if (!strcmp(mode,"success")) {
         static const unsigned char bytes[]={'g','m','a','i','l',' ',0x00,0xff,'\n','.','d','o','t'};
         char path[512];snprintf(path,sizeof path,"%s/google attachment.txt",directory);
         int fd=open(path,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC,0600);CHECK(fd>=0);
         if (fd>=0) { CHECK(write(fd,bytes,sizeof bytes)==(ssize_t)sizeof bytes);CHECK(!close(fd)); }
         char *error=NULL;CHECK(!test_attachment_add(c,path,&error) && !error);
         CHECK(c->attachment_count==1 && c->attachments[0].length==sizeof bytes &&
            !memcmp(c->attachments[0].data,bytes,sizeof bytes));
      }
      if (!strcmp(mode,"wrong-from")) input(c->from,"other@example.invalid");
      if (!strcmp(mode,"success")) {
         elm_entry_entry_set(c->body,"<b>Synthetic Gmail reply</b><br>.dot");
         CHECK(!eflmail_compose_signatures_set(c,directory));phase=201;return ECORE_CALLBACK_RENEW;
      }
      evas_object_smart_callback_call(c->send,"clicked",NULL);
      if (!strcmp(mode,"wrong-from")) { CHECK(!c->smtp && !c->google_pending && !c->draft_busy);phase=7; }
      else { CHECK(c->draft_busy);phase=3; }
   } else if (phase==201 && !c->signature_busy && !c->signature_timer) {
      CHECK(c->signature.count==1 && strstr(c->signature.html,"OAuth signature"));
      evas_object_smart_callback_call(c->send,"clicked",NULL);CHECK(c->draft_busy);phase=3;
   } else if (phase==3 && !c) {
      CHECK(!strcmp(mode,"close-refresh"));finished=1;evas_object_del(app.win);return ECORE_CALLBACK_CANCEL;
   } else if (phase==3 && c && !c->draft_busy && !c->google_pending && !c->google_cleanup && c->result!=1) {
      if (!strcmp(mode,"success") || !strcmp(mode,"no-sent") || !strcmp(mode,"ambiguous-sent")) {
         CHECK(c->result==2 && !elm_object_disabled_get(c->view_sent));memcpy(attempt,c->attempt,33);
         CHECK(elm_object_disabled_get(c->send));evas_object_smart_callback_call(c->send,"clicked",NULL);CHECK(!c->draft_busy);
         evas_object_smart_callback_call(c->view_sent,"clicked",NULL);phase=4;
      } else {
         CHECK(c->result==(!strcmp(mode,"uncertain") ? -2 : !strcmp(mode,"auth-reject") ? -1 : 0));
         if (!strcmp(mode,"offline-refresh") || !strcmp(mode,"switch-refresh")) {
            CHECK(!c->send_allowed && !strcmp(c->account.username,"fixture@example.invalid") && !strcmp(c->draft_account,identity));
         }
         if (!strcmp(mode,"edit-refresh")) CHECK(c->dirty && text_has(c->body,"Newer edits"));
         phase=7;
      }
   } else if (phase==4) {
      if (!strcmp(mode,"no-sent") || !strcmp(mode,"ambiguous-sent")) {
         CHECK(!strcmp(app.live_folders[app.current_folder],"INBOX"));
         CHECK(strstr(elm_object_text_get(app.status_label),"Sent folder"));phase=7;
      } else if (app.content_uid==700 && !strcmp(app.live_folders[app.current_folder],"Archive/Delivered") && idle_acknowledged()) {
         char expected[64];snprintf(expected,sizeof expected,"<%s@eflmail.local>",attempt);
         CHECK(app.content->headers.message_id && !strcmp(app.content->headers.message_id,expected));
         CHECK(text_has(app.reader,"Synthetic Gmail reply"));phase=7;
      }
   } else if (phase==7) {
      if (c) eflmail_compose_request_close(c);
      phase=8;
   } else if (phase==8 && !c) {
      finished=1;evas_object_del(app.win);return ECORE_CALLBACK_CANCEL;
   }
   return ECORE_CALLBACK_RENEW;
}
int main(int argc,char **argv)
{
   if (argc!=7) return 2;
   directory=argv[1];endpoint=argv[2];mode=argv[3];ca=argv[4];google_imap_port=atoi(argv[5]);
   setenv("EFLMAIL_FIXTURE_SMTP_PORT",argv[6],1);
   char path[512];snprintf(path,sizeof path,"%s/accounts.sqlite",directory);Eflmail_Store *store=NULL;
   assert(!eflmail_store_open(path,&store));assert(!eflmail_store_google_account(store,"fixture@example.invalid","fixture-subject",identity));
   assert(!eflmail_store_google_account(store,"other@example.invalid","fixture-other",other_id));assert(!eflmail_store_close(store));
   if (!strcmp(mode,"success")) {
      const char *encoded="iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mP8/x8AAwMCAO+jRZkAAAAASUVORK5CYII=";
      unsigned char *image=NULL;size_t n=0;assert(!eflmail_base64_decode(encoded,strlen(encoded),&image,&n));
      snprintf(path,sizeof path,"%s/logo.png",directory);assert(g_file_set_contents(path,(const char *)image,n,NULL));free(image);
      snprintf(path,sizeof path,"%s/signature.html",directory);assert(g_file_set_contents(path,"<table><tr><td>OAuth signature</td><td><img width='174' height='65' src='logo.png'></td></tr></table>",-1,NULL));
      Eflmail_Signature signature={0};char *error=NULL;assert(!eflmail_signature_import(path,"fixture@example.invalid",0,NULL,&signature,&error));
      assert(!eflmail_signature_profile_save(directory,identity,&signature,NULL,&error));eflmail_signature_clear(&signature);
   }
   if (strcmp(mode,"missing-secret")) { pthread_t worker;assert(!pthread_create(&worker,NULL,seed,NULL));assert(!pthread_join(worker,NULL) && seed_ok); }
   elm_init(1,argv);ecore_con_init();
   int fd=socket(AF_UNIX,SOCK_STREAM,0);assert(fd>=0);struct sockaddr_un address={.sun_family=AF_UNIX};
   assert(snprintf(address.sun_path,sizeof address.sun_path,"%s/control.sock",directory)<(int)sizeof address.sun_path);
   assert(!connect(fd,(struct sockaddr *)&address,sizeof address));
   Ecore_Fd_Handler *handler=ecore_main_fd_handler_add(fd,ECORE_FD_READ,control,NULL,NULL,NULL);
   ecore_timer_add(.01,exercise,NULL);char *args[]={argv[0],NULL};int rc=eflmail_ui_run(1,args);
   ecore_main_fd_handler_del(handler);close(fd);CHECK(!eflmail_google_active());ecore_con_shutdown();elm_shutdown();CHECK(finished);return rc || failed;
}
