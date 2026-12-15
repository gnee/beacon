#include "../store.h"
#include <pthread.h>
#include <sys/stat.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <sqlite3.h>
#include <signal.h>
#include <sys/wait.h>
#include <fcntl.h>
#define DROP_CACHE_SCHEMA "DROP TABLE folder_directory; DROP VIEW body_protection; DROP INDEX memberships_drafts; DROP TABLE draft_bodies; DROP TABLE startup_selection; DROP TABLE account_preferences; DROP TABLE submissions; DROP TABLE local_payloads; DROP TABLE body_errors; DROP TABLE body_pins; DROP TABLE bodies; DROP TABLE offline_policies; DROP TABLE cache_settings; "
static int failures;
#define CHECK(x) do { if (!(x)) { failures++; fprintf(stderr,"Storage failure %s:%d: %s\n",__func__,__LINE__,#x); } } while (0)
static void *wrong_worker(void *data)
{
   Eflmail_Account_Page page;
   CHECK(eflmail_store_accounts_page(data,NULL,1,&page) == EFLMAIL_STORE_THREAD);
   CHECK(eflmail_store_close(data) == EFLMAIL_STORE_THREAD);
   return NULL;
}
static Eflmail_Stored_Account account_metadata(int gmail)
{
   return (Eflmail_Stored_Account){.label="Synthetic account",.provider=gmail ? EFLMAIL_PROVIDER_GMAIL : EFLMAIL_PROVIDER_IMAP,
      .username="test@example.invalid",.imap_host="imap.example.invalid",.imap_port=993,.imap_tls=1,
      .smtp_host="smtp.example.invalid",.smtp_port=465,.smtp_tls=1};
}
static void add_account(Eflmail_Store *s, int gmail, char id[EFLMAIL_STORE_ID_SIZE])
{ Eflmail_Stored_Account a = account_metadata(gmail); CHECK(!eflmail_store_account_add(s,&a,id)); }
static Eflmail_Stored_Message row(uint32_t uid, const char *subject, const char *provider)
{
   return (Eflmail_Stored_Message){.uid=uid,.flags=1,.size=123,.subject=(char *)subject,
      .sender="Test <test@example.invalid>",.date="Synthetic date",.provider_id=(char *)provider};
}
static void write_one(Eflmail_Store *s, const Eflmail_Store_Scope *scope, uint32_t uid,
   const char *subject, const char *provider, char id[EFLMAIL_STORE_ID_SIZE])
{
   Eflmail_Stored_Message m = row(uid,subject,provider);
   CHECK(!eflmail_store_batch_begin(s,scope,NULL));
   CHECK(!eflmail_store_batch_put(s,&m,id));
   CHECK(!eflmail_store_batch_commit(s,uid,"checkpoint",0));
}
static void identity_and_batches(const char *path)
{
   Eflmail_Store *s = NULL; CHECK(!eflmail_store_open(path,&s)); if (!s) return;
   char a[33],b[33],generic[33]; add_account(s,1,a); add_account(s,1,b); add_account(s,0,generic);
   Eflmail_Mailbox_State inbox={0}, archive={0}, other={0}, normalized={0}, plain={0};
   CHECK(!eflmail_store_mailbox_observe(s,a,"INBOX",17,&inbox));
   CHECK(!eflmail_store_mailbox_observe(s,a,"inbox",17,&normalized));
   CHECK(!strcmp(inbox.scope.mailbox_id,normalized.scope.mailbox_id));
   normalized=inbox;
   CHECK(!eflmail_store_mailbox_observe(s,normalized.scope.account_id,"INBOX",17,&normalized));
   CHECK(!strcmp(inbox.scope.mailbox_id,normalized.scope.mailbox_id));
   CHECK(!eflmail_store_mailbox_observe(s,a,"Archive",99,&archive));
   CHECK(!eflmail_store_mailbox_observe(s,b,"INBOX",17,&other));
   CHECK(!eflmail_store_mailbox_observe(s,generic,"INBOX",17,&plain));
   CHECK(eflmail_store_mailbox_observe(s,a,"Unknown",0,&normalized)==EFLMAIL_STORE_INVALID);
   Eflmail_Mailbox_State zero_box={0};
   CHECK(!eflmail_store_mailbox_observe(s,a,"Zero provider ID",1,&zero_box));
   write_one(s,&zero_box.scope,1,"Unsigned zero","0",NULL);
   Eflmail_Message_Page zero_page={0};
   CHECK(!eflmail_store_messages_page(s,&zero_box.scope,0,1,&zero_page) && zero_page.count==1);
   CHECK(!strcmp(zero_page.rows[0].provider_id,"0")); eflmail_message_page_clear(&zero_page);
   char first[33],linked[33],different[33];
   write_one(s,&inbox.scope,1,"Account A","18446744073709551615",first);
   write_one(s,&archive.scope,400,"Account A","18446744073709551615",linked);
   write_one(s,&other.scope,1,"Account B","18446744073709551615",different);
   CHECK(!strcmp(first,linked) && strcmp(first,different));
   Eflmail_Message_Page page={0};
   CHECK(!eflmail_store_messages_page(s,&inbox.scope,0,100,&page) && page.count==1);
   CHECK(!strcmp(page.rows[0].subject,"Account A") && !strcmp(page.rows[0].provider_id,"18446744073709551615"));
   eflmail_message_page_clear(&page);
   CHECK(!eflmail_store_messages_page(s,&other.scope,0,100,&page) && page.count==1);
   CHECK(!strcmp(page.rows[0].subject,"Account B")); eflmail_message_page_clear(&page);
   Eflmail_Store_Scope wrong=inbox.scope; memcpy(wrong.account_id,b,sizeof wrong.account_id);
   CHECK(eflmail_store_messages_page(s,&wrong,0,1,&page)==EFLMAIL_STORE_NOT_FOUND);
   Eflmail_Stored_Message m=row(2,"Uncommitted",NULL), invalid=row(0,"Invalid",NULL);
   CHECK(!eflmail_store_batch_begin(s,&inbox.scope,NULL));
   CHECK(!eflmail_store_batch_put(s,&m,NULL));
   CHECK(eflmail_store_batch_put(s,&invalid,NULL)==EFLMAIL_STORE_INVALID);
   CHECK(eflmail_store_batch_commit(s,2,"wrong",1)==EFLMAIL_STORE_INVALID);
   CHECK(!eflmail_store_mailbox_get(s,a,inbox.scope.mailbox_id,&normalized));
   CHECK(normalized.last_uid==1 && !strcmp(normalized.cursor,"checkpoint") && !normalized.headers_complete);
   CHECK(!eflmail_store_messages_page(s,&inbox.scope,0,100,&page) && page.count==1); eflmail_message_page_clear(&page);
   atomic_bool cancel; atomic_init(&cancel,0);
   CHECK(!eflmail_store_batch_begin(s,&inbox.scope,&cancel));
   CHECK(!eflmail_store_batch_put(s,&m,NULL)); atomic_store(&cancel,1);
   CHECK(eflmail_store_batch_commit(s,2,"cancelled",1)==EFLMAIL_STORE_CANCELLED);
   CHECK(eflmail_store_batch_begin(s,&inbox.scope,&cancel)==EFLMAIL_STORE_CANCELLED);
   CHECK(!eflmail_store_messages_page(s,&inbox.scope,0,100,&page) && page.count==1); eflmail_message_page_clear(&page);
   Eflmail_Stored_Message conflict=row(1,"Conflicting ID","1");
   CHECK(!eflmail_store_batch_begin(s,&inbox.scope,NULL));
   CHECK(eflmail_store_batch_put(s,&conflict,NULL)==EFLMAIL_STORE_INVALID);
   Eflmail_Stored_Message overflow=row(2,"Overflow","18446744073709551616");
   CHECK(!eflmail_store_batch_begin(s,&inbox.scope,NULL));
   CHECK(eflmail_store_batch_put(s,&overflow,NULL)==EFLMAIL_STORE_INVALID);
   CHECK(!eflmail_store_batch_begin(s,&plain.scope,NULL));
   m.provider_id="1"; CHECK(eflmail_store_batch_put(s,&m,NULL)==EFLMAIL_STORE_INVALID);
   char copy1[33],copy2[33];
   write_one(s,&plain.scope,1,"Same header",NULL,copy1);
   write_one(s,&plain.scope,2,"Same header",NULL,copy2); CHECK(strcmp(copy1,copy2));
   CHECK(!eflmail_store_batch_begin(s,&plain.scope,NULL));
   for (uint32_t uid=3;uid<=102;uid++) { m=row(uid,"Paged header",NULL); CHECK(!eflmail_store_batch_put(s,&m,NULL)); }
   CHECK(!eflmail_store_batch_commit(s,102,"complete",1));
   uint32_t before=0, previous=UINT32_MAX; size_t count=0;
   do {
      CHECK(!eflmail_store_messages_page(s,&plain.scope,before,17,&page));
      for (size_t i=0;i<page.count;i++) {
         CHECK(page.rows[i].uid<previous); previous=page.rows[i].uid; count++;
      }
      size_t n=page.count; before=previous; eflmail_message_page_clear(&page);
      if (!n) break;
   } while (count<=102);
   CHECK(count==102);
   CHECK(eflmail_store_messages_page(s,&plain.scope,0,101,&page)==EFLMAIL_STORE_INVALID);
   CHECK(!eflmail_store_batch_begin(s,&plain.scope,NULL));
   for (uint32_t uid=200;uid<300;uid++) { m=row(uid,"Excess batch",NULL); CHECK(!eflmail_store_batch_put(s,&m,NULL)); }
   m.uid=300; CHECK(eflmail_store_batch_put(s,&m,NULL)==EFLMAIL_STORE_INVALID);
   CHECK(!eflmail_store_messages_page(s,&plain.scope,0,1,&page)); CHECK(page.rows[0].uid==102); eflmail_message_page_clear(&page);
   CHECK(!eflmail_store_mailbox_observe(s,a,"INBOX",18,&normalized));
   CHECK(normalized.scope.generation==inbox.scope.generation+1 && !normalized.last_uid && !*normalized.cursor && !normalized.headers_complete);
   CHECK(eflmail_store_batch_begin(s,&inbox.scope,NULL)==EFLMAIL_STORE_STALE);
   CHECK(eflmail_store_messages_page(s,&inbox.scope,0,100,&page)==EFLMAIL_STORE_STALE);
   CHECK(!eflmail_store_messages_page(s,&normalized.scope,0,100,&page) && !page.count); eflmail_message_page_clear(&page);
   char reused[33]; write_one(s,&normalized.scope,1,"Reused UID",NULL,reused); CHECK(strcmp(reused,first));
   CHECK(!eflmail_store_close(s)); s=NULL;
   CHECK(!eflmail_store_open(path,&s));
   CHECK(!eflmail_store_mailbox_get(s,a,normalized.scope.mailbox_id,&inbox));
   CHECK(inbox.scope.uidvalidity==18 && inbox.last_uid==1 && !strcmp(inbox.cursor,"checkpoint"));
   CHECK(!eflmail_store_messages_page(s,&inbox.scope,0,100,&page) && page.count==1);
   CHECK(!strcmp(page.rows[0].subject,"Reused UID")); eflmail_message_page_clear(&page);
   CHECK(!eflmail_store_batch_begin(s,&inbox.scope,NULL)); m=row(UINT32_MAX,"Closed batch",NULL);
   CHECK(!eflmail_store_batch_put(s,&m,NULL)); CHECK(!eflmail_store_close(s));
   CHECK(!eflmail_store_open(path,&s));
   CHECK(!eflmail_store_messages_page(s,&inbox.scope,0,100,&page) && page.count==1); eflmail_message_page_clear(&page);
   write_one(s,&inbox.scope,UINT32_MAX,"Max UID",NULL,NULL);
   CHECK(!eflmail_store_messages_page(s,&inbox.scope,0,1,&page) && page.rows[0].uid==UINT32_MAX); eflmail_message_page_clear(&page);
   CHECK(!eflmail_store_close(s));
   sqlite3 *db=NULL; CHECK(sqlite3_open(path,&db)==SQLITE_OK);
   sqlite3_stmt *st=NULL;
   CHECK(sqlite3_prepare_v2(db,"SELECT count(*) FROM messages WHERE id=? AND account_id=?",-1,&st,NULL)==SQLITE_OK);
   sqlite3_bind_text(st,1,first,-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,2,a,-1,SQLITE_TRANSIENT);
   CHECK(sqlite3_step(st)==SQLITE_ROW && sqlite3_column_int(st,0)==1); sqlite3_finalize(st);
   CHECK(sqlite3_prepare_v2(db,"SELECT count(*) FROM pragma_foreign_key_check",-1,&st,NULL)==SQLITE_OK);
   CHECK(sqlite3_step(st)==SQLITE_ROW && !sqlite3_column_int(st,0)); sqlite3_finalize(st); sqlite3_close(db);
   unlink(path);
}
static void concurrent_checkpoints(const char *path)
{
   Eflmail_Store *writer=NULL,*reader=NULL;
   CHECK(!eflmail_store_open(path,&writer)); if (!writer) return;
   char account[33]; add_account(writer,0,account); Eflmail_Mailbox_State state={0}, seen={0};
   CHECK(!eflmail_store_mailbox_observe(writer,account,"INBOX",1,&state));
   write_one(writer,&state.scope,1,"Committed",NULL,NULL);
   CHECK(!eflmail_store_open(path,&reader));
   CHECK(!eflmail_store_batch_begin(writer,&state.scope,NULL));
   Eflmail_Stored_Message m=row(2,"Pending",NULL); CHECK(!eflmail_store_batch_put(writer,&m,NULL));
   Eflmail_Message_Page page={0};
   CHECK(!eflmail_store_messages_page(reader,&state.scope,0,100,&page) && page.count==1);
   eflmail_message_page_clear(&page);
   CHECK(!eflmail_store_mailbox_get(reader,account,state.scope.mailbox_id,&seen));
   CHECK(seen.last_uid==1 && !strcmp(seen.cursor,"checkpoint"));
   CHECK(eflmail_store_batch_begin(reader,&state.scope,NULL)==EFLMAIL_STORE_BUSY);
   CHECK(!eflmail_store_batch_commit(writer,2,"new checkpoint",1));
   CHECK(!eflmail_store_messages_page(reader,&state.scope,0,100,&page) && page.count==2);
   eflmail_message_page_clear(&page);
   CHECK(!eflmail_store_mailbox_get(reader,account,state.scope.mailbox_id,&seen));
   CHECK(seen.last_uid==2 && !strcmp(seen.cursor,"new checkpoint") && seen.headers_complete);
   CHECK(!eflmail_store_mailbox_observe(reader,account,"INBOX",2,&seen));
   CHECK(eflmail_store_messages_page(writer,&state.scope,0,100,&page)==EFLMAIL_STORE_STALE);
   CHECK(!eflmail_store_close(reader)); CHECK(!eflmail_store_close(writer)); unlink(path);
}

