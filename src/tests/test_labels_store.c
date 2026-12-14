#include "../store.h"
#include "../cache.h"
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <unistd.h>
static void put(Eflmail_Store *s,const Eflmail_Store_Scope *scope,uint32_t uid)
{
 Eflmail_Stored_Message m={.uid=uid,.subject="Synthetic",.sender="fixture@example.invalid",.date="",.provider_id="123456"};
 assert(!eflmail_store_batch_begin(s,scope,NULL)); assert(!eflmail_store_batch_put(s,&m,NULL)); assert(!eflmail_store_batch_commit(s,uid,"",1));
}
static size_t count(Eflmail_Store *s,const Eflmail_Store_Scope *scope)
{
 Eflmail_Message_Page p={0};assert(!eflmail_store_messages_page(s,scope,0,50,&p));size_t n=p.count;eflmail_message_page_clear(&p);return n;
}
int main(void)
{
 char dir[]="/tmp/eflmail-label-store-XXXXXX",path[512],id[33],other[33]; assert(mkdtemp(dir));snprintf(path,sizeof path,"%s/account.sqlite",dir);
 Eflmail_Store *s=NULL;assert(!eflmail_store_open(path,&s));assert(!eflmail_store_google_account(s,"fixture@example.invalid","synthetic",id));
 assert(!eflmail_store_google_account(s,"other@example.invalid","other",other));
 Eflmail_Mailbox_State in={0},work={0},all={0},alien={0};
 assert(!eflmail_store_mailbox_observe(s,id,"INBOX",123,&in));assert(!eflmail_store_mailbox_observe(s,id,"Work",123,&work));
 assert(!eflmail_store_mailbox_observe(s,other,"INBOX",123,&alien));put(s,&in.scope,400);put(s,&work.scope,400);put(s,&alien.scope,400);
 const char raw[]="Subject: Synthetic\r\n\r\nProtected copy";assert(!eflmail_store_body_put(s,&in.scope,400,raw,sizeof raw-1,NULL));
 assert(!eflmail_store_body_pin(s,&in.scope,400,1,NULL));
 Eflmail_Label_Mirror q={.source=in.scope,.uid=400,.provider_id="123456",.removed_folder="INBOX",.destination="[Synthetic]/All Mail",.destination_validity=335,.destination_uid=700};
 atomic_bool cancel=1;assert(eflmail_store_label_apply(s,&q,&cancel)==EFLMAIL_STORE_CANCELLED);assert(count(s,&in.scope)==1);
 assert(!eflmail_store_label_apply(s,&q,NULL));assert(!count(s,&in.scope) && count(s,&work.scope)==1 && count(s,&alien.scope)==1);
 assert(!eflmail_store_mailbox_find(s,id,q.destination,&all));assert(count(s,&all.scope)==1);
 Eflmail_Cache_Stats stats={0};assert(!eflmail_store_cache_stats(s,&all.scope,&stats));assert(stats.account_headers==1 && stats.account_unread==1);
 assert(!eflmail_store_cache_clear(s,id,NULL));void *body=NULL;size_t n=0;assert(!eflmail_store_body_get(s,&all.scope,700,&body,&n));assert(n==sizeof raw-1);free(body);
 /* Reconciliation after a fresh scan removed the original UID is idempotent. */
 assert(!eflmail_store_label_apply(s,&q,NULL));
 put(s,&in.scope,400);q.source=work.scope;q.removed_folder="Work";
 assert(!eflmail_store_label_apply(s,&q,NULL));assert(count(s,&in.scope)==1 && !count(s,&work.scope));
 q.provider_id="987654";assert(eflmail_store_label_apply(s,&q,NULL)==EFLMAIL_STORE_STALE);assert(count(s,&in.scope)==1);
 assert(!eflmail_store_close(s));unlink(path);rmdir(dir);return 0;
}
