#include "../store.h"
#include "../cache.h"
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <unistd.h>
static void put(Eflmail_Store *s,const Eflmail_Store_Scope *scope,uint32_t uid,unsigned flags)
{
   Eflmail_Stored_Message m={.uid=uid,.flags=flags,.subject="Synthetic",.sender="fixture@example.invalid",.date="",.provider_id="123456"};
   assert(!eflmail_store_batch_begin(s,scope,NULL)); assert(!eflmail_store_batch_put(s,&m,NULL)); assert(!eflmail_store_batch_commit(s,uid,"",1));
}
static unsigned flags(Eflmail_Store *s,const Eflmail_Store_Scope *scope)
{
   Eflmail_Message_Page p={0}; assert(!eflmail_store_messages_page(s,scope,0,50,&p)); assert(p.count==1);
   unsigned value=p.rows[0].flags; eflmail_message_page_clear(&p); return value;
}
int main(void)
{
   char directory[]="/tmp/eflmail-seen-XXXXXX",path[512],a[33],b[33]; assert(mkdtemp(directory));
   snprintf(path,sizeof path,"%s/accounts.sqlite",directory); Eflmail_Store *s=NULL; assert(!eflmail_store_open(path,&s));
   assert(!eflmail_store_google_account(s,"fixture@example.invalid","synthetic",a));
   assert(!eflmail_store_google_account(s,"other@example.invalid","other",b));
   Eflmail_Mailbox_State inbox={0},label={0},other={0};
   assert(!eflmail_store_mailbox_observe(s,a,"INBOX",1,&inbox)); assert(!eflmail_store_mailbox_observe(s,a,"Label",1,&label));
   assert(!eflmail_store_mailbox_observe(s,b,"INBOX",1,&other));
   put(s,&inbox.scope,400,EFLMAIL_STORE_FLAG_DRAFT); put(s,&label.scope,77,0); put(s,&other.scope,400,0);
   Eflmail_Cache_Stats stats={0}; assert(!eflmail_store_cache_stats(s,&inbox.scope,&stats));
   assert(stats.account_headers==1 && stats.account_unread==1 && !stats.account_flag_conflicts);
   const char raw[]="Subject: Synthetic\r\n\r\nProtected draft";
   assert(!eflmail_store_body_put(s,&inbox.scope,400,raw,sizeof raw-1,NULL));
   assert(!eflmail_store_seen_set(s,&inbox.scope,400,1,NULL));
   assert(flags(s,&inbox.scope)==(EFLMAIL_STORE_FLAG_DRAFT|EFLMAIL_STORE_FLAG_SEEN));
   assert(flags(s,&label.scope)==EFLMAIL_STORE_FLAG_SEEN && !flags(s,&other.scope));
   assert(!eflmail_store_cache_stats(s,&inbox.scope,&stats)); assert(!stats.account_unread);
   assert(!eflmail_store_seen_set(s,&label.scope,77,0,NULL));
   assert(flags(s,&inbox.scope)==EFLMAIL_STORE_FLAG_DRAFT && !flags(s,&label.scope));
   atomic_bool cancel=1;
   assert(eflmail_store_seen_set(s,&inbox.scope,400,1,&cancel)==EFLMAIL_STORE_CANCELLED);
   assert(flags(s,&inbox.scope)==EFLMAIL_STORE_FLAG_DRAFT);
   assert(!eflmail_store_cache_clear(s,a,NULL)); void *body=NULL; size_t length=0;
   assert(!eflmail_store_body_get(s,&inbox.scope,400,&body,&length)); assert(length==sizeof raw-1); free(body);
   Eflmail_Store_Scope old=inbox.scope; assert(!eflmail_store_mailbox_observe(s,a,"INBOX",2,&inbox));
   assert(eflmail_store_seen_set(s,&old,400,1,NULL)==EFLMAIL_STORE_STALE); assert(!flags(s,&label.scope));
   assert(!eflmail_store_close(s)); unlink(path); rmdir(directory); return 0;
}
