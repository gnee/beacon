/* Include the worker store for private, deterministic SQLITE_FULL injection.
 * No production fault-injection setting is added. All accounts/bytes are fake. */
#include "../store.c"
#include <assert.h>
static const char raw[]="Subject: Synthetic\r\n\r\nOffline body";
static void message(Eflmail_Store *s,const Eflmail_Store_Scope *scope,uint32_t uid,size_t bytes)
{
   Eflmail_Stored_Message m={.uid=uid,.size=bytes,.subject="Synthetic",.sender="fixture@example.invalid",.date=""};
   assert(!eflmail_store_batch_begin(s,scope,NULL)); assert(!eflmail_store_batch_put(s,&m,NULL)); assert(!eflmail_store_batch_commit(s,uid,"",1));
}
static int exists(Eflmail_Store *s,const Eflmail_Store_Scope *scope,uint32_t uid)
{
   void *data=NULL; size_t length=0; int rc=eflmail_store_body_get(s,scope,uid,&data,&length);
   if (!rc) { assert(length==sizeof raw-1 && !memcmp(data,raw,length)); free(data); return 1; }
   assert(rc==EFLMAIL_STORE_NOT_FOUND); return 0;
}
int main(void)
{
   char tmp[]="/tmp/eflmail-cache-XXXXXX"; assert(mkdtemp(tmp)); char path[256]; snprintf(path,sizeof path,"%s/accounts.sqlite",tmp);
   Eflmail_Store *s=NULL; assert(!eflmail_store_open(path,&s));
   Eflmail_Stored_Account account={.label="Synthetic",.username="fixture",.provider=EFLMAIL_PROVIDER_IMAP,
      .imap_host="imap.example.invalid",.imap_port=993,.imap_tls=1,.smtp_host="smtp.example.invalid",.smtp_port=465,.smtp_tls=1};
   char a[33],b[33]; assert(!eflmail_store_account_add(s,&account,a)); assert(!eflmail_store_account_add(s,&account,b));
   Eflmail_Mailbox_State inbox={0},archive={0},other={0};
   assert(!eflmail_store_mailbox_observe(s,a,"INBOX",1,&inbox)); assert(!eflmail_store_mailbox_observe(s,a,"Archive",1,&archive));
   assert(!eflmail_store_mailbox_observe(s,b,"INBOX",1,&other));
   for (uint32_t uid=1;uid<=4;uid++) message(s,&inbox.scope,uid,sizeof raw-1);
   message(s,&archive.scope,1,sizeof raw-1); message(s,&other.scope,1,sizeof raw-1);
   /* Actual v4 headers migrate to v5; a conflicting middle table rolls all
    * prior CREATEs back, preserving the old account/header schema. */
   assert(!execute(s,"DROP TABLE folder_directory; DROP VIEW body_protection; DROP INDEX memberships_drafts; DROP TABLE draft_bodies; DROP TABLE startup_selection; DROP TABLE account_preferences; DROP TABLE submissions; DROP TABLE local_payloads; DROP TABLE body_errors; DROP TABLE body_pins; DROP TABLE bodies; DROP TABLE offline_policies; DROP TABLE cache_settings; CREATE TABLE body_pins(keep TEXT); PRAGMA user_version=4"));
   assert(!eflmail_store_close(s)); s=NULL;
   assert(eflmail_store_open(path,&s)!=0 && !s);
   sqlite3 *db=NULL; assert(sqlite3_open(path,&db)==SQLITE_OK); sqlite3_stmt *st=NULL;
   assert(sqlite3_prepare_v2(db,"PRAGMA user_version",-1,&st,NULL)==SQLITE_OK); assert(sqlite3_step(st)==SQLITE_ROW && sqlite3_column_int(st,0)==4); sqlite3_finalize(st);
   assert(sqlite3_prepare_v2(db,"SELECT 1 FROM cache_settings",-1,&st,NULL)!=SQLITE_OK); sqlite3_finalize(st);
   assert(sqlite3_exec(db,"DROP TABLE body_pins",NULL,NULL,NULL)==SQLITE_OK); sqlite3_close(db);
   assert(!eflmail_store_open(path,&s));
   Eflmail_Cache_Stats stats={0}; assert(!eflmail_store_cache_stats(s,&inbox.scope,&stats)); assert(stats.budget==1000000000 && stats.total==4 && !stats.available);
   assert(!eflmail_store_cache_budget(s,a,2*(sizeof raw-1),NULL));
   assert(!eflmail_store_body_put(s,&inbox.scope,1,raw,sizeof raw-1,NULL));
   assert(!eflmail_store_body_put(s,&inbox.scope,2,raw,sizeof raw-1,NULL)); assert(exists(s,&inbox.scope,1));
   assert(!eflmail_store_body_put(s,&inbox.scope,3,raw,sizeof raw-1,NULL));
   assert(exists(s,&inbox.scope,1) && !exists(s,&inbox.scope,2) && exists(s,&inbox.scope,3));
   assert(!exists(s,&archive.scope,1) && !exists(s,&other.scope,1));
   assert(!eflmail_store_body_put(s,&other.scope,1,raw,sizeof raw-1,NULL));
   assert(!eflmail_store_body_pin(s,&inbox.scope,1,1,NULL));
   assert(!eflmail_store_cache_clear(s,a,NULL)); assert(exists(s,&other.scope,1));
   assert(exists(s,&inbox.scope,1) && !exists(s,&inbox.scope,3));
   assert(!eflmail_store_cache_budget(s,a,0,NULL)); assert(exists(s,&inbox.scope,1) && !exists(s,&inbox.scope,3));
   assert(eflmail_store_body_put(s,&inbox.scope,2,raw,sizeof raw-1,NULL)==EFLMAIL_STORE_QUOTA);
   assert(!eflmail_store_policy_set(s,a,inbox.scope.mailbox_id,(Eflmail_Offline_Policy){EFLMAIL_OFFLINE_ALL,1000},NULL));
   uint32_t next=0; assert(!eflmail_store_body_next(s,&inbox.scope,&next) && next==4);
   assert(!eflmail_store_body_put(s,&inbox.scope,4,raw,sizeof raw-1,NULL));
   atomic_bool cancel; atomic_init(&cancel,1);
   assert(eflmail_store_body_put(s,&inbox.scope,3,raw,sizeof raw-1,&cancel)==EFLMAIL_STORE_CANCELLED);
   assert(!eflmail_store_close(s)); assert(!eflmail_store_open(path,&s));
   assert(exists(s,&inbox.scope,1) && exists(s,&inbox.scope,4));
   assert(!eflmail_store_body_next(s,&inbox.scope,&next) && next==3); /* Resume: skip committed bodies. */
   assert(!eflmail_store_body_error(s,&inbox.scope,3,"Synthetic unavailable body"));
   assert(!eflmail_store_cache_stats(s,&inbox.scope,&stats)); assert(stats.wanted==4 && stats.available==2 && stats.pending==1 && stats.blocked==1);
   assert(!eflmail_store_body_next(s,&inbox.scope,&next) && next==2);
   assert(!eflmail_store_body_retry(s,&inbox.scope)); assert(!eflmail_store_body_next(s,&inbox.scope,&next) && next==3);
   assert(!eflmail_store_body_put(s,&inbox.scope,2,raw,sizeof raw-1,NULL)); assert(!eflmail_store_body_put(s,&inbox.scope,3,raw,sizeof raw-1,NULL));
   assert(eflmail_store_body_next(s,&inbox.scope,&next)==EFLMAIL_STORE_NOT_FOUND);
   assert(!eflmail_store_cache_stats(s,&inbox.scope,&stats)); assert(stats.pinned_bytes==4*(sizeof raw-1) && !stats.evictable_bytes);
   assert(!eflmail_store_policy_set(s,a,inbox.scope.mailbox_id,(Eflmail_Offline_Policy){EFLMAIL_OFFLINE_RECENT,2},NULL));
   assert(exists(s,&inbox.scope,1) && !exists(s,&inbox.scope,2) && exists(s,&inbox.scope,3) && exists(s,&inbox.scope,4));
   assert(!eflmail_store_policy_set(s,a,NULL,(Eflmail_Offline_Policy){EFLMAIL_OFFLINE_ALL,1000},NULL));
   assert(!eflmail_store_cache_stats(s,&archive.scope,&stats)); assert(stats.wanted==1 && stats.pending==1);
   assert(!eflmail_store_policy_set(s,a,archive.scope.mailbox_id,(Eflmail_Offline_Policy){EFLMAIL_OFFLINE_DEMAND,1000},NULL));
   assert(!eflmail_store_cache_stats(s,&archive.scope,&stats)); assert(!stats.wanted);
   /* A complete transaction failing with SQLITE_FULL preserves existing pins. */
   message(s,&inbox.scope,5,1024*1024); int pages=0; assert(!scalar(s,"PRAGMA page_count",&pages));
   char pragma[80]; snprintf(pragma,sizeof pragma,"PRAGMA max_page_count=%d",pages); assert(!execute(s,pragma));
   char *large=malloc(1024*1024); assert(large); memset(large,'x',1024*1024);
   assert(eflmail_store_body_put(s,&inbox.scope,5,large,1024*1024,NULL)==EFLMAIL_STORE_FULL); free(large);
   assert(exists(s,&inbox.scope,1) && exists(s,&inbox.scope,4) && !exists(s,&inbox.scope,5));
   assert(!execute(s,"PRAGMA max_page_count=1073741823"));
   Eflmail_Store_Scope old=inbox.scope; assert(!eflmail_store_mailbox_observe(s,a,"INBOX",2,&inbox));
   void *data=NULL; size_t length=0; assert(eflmail_store_body_get(s,&old,1,&data,&length)==EFLMAIL_STORE_STALE);
   message(s,&inbox.scope,1,sizeof raw-1); assert(!exists(s,&inbox.scope,1));
   assert(!eflmail_store_close(s)); unlink(path); rmdir(tmp);
   puts("Cache: isolation, LRU, pins, policy, restart/resume, quota, cancellation, disk-full and UID reuse OK"); return 0;
}
