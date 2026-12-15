#define _GNU_SOURCE
#include "../notify.h"
#include <assert.h>
#include <errno.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static char *directory(void)
{
   char *dir=g_dir_make_tmp("eflmail-notify-XXXXXX",NULL);
   assert(dir);
   assert(!chmod(dir,0700));
   return dir;
}

static void clear_directory(const char *dir)
{
   GDir *entries=g_dir_open(dir,0,NULL);
   const char *name;
   while (entries && (name=g_dir_read_name(entries))) {
      char *path=g_build_filename(dir,name,NULL);
      unlink(path);
      g_free(path);
   }
   if (entries) g_dir_close(entries);
   rmdir(dir);
   g_free((char *)dir);
}

typedef struct {
   unsigned count;
   int fail;
   char sender[64];
} Delivery;

static int deliver(void *data,const Eflmail_Notify_Message *message,unsigned *id)
{
   Delivery *delivery=data;
   delivery->count++;
   snprintf(delivery->sender,sizeof delivery->sender,"%s",message->sender ? message->sender : "");
   if (id) *id=delivery->count;
   return delivery->fail ? -1 : 0;
}

typedef struct {
   unsigned calls;
   char account[64],mailbox[64],uid[64];
} Opened;

static void opened(void *data,const char *account,const char *mailbox,const char *uid)
{
   Opened *opened=data;
   opened->calls++;
   snprintf(opened->account,sizeof opened->account,"%s",account);
   snprintf(opened->mailbox,sizeof opened->mailbox,"%s",mailbox);
   snprintf(opened->uid,sizeof opened->uid,"%s",uid);
}

static Eflmail_Notify_Message message(const char *uid,const char *message_id)
{
   Eflmail_Notify_Message m={0};
   m.account_id="aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
   m.account_label="Work";
   m.mailbox="INBOX";
   m.uidvalidity=42;
   m.uid=uid;
   m.message_id=message_id;
   m.sender="Alice <alice@example.invalid>";
   m.subject="Synthetic arrival";
   return m;
}

static void basic(void)
{
   char *dir=directory(); char *error=NULL; Delivery delivery={0}; Opened opened_calls={0};
   Eflmail_Notify *notify=eflmail_notify_new(dir,opened,&opened_calls,&error);
   assert(notify && !error);
   eflmail_notify_set_deliver(notify,deliver,&delivery);
   Eflmail_Notify_Message m=message("7",NULL);
   assert(eflmail_notify_arrival(notify,&m,0,&error)==1 && !error);
   assert(delivery.count==1 && !strcmp(delivery.sender,m.sender));
   assert(eflmail_notify_arrival(notify,&m,0,&error)==0 && !error);
   assert(delivery.count==1);
   m.uidvalidity=43;
   assert(eflmail_notify_arrival(notify,&m,0,&error)==1);
   m.uidvalidity=42; m.mailbox="Archive";
   assert(eflmail_notify_arrival(notify,&m,0,&error)==1);
   m.mailbox="INBOX"; m.uid="8";
   assert(eflmail_notify_arrival(notify,&m,1,&error)==0);
   assert(delivery.count==3);
   assert(eflmail_notify_arrival(notify,&m,0,&error)==0);
   assert(delivery.count==3);
   Eflmail_Notify_Message fallback=message(NULL,"<id@example.invalid>");
   assert(eflmail_notify_arrival(notify,&fallback,0,&error)==1);
   assert(eflmail_notify_arrival(notify,&fallback,0,&error)==0);
   fallback.message_id="<other@example.invalid>";
   assert(eflmail_notify_arrival(notify,&fallback,0,&error)==1);
   assert(opened_calls.calls==0);
   eflmail_notify_set_deliver(notify,NULL,NULL);
   eflmail_notify_free(notify);
   clear_directory(dir);
}

static void batching(void)
{
   char *dir=directory(); char *error=NULL; Delivery delivery={0};
   Eflmail_Notify *notify=eflmail_notify_new(dir,NULL,NULL,&error);
   assert(notify && !error);
   eflmail_notify_set_deliver(notify,deliver,&delivery);
   Eflmail_Notify_Message m=message("21",NULL);
   /* Backfill events stay in memory: no delivery and no state file yet. */
   assert(eflmail_notify_arrival(notify,&m,1,&error)==0 && !error);
   m.uid="22";
   assert(eflmail_notify_arrival(notify,&m,1,&error)==0 && !error);
   assert(delivery.count==0);
   char *path=g_build_filename(dir,"notifications.seen",NULL);
   struct stat st;
   assert(stat(path,&st)==-1 && errno==ENOENT);
   /* settle persists the batch once and is a no-op while clean. */
   assert(eflmail_notify_settle(notify,&error)==0 && !error);
   assert(!stat(path,&st) && (st.st_mode&0777)==0600);
   assert(eflmail_notify_settle(notify,&error)==0 && !error);
   eflmail_notify_free(notify);
   Delivery restarted={0};
   notify=eflmail_notify_new(dir,NULL,NULL,&error); assert(notify && !error);
   eflmail_notify_set_deliver(notify,deliver,&restarted);
   m.uid="21";
   assert(eflmail_notify_arrival(notify,&m,0,&error)==0 && restarted.count==0);
   eflmail_notify_free(notify);

   /* free() performs a best-effort save of an unsettled batch. */
   notify=eflmail_notify_new(dir,NULL,NULL,&error); assert(notify && !error);
   m.uid="23";
   assert(eflmail_notify_arrival(notify,&m,1,&error)==0);
   eflmail_notify_free(notify);
   Delivery restarted2={0};
   notify=eflmail_notify_new(dir,NULL,NULL,&error); assert(notify && !error);
   eflmail_notify_set_deliver(notify,deliver,&restarted2);
   assert(eflmail_notify_arrival(notify,&m,0,&error)==0 && restarted2.count==0);
   assert(-1==eflmail_notify_settle(NULL,&error) && error); g_free(error); error=NULL;
   eflmail_notify_free(notify);
   g_free(path); clear_directory(dir);
}

