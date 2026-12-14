#include "../connection.h"
#include <Ecore.h>
#include <Ecore_Con.h>
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
static Eflmail_Connection *conn;
static const char *mode; static uint64_t serial; static int started,completed,callbacks;
static Eina_Bool deadline(void *d) { (void)d; fprintf(stderr,"label deadline %s callbacks=%d\n",mode,callbacks); ecore_main_loop_quit(); return 0; }
static void folders(void *d,const char **names,int n) {
 (void)d;(void)names; assert(!strncmp(mode,"trash",5) ? n>=2 : n==4);
 if (!strncmp(mode,"trash",5)) {
   assert(!eflmail_connection_select(conn,!strcmp(mode,"trash-source") ? "[Synthetic]/Corbeille" : !strcmp(mode,"trash-drafts") ? "Drafts" : "INBOX"));return;
 }
 assert(eflmail_connection_folder_role(conn,"[Synthetic]/All Mail")==EFLMAIL_FOLDER_ALL);
 assert(!eflmail_connection_select(conn,!strcmp(mode,"remove") || !strcmp(mode,"archive-work") ? "Work" : "INBOX"));
}
static void history(void *d,const Eflmail_History_Page *p) {
 (void)d; serial=p->serial; assert(p->uidvalidity==123); assert(!eflmail_connection_history_next(conn));
}
static void result(void *d,const Eflmail_Label_Result *r) {
 (void)d; callbacks++; assert(r->serial==serial && r->uid==400 && !strcmp(r->provider_id,"123456"));
 int trash=!strncmp(mode,"trash",5);
 if ((!strcmp(mode,"drop") || !strncmp(mode,"trash-drop",10) || !strcmp(mode,"trash-timeout")) && callbacks==1) { assert(r->result==EFLMAIL_ACTION_UNCERTAIN); return; }
 Eflmail_Action_Result want=(!strcmp(mode,"rejected") || !strcmp(mode,"wrong-id") || !strcmp(mode,"draft") || !strcmp(mode,"readonly")) ? EFLMAIL_ACTION_FAILED :
 (!strcmp(mode,"post-conflict") || !strcmp(mode,"lost-label") || !strcmp(mode,"dest-id")) ? EFLMAIL_ACTION_UNCERTAIN : EFLMAIL_ACTION_CONFIRMED;
 if (trash) {
   if (!strcmp(mode,"trash-rejected") || !strcmp(mode,"trash-draft") || !strcmp(mode,"trash-label-draft") || !strcmp(mode,"trash-wrong-id") || !strcmp(mode,"trash-readonly") || !strcmp(mode,"trash-already")) want=EFLMAIL_ACTION_FAILED;
   else if (strstr(mode,"trash-post-") || !strncmp(mode,"trash-drop-",11) || !strcmp(mode,"trash-dest-empty") || !strcmp(mode,"trash-dest-multiple") || !strcmp(mode,"trash-dest-writable")) want=EFLMAIL_ACTION_UNCERTAIN;
   else if (!strcmp(mode,"trash-switch")) want=EFLMAIL_ACTION_CANCELLED;
   assert(r->action==EFLMAIL_LABEL_TRASH);
 }
 assert(r->result==want);
 if (want==EFLMAIL_ACTION_CONFIRMED) { assert(r->destination_uid==700 && r->destination_validity==335); assert(r->reconciliation==(!strcmp(mode,"drop") || !strcmp(mode,"trash-drop") || !strcmp(mode,"trash-timeout")));if (trash) assert(!strcmp(r->destination,"[Synthetic]/Corbeille")); }
 completed=1; ecore_main_loop_quit();
}
static void status(void *d,const char *s) {
 (void)d;
 if (started && !strcmp(mode,"trash-switch") && strstr(s,"Moving message")) { assert(!eflmail_connection_select(conn,"Other"));return; }
 if (started || !strstr(s,"IDLE")) return;
 started=1;
 Eflmail_Label_Action action=!strncmp(mode,"trash",5) ? EFLMAIL_LABEL_TRASH : !strcmp(mode,"remove") ? EFLMAIL_LABEL_REMOVE : EFLMAIL_LABEL_ARCHIVE;
 if (!strcmp(mode,"trash-missing") || !strcmp(mode,"trash-ambiguous") || !strcmp(mode,"trash-mixed") || !strcmp(mode,"trash-generic") || !strcmp(mode,"trash-source") || !strcmp(mode,"trash-drafts")) {
   assert(!eflmail_connection_labels_available(conn,action));assert(eflmail_connection_labels(conn,serial,123,400,"123456",action)<0);completed=1;ecore_main_loop_quit();return;
 }
 assert(eflmail_connection_labels(conn,serial,123,400,"0",action)<0);
 assert(eflmail_connection_labels(conn,serial+1,123,400,"123456",action)<0);
 assert(eflmail_connection_labels(conn,serial,124,400,"123456",action)<0);
 assert(eflmail_connection_labels(conn,serial,123,0,"123456",action)<0);
 assert(eflmail_connection_labels(conn,serial,123,400,"123456",(Eflmail_Label_Action)99)<0);
 assert(!eflmail_connection_labels(conn,serial,123,400,"123456",action));
}
int main(int argc,char **argv) {
 if(argc!=3)return 2;
 mode=argv[2]; ecore_init();ecore_con_init();
 Eflmail_Connection_Cbs cb={.on_folders=folders,.on_history=history,.on_status=status,.on_labels=result};
 conn=eflmail_connection_new("127.0.0.1",atoi(argv[1]),0,"fixture","synthetic",&cb);assert(conn);
 assert(!eflmail_connection_history_set(conn,1)); assert(!eflmail_connection_options_set(conn,.8,NULL));
 assert(!eflmail_connection_monitor_options_set(conn,10,10,.02)); assert(!eflmail_connection_start(conn));
 Ecore_Timer *timer=ecore_timer_add(8,deadline,NULL);ecore_main_loop_begin();ecore_timer_del(timer);
 eflmail_connection_free(conn);ecore_con_shutdown();ecore_shutdown();assert(completed);return 0;
}
