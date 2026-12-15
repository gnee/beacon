/* All data synthetic. Include store internals only for migration/FULL and
 * interrupted-transaction injection, never a production fault switch. */
#include "../store.c"
#include <assert.h>
static const char raw[]="Subject: Synthetic\r\n\r\nStored body";
static const char draft[]={ 'd','r','a','f','t',0,'v','1' };
static const char imported[]="Subject: Synthetic local-only\r\n\r\nOnly local copy";
static const char *did="11111111111111111111111111111111",*iid="22222222222222222222222222222222";
static void header(Eflmail_Store *s,const Eflmail_Store_Scope *scope,uint32_t uid,uint32_t flags)
{
   Eflmail_Stored_Message m={.uid=uid,.flags=flags,.size=sizeof raw-1,.subject="Synthetic",.sender="fixture@example.invalid",.date=""};
   assert(!eflmail_store_batch_begin(s,scope,NULL)); assert(!eflmail_store_batch_put(s,&m,NULL)); assert(!eflmail_store_batch_commit(s,uid,"",1));
}
static void local_equal(Eflmail_Store *s,const char *account,const char *id,Eflmail_Local_Kind kind,const void *want,size_t n)
{
   void *data=NULL; size_t length=0;
   assert(!eflmail_store_local_get(s,account,id,kind,&data,&length));
   assert(data && length==n && (!n || !memcmp(data,want,n))); free(data);
}
static int body_exists(Eflmail_Store *s,const Eflmail_Store_Scope *scope,uint32_t uid)
{
   void *data=NULL; size_t n=0; int rc=eflmail_store_body_get(s,scope,uid,&data,&n);
   if (rc==EFLMAIL_STORE_NOT_FOUND) return 0;
   assert(!rc && n==sizeof raw-1 && !memcmp(data,raw,n)); free(data); return 1;
}
static void add_account(Eflmail_Store *s,char id[33])
{
   Eflmail_Stored_Account account={.label="Synthetic storage",.username="fixture",.provider=EFLMAIL_PROVIDER_IMAP,
      .imap_host="imap.example.invalid",.imap_port=993,.imap_tls=1,.smtp_host="smtp.example.invalid",.smtp_port=465,.smtp_tls=1};
   assert(!eflmail_store_account_add(s,&account,id));
}
static void migration(const char *path)
{
   Eflmail_Store *s=NULL; assert(!eflmail_store_open(path,&s)); char account[33]; add_account(s,account);
   Eflmail_Mailbox_State box={0}; assert(!eflmail_store_mailbox_observe(s,account,"INBOX",1,&box));
   header(s,&box.scope,1,EFLMAIL_STORE_FLAG_DRAFT); header(s,&box.scope,2,0);
   assert(!eflmail_store_body_put(s,&box.scope,1,raw,sizeof raw-1,NULL));
   assert(!eflmail_store_body_pin(s,&box.scope,2,1,NULL)); assert(!eflmail_store_body_put(s,&box.scope,2,raw,sizeof raw-1,NULL));
   assert(!eflmail_store_cache_budget(s,account,12345,NULL));
   assert(!execute(s,"DROP TABLE folder_directory; DROP VIEW body_protection; DROP INDEX memberships_drafts; DROP TABLE draft_bodies; DROP TABLE startup_selection; DROP TABLE account_preferences; DROP TABLE submissions; DROP TABLE local_payloads; PRAGMA user_version=5; CREATE TABLE body_protection(conflict TEXT)"));
   assert(!eflmail_store_close(s)); s=NULL;
   assert(eflmail_store_open(path,&s)!=0 && !s);
   sqlite3 *db=NULL; assert(sqlite3_open(path,&db)==SQLITE_OK); sqlite3_stmt *st=NULL;
   assert(sqlite3_prepare_v2(db,"PRAGMA user_version",-1,&st,NULL)==SQLITE_OK); assert(sqlite3_step(st)==SQLITE_ROW && sqlite3_column_int(st,0)==5); sqlite3_finalize(st);
   assert(sqlite3_prepare_v2(db,"SELECT count(*) FROM sqlite_master WHERE name IN('draft_bodies','local_payloads','memberships_drafts')",-1,&st,NULL)==SQLITE_OK);
   assert(sqlite3_step(st)==SQLITE_ROW && !sqlite3_column_int(st,0)); sqlite3_finalize(st);
   assert(sqlite3_exec(db,"DROP TABLE body_protection",NULL,NULL,NULL)==SQLITE_OK); sqlite3_close(db);
   assert(!eflmail_store_open(path,&s)); Eflmail_Cache_Stats stats={0};
   assert(!eflmail_store_cache_stats(s,&box.scope,&stats)); assert(stats.budget==12345 && stats.draft_bytes==sizeof raw-1 && stats.pinned_bytes==sizeof raw-1 && !stats.evictable_bytes);
   assert(body_exists(s,&box.scope,1) && body_exists(s,&box.scope,2));
   assert(!eflmail_store_body_pin(s,&box.scope,1,0,NULL)); assert(!eflmail_store_cache_budget(s,account,0,NULL));
   assert(!eflmail_store_cache_clear(s,account,NULL)); assert(body_exists(s,&box.scope,1) && body_exists(s,&box.scope,2));
   assert(!eflmail_store_close(s)); unlink(path);
}
int main(void)
{
   char tmp[]="/tmp/eflmail-storage-classes-XXXXXX"; assert(mkdtemp(tmp)); char path[512]; snprintf(path,sizeof path,"%s/accounts.sqlite",tmp);
   Eflmail_Store *s=NULL; assert(!eflmail_store_open(path,&s)); char a[33],b[33]; add_account(s,a); add_account(s,b);
   Eflmail_Mailbox_State box={0},other={0}; assert(!eflmail_store_mailbox_observe(s,a,"INBOX",7,&box)); assert(!eflmail_store_mailbox_observe(s,b,"INBOX",7,&other));
   Eflmail_Cache_Stats stats={0}; assert(!eflmail_store_cache_stats(s,&box.scope,&stats)); assert(stats.budget==UINT64_C(1000000000));
   for (uint32_t uid=1;uid<=4;uid++) { header(s,&box.scope,uid,uid==3 ? EFLMAIL_STORE_FLAG_DRAFT : 0); assert(!eflmail_store_body_put(s,&box.scope,uid,raw,sizeof raw-1,NULL)); }
   assert(!eflmail_store_body_pin(s,&box.scope,2,1,NULL)); assert(!eflmail_store_body_pin(s,&box.scope,3,1,NULL));
   header(s,&box.scope,4,EFLMAIL_STORE_FLAG_DRAFT); /* Already cached body becomes a Draft. */
   assert(!eflmail_store_local_put(s,a,did,EFLMAIL_LOCAL_DRAFT,draft,sizeof draft,NULL));
   assert(!eflmail_store_local_put(s,a,iid,EFLMAIL_LOCAL_IMPORT,imported,sizeof imported-1,NULL));
   assert(!eflmail_store_cache_stats(s,&box.scope,&stats));
   assert(stats.evictable_bytes==sizeof raw-1 && stats.pinned_bytes==sizeof raw-1);
   assert(stats.draft_bytes==2*(sizeof raw-1)+sizeof draft && stats.draft_count==3);
   assert(stats.local_only_bytes==sizeof imported-1 && stats.local_only_count==1);
   assert(eflmail_store_local_put(s,a,did,EFLMAIL_LOCAL_IMPORT,raw,sizeof raw-1,NULL)==EFLMAIL_STORE_INVALID);
   assert(eflmail_store_local_put(s,a,iid,EFLMAIL_LOCAL_IMPORT,NULL,0,NULL)==EFLMAIL_STORE_INVALID);
   assert(eflmail_store_local_put(s,a,did,EFLMAIL_LOCAL_DRAFT,raw,EFLMAIL_LOCAL_PAYLOAD_MAX+1u,NULL)==EFLMAIL_STORE_INVALID);
   assert(eflmail_store_local_put(s,a,did,(Eflmail_Local_Kind)8,raw,sizeof raw-1,NULL)==EFLMAIL_STORE_INVALID);
   void *data=NULL; size_t n=0; assert(eflmail_store_local_get(s,b,did,EFLMAIL_LOCAL_DRAFT,&data,&n)==EFLMAIL_STORE_NOT_FOUND);
   assert(!eflmail_store_local_put(s,b,did,EFLMAIL_LOCAL_DRAFT,raw,sizeof raw-1,NULL));
   header(s,&other.scope,1,0); assert(!eflmail_store_body_put(s,&other.scope,1,raw,sizeof raw-1,NULL));
   atomic_bool cancel; atomic_init(&cancel,1);
   assert(eflmail_store_local_put(s,a,did,EFLMAIL_LOCAL_DRAFT,raw,sizeof raw-1,&cancel)==EFLMAIL_STORE_CANCELLED);
   local_equal(s,a,did,EFLMAIL_LOCAL_DRAFT,draft,sizeof draft);
   assert(!eflmail_store_cache_budget(s,a,0,NULL)); assert(!body_exists(s,&box.scope,1) && body_exists(s,&box.scope,2) && body_exists(s,&box.scope,3));
   assert(!eflmail_store_policy_set(s,a,NULL,(Eflmail_Offline_Policy){EFLMAIL_OFFLINE_ALL,1000},NULL));
   assert(!eflmail_store_policy_set(s,a,NULL,(Eflmail_Offline_Policy){EFLMAIL_OFFLINE_DEMAND,1000},NULL));
   assert(!eflmail_store_body_pin(s,&box.scope,3,0,NULL));
   assert(!eflmail_store_cache_clear(s,a,NULL));
   assert(body_exists(s,&box.scope,2) && body_exists(s,&box.scope,3) && body_exists(s,&box.scope,4) && body_exists(s,&other.scope,1));
   local_equal(s,a,did,EFLMAIL_LOCAL_DRAFT,draft,sizeof draft); local_equal(s,a,iid,EFLMAIL_LOCAL_IMPORT,imported,sizeof imported-1);
   local_equal(s,b,did,EFLMAIL_LOCAL_DRAFT,raw,sizeof raw-1);
   /* Cache budget zero never applies to new durable writes, including empty drafts. */
   assert(!eflmail_store_local_put(s,a,did,EFLMAIL_LOCAL_DRAFT,NULL,0,NULL)); local_equal(s,a,did,EFLMAIL_LOCAL_DRAFT,"",0);
   assert(!eflmail_store_local_put(s,a,did,EFLMAIL_LOCAL_DRAFT,draft,sizeof draft,NULL));
   /* FULL and interrupted replacement preserve the previously committed draft. */
   int pages=0; assert(!scalar(s,"PRAGMA page_count",&pages)); char pragma[80]; snprintf(pragma,sizeof pragma,"PRAGMA max_page_count=%d",pages); assert(!execute(s,pragma));
   char *large=malloc(1024*1024); assert(large); memset(large,'x',1024*1024);
   assert(eflmail_store_local_put(s,a,did,EFLMAIL_LOCAL_DRAFT,large,1024*1024,NULL)==EFLMAIL_STORE_FULL); free(large);
   local_equal(s,a,did,EFLMAIL_LOCAL_DRAFT,draft,sizeof draft); assert(!execute(s,"PRAGMA max_page_count=1073741823"));
   assert(!eflmail_store_cache_budget(s,a,17,NULL));
   assert(!execute(s,"BEGIN IMMEDIATE; UPDATE local_payloads SET raw=x'616263' WHERE kind=0")); assert(!eflmail_store_close(s));
   assert(!eflmail_store_open(path,&s)); local_equal(s,a,did,EFLMAIL_LOCAL_DRAFT,draft,sizeof draft); local_equal(s,b,did,EFLMAIL_LOCAL_DRAFT,raw,sizeof raw-1);
   assert(!eflmail_store_cache_stats(s,&box.scope,&stats)); assert(stats.budget==17 && stats.draft_count==3 && !stats.evictable_bytes);
   assert(!eflmail_store_cache_stats(s,&other.scope,&stats)); assert(stats.budget==UINT64_C(1000000000) && stats.draft_count==1 && !stats.local_only_bytes);
   /* No UID-generation change can retire durable user records or draft retention. */
   assert(!eflmail_store_mailbox_observe(s,a,"INBOX",8,&box)); assert(!eflmail_store_cache_clear(s,a,NULL));
   local_equal(s,a,did,EFLMAIL_LOCAL_DRAFT,draft,sizeof draft); local_equal(s,a,iid,EFLMAIL_LOCAL_IMPORT,imported,sizeof imported-1);
   assert(!eflmail_store_cache_stats(s,&box.scope,&stats)); assert(stats.draft_count==3 && stats.draft_bytes==2*(sizeof raw-1)+sizeof draft);
   assert(!eflmail_store_close(s)); unlink(path);
   snprintf(path,sizeof path,"%s/migration.sqlite",tmp); migration(path); rmdir(tmp);
   puts("Storage classes: disjoint counters, durable drafts/imports, Draft flags, zero quota/clear, restart, FULL, rollback and v5 migration OK"); return 0;
}