static void interrupted_writer(const char *path)
{
   Eflmail_Store *s=NULL; CHECK(!eflmail_store_open(path,&s)); if (!s) return;
   char a[33]; add_account(s,0,a); Eflmail_Mailbox_State state={0};
   CHECK(!eflmail_store_mailbox_observe(s,a,"INBOX",9,&state));
   write_one(s,&state.scope,1,"Committed baseline",NULL,NULL); CHECK(!eflmail_store_close(s));
   int ready[2]; CHECK(!pipe(ready)); pid_t pid=fork(); CHECK(pid>=0);
   if (!pid) {
      close(ready[0]);
      if (eflmail_store_open(path,&s) || eflmail_store_batch_begin(s,&state.scope,NULL)) _exit(3);
      Eflmail_Stored_Message m=row(2,"Killed writer",NULL);
      if (eflmail_store_batch_put(s,&m,NULL) || write(ready[1],"r",1)!=1) _exit(4);
      for (;;) pause();
   }
   close(ready[1]); char byte=0; CHECK(read(ready[0],&byte,1)==1 && byte=='r'); close(ready[0]);
   CHECK(!kill(pid,SIGKILL)); int status=0; CHECK(waitpid(pid,&status,0)==pid);
   CHECK(WIFSIGNALED(status) && WTERMSIG(status)==SIGKILL);
   CHECK(!eflmail_store_open(path,&s));
   Eflmail_Message_Page page={0}; CHECK(!eflmail_store_messages_page(s,&state.scope,0,100,&page) && page.count==1);
   CHECK(!strcmp(page.rows[0].subject,"Committed baseline")); eflmail_message_page_clear(&page);
   CHECK(!eflmail_store_mailbox_get(s,a,state.scope.mailbox_id,&state));
   CHECK(state.last_uid==1 && !strcmp(state.cursor,"checkpoint") && !state.headers_complete);
   write_one(s,&state.scope,2,"Resumed",NULL,NULL); CHECK(!eflmail_store_close(s)); unlink(path);
}
static char *read_file(const char *path)
{
   FILE *file=fopen(path,"rb"); CHECK(file); if (!file) return NULL;
   char *text=calloc(32769,1); CHECK(text); if (!text) { fclose(file); return NULL; }
   size_t n=fread(text,1,32768,file); CHECK(n && !ferror(file)); fclose(file); return text;
}
static void create_v1(const char *path, const char *fixture)
{
   int fd=open(path,O_CREAT|O_EXCL|O_RDWR,0600); CHECK(fd>=0); if (fd>=0) close(fd);
   sqlite3 *db=NULL; CHECK(sqlite3_open(path,&db)==SQLITE_OK);
   char *sql=read_file(fixture); CHECK(sql);
   if (sql) CHECK(sqlite3_exec(db,sql,NULL,NULL,NULL)==SQLITE_OK);
   free(sql); sqlite3_close(db);
}
static uint64_t file_hash(const char *path)
{
   FILE *file=fopen(path,"rb"); CHECK(file); uint64_t hash=1469598103934665603ULL;
   if (!file) return 0;
   unsigned char bytes[4096]; size_t n;
   while ((n=fread(bytes,1,sizeof bytes,file))) for (size_t i=0;i<n;i++) hash=(hash^bytes[i])*1099511628211ULL;
   fclose(file); return hash;
}
static void migrations(const char *path, const char *fixture)
{
   create_v1(path,fixture); Eflmail_Store *s=NULL;
   CHECK(!eflmail_store_open(path,&s)); if (!s) return;
   Eflmail_Stored_Account a={0}; CHECK(!eflmail_store_account_get(s,"11111111111111111111111111111111",&a));
   CHECK(!strcmp(a.label,"Legacy synthetic")); eflmail_stored_account_clear(&a);
   CHECK(!eflmail_store_close(s));
   sqlite3 *db=NULL; CHECK(sqlite3_open(path,&db)==SQLITE_OK);
   CHECK(sqlite3_exec(db,"PRAGMA user_version=99",NULL,NULL,NULL)==SQLITE_OK); sqlite3_close(db);
   uint64_t before=file_hash(path);
   CHECK(eflmail_store_open(path,&s)==EFLMAIL_STORE_SCHEMA && !s);
   CHECK(before==file_hash(path)); unlink(path);
   create_v1(path,fixture);
   CHECK(sqlite3_open(path,&db)==SQLITE_OK);
   CHECK(sqlite3_exec(db,"CREATE TABLE messages(keep TEXT)",NULL,NULL,NULL)==SQLITE_OK); sqlite3_close(db);
   CHECK(eflmail_store_open(path,&s)!=EFLMAIL_STORE_OK && !s);
   CHECK(sqlite3_open(path,&db)==SQLITE_OK); sqlite3_stmt *st=NULL;
   CHECK(sqlite3_prepare_v2(db,"PRAGMA user_version",-1,&st,NULL)==SQLITE_OK);
   CHECK(sqlite3_step(st)==SQLITE_ROW && sqlite3_column_int(st,0)==1); sqlite3_finalize(st);
   CHECK(sqlite3_prepare_v2(db,"SELECT count(*) FROM sqlite_master WHERE name='mailboxes'",-1,&st,NULL)==SQLITE_OK);
   CHECK(sqlite3_step(st)==SQLITE_ROW && !sqlite3_column_int(st,0)); sqlite3_finalize(st);
   CHECK(sqlite3_exec(db,"DROP TABLE messages",NULL,NULL,NULL)==SQLITE_OK); sqlite3_close(db);
   CHECK(!eflmail_store_open(path,&s)); CHECK(!eflmail_store_account_get(s,"11111111111111111111111111111111",&a));
   eflmail_stored_account_clear(&a); CHECK(!eflmail_store_close(s)); unlink(path);
}