static void persistence(void)
{
   char *dir=directory(); char *error=NULL; Delivery delivery={0};
   Eflmail_Notify *notify=eflmail_notify_new(dir,NULL,NULL,&error);
   assert(notify && !error);
   eflmail_notify_set_deliver(notify,deliver,&delivery);
   Eflmail_Notify_Message m=message("9",NULL);
   assert(eflmail_notify_arrival(notify,&m,0,&error)==1);
   eflmail_notify_free(notify);
   char *path=g_build_filename(dir,"notifications.seen",NULL);
   struct stat st; assert(!stat(path,&st) && (st.st_mode&0777)==0600);
   char *state=NULL; gsize state_length=0; assert(g_file_get_contents(path,&state,&state_length,NULL));
   assert(g_str_has_prefix(state,"eflmail-notify 1\n"));
   assert(state_length==strlen("eflmail-notify 1\n")+65);
   g_free(state);
   GDir *entries=g_dir_open(dir,0,NULL); const char *name;
   while ((name=g_dir_read_name(entries))) assert(!strcmp(name,"notifications.seen"));
   g_dir_close(entries);
   Delivery restarted={0};
   notify=eflmail_notify_new(dir,NULL,NULL,&error); assert(notify && !error);
   eflmail_notify_set_deliver(notify,deliver,&restarted);
   assert(eflmail_notify_arrival(notify,&m,0,&error)==0 && restarted.count==0);
   m.uid="10";
   assert(eflmail_notify_arrival(notify,&m,0,&error)==1 && restarted.count==1);
   eflmail_notify_free(notify);
   g_free(path); clear_directory(dir);
}

static void failures(void)
{
   char *dir=directory(); char *error=NULL; Delivery delivery={0};
   Eflmail_Notify *notify=eflmail_notify_new(dir,NULL,NULL,&error);
   assert(notify && !error);
   eflmail_notify_set_deliver(notify,deliver,&delivery);
   delivery.fail=1;
   Eflmail_Notify_Message m=message("11",NULL);
   assert(eflmail_notify_arrival(notify,&m,0,&error)==-1 && error);
   g_free(error); error=NULL;
   assert(delivery.count==1);
   delivery.fail=0;
   assert(eflmail_notify_arrival(notify,&m,0,&error)==0 && delivery.count==1);
   assert(-1==eflmail_notify_arrival(NULL,&m,0,&error) && error); g_free(error); error=NULL;
   assert(-1==eflmail_notify_arrival(notify,NULL,0,&error) && error); g_free(error); error=NULL;
   Eflmail_Notify_Message invalid={0};
   assert(-1==eflmail_notify_arrival(notify,&invalid,0,&error) && error); g_free(error); error=NULL;
   invalid.account_id=m.account_id; invalid.mailbox=m.mailbox;
   assert(-1==eflmail_notify_arrival(notify,&invalid,0,&error) && error); g_free(error); error=NULL;
   invalid.uid="12"; invalid.uidvalidity=1;
   invalid.sender=NULL; invalid.subject=NULL; invalid.account_label=NULL;
   assert(1==eflmail_notify_arrival(notify,&invalid,0,&error) && !error);
   char *long_account=g_strnfill(257,'a'); invalid.account_id=long_account;
   assert(-1==eflmail_notify_arrival(notify,&invalid,0,&error) && error); g_free(error); error=NULL;
   g_free(long_account); invalid.account_id=m.account_id;
   char *long_mailbox=g_strnfill(4097,'b'); invalid.mailbox=long_mailbox;
   assert(-1==eflmail_notify_arrival(notify,&invalid,0,&error) && error); g_free(error); error=NULL;
   g_free(long_mailbox); invalid.mailbox=m.mailbox;
   char *long_uid=g_strnfill(65,'c'); invalid.uid=long_uid;
   assert(-1==eflmail_notify_arrival(notify,&invalid,0,&error) && error); g_free(error); error=NULL;
   g_free(long_uid);
   eflmail_notify_free(notify); eflmail_notify_free(NULL);
   clear_directory(dir);

   dir=directory(); assert(!chmod(dir,0755));
   assert(!eflmail_notify_new(dir,NULL,NULL,&error) && error); g_free(error); error=NULL;
   assert(!chmod(dir,0700));
   notify=eflmail_notify_new(dir,NULL,NULL,&error); assert(notify && !error);
   eflmail_notify_free(notify);
   char *path=g_build_filename(dir,"notifications.seen",NULL);
   assert(g_file_set_contents(path,"invalid\n",-1,NULL)); assert(!chmod(path,0600));
   assert(!eflmail_notify_new(dir,NULL,NULL,&error) && error); g_free(error); error=NULL;
   const char *valid="eflmail-notify 1\n";
   assert(g_file_set_contents(path,valid,-1,NULL)); assert(!chmod(path,0644));
   assert(!eflmail_notify_new(dir,NULL,NULL,&error) && error); g_free(error); error=NULL;
   assert(!chmod(path,0600));
   unlink(path); assert(!symlink("/etc/hostname",path));
   assert(!eflmail_notify_new(dir,NULL,NULL,&error) && error); g_free(error); error=NULL;
   unlink(path); g_free(path); clear_directory(dir);
}

int main(void)
{
   basic();
   batching();
   persistence();
   failures();
   return 0;
}
