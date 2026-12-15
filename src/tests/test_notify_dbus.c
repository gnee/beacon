#define _GNU_SOURCE
#include "../notify.h"
#include <Ecore.h>
#include <glib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int activated;
static char opened_account[64],opened_mailbox[64],opened_uid[64];

static void opened(void *data,const char *account,const char *mailbox,const char *uid)
{
   (void)data;
   activated++;
   snprintf(opened_account,sizeof opened_account,"%s",account ? account : "");
   snprintf(opened_mailbox,sizeof opened_mailbox,"%s",mailbox ? mailbox : "");
   snprintf(opened_uid,sizeof opened_uid,"%s",uid ? uid : "");
   ecore_main_loop_quit();
}

static Eina_Bool timeout_cb(void *data)
{
   (void)data;
   ecore_main_loop_quit();
   return ECORE_CALLBACK_CANCEL;
}

int main(int argc,char **argv)
{
   if (argc!=2) { fprintf(stderr,"usage: %s STATE_DIRECTORY\n",argv[0]); return 2; }
   if (!ecore_init()) { fprintf(stderr,"ecore_init failed\n"); return 2; }
   char *error=NULL;
   Eflmail_Notify *notify=eflmail_notify_new(argv[1],opened,NULL,&error);
   if (!notify) { fprintf(stderr,"notify_new: %s\n",error ? error : "(none)"); g_free(error); ecore_shutdown(); return 1; }
   Eflmail_Notify_Message message={0};
   message.account_id="aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
   message.account_label="Work";
   message.mailbox="INBOX";
   message.uidvalidity=42;
   message.uid="7";
   message.sender="Alice <alice@example.invalid>";
   message.subject="<b>Hello</b> from C3 & <a href=\"http://example.invalid\">link</a>";
   int result=eflmail_notify_arrival(notify,&message,0,&error);
   if (result!=1) {
      fprintf(stderr,"arrival: %d %s\n",result,error ? error : "(none)");
      g_free(error); eflmail_notify_free(notify); ecore_shutdown(); return 1;
   }
   Ecore_Timer *timer=ecore_timer_add(5.0,timeout_cb,NULL);
   ecore_main_loop_begin();
   if (timer) ecore_timer_del(timer);
   Eflmail_Notify_Message sync={0};
   sync.account_id=message.account_id; sync.account_label="Work"; sync.mailbox="INBOX";
   sync.uidvalidity=42; sync.uid="8"; sync.sender="Alice"; sync.subject="Historical";
   int duplicate=eflmail_notify_arrival(notify,&message,0,&error);
   int initial=eflmail_notify_arrival(notify,&sync,1,&error);
   /* Hardening: a request freed before its reply is dispatched must be
    * cancelled, never delivered into freed memory. The mock replies
    * asynchronously, so the reply is still in flight here. */
   Eflmail_Notify_Message late={0};
   late.account_id=message.account_id; late.account_label="Work"; late.mailbox="INBOX";
   late.uidvalidity=42; late.uid="9"; late.sender="Alice"; late.subject="Late";
   int late_delivered=eflmail_notify_arrival(notify,&late,0,&error);
   if (late_delivered!=1) {
      fprintf(stderr,"late arrival: %d %s\n",late_delivered,error ? error : "(none)");
      g_free(error); eflmail_notify_free(notify); ecore_shutdown(); return 1;
   }
   eflmail_notify_free(notify);
   Ecore_Timer *late_timer=ecore_timer_add(1.0,timeout_cb,NULL);
   ecore_main_loop_begin();
   if (late_timer) ecore_timer_del(late_timer);
   ecore_shutdown();
   printf("OPENED=%d ACCOUNT=%s MAILBOX=%s UID=%s DUPLICATE=%d INITIAL=%d LATE=%d\n",
      activated,opened_account,opened_mailbox,opened_uid,duplicate,initial,late_delivered);
   int ok=activated==1 && !strcmp(opened_account,message.account_id) &&
      !strcmp(opened_mailbox,"INBOX") && !strcmp(opened_uid,"7") &&
      duplicate==0 && initial==0 && late_delivered==1 && !error;
   g_free(error);
   return ok ? 0 : 1;
}