static void google_identity(const char *path)
{
   Eflmail_Store *s=NULL; CHECK(!eflmail_store_open(path,&s)); if (!s) return;
   char a[33],b[33],other[33];
   CHECK(eflmail_store_google_account(s,"google@example.invalid",NULL,a)==EFLMAIL_STORE_NOT_FOUND);
   CHECK(!eflmail_store_google_account(s,"google@example.invalid","stable-subject",a));
   CHECK(!eflmail_store_google_account(s,"GOOGLE@example.invalid",NULL,b) && !strcmp(a,b));
   CHECK(!eflmail_store_google_account(s,"google@example.invalid","stable-subject",b) && !strcmp(a,b));
   CHECK(eflmail_store_google_account(s,"google@example.invalid","different-subject",b)==EFLMAIL_STORE_INVALID);
   CHECK(eflmail_store_google_account(s,"different@example.invalid","stable-subject",b)==EFLMAIL_STORE_INVALID);
   CHECK(eflmail_store_google_account(s,"different@example.invalid",NULL,b)==EFLMAIL_STORE_NOT_FOUND);
   Eflmail_Stored_Account legacy=account_metadata(1); legacy.username="legacy@example.invalid";
   CHECK(!eflmail_store_account_add(s,&legacy,other));
   CHECK(eflmail_store_google_account(s,legacy.username,"legacy-claim",b)==EFLMAIL_STORE_INVALID);
   CHECK(!eflmail_store_close(s));
   CHECK(!eflmail_store_open(path,&s));
   CHECK(eflmail_store_google_account(s,"google@example.invalid","different-subject",b)==EFLMAIL_STORE_INVALID);
   CHECK(!eflmail_store_google_account(s,"google@example.invalid",NULL,b) && !strcmp(a,b));
   CHECK(!eflmail_store_close(s)); unlink(path);
   /* Exercise the actual v2 -> v3 upgrade, preserving non-Google metadata. */
   CHECK(!eflmail_store_open(path,&s)); add_account(s,0,a); CHECK(!eflmail_store_close(s));
   sqlite3 *db=NULL; CHECK(sqlite3_open(path,&db)==SQLITE_OK);
   CHECK(sqlite3_exec(db,DROP_CACHE_SCHEMA "DROP TABLE google_identities; DROP TABLE imap_profiles; ALTER TABLE mailboxes DROP COLUMN scan_revision; ALTER TABLE memberships DROP COLUMN scan_revision; PRAGMA user_version=2",NULL,NULL,NULL)==SQLITE_OK); sqlite3_close(db);
   CHECK(!eflmail_store_open(path,&s));
   Eflmail_Stored_Account saved={0}; CHECK(!eflmail_store_account_get(s,a,&saved)); eflmail_stored_account_clear(&saved);
   CHECK(!eflmail_store_google_account(s,"new@example.invalid","new-subject",b));
   CHECK(!eflmail_store_close(s)); unlink(path);
}

