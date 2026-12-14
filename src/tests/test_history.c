#include "../history.h"
#include <Ecore.h>
#include <Ecore_Con.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static Eflmail_Connection *conn;
static Eflmail_History *history;
static unsigned long count,expected;
static uint32_t cursor;
static uint64_t serial;
static int phase,failed,ticks,completed;
static const char *scenario;
#define CHECK(x) do { if (!(x)) { failed=1; fprintf(stderr,"History failure %d: %s\n",__LINE__,#x); } } while (0)
static Eina_Bool pulse(void *data) { (void)data; ticks++; return ECORE_CALLBACK_RENEW; }
static Eina_Bool deadline(void *data) { (void)data; failed=1; ecore_main_loop_quit(); return ECORE_CALLBACK_CANCEL; }
static void stored(void *data,const Eflmail_History_Result *r,const char *error)
{
   (void)data; CHECK(r && !error); if (!r) { fprintf(stderr,"%s\n",error); ecore_main_loop_quit(); return; }
   if (!r->read) {
      CHECK(!eflmail_connection_history_next(conn));
      if (r->state.headers_complete) {
         if (!strcmp(scenario,"append") && r->state.last_uid==30000) return;
         phase=1; expected=!strcmp(scenario,"append") ? 30003 : 30000; count=0; cursor=0;
         CHECK(!eflmail_history_read(history,0,0));
      }
   } else if (phase==1) {
      const Eflmail_Message_Page *page=r->page; CHECK(page->count<=50);
      if (!page->count) {
         CHECK(count==(!strcmp(scenario,"expunge") ? 9999 : !strcmp(scenario,"append") ? 10001 : 10000));
         CHECK(expected==(!strcmp(scenario,"expunge") ? 3 : 0));
         phase=2; CHECK(!eflmail_history_read(history,cursor,1));
      } else {
         for (size_t i=0;i<page->count;i++) { CHECK(page->rows[i].uid==expected); CHECK((page->rows[i].flags&EFLMAIL_STORE_FLAG_DRAFT)==(expected==30000 ? EFLMAIL_STORE_FLAG_DRAFT : 0));
            if (!strcmp(scenario,"gmail")) {
               char provider[32]; snprintf(provider,sizeof provider,"%llu",(unsigned long long)(UINT64_MAX-expected/3+1));
               CHECK(page->rows[i].provider_id && !strcmp(page->rows[i].provider_id,provider));
            }
            expected-=3; count++; }
         cursor=page->rows[page->count-1].uid; CHECK(!eflmail_history_read(history,cursor,0));
      }
   } else {
      CHECK(r->page->count==50 && r->page->rows[0].uid==cursor+150);
      CHECK(eflmail_connection_fetch_scoped_body(conn,serial-1,30000)<0);
      CHECK(!eflmail_connection_fetch_scoped_body(conn,serial,30000));
   }
}
static void headers(void *data,const Eflmail_History_Page *page)
{
   (void)data; CHECK(page->count<=50); CHECK(page->last_sequence-page->first_sequence<50);
   serial=page->serial; CHECK(!eflmail_history_write(history,page));
}
static void body(void *data,unsigned long uid,const char *text,const char *error)
{ (void)data; CHECK(uid==30000 && text && strstr(text,"On demand") && !error); completed=1; ecore_main_loop_quit(); }
static void status(void *data,const char *text)
{
   (void)data;
   if (strstr(text,"metadata") && (!strcmp(scenario,"missing") || !strcmp(scenario,"duplicate"))) {
      completed=1; ecore_main_loop_quit();
   }
}
static void folders(void *data,const char **names,int n)
{ (void)data; CHECK(n==1); CHECK(!eflmail_connection_select(conn,names[0])); }
int main(int argc,char **argv)
{
   if (argc!=4) return 2;
   scenario=argv[3]; ecore_init(); ecore_con_init();
   Eflmail_History_Config config={.directory=argv[2],.profile_key="1111111111111111111111111111111111111111111111111111111111111111",.metadata={
      .label="Synthetic history",.provider=EFLMAIL_PROVIDER_IMAP,.username="fixture",.imap_host="127.0.0.1",.imap_port=993,.imap_tls=1,
      .smtp_host="smtp.example.invalid",.smtp_port=465,.smtp_tls=1}};
   char gmail_account[33];
   if (!strcmp(scenario,"gmail")) {
      char path[512]; snprintf(path,sizeof path,"%s/accounts.sqlite",argv[2]); Eflmail_Store *store=NULL;
      CHECK(!eflmail_store_open(path,&store));
      CHECK(!eflmail_store_google_account(store,"fixture@example.invalid","fixture-subject",gmail_account));
      CHECK(!eflmail_store_close(store)); config.account_id=gmail_account;
   }
   history=eflmail_history_new(&config,stored,NULL); CHECK(history);
   Eflmail_Connection_Cbs cbs={.on_status=status,.on_folders=folders,.on_history=headers,.on_body=body};
   conn=eflmail_connection_new("127.0.0.1",atoi(argv[1]),0,"fixture","synthetic",&cbs);
   CHECK(!eflmail_connection_history_set(conn,1)); CHECK(!eflmail_connection_start(conn));
   Ecore_Timer *timer=ecore_timer_add(25,deadline,NULL),*ticker=ecore_timer_add(.01,pulse,NULL); ecore_main_loop_begin();
   ecore_timer_del(timer); ecore_timer_del(ticker);
   eflmail_history_free(history); eflmail_connection_free(conn); ecore_con_shutdown(); ecore_shutdown();
   CHECK(completed && (ticks>5 || !strcmp(scenario,"missing") || !strcmp(scenario,"duplicate"))); return failed;
}
