#include "../connection.h"
#include <Ecore.h>
#include <Ecore_Con.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
static Eflmail_Connection *conn;
static const char *scenario;
static int calls, folders, failed, rejected;
static void needed(void *data)
{ (void)data; calls++; eflmail_connection_oauth_token(conn,!strcmp(scenario,"invalid") ? "injected\r\n" : !strcmp(scenario,"missing") ? NULL : "fixture-access"); }
static void login(void *data,int ok,const char *error)
{ (void)data; if (!ok) { rejected++; if (!error || strstr(error,"fixture-access")) failed=1; ecore_main_loop_quit(); } }
static void listed(void *data,const char **names,int count)
{ (void)data; (void)names; if (count!=1) failed=1; folders++; if (strcmp(scenario,"reconnect") || folders==2) ecore_main_loop_quit(); }
static Eina_Bool deadline(void *data) { (void)data; failed=1; ecore_main_loop_quit(); return ECORE_CALLBACK_CANCEL; }
int main(int argc,char **argv)
{
   if (argc!=3) return 2;
   scenario=argv[2]; ecore_init(); ecore_con_init();
   Eflmail_Connection_Cbs cbs={.on_login=login,.on_folders=listed};
   conn=eflmail_connection_new("127.0.0.1",atoi(argv[1]),0,"fixture@example.invalid",NULL,&cbs);
   if (!conn || eflmail_connection_oauth_set(conn,needed,NULL)) return 1;
   eflmail_connection_options_set(conn,1,NULL); eflmail_connection_monitor_options_set(conn,.05,.05,.01);
   Ecore_Timer *timer=ecore_timer_add(4,deadline,NULL); eflmail_connection_start(conn); ecore_main_loop_begin(); ecore_timer_del(timer);
   eflmail_connection_free(conn); ecore_con_shutdown(); ecore_shutdown();
   int ok=!strcmp(scenario,"ok") || !strcmp(scenario,"reconnect");
   return failed || (ok ? rejected || folders!=(!strcmp(scenario,"reconnect") ? 2 : 1) || calls!=folders : rejected!=1 || calls!=1);
}