static void complete_history(const char *path)
{
   Eflmail_Store *s=NULL; CHECK(!eflmail_store_open(path,&s)); if (!s) return;
   char account[33]; add_account(s,0,account); Eflmail_Mailbox_State state={0};
   CHECK(!eflmail_store_mailbox_observe(s,account,"Archive",42,&state));
   uint64_t revision=0; CHECK(!eflmail_store_history_start(s,&state.scope,&revision));
   for (uint32_t start=10000;start;start-=100) {
      CHECK(!eflmail_store_history_batch(s,&state.scope,revision,NULL));
      for (uint32_t uid=start;uid>start-100;uid--) {
         Eflmail_Stored_Message m=row(uid*3,"History",NULL); CHECK(!eflmail_store_batch_put(s,&m,NULL));
      }
      CHECK(!eflmail_store_batch_commit(s,30000,"history",start==100));
   }
   uint32_t cursor=0,expected=30000; size_t total=0;
   Eflmail_Message_Page page={0};
   do {
      CHECK(!eflmail_store_history_page(s,&state.scope,revision,cursor,0,50,&page));
      for (size_t i=0;i<page.count;i++) { CHECK(page.rows[i].uid==expected); expected-=3; total++; }
      if (page.count) cursor=page.rows[page.count-1].uid;
      size_t count=page.count; eflmail_message_page_clear(&page); if (!count) break;
   } while (1);
   CHECK(total==10000 && !expected);
   CHECK(!eflmail_store_history_page(s,&state.scope,revision,3,1,50,&page));
   CHECK(page.count==50 && page.rows[0].uid==153 && page.rows[49].uid==6); eflmail_message_page_clear(&page);
   CHECK(!eflmail_store_close(s)); CHECK(!eflmail_store_open(path,&s));
   CHECK(!eflmail_store_mailbox_get(s,account,state.scope.mailbox_id,&state));
   CHECK(state.headers_complete && state.scan_revision==revision);
   CHECK(!eflmail_store_history_page(s,&state.scope,revision,4,0,50,&page));
   CHECK(page.count==1 && page.rows[0].uid==3); eflmail_message_page_clear(&page);
   uint64_t next=0; CHECK(!eflmail_store_history_start(s,&state.scope,&next)); CHECK(next!=revision);
   CHECK(eflmail_store_history_page(s,&state.scope,revision,0,0,50,&page)==EFLMAIL_STORE_STALE);
   CHECK(eflmail_store_history_batch(s,&state.scope,revision,NULL)==EFLMAIL_STORE_STALE);
   CHECK(!eflmail_store_history_batch(s,&state.scope,next,NULL));
   Eflmail_Stored_Message survivor=row(3,"Survivor",NULL); CHECK(!eflmail_store_batch_put(s,&survivor,NULL));
   CHECK(!eflmail_store_batch_commit(s,3,"",1));
   CHECK(!eflmail_store_mailbox_get(s,account,state.scope.mailbox_id,&state)); CHECK(state.last_uid==3);
   CHECK(!eflmail_store_history_page(s,&state.scope,next,0,0,50,&page)); CHECK(page.count==1); eflmail_message_page_clear(&page);
   CHECK(!eflmail_store_messages_page(s,&state.scope,0,50,&page)); CHECK(page.count==1); eflmail_message_page_clear(&page);
   CHECK(!eflmail_store_close(s)); unlink(path);
}

