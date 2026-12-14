/* Temporary stores only. Private SQL injects a conflicting historical copy. */
#include "../store.c"
#include <assert.h>
static void rows(Eflmail_Store *s,const Eflmail_Store_Scope *scope,unsigned first,unsigned last,uint64_t revision)
{
   assert(!(revision ? eflmail_store_history_batch(s,scope,revision,NULL) : eflmail_store_batch_begin(s,scope,NULL)));
   for (unsigned uid=first;uid<=last;uid++) {
      char provider[32];snprintf(provider,sizeof provider,"%u",uid);
      Eflmail_Stored_Message m={.uid=uid,.provider_id=provider,.flags=uid%2 ? 0 : EFLMAIL_STORE_FLAG_SEEN,.subject="Fixture",.sender="fixture@example.invalid",.date=""};
      assert(!eflmail_store_batch_put(s,&m,NULL));
   }
   assert(!eflmail_store_batch_commit(s,last,"",revision ? 0 : 1));
}
static Eflmail_Cache_Stats stats(Eflmail_Store *s,const Eflmail_Store_Scope *scope)
{ Eflmail_Cache_Stats out={0};assert(!eflmail_store_cache_stats(s,scope,&out));return out; }
int main(void)
{
   char dir[]="/tmp/eflmail-unread-XXXXXX",path[512],a[33],b[33];assert(mkdtemp(dir));snprintf(path,sizeof path,"%s/accounts.sqlite",dir);
   Eflmail_Store *s=NULL;assert(!eflmail_store_open(path,&s));
   assert(!eflmail_store_google_account(s,"a@example.invalid","a",a));assert(!eflmail_store_google_account(s,"b@example.invalid","b",b));
   Eflmail_Mailbox_State in={0},label={0},empty={0},other={0};
   assert(!eflmail_store_mailbox_observe(s,a,"INBOX",1,&in));assert(!eflmail_store_mailbox_observe(s,a,"Label",1,&label));
   assert(!eflmail_store_mailbox_observe(s,a,"Unfinished",1,&empty));assert(!eflmail_store_mailbox_observe(s,b,"INBOX",1,&other));
   rows(s,&in.scope,1,100,0);rows(s,&in.scope,101,160,0);rows(s,&label.scope,1,20,0);rows(s,&other.scope,1,1,0);
   Eflmail_Cache_Stats c=stats(s,&in.scope);
   assert(c.account_headers==160 && c.account_unread==80 && !c.account_flag_conflicts);
   assert(c.account_mailboxes==3 && c.account_incomplete_mailboxes==1 && !c.account_unconfirmed_headers);
   Eflmail_Message_Page p={0};assert(!eflmail_store_messages_page(s,&in.scope,0,50,&p));assert(p.rows[49].uid==111);eflmail_message_page_clear(&p);
   assert(!eflmail_store_seen_set(s,&in.scope,1,1,NULL));c=stats(s,&in.scope);assert(c.account_unread==79);
   assert(stats(s,&other.scope).account_unread==1); /* same provider id, other account */
   sqlite3_stmt *st=NULL;assert(sqlite3_prepare_v2(s->db,"UPDATE memberships SET flags=flags & ~1 WHERE account_id=? AND mailbox_id=? AND uid=2",-1,&st,NULL)==SQLITE_OK);
   sqlite3_bind_text(st,1,a,-1,SQLITE_TRANSIENT);sqlite3_bind_text(st,2,label.scope.mailbox_id,-1,SQLITE_TRANSIENT);assert(sqlite3_step(st)==SQLITE_DONE);sqlite3_finalize(st);
   c=stats(s,&in.scope);assert(c.account_unread==79 && c.account_flag_conflicts==1);
   assert(!eflmail_store_seen_set(s,&in.scope,2,0,NULL));c=stats(s,&in.scope);assert(c.account_unread==80 && !c.account_flag_conflicts);
   uint64_t revision=0;assert(!eflmail_store_history_start(s,&in.scope,&revision));
   assert(eflmail_store_seen_observe(s,&in.scope,0,1,0,NULL)==EFLMAIL_STORE_STALE);
   assert(stats(s,&in.scope).account_unread==80);
   assert(!eflmail_store_seen_observe(s,&in.scope,revision,2,1,NULL));
   assert(stats(s,&in.scope).account_unread==79);
   atomic_bool cancel=1;assert(eflmail_store_seen_observe(s,&in.scope,revision,1,0,&cancel)==EFLMAIL_STORE_CANCELLED);
   c=stats(s,&in.scope);assert(c.account_incomplete_mailboxes==2 && c.account_unconfirmed_headers==140);
   rows(s,&in.scope,101,150,revision);c=stats(s,&in.scope);
   assert(c.account_unconfirmed_headers==90 && c.account_headers==160 && c.account_incomplete_mailboxes==2);
   assert(!eflmail_store_close(s));assert(!eflmail_store_open(path,&s));
   Eflmail_Cache_Stats restarted=stats(s,&in.scope);
   assert(restarted.account_unread==c.account_unread && restarted.account_headers==160 && restarted.account_unconfirmed_headers==90 && restarted.account_incomplete_mailboxes==2);
   Eflmail_Store_Scope old=in.scope;assert(!eflmail_store_mailbox_observe(s,a,"INBOX",2,&in));
   assert(eflmail_store_seen_set(s,&old,1,0,NULL)==EFLMAIL_STORE_STALE);
   c=stats(s,&in.scope);assert(c.account_headers==20 && c.account_unconfirmed_headers==0);
   assert(stats(s,&other.scope).account_headers==1);
   assert(!eflmail_store_close(s));assert(!unlink(path));assert(!rmdir(dir));
   puts("Unread counts: old rows, canonical dedup, conflicts, partial scans, restart, epochs and account isolation passed");return 0;
}
