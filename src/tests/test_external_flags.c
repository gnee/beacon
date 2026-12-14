#include "../connection.h"
#include <Ecore.h>
#include <Ecore_Con.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static Eflmail_Connection *conn;
static const char *mode;
static int completed,observations,changes,pages,body_started,action_done;
static uint64_t serial;
static Ecore_Timer *timer;
static void finish(void) { completed=1;ecore_main_loop_quit(); }
static Eina_Bool deadline(void *d) { (void)d;timer=NULL;fprintf(stderr,"external flags timeout: %s pages=%d flags=%d changes=%d\n",mode,pages,observations,changes);ecore_main_loop_quit();return 0; }
static void folders(void *d,const char **names,int n) { (void)d;assert(n==1);assert(!eflmail_connection_select(conn,names[0])); }
static void history(void *d,const Eflmail_History_Page *p)
{
   (void)d;pages++;serial=p->serial;assert(p->uidvalidity==123 && p->count==(!strcmp(mode,"action") ? 2 : 1) && p->messages[0].uid==400);
   if (!strcmp(mode,"action") && pages==2) { assert(action_done && changes && !observations && p->messages[0].seen && p->messages[1].seen);finish();return; }
   if ((!strcmp(mode,"scan") && pages==1) || (!strcmp(mode,"sequence") && pages==2) ||
       (!strcmp(mode,"decline") && pages==2) || (!strcmp(mode,"duplicate") && pages==2) ||
       (!strcmp(mode,"quoted") && pages==2) || (!strcmp(mode,"nested") && pages==2)) {
      assert(changes>=1 && p->messages[0].seen);finish();return;
   }
   assert(!p->messages[0].seen);assert(!eflmail_connection_history_next(conn));
}
static int flags(void *d,uint64_t scope,uint32_t uid,int seen)
{
   (void)d;assert(scope==serial && uid==400);observations++;
   if (!strcmp(mode,"decline")) { assert(seen);return -1; }
   if (!strcmp(mode,"idle")) { assert(seen==(observations==1));if (observations==2) finish(); }
   else { assert(seen);if (!strcmp(mode,"poll")) finish(); }
   return 0;
}
static void changed(void *d,unsigned long count) { (void)d;assert(count==(!strcmp(mode,"action") ? 2u : 1u));changes++; }
static void seen(void *d,uint64_t scope,uint32_t uid,int value,Eflmail_Action_Result result)
{ (void)d;assert(!strcmp(mode,"action") && scope==serial && uid==400 && value && result==EFLMAIL_ACTION_CONFIRMED);action_done=1; }
static void status(void *d,const char *s)
{
   (void)d;if ((strcmp(mode,"body") && strcmp(mode,"action")) || body_started || !strstr(s,"IDLE")) return;
   body_started=1;
   if (!strcmp(mode,"action")) assert(!eflmail_connection_set_seen(conn,serial,123,400,1));
   else assert(!eflmail_connection_fetch_scoped_body(conn,serial,400));
}
static void body(void *d,unsigned long uid,const char *text,const char *error)
{ (void)d;assert(uid==400 && text && strstr(text,"Kept body") && !error && observations==1);finish(); }
int main(int argc,char **argv)
{
   if (argc!=3) return 2;
   mode=argv[2];ecore_con_init();
   Eflmail_Connection_Cbs cb={.on_folders=folders,.on_history=history,.on_mailbox_change=changed,.on_flags=flags,.on_status=status,.on_body=body,.on_seen=seen};
   conn=eflmail_connection_new("127.0.0.1",atoi(argv[1]),0,"fixture","synthetic",&cb);assert(conn);
   assert(!eflmail_connection_history_set(conn,1));assert(!eflmail_connection_monitor_options_set(conn,10,.02,.02));
   assert(!eflmail_connection_start(conn));timer=ecore_timer_add(3,deadline,NULL);ecore_main_loop_begin();if (timer) ecore_timer_del(timer);
   eflmail_connection_free(conn);ecore_con_shutdown();assert(completed);return 0;
}