static void imap_profiles(const char *path)
{
   Eflmail_Store *s=NULL; CHECK(!eflmail_store_open(path,&s)); if (!s) return;
   const char *one="1111111111111111111111111111111111111111111111111111111111111111";
   const char *two="2222222222222222222222222222222222222222222222222222222222222222";
   Eflmail_Stored_Account account=account_metadata(0); char a[33],b[33],again[33];
   CHECK(!eflmail_store_imap_account(s,one,&account,a));
   CHECK(!eflmail_store_imap_account(s,one,&account,again) && !strcmp(a,again));
   CHECK(!eflmail_store_imap_account(s,two,&account,b) && strcmp(a,b));
   account.username="changed@example.invalid";
   CHECK(eflmail_store_imap_account(s,one,&account,again)==EFLMAIL_STORE_INVALID);
   account.username="test@example.invalid";
   CHECK(!eflmail_store_close(s)); CHECK(!eflmail_store_open(path,&s));
   CHECK(!eflmail_store_imap_account(s,one,&account,again) && !strcmp(a,again));
   CHECK(!eflmail_store_close(s)); unlink(path);
}

static void schema_four(const char *path)
{
   Eflmail_Store *s=NULL; CHECK(!eflmail_store_open(path,&s)); if (!s) return;
   char account[33],again[33]; CHECK(!eflmail_store_google_account(s,"migration@example.invalid","migration-subject",account));
   Eflmail_Mailbox_State state={0}; CHECK(!eflmail_store_mailbox_observe(s,account,"INBOX",8,&state));
   write_one(s,&state.scope,1,"Preserved v3 header",NULL,NULL); CHECK(!eflmail_store_close(s));
   sqlite3 *db=NULL; CHECK(sqlite3_open(path,&db)==SQLITE_OK);
   CHECK(sqlite3_exec(db,DROP_CACHE_SCHEMA "DROP TABLE imap_profiles; ALTER TABLE mailboxes DROP COLUMN scan_revision; "
      "ALTER TABLE memberships DROP COLUMN scan_revision; PRAGMA user_version=3",NULL,NULL,NULL)==SQLITE_OK); sqlite3_close(db);
   CHECK(!eflmail_store_open(path,&s));
   CHECK(!eflmail_store_google_account(s,"migration@example.invalid","migration-subject",again) && !strcmp(account,again));
   Eflmail_Message_Page page={0}; CHECK(!eflmail_store_messages_page(s,&state.scope,0,50,&page));
   CHECK(page.count==1 && !strcmp(page.rows[0].subject,"Preserved v3 header")); eflmail_message_page_clear(&page);
   CHECK(!eflmail_store_close(s));
   CHECK(sqlite3_open(path,&db)==SQLITE_OK);
   CHECK(sqlite3_exec(db,DROP_CACHE_SCHEMA "DROP TABLE imap_profiles; ALTER TABLE mailboxes DROP COLUMN scan_revision; PRAGMA user_version=3",NULL,NULL,NULL)==SQLITE_OK); sqlite3_close(db);
   CHECK(eflmail_store_open(path,&s)!=EFLMAIL_STORE_OK && !s);
   CHECK(sqlite3_open(path,&db)==SQLITE_OK); sqlite3_stmt *st=NULL;
   CHECK(sqlite3_prepare_v2(db,"PRAGMA user_version",-1,&st,NULL)==SQLITE_OK);
   CHECK(sqlite3_step(st)==SQLITE_ROW && sqlite3_column_int(st,0)==3); sqlite3_finalize(st);
   CHECK(sqlite3_prepare_v2(db,"SELECT scan_revision FROM mailboxes",-1,&st,NULL)!=SQLITE_OK); sqlite3_finalize(st);
   CHECK(sqlite3_exec(db,"ALTER TABLE memberships DROP COLUMN scan_revision",NULL,NULL,NULL)==SQLITE_OK); sqlite3_close(db);
   CHECK(!eflmail_store_open(path,&s)); CHECK(!eflmail_store_close(s)); unlink(path);
}

