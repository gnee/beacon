/* Synthetic Trash mirror: fault hooks stay private to the storage fixture. */
#include "../store.c"
#include <assert.h>
static const char raw[]="Subject: Synthetic\r\n\r\nDurable data";
static const char *did="11111111111111111111111111111111",*iid="22222222222222222222222222222222";
static void put(Eflmail_Store *s,const Eflmail_Store_Scope *scope,uint32_t uid,const char *provider,uint32_t flags)
{
   Eflmail_Stored_Message m={.uid=uid,.provider_id=(char *)provider,.flags=flags,.subject="Fixture",.sender="fixture@example.invalid",.date=""};
   assert(!eflmail_store_batch_begin(s,scope,NULL));int rc=eflmail_store_batch_put(s,&m,NULL);
   if (rc) fprintf(stderr,"put uid=%u provider=%s failed: %s\n",uid,provider ? provider : "none",eflmail_store_result_string(rc));
   assert(!rc);assert(!eflmail_store_batch_commit(s,uid,"checkpoint",1));
}
static size_t count(Eflmail_Store *s,const Eflmail_Store_Scope *scope)
{
   Eflmail_Message_Page p={0};assert(!eflmail_store_messages_page(s,scope,0,50,&p));size_t n=p.count;eflmail_message_page_clear(&p);return n;
}
static void late_cancel(void *data,int op,const char *db,const char *table,sqlite3_int64 row)
{ (void)db;(void)row;if (op==SQLITE_UPDATE && !strcmp(table,"mailboxes")) atomic_store((atomic_bool *)data,1); }
static void durable(Eflmail_Store *s,const char *account)
{
   const char *ids[]={did,iid};
   for (int kind=0;kind<2;kind++) { void *p=NULL;size_t n=0;assert(!eflmail_store_local_get(s,account,ids[kind],(Eflmail_Local_Kind)kind,&p,&n));assert(n==sizeof raw-1 && !memcmp(p,raw,n));free(p); }
}
int main(void)
{
   char dir[]="/tmp/eflmail-trash-store-XXXXXX",path[512],id[33],other[33],generic[33];assert(mkdtemp(dir));snprintf(path,sizeof path,"%s/accounts.sqlite",dir);
   Eflmail_Store *s=NULL;assert(!eflmail_store_open(path,&s));
   assert(!eflmail_store_google_account(s,"fixture@example.invalid","synthetic",id));
   assert(!eflmail_store_google_account(s,"other@example.invalid","other",other));
   Eflmail_Stored_Account account={.provider=EFLMAIL_PROVIDER_IMAP,.label="Generic",.username="fixture",.imap_host="imap.example.invalid",.smtp_host="smtp.example.invalid",.imap_port=993,.smtp_port=465,.imap_tls=1,.smtp_tls=1};
   assert(!eflmail_store_account_add(s,&account,generic));
   Eflmail_Mailbox_State in={0},work={0},all={0},trash={0},alien={0},gsource={0};
   assert(!eflmail_store_mailbox_observe(s,id,"INBOX",123,&in));assert(!eflmail_store_mailbox_observe(s,id,"Work",123,&work));
   assert(!eflmail_store_mailbox_observe(s,id,"All Mail",123,&all));assert(!eflmail_store_mailbox_observe(s,id,"Corbeille",999,&trash));
   assert(!eflmail_store_mailbox_observe(s,other,"INBOX",123,&alien));assert(!eflmail_store_mailbox_observe(s,generic,"INBOX",123,&gsource));
   /* Cached Draft flag can be stale relative to verified server metadata.
    * Its retained body must survive retiring every old membership. */
   put(s,&in.scope,400,"123456",EFLMAIL_STORE_FLAG_DRAFT);put(s,&work.scope,400,"123456",0);put(s,&work.scope,410,"789012",0);
   put(s,&all.scope,400,"123456",0);put(s,&trash.scope,900,"888888",0);put(s,&alien.scope,400,"123456",0);put(s,&gsource.scope,400,NULL,0);
   assert(!eflmail_store_body_put(s,&in.scope,400,raw,sizeof raw-1,NULL));
   assert(!eflmail_store_body_put(s,&trash.scope,900,raw,sizeof raw-1,NULL));assert(!eflmail_store_body_pin(s,&trash.scope,900,1,NULL));
   const char *accounts[]={id,other};for (int a=0;a<2;a++) {
      assert(!eflmail_store_local_put(s,accounts[a],did,EFLMAIL_LOCAL_DRAFT,raw,sizeof raw-1,NULL));
      assert(!eflmail_store_local_put(s,accounts[a],iid,EFLMAIL_LOCAL_IMPORT,raw,sizeof raw-1,NULL));
   }
   Eflmail_Label_Mirror base={.source=in.scope,.uid=400,.provider_id="123456",.removed_folder="INBOX",.destination="Corbeille",.destination_uid=700,.destination_validity=335,.flags=EFLMAIL_STORE_FLAG_SEEN,.trash=1};
   for (int i=0;i<13;i++) {
      Eflmail_Label_Mirror q=base;atomic_bool cancel=0;const atomic_bool *flag=NULL;sqlite3 *reader=NULL;
      int expected=EFLMAIL_STORE_CANCELLED;
      if (i<2) { flag=&cancel;atomic_store(&cancel,1);if (i==1) q.destination="New Trash"; }
      if (i==2) { q.source.generation++;expected=EFLMAIL_STORE_STALE; }
      if (i==3) { q.provider_id="987654";expected=EFLMAIL_STORE_STALE; }
      if (i==4) { q.source=work.scope;q.uid=410;expected=EFLMAIL_STORE_STALE; }
      if (i==5) { q.source=gsource.scope;expected=EFLMAIL_STORE_INVALID; }
      if (i==6) { q.flags|=EFLMAIL_STORE_FLAG_DRAFT;expected=EFLMAIL_STORE_INVALID; }
      if (i==7) { assert(!execute(s,"CREATE TEMP TRIGGER fail_trash BEFORE INSERT ON memberships WHEN NEW.uid=700 BEGIN SELECT RAISE(ABORT,'synthetic failure'); END"));expected=EFLMAIL_STORE_INVALID; }
      if (i==8) { flag=&cancel;sqlite3_update_hook(s->db,late_cancel,&cancel); }
      if (i==9) { assert(sqlite3_open(path,&reader)==SQLITE_OK);assert(sqlite3_exec(reader,"BEGIN; SELECT * FROM mailboxes",NULL,NULL,NULL)==SQLITE_OK);expected=EFLMAIL_STORE_BUSY; }
      if (i==10) { q.destination_validity=999;q.destination_uid=900;expected=EFLMAIL_STORE_STALE; }
      if (i==11) { q.trash=2;expected=EFLMAIL_STORE_INVALID; }
      if (i==12) { q.removed_folder=q.destination;expected=EFLMAIL_STORE_INVALID; }
      sqlite3_int64 n=0;unsigned char *before=sqlite3_serialize(s->db,"main",&n,0);assert(before);
      assert(eflmail_store_label_apply(s,&q,flag)==expected);
      if (i==8) { assert(atomic_load(&cancel));sqlite3_update_hook(s->db,NULL,NULL); }
      sqlite3_int64 length=0;unsigned char *after=sqlite3_serialize(s->db,"main",&length,0);
      assert(after && n==length && !memcmp(before,after,(size_t)n));sqlite3_free(before);sqlite3_free(after);assert(sqlite3_get_autocommit(s->db));
      if (reader) { assert(sqlite3_exec(reader,"ROLLBACK",NULL,NULL,NULL)==SQLITE_OK);assert(sqlite3_close(reader)==SQLITE_OK); }
      if (i==7) assert(!execute(s,"DROP TRIGGER fail_trash"));
      durable(s,id);durable(s,other);
   }
   assert(!eflmail_store_label_apply(s,&base,NULL));Eflmail_Mailbox_State dest={0};assert(!eflmail_store_mailbox_find(s,id,"Corbeille",&dest));
   assert(dest.scope.uidvalidity==335 && dest.scope.generation==trash.scope.generation+1);
   assert(count(s,&in.scope)==0 && count(s,&work.scope)==1 && count(s,&all.scope)==0 && count(s,&dest.scope)==1 && count(s,&alien.scope)==1);
   Eflmail_Mailbox_State state={0};assert(!eflmail_store_mailbox_get(s,id,work.scope.mailbox_id,&state));assert(!state.headers_complete);
   assert(!eflmail_store_mailbox_get(s,id,all.scope.mailbox_id,&state));assert(!state.headers_complete);
   assert(!eflmail_store_mailbox_get(s,other,alien.scope.mailbox_id,&state));assert(state.headers_complete);
   Eflmail_Message_Page page={0};assert(!eflmail_store_messages_page(s,&dest.scope,0,50,&page));assert(page.rows[0].uid==700 && page.rows[0].flags==EFLMAIL_STORE_FLAG_SEEN);eflmail_message_page_clear(&page);
   assert(!eflmail_store_label_apply(s,&base,NULL)); /* reconciled source vanished */
   assert(!eflmail_store_cache_budget(s,id,0,NULL));assert(!eflmail_store_cache_clear(s,id,NULL));
   Eflmail_Cache_Stats stats={0};assert(!eflmail_store_cache_stats(s,&dest.scope,&stats));
   assert(stats.pinned_bytes==sizeof raw-1 && stats.draft_bytes==2*(sizeof raw-1) && stats.local_only_bytes==sizeof raw-1);
   assert(!eflmail_store_close(s));assert(!eflmail_store_open(path,&s));
   void *p=NULL;size_t n=0;assert(!eflmail_store_body_get(s,&dest.scope,700,&p,&n));assert(n==sizeof raw-1 && !memcmp(p,raw,n));free(p);
   durable(s,id);durable(s,other);assert(count(s,&work.scope)==1 && count(s,&alien.scope)==1);
   assert(!eflmail_store_close(s));assert(!unlink(path));assert(!rmdir(dir));
   puts("Trash: 13 rollback/refusal cases, canonical view retirement, isolation, protection and restart passed");return 0;
}
