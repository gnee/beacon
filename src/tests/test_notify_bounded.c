#define _GNU_SOURCE
#include "../notify.h"
#include <assert.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int deliveries;
static int deliver(void *data,const Eflmail_Notify_Message *message,unsigned *id)
{
   (void)data; (void)message; (void)id; deliveries++; return 0;
}

static Eflmail_Notify_Message message(const char *uid)
{
   Eflmail_Notify_Message m={0};
   m.account_id="aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
   m.mailbox="INBOX";
   m.uidvalidity=1;
   m.uid=uid;
   return m;
}

int main(void)
{
   char *dir=g_dir_make_tmp("eflmail-notify-bounded-XXXXXX",NULL); assert(dir);
   assert(!chmod(dir,0700)); char *error=NULL;
   Eflmail_Notify *notify=eflmail_notify_new(dir,NULL,NULL,&error); assert(notify && !error);
   eflmail_notify_set_deliver(notify,deliver,NULL);
   for (unsigned i=1;i<=5;i++) {
      char uid[16]; snprintf(uid,sizeof uid,"%u",i);
      Eflmail_Notify_Message m=message(uid);
      assert(eflmail_notify_arrival(notify,&m,0,&error)==1 && !error);
   }
   assert(deliveries==5);
   eflmail_notify_free(notify);
   char *path=g_build_filename(dir,"notifications.seen",NULL);
   char *state=NULL; gsize length=0; assert(g_file_get_contents(path,&state,&length,NULL));
   unsigned lines=0; for (gsize i=0;i<length;i++) if (state[i]=='\n') lines++;
   assert(lines==5); /* header plus four retained keys */
   g_free(state); deliveries=0;
   notify=eflmail_notify_new(dir,NULL,NULL,&error); assert(notify && !error);
   eflmail_notify_set_deliver(notify,deliver,NULL);
   Eflmail_Notify_Message first=message("1");
   assert(eflmail_notify_arrival(notify,&first,0,&error)==1 && deliveries==1);
   Eflmail_Notify_Message last=message("5");
   assert(eflmail_notify_arrival(notify,&last,0,&error)==0 && deliveries==1);
   Eflmail_Notify_Message evicted=message("2");
   assert(eflmail_notify_arrival(notify,&evicted,0,&error)==1 && deliveries==2);
   eflmail_notify_free(notify);
   unlink(path); g_free(path); rmdir(dir); g_free(dir);
   return 0;
}