typedef struct { pthread_barrier_t *barrier; const char *path; int result; } Open_Race;
static void *open_race(void *data)
{
   Open_Race *r=data; pthread_barrier_wait(r->barrier);
   Eflmail_Store *store=NULL; r->result=eflmail_store_open(r->path,&store);
   if (!r->result) r->result=eflmail_store_close(store);
   return NULL;
}
static void concurrent_creation(const char *path)
{
   pthread_barrier_t barrier; CHECK(!pthread_barrier_init(&barrier,NULL,6));
   pthread_t threads[6]; Open_Race jobs[6];
   for (int i=0;i<6;i++) { jobs[i]=(Open_Race){&barrier,path,0}; CHECK(!pthread_create(&threads[i],NULL,open_race,&jobs[i])); }
   for (int i=0;i<6;i++) { pthread_join(threads[i],NULL); if (jobs[i].result) fprintf(stderr,"Concurrent initial open result=%d\n",jobs[i].result); CHECK(!jobs[i].result); }
   pthread_barrier_destroy(&barrier); unlink(path);
}

int main(int argc, char **argv)
{
   if (argc != 2) return 2;
   char directory[] = "/tmp/eflmail-store-XXXXXX"; CHECK(mkdtemp(directory));
   char path[256]; snprintf(path,sizeof path,"%s/store.sqlite",directory);
   Eflmail_Store *s = NULL;
   CHECK(!eflmail_store_open(path,&s));
   if (!s) return 1;
   struct stat st; CHECK(!stat(path,&st) && (st.st_mode&0777) == 0600);
   Eflmail_Account_Page empty={0}; CHECK(!eflmail_store_accounts_page(s,NULL,1,&empty) && !empty.count);
   eflmail_account_page_clear(&empty);
   Eflmail_Stored_Account account = {.label="Synthetic account",.provider=EFLMAIL_PROVIDER_IMAP,
      .username="test@example.invalid",.imap_host="imap.example.invalid",.imap_port=993,.imap_tls=1,
      .smtp_host="smtp.example.invalid",.smtp_port=465,.smtp_tls=1};
   char a[EFLMAIL_STORE_ID_SIZE], b[EFLMAIL_STORE_ID_SIZE];
   CHECK(!eflmail_store_account_add(s,&account,a));
   CHECK(!eflmail_store_account_add(s,&account,b));
   CHECK(strlen(a)==32 && strcmp(a,b));
   CHECK(!eflmail_store_account_rename(s,a,"Renamed account"));
   Eflmail_Stored_Account read = {0};
   CHECK(!eflmail_store_account_get(s,b,&read));
   CHECK(!strcmp(read.label,"Synthetic account")); eflmail_stored_account_clear(&read);
   pthread_t thread; CHECK(!pthread_create(&thread,NULL,wrong_worker,s)); pthread_join(thread,NULL);
   CHECK(!eflmail_store_close(s)); s = NULL;
   CHECK(!eflmail_store_open(path,&s));
   CHECK(!eflmail_store_account_get(s,a,&read));
   CHECK(!strcmp(read.id,a) && !strcmp(read.label,"Renamed account")); eflmail_stored_account_clear(&read);
   Eflmail_Account_Page page = {0};
   CHECK(!eflmail_store_accounts_page(s,NULL,1,&page) && page.count==1);
   char cursor[EFLMAIL_STORE_ID_SIZE]; memcpy(cursor,page.rows[0].id,sizeof cursor); eflmail_account_page_clear(&page);
   CHECK(!eflmail_store_accounts_page(s,cursor,1,&page) && page.count==1);
   CHECK(strcmp(cursor,page.rows[0].id)<0); eflmail_account_page_clear(&page);
   CHECK(eflmail_store_accounts_page(s,NULL,33,&page) == EFLMAIL_STORE_INVALID);
   CHECK(eflmail_store_account_get(s,"not-an-id",&read) == EFLMAIL_STORE_INVALID);
   account.imap_port=0; CHECK(eflmail_store_account_add(s,&account,cursor) == EFLMAIL_STORE_INVALID);
   CHECK(!eflmail_store_close(s));
   CHECK(!chmod(path,0644)); CHECK(eflmail_store_open(path,&s) == EFLMAIL_STORE_IO); CHECK(!s);
   unlink(path);
   concurrent_creation(path);
   schema_four(path);
   imap_profiles(path);
   complete_history(path);
   google_identity(path);
   identity_and_batches(path);
   concurrent_checkpoints(path);
   interrupted_writer(path);
   migrations(path,argv[1]);
   char link[256]; snprintf(link,sizeof link,"%s/link.sqlite",directory);
   CHECK(!symlink(path,link)); CHECK(eflmail_store_open(link,&s)==EFLMAIL_STORE_IO); CHECK(!s); unlink(link);
   CHECK(!rmdir(directory));
   return failures ? 1 : 0;
}
