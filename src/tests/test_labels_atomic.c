/* Private SQLite hooks provide deterministic late cancellation/failure without
 * a production fault API, network traffic or real account data. */
#include "../store.c"
#include <assert.h>

static const char raw[]="Subject: Fixture\r\n\r\nProtected synthetic body";
static const char *draft_id="11111111111111111111111111111111";
static const char *import_id="22222222222222222222222222222222";

static void put(Eflmail_Store *s,const Eflmail_Store_Scope *scope,uint32_t uid,const char *provider,uint32_t flags)
{
   Eflmail_Stored_Message m={.uid=uid,.flags=flags,.provider_id=(char *)provider,
      .subject="Fixture",.sender="fixture@example.invalid",.date=""};
   assert(!eflmail_store_batch_begin(s,scope,NULL));
   assert(!eflmail_store_batch_put(s,&m,NULL));
   assert(!eflmail_store_batch_commit(s,uid,"checkpoint",1));
   assert(!eflmail_store_body_put(s,scope,uid,raw,sizeof raw-1,NULL));
   assert(!eflmail_store_body_pin(s,scope,uid,1,NULL));
}
static void protected_data(Eflmail_Store *s,const Eflmail_Store_Scope *scope,uint32_t uid)
{
   void *data=NULL;size_t n=0;
   assert(!eflmail_store_body_get(s,scope,uid,&data,&n));
   assert(n==sizeof raw-1 && !memcmp(data,raw,n));free(data);
   const char *ids[]={draft_id,import_id};
   for (int kind=0;kind<2;kind++) {
      assert(!eflmail_store_local_get(s,scope->account_id,ids[kind],(Eflmail_Local_Kind)kind,&data,&n));
      assert(n==sizeof raw-1 && !memcmp(data,raw,n));free(data);
   }
}
static void cancel_after_write(void *data,int op,const char *db,const char *table,sqlite3_int64 row)
{
   (void)db;(void)row;
   if (op==SQLITE_UPDATE && !strcmp(table,"mailboxes")) atomic_store((atomic_bool *)data,1);
}
static void unchanged(Eflmail_Store *s,const unsigned char *before,sqlite3_int64 length)
{
   sqlite3_int64 n=0;unsigned char *after=sqlite3_serialize(s->db,"main",&n,0);
   assert(after && n==length && !memcmp(before,after,(size_t)n));sqlite3_free(after);
   assert(sqlite3_get_autocommit(s->db));
}
int main(void)
{
   char dir[]="/tmp/eflmail-label-atomic-XXXXXX",path[512],id[33],other[33];
   assert(mkdtemp(dir));snprintf(path,sizeof path,"%s/account.sqlite",dir);
   Eflmail_Store *s=NULL;assert(!eflmail_store_open(path,&s));
   assert(!eflmail_store_google_account(s,"fixture@example.invalid","synthetic",id));
   assert(!eflmail_store_google_account(s,"other@example.invalid","other",other));
   Eflmail_Mailbox_State in={0},work={0},dest={0},alien={0};
   assert(!eflmail_store_mailbox_observe(s,id,"INBOX",123,&in));
   assert(!eflmail_store_mailbox_observe(s,id,"Work",123,&work));
   assert(!eflmail_store_mailbox_observe(s,id,"All Mail",999,&dest));
   assert(!eflmail_store_mailbox_observe(s,other,"All Mail",999,&alien));
   put(s,&in.scope,400,"123456",EFLMAIL_STORE_FLAG_DRAFT);put(s,&work.scope,400,"123456",EFLMAIL_STORE_FLAG_DRAFT);
   put(s,&dest.scope,900,"789012",0);put(s,&alien.scope,900,"123456",0);
   const char *accounts[]={id,other};
   for (int i=0;i<2;i++) {
      assert(!eflmail_store_local_put(s,accounts[i],draft_id,EFLMAIL_LOCAL_DRAFT,raw,sizeof raw-1,NULL));
      assert(!eflmail_store_local_put(s,accounts[i],import_id,EFLMAIL_LOCAL_IMPORT,raw,sizeof raw-1,NULL));
   }
   Eflmail_Label_Mirror base={.source=in.scope,.uid=400,.provider_id="123456",
      .removed_folder="INBOX",.destination="All Mail",.destination_validity=335,
      .destination_uid=700,.flags=EFLMAIL_STORE_FLAG_SEEN};
   for (int scenario=0;scenario<10;scenario++) {
      Eflmail_Label_Mirror q=base;atomic_bool cancel=0;const atomic_bool *flag=NULL;
      sqlite3 *reader=NULL;
      int expected=EFLMAIL_STORE_CANCELLED;
      if (scenario==0 || scenario==1) { atomic_store(&cancel,1);flag=&cancel; }
      if (scenario==1) q.destination="New destination";
      if (scenario==2) { q.source.generation++;expected=EFLMAIL_STORE_STALE; }
      if (scenario==3) { q.provider_id="987654";expected=EFLMAIL_STORE_STALE; }
      if (scenario==4) {
         flag=&cancel;sqlite3_update_hook(s->db,cancel_after_write,&cancel);
      }
      if (scenario==5) {
         assert(!execute(s,"CREATE TEMP TRIGGER fail_label BEFORE INSERT ON memberships "
            "WHEN NEW.uid=700 BEGIN SELECT RAISE(ABORT,'synthetic late failure'); END"));
         expected=EFLMAIL_STORE_INVALID;
      }
      if (scenario==6) { q.source=dest.scope;q.source.generation++;expected=EFLMAIL_STORE_STALE; }
      if (scenario==7) {
         assert(sqlite3_open(path,&reader)==SQLITE_OK);
         assert(sqlite3_exec(reader,"BEGIN; SELECT * FROM mailboxes",NULL,NULL,NULL)==SQLITE_OK);
         expected=EFLMAIL_STORE_BUSY; /* read lock allows writes, prevents COMMIT */
      }
      if (scenario==8) { q.destination_validity=999;q.destination_uid=900;expected=EFLMAIL_STORE_STALE; }
      if (scenario==9) { q.provider_id=NULL;expected=EFLMAIL_STORE_INVALID; }
      sqlite3_int64 n=0;unsigned char *before=sqlite3_serialize(s->db,"main",&n,0);assert(before);
      int result=eflmail_store_label_apply(s,&q,flag);
      assert(result==expected);
      if (scenario==4) { assert(atomic_load(&cancel));sqlite3_update_hook(s->db,NULL,NULL); }
      unchanged(s,before,n);sqlite3_free(before);
      if (reader) { assert(sqlite3_exec(reader,"ROLLBACK",NULL,NULL,NULL)==SQLITE_OK);assert(sqlite3_close(reader)==SQLITE_OK); }
      if (scenario==5) assert(!execute(s,"DROP TRIGGER fail_label"));
      protected_data(s,&in.scope,400);protected_data(s,&dest.scope,900);protected_data(s,&alien.scope,900);
      printf("rollback scenario %d passed\n",scenario);
   }
   /* Public observe still owns its transaction, rejects nested batches, and
    * zeros an unsuccessful output. Its contract must survive refactoring. */
   assert(!eflmail_store_batch_begin(s,&in.scope,NULL));
   Eflmail_Mailbox_State observed={0};
   assert(eflmail_store_mailbox_observe(s,id,"INBOX",123,&observed)==EFLMAIL_STORE_INVALID);
   assert(!eflmail_store_batch_abort(s));
   assert(!eflmail_store_mailbox_observe(s,id,"INBOX",123,&observed));
   Eflmail_Cache_Stats prior={0},after={0};
   assert(!eflmail_store_cache_stats(s,&in.scope,&prior));
   assert(!eflmail_store_label_apply(s,&base,NULL));
   assert(!eflmail_store_mailbox_find(s,id,"All Mail",&observed));
   assert(observed.scope.uidvalidity==335 && observed.scope.generation==dest.scope.generation+1);
   protected_data(s,&observed.scope,700);protected_data(s,&work.scope,400);protected_data(s,&alien.scope,900);
   /* Source membership disappeared after reconciliation: verified canonical
    * identity still permits an idempotent application. */
   assert(!eflmail_store_label_apply(s,&base,NULL));
   assert(!eflmail_store_cache_budget(s,id,0,NULL));
   assert(!eflmail_store_cache_clear(s,id,NULL));
   assert(!eflmail_store_cache_stats(s,&observed.scope,&after));
   /* Intrinsically retained Draft bodies and optional pins have separate counters. */
   assert(after.pinned_bytes==prior.pinned_bytes && after.pinned_bytes==sizeof raw-1);
   assert(after.draft_bytes==prior.draft_bytes && after.local_only_bytes==prior.local_only_bytes);
   assert(after.draft_bytes==2*(sizeof raw-1) && after.local_only_bytes==sizeof raw-1);
   assert(!eflmail_store_close(s));assert(!eflmail_store_open(path,&s));
   assert(!eflmail_store_mailbox_find(s,id,"All Mail",&observed));
   protected_data(s,&observed.scope,700);protected_data(s,&alien.scope,900);
   assert(!eflmail_store_close(s));assert(!unlink(path));assert(!rmdir(dir));
   puts("label rollback, late cancellation/failure, protection, isolation and restart passed");
   return 0;
}
