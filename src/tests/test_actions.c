#include "../connection.h"
#include <Ecore.h>
#include <Ecore_Con.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static Eflmail_Connection *conn;
static const char *scenario; static uint64_t serial; static uint32_t validity;
static int actions,completed,started,reconnected;
static Eina_Bool deadline(void *data)
{ (void)data; fprintf(stderr,"Action fixture deadline: %s actions=%d started=%d\n",scenario,actions,started); ecore_main_loop_quit(); return ECORE_CALLBACK_CANCEL; }
static void folders(void *data,const char **names,int count)
{ (void)data; assert(count==2 && !strcmp(names[0],"INBOX")); assert(!eflmail_connection_select(conn,names[0])); }
static void history(void *data,const Eflmail_History_Page *page)
{
   (void)data; assert(page->count==1 && page->uidvalidity==123);
   serial=page->serial; validity=page->uidvalidity;
   if (!actions) assert(page->messages[0].seen==!strcmp(scenario,"already"));
   if ((!strcmp(scenario,"drop") || !strcmp(scenario,"timeout") || !strcmp(scenario,"drop-before")) && actions) {
      assert(page->messages[0].seen==!!strcmp(scenario,"drop-before")); reconnected=completed=1; ecore_main_loop_quit(); return;
   }
   assert(!eflmail_connection_history_next(conn));
}
static void result(void *data,uint64_t scope,uint32_t uid,int seen,Eflmail_Action_Result outcome)
{
   (void)data; assert(scope==serial && uid==400 && (seen==0 || seen==1)); actions++;
   if (!strcmp(scenario,"drop") || !strcmp(scenario,"timeout") || !strcmp(scenario,"drop-before")) { assert(outcome==(!strcmp(scenario,"drop-before") ? EFLMAIL_ACTION_FAILED : EFLMAIL_ACTION_UNCERTAIN)); return; }
   Eflmail_Action_Result expected=(!strcmp(scenario,"success") || !strcmp(scenario,"already") || !strcmp(scenario,"spoof-flags")) ? EFLMAIL_ACTION_CONFIRMED :
      !strcmp(scenario,"switch") ? EFLMAIL_ACTION_CANCELLED : (!strcmp(scenario,"missing-after") || !strcmp(scenario,"conflict") || !strcmp(scenario,"restore-changed") || !strcmp(scenario,"restore-writable")) ? EFLMAIL_ACTION_UNCERTAIN : EFLMAIL_ACTION_FAILED;
   assert(outcome==expected);
   if (!strcmp(scenario,"success") && actions==1) {
      assert(!eflmail_connection_set_seen(conn,serial,validity,400,0)); return;
   }
   completed=1; ecore_main_loop_quit();
}
static void status(void *data,const char *text)
{
   (void)data;
   if (!started && strstr(text,"IDLE")) {
      started=1;
      assert(eflmail_connection_set_seen(conn,serial-1,validity,400,1)<0);
      assert(eflmail_connection_set_seen(conn,serial,validity+1,400,1)<0);
      assert(eflmail_connection_set_seen(conn,serial,validity,0,1)<0);
      assert(!eflmail_connection_set_seen(conn,serial,validity,400,1));
      assert(eflmail_connection_seen_busy(conn));
      assert(eflmail_connection_set_seen(conn,serial,validity,400,0)<0);
   }
   if (!strcmp(scenario,"switch") && strstr(text,"Updating read state")) assert(!eflmail_connection_select(conn,"Other"));
}
int main(int argc,char **argv)
{
   if (argc!=3) return 2;
   scenario=argv[2]; ecore_init(); ecore_con_init();
   Eflmail_Connection_Cbs cbs={.on_folders=folders,.on_history=history,.on_status=status,.on_seen=result};
   conn=eflmail_connection_new("127.0.0.1",atoi(argv[1]),0,"fixture","synthetic",&cbs); assert(conn);
   assert(!eflmail_connection_history_set(conn,1));
   assert(!eflmail_connection_options_set(conn,.8,NULL));
   assert(!eflmail_connection_monitor_options_set(conn,10,10,.02));
   assert(!eflmail_connection_start(conn)); Ecore_Timer *timer=ecore_timer_add(8,deadline,NULL); ecore_main_loop_begin();
   ecore_timer_del(timer); eflmail_connection_free(conn); ecore_con_shutdown(); ecore_shutdown();
   assert(completed && actions==(!strcmp(scenario,"success") ? 2 : 1));
   assert((strcmp(scenario,"drop") && strcmp(scenario,"timeout")) || reconnected); return 0;
}
