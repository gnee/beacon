#define _GNU_SOURCE
#include "../ui.c"
#include <sys/socket.h>
#include <sys/un.h>
static int phase,ticks,failed,completed,port,idle_ready;
static const char *mode,*directory;
static Eflmail_Content *original;
static uint64_t original_serial;
#define CHECK(x) do { if (!(x)) { failed++;fprintf(stderr,"external UI %d: %s\n",__LINE__,#x); } } while (0)
static void status(void *d,const char *s) { idle_ready=strstr(s,"IDLE")!=NULL;conn_on_status(d,s); }
static void signal_server(char value)
{
   int fd=socket(AF_UNIX,SOCK_STREAM|SOCK_NONBLOCK,0);CHECK(fd>=0);
   struct sockaddr_un address={.sun_family=AF_UNIX};snprintf(address.sun_path,sizeof address.sun_path,"%s/control",directory);
   CHECK(!connect(fd,(struct sockaddr *)&address,sizeof address));CHECK(write(fd,&value,1)==1);close(fd);
}
static Eina_Bool finish(void) { completed=1;evas_object_del(app.win);return 0; }
static int settled(void)
{ return app.history_state.headers_complete && app.content && !app.requested_uid && !app.observed_pending && !app.observed_count && !eflmail_offline_busy(app.body_cache) && idle_ready && eflmail_connection_seen_ready(app.conn); }
static Eina_Bool exercise(void *data)
{
   (void)data;if (++ticks>1500 || failed) { CHECK(ticks<=1500);return finish(); }
   if (!phase) {
      reset_account_view();app.history_directory=directory;
      char path[512],other[33];snprintf(path,sizeof path,"%s/accounts.sqlite",directory);Eflmail_Store *store=NULL;
      CHECK(!eflmail_store_open(path,&store));CHECK(!eflmail_store_google_account(store,"fixture@example.invalid","synthetic",app.storage_id));
      CHECK(!eflmail_store_google_account(store,"other@example.invalid","other",other));
      Eflmail_Mailbox_State label={0},alien={0};CHECK(!eflmail_store_mailbox_observe(store,app.storage_id,"Label",123,&label));CHECK(!eflmail_store_mailbox_observe(store,other,"INBOX",123,&alien));
      const char *provider=!strcmp(mode,"old") ? "100001" : "123456";
      Eflmail_Stored_Message m={.uid=700,.provider_id=(char *)provider,.subject="Cached alias",.sender="fixture@example.invalid",.date=""};
      CHECK(!eflmail_store_batch_begin(store,&label.scope,NULL));CHECK(!eflmail_store_batch_put(store,&m,NULL));CHECK(!eflmail_store_batch_commit(store,700,"",1));
      CHECK(!eflmail_store_batch_begin(store,&alien.scope,NULL));CHECK(!eflmail_store_batch_put(store,&m,NULL));CHECK(!eflmail_store_batch_commit(store,700,"",1));CHECK(!eflmail_store_close(store));
      app.google_email=strdup("fixture@example.invalid");eflmail_account_init(&app.account);
      app.account.name=strdup("Synthetic flags");app.account.username=strdup("fixture");app.account.imap_host=strdup("127.0.0.1");app.account.imap_port=port;
      app.account_ready=1;app.mode=UI_ACCOUNT;show_workspace(1);
      Eflmail_Connection_Cbs cb={.user_data=&app,.on_status=status,.on_login=conn_on_login,.on_folders=conn_on_folders,.on_messages=conn_on_messages,
         .on_body=conn_on_body,.on_content=conn_on_content,.on_raw_body=conn_on_raw_body,.on_history=conn_on_history,.on_mailbox_selected=conn_on_selected,
         .on_mailbox_change=conn_on_change,.on_seen=conn_on_seen,.on_labels=conn_on_labels,.on_flags=conn_on_flags};
      app.conn=eflmail_connection_new("127.0.0.1",port,0,"fixture","synthetic",&cb);CHECK(app.conn);
      CHECK(!eflmail_connection_history_set(app.conn,1));CHECK(!eflmail_connection_monitor_options_set(app.conn,10,10,.02));CHECK(!eflmail_connection_start(app.conn));phase=1;
   } else if (phase==1 && settled()) {
      CHECK(app.selected_uid==400 && !(app.live_flags[0]&1));CHECK(app.live_flags[0]&EFLMAIL_STORE_FLAG_DRAFT);
      original=app.content;original_serial=app.history_serial;
      CHECK(strstr(elm_object_text_get(app.unread_label),"partial coverage"));
      CHECK(strstr(elm_object_text_get(app.unread_label),"folders incomplete"));
      if (!strcmp(mode,"guards")) {
         CHECK(conn_on_flags(NULL,app.history_serial+1,400,1)<0);
         app.offline_mode=1;CHECK(conn_on_flags(NULL,app.history_serial,400,1)<0);unread_status();CHECK(strstr(elm_object_text_get(app.unread_label),"offline/stale"));app.offline_mode=0;
         app.observed_pending=1;app.observed_uid=400;app.observed_seen=1; /* simulate a snapshot already submitted */
         CHECK(!conn_on_flags(NULL,app.history_serial,400,1) && !app.observed_count);
         CHECK(!conn_on_flags(NULL,app.history_serial,400,0));CHECK(!conn_on_flags(NULL,app.history_serial,400,1));
         CHECK(app.observed_count==1 && app.observed[0].seen==1);
         for (int i=0;i<49;i++) CHECK(!conn_on_flags(NULL,app.history_serial,(uint32_t)(500+i),1));
         CHECK(app.observed_count==50 && conn_on_flags(NULL,app.history_serial,999,1)<0 && !app.observed_count && app.unread_stale);
         CHECK(elm_object_disabled_get(app.seen_button));app.observed_pending=0;signal_server('G');return finish();
      }
      signal_server('1');phase=2;ticks=0;
   } else if (phase==2 && settled()) {
      unsigned want=!strcmp(mode,"old") ? 159 : 0;
      if (app.cache_stats.account_unread!=want) return ECORE_CALLBACK_RENEW;
      if (!strcmp(mode,"uid") || !strcmp(mode,"old")) CHECK(app.history_serial==original_serial && app.content==original && app.selected_uid==400);
      else CHECK(app.history_serial>original_serial);
      CHECK(!app.unread_stale);
      if (!strcmp(mode,"old")) { CHECK(!(app.live_flags[0]&1) && app.message_count==50);return finish(); }
      CHECK(app.live_flags[0]&1);
      if (!strcmp(mode,"uid")) { signal_server('0');phase=3; } else return finish();
   } else if (phase==3 && settled() && app.cache_stats.account_unread==1) {
      CHECK(!(app.live_flags[0]&1) && (app.live_flags[0]&EFLMAIL_STORE_FLAG_DRAFT));
      CHECK(app.content==original && app.history_serial==original_serial);return finish();
   }
   return ECORE_CALLBACK_RENEW;
}
int main(int argc,char **argv)
{
   if (argc!=4) return 2;
   port=atoi(argv[1]);mode=argv[2];directory=argv[3];setenv("ELM_ENGINE","software_x11",1);elm_init(1,argv);
   ecore_timer_add(.01,exercise,NULL);char *args[]={argv[0],"--demo",NULL};int rc=eflmail_ui_run(2,args);elm_shutdown();
   char path[512];snprintf(path,sizeof path,"%s/accounts.sqlite",directory);Eflmail_Store *store=NULL;CHECK(!eflmail_store_open(path,&store));
   Eflmail_Account_Page accounts={0};CHECK(!eflmail_store_accounts_page(store,NULL,5,&accounts));CHECK(accounts.count==2);
   for (size_t i=0;i<accounts.count;i++) {
      int own=!strcmp(accounts.rows[i].username,"fixture@example.invalid");Eflmail_Mailbox_State box={0};
      CHECK(!eflmail_store_mailbox_find(store,accounts.rows[i].id,own ? "Label" : "INBOX",&box));
      Eflmail_Message_Page p={0};CHECK(!eflmail_store_messages_page(store,&box.scope,0,50,&p));CHECK(p.count==1);
      int seen=own && strcmp(mode,"uid") && strcmp(mode,"guards");if (p.count) CHECK(!!(p.rows[0].flags&1)==seen);eflmail_message_page_clear(&p);
   }
   eflmail_account_page_clear(&accounts);CHECK(!eflmail_store_close(store));return rc || failed || !completed;
}
