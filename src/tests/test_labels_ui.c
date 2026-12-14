#define _GNU_SOURCE
#include "../ui.c"
static int phase,ticks,failures,completed,port,idle_ready;
static const char *scenario,*directory;
#define CHECK(x) do { if (!(x)) { failures++; fprintf(stderr,"Label UI failure %d: %s\n",__LINE__,#x); } } while (0)
#include "ui_capture.h"
static void label_fixture_status(void *data,const char *status)
{
 /* seen_ready also allows IDLE_START, while the continuation is unread. A
  * successful normal-close fixture must wait for actual IDLE acknowledgement,
  * rather than racing that reply and resetting the loopback socket. */
 idle_ready=strstr(status,"IDLE")!=NULL;
 conn_on_status(data,status);
}
static void label_fixture_folders(void *d,const char **names,int n)
{
 if (!strcmp(scenario,"remove")) { const char *sorted[]={"Work","INBOX","[Synthetic]/All Mail","[Synthetic]/Trash"};conn_on_folders(d,sorted,n); }
 else conn_on_folders(d,names,n);
}
static Eina_Bool finish(void) { completed=1;evas_object_del(app.win);return 0; }
static Eina_Bool exercise(void *data)
{
 (void)data;if (++ticks>1200 || failures) { CHECK(ticks<=1200);return finish(); }
 if (!phase) {
   reset_account_view(); app.history_directory=directory;
   char path[512];snprintf(path,sizeof path,"%s/accounts.sqlite",directory);Eflmail_Store *store=NULL;
   CHECK(!eflmail_store_open(path,&store));CHECK(!eflmail_store_google_account(store,"fixture@example.invalid","Synthetic labels",app.storage_id));CHECK(!eflmail_store_close(store));
   app.google_email=strdup("fixture@example.invalid");eflmail_account_init(&app.account);
   app.account.name=strdup("Synthetic label fixture");app.account.username=strdup("fixture");app.account.imap_host=strdup("127.0.0.1");app.account.imap_port=port;
   app.account_ready=1;app.mode=UI_ACCOUNT;show_workspace(1);
   Eflmail_Connection_Cbs cb={.user_data=&app,.on_status=label_fixture_status,.on_login=conn_on_login,.on_folders=label_fixture_folders,.on_messages=conn_on_messages,
    .on_body=conn_on_body,.on_content=conn_on_content,.on_raw_body=conn_on_raw_body,.on_history=conn_on_history,.on_mailbox_selected=conn_on_selected,.on_mailbox_change=conn_on_change,.on_seen=conn_on_seen,.on_labels=conn_on_labels};
   app.conn=eflmail_connection_new("127.0.0.1",port,0,"fixture","synthetic",&cb);CHECK(app.conn);
   CHECK(!eflmail_connection_history_set(app.conn,1));CHECK(!eflmail_connection_options_set(app.conn,.8,NULL));CHECK(!eflmail_connection_monitor_options_set(app.conn,10,10,.02));CHECK(!eflmail_connection_start(app.conn));phase=1;
 } else if (phase==1 && app.content && app.history_state.headers_complete && !app.requested_uid && !eflmail_offline_busy(app.body_cache) && eflmail_connection_seen_ready(app.conn)) {
   CHECK(app.message_count==1 && app.selected_uid==400 && app.live_provider_ids[0]);
   seen_controls();CHECK(app.trash_button && !elm_object_disabled_get(app.trash_button));
   app.offline_mode=1;seen_controls();CHECK(elm_object_disabled_get(app.trash_button));
   on_label_clicked((void *)(intptr_t)EFLMAIL_LABEL_TRASH,app.trash_button,NULL);CHECK(!app.label_pending);
   app.offline_mode=0;uint32_t flags=app.live_flags[0];app.live_flags[0]|=EFLMAIL_STORE_FLAG_DRAFT;
   seen_controls();CHECK(elm_object_disabled_get(app.trash_button));
   on_label_clicked((void *)(intptr_t)EFLMAIL_LABEL_TRASH,app.trash_button,NULL);CHECK(!app.label_pending);
   app.live_flags[0]=flags;seen_controls();CHECK(!elm_object_disabled_get(app.trash_button));
   CHECK(!elm_object_disabled_get(app.archive_button));CHECK(elm_object_disabled_get(app.remove_label_button)==!!strcmp(scenario,"remove"));
   evas_object_smart_callback_call(app.reader_more,"clicked",NULL);evas_object_resize(app.win,800,600);phase=2;ticks=0;
 } else if (phase==2 && ticks>30 && eflmail_connection_seen_ready(app.conn)) {
   Evas_Object *button=!strncmp(scenario,"trash",5) ? app.trash_button : !strcmp(scenario,"remove") ? app.remove_label_button : app.archive_button;
   Evas_Coord x,y,w,h,ww,wh;evas_object_geometry_get(button,&x,&y,&w,&h);evas_object_geometry_get(app.win,NULL,NULL,&ww,&wh);
   CHECK(w>0 && h>0 && x>=0 && y>=0 && x+w<=ww && y+h<=wh);snapshot_window(app.win,"labels-before");
   evas_object_smart_callback_call(button,"clicked",NULL);CHECK(app.label_pending && app.message_count==1);CHECK(elm_object_disabled_get(app.seen_button));phase=3;ticks=0;
 } else if (phase==3 && !app.label_pending && app.history_state.headers_complete && !app.requested_uid &&
            !eflmail_history_busy(app.history) && !eflmail_offline_busy(app.body_cache) && idle_ready && eflmail_connection_seen_ready(app.conn)) {
   if (!strcmp(scenario,"rejected") || !strcmp(scenario,"trash-rejected")) { CHECK(app.message_count==1);CHECK(app.label_feedback && strstr(app.label_feedback,"not confirmed")); }
   else { CHECK(app.message_count==0);CHECK(app.label_feedback && strstr(app.label_feedback,"saved locally"));CHECK(app.cache_stats.account_unread==1); }
   snapshot_window(app.win,"labels-after");return finish();
 }
 return ECORE_CALLBACK_RENEW;
}
int main(int argc,char **argv)
{
 if(argc!=4)return 2;
 port=atoi(argv[1]);scenario=argv[2];directory=argv[3];setenv("ELM_ENGINE","software_x11",1);elm_init(1,argv);
 ecore_timer_add(.01,exercise,NULL);char *args[]={argv[0],"--demo",NULL};int rc=eflmail_ui_run(2,args);elm_shutdown();
 char path[512];snprintf(path,sizeof path,"%s/accounts.sqlite",directory);Eflmail_Store *s=NULL;CHECK(!eflmail_store_open(path,&s));
 Eflmail_Account_Page a={0};Eflmail_Mailbox_State all={0};Eflmail_Message_Page p={0};CHECK(!eflmail_store_accounts_page(s,NULL,1,&a));CHECK(a.count==1);
 if(strcmp(scenario,"rejected") && strcmp(scenario,"trash-rejected")) { CHECK(!eflmail_store_mailbox_find(s,a.rows[0].id,!strncmp(scenario,"trash",5) ? "[Synthetic]/Corbeille" : "[Synthetic]/All Mail",&all));CHECK(!eflmail_store_messages_page(s,&all.scope,0,50,&p));CHECK(p.count==1 && p.rows[0].uid==700); }
 eflmail_message_page_clear(&p);eflmail_account_page_clear(&a);eflmail_store_close(s);return rc || failures || !completed;
}
