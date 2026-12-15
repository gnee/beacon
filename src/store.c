#define _GNU_SOURCE
#include "store.h"
#include "cache.h"
#include <sqlite3.h>
#include <pthread.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <limits.h>
#include <glib.h>

#define STORE_APPLICATION_ID 1162235212 /* EFML */
#define STORE_SCHEMA_VERSION 9
struct Eflmail_Store {
   sqlite3 *db;
   pthread_t owner;
   int in_batch;
   size_t batch_count;
   uint64_t batch_revision;
   Eflmail_Store_Scope batch_scope;
   const atomic_bool *cancelled;
};
static int owned(Eflmail_Store *s)
{ return s && pthread_equal(s->owner,pthread_self()); }
static int sql_result(int result)
{
   switch (result & 255) {
      case SQLITE_OK: case SQLITE_DONE: case SQLITE_ROW: return EFLMAIL_STORE_OK;
      case SQLITE_BUSY: case SQLITE_LOCKED: return EFLMAIL_STORE_BUSY;
      case SQLITE_IOERR: case SQLITE_CANTOPEN: case SQLITE_READONLY: return EFLMAIL_STORE_IO;
      case SQLITE_FULL: return EFLMAIL_STORE_FULL;
      case SQLITE_CONSTRAINT: case SQLITE_TOOBIG: return EFLMAIL_STORE_INVALID;
      default: return EFLMAIL_STORE_ERROR;
   }
}
const char *eflmail_store_result_string(int result)
{
   switch (result) {
      case EFLMAIL_STORE_OK: return "Storage operation completed";
      case EFLMAIL_STORE_INVALID: return "Invalid storage input";
      case EFLMAIL_STORE_NOT_FOUND: return "Storage record not found";
      case EFLMAIL_STORE_BUSY: return "Storage is busy";
      case EFLMAIL_STORE_IO: return "Storage file operation failed";
      case EFLMAIL_STORE_FULL: return "Storage device is full";
      case EFLMAIL_STORE_QUOTA: return "Cache budget exceeded; pin this message or increase the cache budget";
      case EFLMAIL_STORE_SCHEMA: return "Unsupported storage schema";
      case EFLMAIL_STORE_THREAD: return "Storage used from the wrong worker";
      case EFLMAIL_STORE_STALE: return "Stale mailbox generation";
      case EFLMAIL_STORE_CANCELLED: return "Storage operation cancelled";
      default: return "Storage database error";
   }
}
static int execute(Eflmail_Store *s, const char *sql)
{ return sql_result(sqlite3_exec(s->db,sql,NULL,NULL,NULL)); }
static int scalar(Eflmail_Store *s, const char *sql, int *out)
{
   sqlite3_stmt *st = NULL;
   int rc = sqlite3_prepare_v2(s->db,sql,-1,&st,NULL);
   if (rc == SQLITE_OK) {
      rc = sqlite3_step(st);
      if (rc == SQLITE_ROW) *out = sqlite3_column_int(st,0);
      else if (rc == SQLITE_DONE) rc = SQLITE_ERROR;
   }
   sqlite3_finalize(st);
   return sql_result(rc);
}
static int id_valid(const char *id)
{
   return id && strlen(id) == 32 && strspn(id,"0123456789abcdef") == 32;
}
static int text_valid(const char *s, size_t max, int empty)
{
   if (!s || (!empty && !*s) || strnlen(s,max+1)>max) return 0;
   for (const unsigned char *p = (const unsigned char *)s; *p; p++)
      if (*p < 32 || *p == 127) return 0;
   return 1;
}
static int new_id(char id[EFLMAIL_STORE_ID_SIZE])
{
   unsigned char bytes[16]; size_t used = 0;
   while (used < sizeof bytes) {
      ssize_t n = getrandom(bytes+used,sizeof bytes-used,0);
      if (n < 0 && errno == EINTR) continue;
      if (n <= 0) return EFLMAIL_STORE_IO;
      used += (size_t)n;
   }
   const char *digits = "0123456789abcdef";
   for (int i=0;i<16;i++) { id[i*2] = digits[bytes[i]>>4]; id[i*2+1] = digits[bytes[i]&15]; }
   id[32] = 0;
   return EFLMAIL_STORE_OK;
}
static int upgrade_v2(Eflmail_Store *s)
{
   int rc = execute(s,
      "CREATE TABLE mailboxes("
      "account_id TEXT NOT NULL REFERENCES accounts(id), id TEXT NOT NULL, wire_name TEXT NOT NULL,"
      "uidvalidity INTEGER NOT NULL CHECK(uidvalidity BETWEEN 1 AND 4294967295),"
      "generation INTEGER NOT NULL CHECK(generation>=1),"
      "last_uid INTEGER NOT NULL DEFAULT 0 CHECK(last_uid BETWEEN 0 AND 4294967295),"
      "sync_cursor TEXT NOT NULL DEFAULT '' CHECK(length(sync_cursor)<=256),"
      "headers_complete INTEGER NOT NULL DEFAULT 0 CHECK(headers_complete IN(0,1)),"
      "PRIMARY KEY(account_id,id), UNIQUE(account_id,wire_name), UNIQUE(account_id,id,uidvalidity,generation)"
      ") STRICT;"
      "CREATE TABLE messages("
      "account_id TEXT NOT NULL REFERENCES accounts(id), id TEXT NOT NULL, provider_id TEXT,"
      "subject TEXT NOT NULL, sender TEXT NOT NULL, date TEXT NOT NULL, bytes INTEGER NOT NULL CHECK(bytes>=0),"
      "PRIMARY KEY(account_id,id), UNIQUE(account_id,provider_id)"
      ") STRICT;"
      "CREATE TABLE memberships("
      "account_id TEXT NOT NULL, mailbox_id TEXT NOT NULL, uidvalidity INTEGER NOT NULL, generation INTEGER NOT NULL,"
      "uid INTEGER NOT NULL CHECK(uid BETWEEN 1 AND 4294967295), message_id TEXT NOT NULL,"
      "flags INTEGER NOT NULL CHECK(flags BETWEEN 0 AND 4294967295),"
      "PRIMARY KEY(account_id,mailbox_id,uidvalidity,generation,uid),"
      "FOREIGN KEY(account_id,mailbox_id,uidvalidity,generation) REFERENCES mailboxes(account_id,id,uidvalidity,generation),"
      "FOREIGN KEY(account_id,message_id) REFERENCES messages(account_id,id)"
      ") STRICT;"
      "CREATE INDEX membership_message ON memberships(account_id,message_id);"
      "PRAGMA user_version=2;");
   return rc;
}
static int upgrade_v3(Eflmail_Store *s)
{
   int rc=execute(s,""
      "CREATE TABLE google_identities(account_id TEXT PRIMARY KEY REFERENCES accounts(id),"
      "subject TEXT NOT NULL UNIQUE CHECK(length(subject) BETWEEN 1 AND 255)) STRICT;"
      "PRAGMA user_version=3;");
   return rc;
}
static int upgrade_v4(Eflmail_Store *s)
{
   int rc=execute(s,""
      "ALTER TABLE mailboxes ADD COLUMN scan_revision INTEGER NOT NULL DEFAULT 0 CHECK(scan_revision>=0);"
      "ALTER TABLE memberships ADD COLUMN scan_revision INTEGER NOT NULL DEFAULT 0 CHECK(scan_revision>=0);"
      "CREATE TABLE imap_profiles(profile_key TEXT PRIMARY KEY CHECK(length(profile_key)=64),"
      "account_id TEXT NOT NULL UNIQUE REFERENCES accounts(id)) STRICT;"
      "PRAGMA user_version=4;");
   return rc;
}
static int upgrade_v5(Eflmail_Store *s)
{
   return execute(s,
      "CREATE TABLE cache_settings(account_id TEXT PRIMARY KEY REFERENCES accounts(id), budget INTEGER NOT NULL CHECK(budget>=0)) STRICT;"
      "CREATE TABLE offline_policies(account_id TEXT NOT NULL REFERENCES accounts(id),mailbox_id TEXT NOT NULL,"
      "mode INTEGER NOT NULL CHECK(mode BETWEEN 0 AND 2),recent INTEGER NOT NULL CHECK(recent BETWEEN 1 AND 1000000),PRIMARY KEY(account_id,mailbox_id)) STRICT;"
      "CREATE TABLE bodies(account_id TEXT NOT NULL,message_id TEXT NOT NULL,raw BLOB NOT NULL CHECK(length(raw) BETWEEN 1 AND 67108864),"
      "touched INTEGER NOT NULL CHECK(touched>=1),PRIMARY KEY(account_id,message_id),"
      "FOREIGN KEY(account_id,message_id) REFERENCES messages(account_id,id)) STRICT;"
      "CREATE INDEX bodies_lru ON bodies(account_id,touched,message_id);"
      "CREATE TABLE body_pins(account_id TEXT NOT NULL,mailbox_id TEXT NOT NULL,message_id TEXT NOT NULL,kind INTEGER NOT NULL CHECK(kind IN(0,1)),"
      "PRIMARY KEY(account_id,mailbox_id,message_id,kind),FOREIGN KEY(account_id,message_id) REFERENCES messages(account_id,id)) STRICT;"
      "CREATE INDEX body_pin_message ON body_pins(account_id,message_id);"
      "CREATE TABLE body_errors(account_id TEXT NOT NULL,message_id TEXT NOT NULL,error TEXT NOT NULL,PRIMARY KEY(account_id,message_id),"
      "FOREIGN KEY(account_id,message_id) REFERENCES messages(account_id,id)) STRICT;"
      "PRAGMA user_version=5;");
}
static int upgrade_v6(Eflmail_Store *s)
{
   return execute(s,
      "CREATE TABLE local_payloads(account_id TEXT NOT NULL REFERENCES accounts(id),"
      "id TEXT NOT NULL CHECK(length(id)=32 AND id NOT GLOB '*[^0-9a-f]*'),"
      "kind INTEGER NOT NULL CHECK(kind IN(0,1)),raw BLOB NOT NULL CHECK(length(raw)<=67108864 AND (kind=0 OR length(raw)>0)),"
      "PRIMARY KEY(account_id,id)) STRICT;"
      "CREATE TABLE draft_bodies(account_id TEXT NOT NULL,message_id TEXT NOT NULL,"
      "PRIMARY KEY(account_id,message_id),FOREIGN KEY(account_id,message_id) REFERENCES messages(account_id,id)) STRICT;"
      "CREATE INDEX memberships_drafts ON memberships(account_id,message_id) WHERE (flags&2)<>0;"
      "INSERT INTO draft_bodies SELECT DISTINCT m.account_id,m.message_id FROM memberships m "
      "JOIN bodies b ON b.account_id=m.account_id AND b.message_id=m.message_id WHERE (m.flags&2)<>0;"
      "CREATE VIEW body_protection AS SELECT account_id,message_id FROM body_pins "
      "UNION ALL SELECT account_id,message_id FROM draft_bodies;"
      "PRAGMA user_version=6;");
}
static int upgrade_v7(Eflmail_Store *s)
{
   return execute(s,
      "CREATE TABLE submissions(seq INTEGER PRIMARY KEY,account_id TEXT NOT NULL,draft_id TEXT NOT NULL,"
      "attempt TEXT NOT NULL CHECK(length(attempt)=32 AND attempt NOT GLOB '*[^0-9a-f]*'),"
      "state INTEGER NOT NULL CHECK(state BETWEEN 1 AND 4),"
      "digest TEXT NOT NULL CHECK(length(digest)=64 AND digest NOT GLOB '*[^0-9a-f]*'),"
      "UNIQUE(account_id,draft_id,attempt),FOREIGN KEY(account_id,draft_id) REFERENCES local_payloads(account_id,id)) STRICT;"
      "CREATE INDEX submissions_draft ON submissions(account_id,draft_id,seq DESC);"
      "CREATE UNIQUE INDEX submissions_lock ON submissions(account_id,draft_id) WHERE state IN(1,3,4);"
      "PRAGMA user_version=7;");
}
static int upgrade_v8(Eflmail_Store *s)
{
   return execute(s,
      "CREATE TABLE account_preferences(account_id TEXT PRIMARY KEY REFERENCES accounts(id),"
      "startup_online INTEGER NOT NULL DEFAULT 0 CHECK(startup_online IN(0,1)),"
      "profile_path TEXT CHECK(profile_path IS NULL OR (length(profile_path) BETWEEN 1 AND 4096 AND substr(profile_path,1,1)='/'))) STRICT;"
      "CREATE TABLE startup_selection(singleton INTEGER PRIMARY KEY CHECK(singleton=1),account_id TEXT NOT NULL REFERENCES accounts(id)) STRICT;"
      "PRAGMA user_version=8;");
}
static int upgrade_v9(Eflmail_Store *s)
{
   return execute(s,"CREATE TABLE folder_directory(account_id TEXT NOT NULL REFERENCES accounts(id),"
      "position INTEGER NOT NULL CHECK(position BETWEEN 0 AND 511),name TEXT NOT NULL CHECK(length(name) BETWEEN 1 AND 4096),"
      "PRIMARY KEY(account_id,position),UNIQUE(account_id,name)) STRICT;PRAGMA user_version=9;");
}
static int retain_drafts(Eflmail_Store *s,const char *account)
{
   sqlite3_stmt *st=NULL; int rc=sqlite3_prepare_v2(s->db,
      "INSERT OR IGNORE INTO draft_bodies SELECT m.account_id,m.message_id FROM memberships m "
      "WHERE m.account_id=? AND (m.flags&2)<>0 "
      "AND EXISTS(SELECT 1 FROM bodies b WHERE b.account_id=m.account_id AND b.message_id=m.message_id)",-1,&st,NULL);
   if (rc==SQLITE_OK) { sqlite3_bind_text(st,1,account,-1,SQLITE_TRANSIENT); rc=sqlite3_step(st); }
   int result=sql_result(rc); sqlite3_finalize(st); return result;
}
static int refresh_pins(Eflmail_Store *,const char *,const char *);
static int evict_cache(Eflmail_Store *,const char *,const atomic_bool *);
static int schema_header(Eflmail_Store *s,int *version)
{
   int app=0,count=0,rc=scalar(s,"PRAGMA application_id",&app);
   if (!rc) rc=scalar(s,"PRAGMA user_version",version);
   if (rc) return rc;
   if ((app && app!=STORE_APPLICATION_ID) || *version<0 || *version>STORE_SCHEMA_VERSION) return EFLMAIL_STORE_SCHEMA;
   if (*version) return app==STORE_APPLICATION_ID ? 0 : EFLMAIL_STORE_SCHEMA;
   rc=scalar(s,"SELECT count(*) FROM sqlite_master WHERE name NOT LIKE 'sqlite_%'",&count);
   return rc ? rc : (count || app) ? EFLMAIL_STORE_SCHEMA : 0;
}
static int schema(Eflmail_Store *s)
{
   /* Validate one read snapshot before changing settings, including future or
    * foreign files. Re-read under the writer lock: another opener may have
    * initialized/upgraded this file while this handle waited. */
   int version=0,rc=execute(s,"BEGIN");
   if (!rc) rc=schema_header(s,&version);
   if (!rc) rc=execute(s,"COMMIT");
   if (rc) { execute(s,"ROLLBACK"); return rc; }
   rc=execute(s,"PRAGMA foreign_keys=ON; PRAGMA synchronous=FULL;"
      "PRAGMA journal_mode=DELETE; PRAGMA cache_size=-2048;");
   if (rc || version==STORE_SCHEMA_VERSION) return rc;
   rc=execute(s,"BEGIN IMMEDIATE"); if (rc) return rc;
   rc=schema_header(s,&version);
   if (!rc && !version) rc=execute(s,
      "CREATE TABLE accounts("
      "id TEXT PRIMARY KEY CHECK(length(id)=32 AND id NOT GLOB '*[^0-9a-f]*'),"
      "label TEXT NOT NULL, provider INTEGER NOT NULL CHECK(provider IN(0,1)),"
      "username TEXT NOT NULL, imap_host TEXT NOT NULL, imap_port INTEGER NOT NULL CHECK(imap_port BETWEEN 1 AND 65535),"
      "imap_tls INTEGER NOT NULL CHECK(imap_tls IN(0,1)), smtp_host TEXT NOT NULL,"
      "smtp_port INTEGER NOT NULL CHECK(smtp_port BETWEEN 1 AND 65535), smtp_tls INTEGER NOT NULL CHECK(smtp_tls IN(0,1))"
      ") STRICT; PRAGMA application_id=1162235212; PRAGMA user_version=1;");
   if (!rc && version<2) rc=upgrade_v2(s);
   if (!rc && version<3) rc=upgrade_v3(s);
   if (!rc && version<4) rc=upgrade_v4(s);
   if (!rc && version<5) rc=upgrade_v5(s);
   if (!rc && version<6) rc=upgrade_v6(s);
   if (!rc && version<7) rc=upgrade_v7(s);
   if (!rc && version<8) rc=upgrade_v8(s);
   if (!rc && version<9) rc=upgrade_v9(s);
   if (!rc) rc=execute(s,"COMMIT");
   if (rc) execute(s,"ROLLBACK");
   return rc;
}
int eflmail_store_open(const char *path, Eflmail_Store **out)
{
   if (!out) return EFLMAIL_STORE_INVALID;
   *out = NULL;
   if (!path || !*path) return EFLMAIL_STORE_INVALID;
   int fd = open(path,O_RDWR|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
   if (fd < 0 && errno == EEXIST) fd = open(path,O_RDWR|O_NOFOLLOW|O_CLOEXEC);
   if (fd < 0) return EFLMAIL_STORE_IO;
   struct stat st;
   int safe = !fstat(fd,&st) && S_ISREG(st.st_mode) && st.st_uid == geteuid() && !(st.st_mode&0077);
   close(fd);
   if (!safe) return EFLMAIL_STORE_IO;
   Eflmail_Store *s = calloc(1,sizeof *s);
   if (!s) return EFLMAIL_STORE_ERROR;
   s->owner = pthread_self();
   int rc = sqlite3_open_v2(path,&s->db,SQLITE_OPEN_READWRITE|SQLITE_OPEN_NOMUTEX|SQLITE_OPEN_NOFOLLOW,NULL);
   if (rc == SQLITE_OK) {
      sqlite3_busy_timeout(s->db,100);
      rc = schema(s);
   } else rc = sql_result(rc);
   if (rc) { sqlite3_close(s->db); free(s); return rc; }
   *out = s; return EFLMAIL_STORE_OK;
}
int eflmail_store_close(Eflmail_Store *s)
{
   if (!s) return EFLMAIL_STORE_OK;
   if (!owned(s)) return EFLMAIL_STORE_THREAD;
   if (s->in_batch) execute(s,"ROLLBACK");
   int rc = sql_result(sqlite3_close(s->db));
   if (!rc) free(s);
   return rc;
}
void eflmail_stored_account_clear(Eflmail_Stored_Account *a)
{
   free(a->label); free(a->username); free(a->imap_host); free(a->smtp_host);
   memset(a,0,sizeof *a);
}
void eflmail_account_page_clear(Eflmail_Account_Page *page)
{
   for (size_t i=0;i<page->count;i++) eflmail_stored_account_clear(&page->rows[i]);
   memset(page,0,sizeof *page);
}
static int account_read(sqlite3_stmt *st, Eflmail_Stored_Account *a)
{
   if (sqlite3_column_count(st) != 10) return EFLMAIL_STORE_SCHEMA;
   const int fields[] = {0,1,3,4,7};
   for (size_t i=0;i<sizeof fields/sizeof fields[0];i++)
      if (!sqlite3_column_text(st,fields[i])) return EFLMAIL_STORE_SCHEMA;
   const char *id = (const char *)sqlite3_column_text(st,0);
   if (!id_valid(id)) return EFLMAIL_STORE_SCHEMA;
   memcpy(a->id,id,EFLMAIL_STORE_ID_SIZE);
   a->label = strdup((const char *)sqlite3_column_text(st,1));
   a->provider = sqlite3_column_int(st,2);
   a->username = strdup((const char *)sqlite3_column_text(st,3));
   a->imap_host = strdup((const char *)sqlite3_column_text(st,4));
   a->imap_port = sqlite3_column_int(st,5); a->imap_tls = sqlite3_column_int(st,6);
   a->smtp_host = strdup((const char *)sqlite3_column_text(st,7));
   a->smtp_port = sqlite3_column_int(st,8); a->smtp_tls = sqlite3_column_int(st,9);
   if (!a->label || !a->username || !a->imap_host || !a->smtp_host) {
      eflmail_stored_account_clear(a); return EFLMAIL_STORE_ERROR;
   }
   return EFLMAIL_STORE_OK;
}
int eflmail_store_account_add(Eflmail_Store *s, const Eflmail_Stored_Account *a, char id[EFLMAIL_STORE_ID_SIZE])
{
   if (!owned(s)) return EFLMAIL_STORE_THREAD;
   if (s->in_batch) return EFLMAIL_STORE_INVALID;
   if (!a || !id || !text_valid(a->label,256,0) || !text_valid(a->username,1024,0) ||
       !text_valid(a->imap_host,253,0) || !text_valid(a->smtp_host,253,0) ||
       a->imap_port<1 || a->imap_port>65535 || a->smtp_port<1 || a->smtp_port>65535 ||
       (a->imap_tls != 0 && a->imap_tls != 1) || (a->smtp_tls != 0 && a->smtp_tls != 1) ||
       (a->provider != EFLMAIL_PROVIDER_IMAP && a->provider != EFLMAIL_PROVIDER_GMAIL)) return EFLMAIL_STORE_INVALID;
   id[0] = 0;
   char generated[EFLMAIL_STORE_ID_SIZE];
   int rc = new_id(generated); if (rc) return rc;
   sqlite3_stmt *st = NULL;
   rc = sqlite3_prepare_v2(s->db,"INSERT INTO accounts VALUES(?,?,?,?,?,?,?,?,?,?)",-1,&st,NULL);
   if (rc == SQLITE_OK) {
      sqlite3_bind_text(st,1,generated,-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,2,a->label,-1,SQLITE_TRANSIENT);
      sqlite3_bind_int(st,3,a->provider); sqlite3_bind_text(st,4,a->username,-1,SQLITE_TRANSIENT);
      sqlite3_bind_text(st,5,a->imap_host,-1,SQLITE_TRANSIENT); sqlite3_bind_int(st,6,a->imap_port);
      sqlite3_bind_int(st,7,a->imap_tls); sqlite3_bind_text(st,8,a->smtp_host,-1,SQLITE_TRANSIENT);
      sqlite3_bind_int(st,9,a->smtp_port); sqlite3_bind_int(st,10,a->smtp_tls);
      rc = sqlite3_step(st);
   }
   sqlite3_finalize(st);
   if (rc == SQLITE_DONE) memcpy(id,generated,EFLMAIL_STORE_ID_SIZE);
   return sql_result(rc);
}
int eflmail_store_account_get(Eflmail_Store *s, const char *id, Eflmail_Stored_Account *out)
{
   if (!owned(s)) return EFLMAIL_STORE_THREAD;
   if (s->in_batch) return EFLMAIL_STORE_INVALID;
   if (!out || !id_valid(id)) return EFLMAIL_STORE_INVALID;
   char id_copy[EFLMAIL_STORE_ID_SIZE]; memcpy(id_copy,id,sizeof id_copy);
   memset(out,0,sizeof *out); sqlite3_stmt *st = NULL;
   int rc = sqlite3_prepare_v2(s->db,"SELECT * FROM accounts WHERE id=?",-1,&st,NULL);
   int result;
   if (rc == SQLITE_OK) { sqlite3_bind_text(st,1,id_copy,-1,SQLITE_TRANSIENT); rc = sqlite3_step(st); }
   if (rc == SQLITE_ROW) result = account_read(st,out);
   else result = rc == SQLITE_DONE ? EFLMAIL_STORE_NOT_FOUND : sql_result(rc);
   sqlite3_finalize(st); return result;
}
int eflmail_store_account_rename(Eflmail_Store *s, const char *id, const char *label)
{
   if (!owned(s)) return EFLMAIL_STORE_THREAD;
   if (s->in_batch) return EFLMAIL_STORE_INVALID;
   if (!id_valid(id) || !text_valid(label,256,0)) return EFLMAIL_STORE_INVALID;
   sqlite3_stmt *st = NULL;
   int rc = sqlite3_prepare_v2(s->db,"UPDATE accounts SET label=? WHERE id=?",-1,&st,NULL);
   if (rc == SQLITE_OK) {
      sqlite3_bind_text(st,1,label,-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,2,id,-1,SQLITE_TRANSIENT); rc = sqlite3_step(st);
   }
   int result = rc == SQLITE_DONE && !sqlite3_changes(s->db) ? EFLMAIL_STORE_NOT_FOUND : sql_result(rc);
   sqlite3_finalize(st); return result;
}
int eflmail_store_accounts_page(Eflmail_Store *s, const char *after, size_t limit, Eflmail_Account_Page *out)
{
   if (!owned(s)) return EFLMAIL_STORE_THREAD;
   if (s->in_batch) return EFLMAIL_STORE_INVALID;
   if (!out || (after && !id_valid(after)) || !limit || limit>EFLMAIL_STORE_ACCOUNT_PAGE) return EFLMAIL_STORE_INVALID;
   memset(out,0,sizeof *out); sqlite3_stmt *st = NULL;
   int rc = sqlite3_prepare_v2(s->db,"SELECT * FROM accounts WHERE id>? ORDER BY id LIMIT ?",-1,&st,NULL);
   int result = sql_result(rc);
   if (rc == SQLITE_OK) {
      sqlite3_bind_text(st,1,after ? after : "",-1,SQLITE_TRANSIENT); sqlite3_bind_int(st,2,(int)limit);
      while ((rc = sqlite3_step(st)) == SQLITE_ROW) {
         result = account_read(st,&out->rows[out->count]);
         if (result) break;
         out->count++;
      }
      if (!result && rc != SQLITE_DONE) result = sql_result(rc);
   }
   sqlite3_finalize(st);
   if (result) eflmail_account_page_clear(out);
   return result;
}

static int scope_valid(const Eflmail_Store_Scope *scope)
{
   return scope && id_valid(scope->account_id) && id_valid(scope->mailbox_id) &&
      scope->uidvalidity && scope->generation && scope->generation <= INT64_MAX;
}
static void bind_scope(sqlite3_stmt *st, int first, const Eflmail_Store_Scope *scope)
{
   sqlite3_bind_text(st,first,scope->account_id,-1,SQLITE_TRANSIENT);
   sqlite3_bind_text(st,first+1,scope->mailbox_id,-1,SQLITE_TRANSIENT);
   sqlite3_bind_int64(st,first+2,scope->uidvalidity);
   sqlite3_bind_int64(st,first+3,(sqlite3_int64)scope->generation);
}
static int state_read(sqlite3_stmt *st, Eflmail_Mailbox_State *out)
{
   const char *account = (const char *)sqlite3_column_text(st,0);
   const char *mailbox = (const char *)sqlite3_column_text(st,1);
   const char *cursor = (const char *)sqlite3_column_text(st,6);
   sqlite3_int64 validity = sqlite3_column_int64(st,2), generation = sqlite3_column_int64(st,3);
   if (!id_valid(account) || !id_valid(mailbox) || !cursor || strlen(cursor)>256 ||
       validity<=0 || validity>UINT32_MAX || generation<=0) return EFLMAIL_STORE_SCHEMA;
   memcpy(out->scope.account_id,account,EFLMAIL_STORE_ID_SIZE);
   memcpy(out->scope.mailbox_id,mailbox,EFLMAIL_STORE_ID_SIZE);
   out->scope.uidvalidity = (uint32_t)validity; out->scope.generation = (uint64_t)generation;
   out->last_uid = (uint32_t)sqlite3_column_int64(st,4); out->headers_complete = sqlite3_column_int(st,5);
   out->scan_revision=(uint64_t)sqlite3_column_int64(st,7);
   memcpy(out->cursor,cursor,strlen(cursor)+1); return EFLMAIL_STORE_OK;
}
static int state_get(Eflmail_Store *s, const char *account, const char *mailbox, Eflmail_Mailbox_State *out)
{
   sqlite3_stmt *st = NULL;
   int rc = sqlite3_prepare_v2(s->db,
      "SELECT account_id,id,uidvalidity,generation,last_uid,headers_complete,sync_cursor,scan_revision FROM mailboxes WHERE account_id=? AND id=?",-1,&st,NULL);
   if (rc == SQLITE_OK) {
      sqlite3_bind_text(st,1,account,-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,2,mailbox,-1,SQLITE_TRANSIENT);
      rc = sqlite3_step(st);
   }
   int result = rc == SQLITE_ROW ? state_read(st,out) : rc == SQLITE_DONE ? EFLMAIL_STORE_NOT_FOUND : sql_result(rc);
   sqlite3_finalize(st); return result;
}
static int current_scope(Eflmail_Store *s, const Eflmail_Store_Scope *scope)
{
   Eflmail_Mailbox_State state = {0};
   int rc = state_get(s,scope->account_id,scope->mailbox_id,&state);
   if (rc) return rc;
   return state.scope.uidvalidity == scope->uidvalidity && state.scope.generation == scope->generation ?
      EFLMAIL_STORE_OK : EFLMAIL_STORE_STALE;
}
int eflmail_store_mailbox_get(Eflmail_Store *s, const char *account, const char *mailbox, Eflmail_Mailbox_State *out)
{
   if (!owned(s)) return EFLMAIL_STORE_THREAD;
   if (s->in_batch || !id_valid(account) || !id_valid(mailbox) || !out) return EFLMAIL_STORE_INVALID;
   /* The caller may refresh a state in place using its own scope IDs. */
   char account_copy[EFLMAIL_STORE_ID_SIZE], mailbox_copy[EFLMAIL_STORE_ID_SIZE];
   memcpy(account_copy,account,sizeof account_copy); memcpy(mailbox_copy,mailbox,sizeof mailbox_copy);
   memset(out,0,sizeof *out); return state_get(s,account_copy,mailbox_copy,out);
}
/* Caller owns the transaction: observation may invalidate old memberships and
 * must commit/roll back with the operation that requested the new epoch. */
static int mailbox_observe_in_transaction(Eflmail_Store *s, const char *account, const char *name,
   uint32_t validity, Eflmail_Mailbox_State *out)
{
   if (!owned(s)) return EFLMAIL_STORE_THREAD;
   if (s->in_batch || !out || !id_valid(account) || !validity || !text_valid(name,4096,0)) return EFLMAIL_STORE_INVALID;
   char account_copy[EFLMAIL_STORE_ID_SIZE], wire_copy[4097];
   memcpy(account_copy,account,sizeof account_copy);
   strcpy(wire_copy,!strcasecmp(name,"INBOX") ? "INBOX" : name);
   account = account_copy;
   memset(out,0,sizeof *out);
   const char *wire = wire_copy;
   int result = EFLMAIL_STORE_OK;
   sqlite3_stmt *st = NULL;
   int rc = sqlite3_prepare_v2(s->db,
      "SELECT account_id,id,uidvalidity,generation,last_uid,headers_complete,sync_cursor,scan_revision FROM mailboxes WHERE account_id=? AND wire_name=?",-1,&st,NULL);
   if (rc == SQLITE_OK) {
      sqlite3_bind_text(st,1,account,-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,2,wire,-1,SQLITE_TRANSIENT);
      rc = sqlite3_step(st);
   }
   int found = rc == SQLITE_ROW;
   if (found) result = state_read(st,out);
   else if (rc != SQLITE_DONE) result = sql_result(rc);
   sqlite3_finalize(st); st = NULL;
   if (result) goto fail;
   if (!found) {
      memcpy(out->scope.account_id,account,EFLMAIL_STORE_ID_SIZE);
      result = new_id(out->scope.mailbox_id); if (result) goto fail;
      out->scope.uidvalidity = validity; out->scope.generation = 1;
      rc = sqlite3_prepare_v2(s->db,"INSERT INTO mailboxes(account_id,id,wire_name,uidvalidity,generation) VALUES(?,?,?,?,1)",-1,&st,NULL);
      if (rc == SQLITE_OK) {
         sqlite3_bind_text(st,1,account,-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,2,out->scope.mailbox_id,-1,SQLITE_TRANSIENT);
         sqlite3_bind_text(st,3,wire,-1,SQLITE_TRANSIENT); sqlite3_bind_int64(st,4,validity); rc = sqlite3_step(st);
      }
      result = sql_result(rc); sqlite3_finalize(st); st = NULL;
   } else if (out->scope.uidvalidity != validity) {
      if (out->scope.generation >= INT64_MAX) { result = EFLMAIL_STORE_INVALID; goto fail; }
      rc = sqlite3_prepare_v2(s->db,"DELETE FROM memberships WHERE account_id=? AND mailbox_id=?",-1,&st,NULL);
      if (rc == SQLITE_OK) {
         sqlite3_bind_text(st,1,account,-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,2,out->scope.mailbox_id,-1,SQLITE_TRANSIENT); rc = sqlite3_step(st);
      }
      result = sql_result(rc); sqlite3_finalize(st); st = NULL; if (result) goto fail;
      rc = sqlite3_prepare_v2(s->db,
         "UPDATE mailboxes SET uidvalidity=?,generation=generation+1,last_uid=0,sync_cursor='',headers_complete=0 WHERE account_id=? AND id=?",-1,&st,NULL);
      if (rc == SQLITE_OK) {
         sqlite3_bind_int64(st,1,validity); sqlite3_bind_text(st,2,account,-1,SQLITE_TRANSIENT);
         sqlite3_bind_text(st,3,out->scope.mailbox_id,-1,SQLITE_TRANSIENT); rc = sqlite3_step(st);
      }
      result = sql_result(rc); sqlite3_finalize(st); st = NULL;
      out->scope.uidvalidity = validity; out->scope.generation++; out->last_uid = 0;
      out->headers_complete = 0; out->cursor[0] = 0;
   }
   if (result) goto fail;
   return EFLMAIL_STORE_OK;
fail:
   memset(out,0,sizeof *out); return result;
}
int eflmail_store_mailbox_observe(Eflmail_Store *s, const char *account, const char *name,
   uint32_t validity, Eflmail_Mailbox_State *out)
{
   if (!owned(s)) return EFLMAIL_STORE_THREAD;
   if (s->in_batch || !out || !id_valid(account) || !validity || !text_valid(name,4096,0)) return EFLMAIL_STORE_INVALID;
   int result=execute(s,"BEGIN IMMEDIATE");
   if (!result) {
      result=mailbox_observe_in_transaction(s,account,name,validity,out);
      if (!result) result=execute(s,"COMMIT");
      if (result) execute(s,"ROLLBACK");
   }
   if (result) memset(out,0,sizeof *out);
   return result;
}
int eflmail_store_batch_abort(Eflmail_Store *s)
{
   if (!owned(s)) return EFLMAIL_STORE_THREAD;
   int rc = s->in_batch ? execute(s,"ROLLBACK") : EFLMAIL_STORE_OK;
   s->in_batch = 0; s->cancelled = NULL; s->batch_count = 0;
   return rc;
}
static int abort_error(Eflmail_Store *s, int result)
{ eflmail_store_batch_abort(s); return result; }
static int cancelled(Eflmail_Store *s)
{ return s->cancelled && atomic_load(s->cancelled); }
int eflmail_store_batch_begin(Eflmail_Store *s, const Eflmail_Store_Scope *scope, const atomic_bool *cancel)
{
   if (!owned(s)) return EFLMAIL_STORE_THREAD;
   if (s->in_batch || !scope_valid(scope)) return EFLMAIL_STORE_INVALID;
   if (cancel && atomic_load(cancel)) return EFLMAIL_STORE_CANCELLED;
   int result = execute(s,"BEGIN IMMEDIATE"); if (result) return result;
   result = current_scope(s,scope);
   if (result) { execute(s,"ROLLBACK"); return result; }
   s->batch_scope = *scope; s->in_batch = 1; s->batch_count = 0; s->batch_revision=0; s->cancelled = cancel;
   return EFLMAIL_STORE_OK;
}
static int provider_valid(const char *id)
{
   if (!id) return 1;
   size_t n = strnlen(id,21);
   return n && n<=20 && (n==1 || id[0]!='0') && strspn(id,"0123456789")==n &&
      (n<20 || strcmp(id,"18446744073709551615")<=0);
}
int eflmail_store_batch_put(Eflmail_Store *s, const Eflmail_Stored_Message *m, char id[EFLMAIL_STORE_ID_SIZE])
{
   if (!owned(s)) return EFLMAIL_STORE_THREAD;
   if (id) id[0] = 0;
   if (!s->in_batch) return EFLMAIL_STORE_INVALID;
   if (cancelled(s)) return abort_error(s,EFLMAIL_STORE_CANCELLED);
   if (!m || !m->uid || m->size>INT64_MAX || !provider_valid(m->provider_id) ||
       !text_valid(m->subject,16384,1) || !text_valid(m->sender,16384,1) || !text_valid(m->date,16384,1) ||
       s->batch_count>=EFLMAIL_STORE_BATCH_MAX) return abort_error(s,EFLMAIL_STORE_INVALID);
   const Eflmail_Store_Scope *scope = &s->batch_scope;
   sqlite3_stmt *st = NULL; char chosen[EFLMAIL_STORE_ID_SIZE] = {0}, previous_provider[21] = {0};
   int result = 0;
   if (m->provider_id) {
      int rc = sqlite3_prepare_v2(s->db,"SELECT provider FROM accounts WHERE id=?",-1,&st,NULL);
      if (rc == SQLITE_OK) { sqlite3_bind_text(st,1,scope->account_id,-1,SQLITE_TRANSIENT); rc = sqlite3_step(st); }
      if (rc != SQLITE_ROW || sqlite3_column_int(st,0) != EFLMAIL_PROVIDER_GMAIL) result = EFLMAIL_STORE_INVALID;
      sqlite3_finalize(st); st = NULL; if (result) return abort_error(s,result);
   }
   int rc = sqlite3_prepare_v2(s->db,
      "SELECT m.id,m.provider_id FROM memberships b JOIN messages m ON m.account_id=b.account_id AND m.id=b.message_id "
      "WHERE b.account_id=? AND b.mailbox_id=? AND b.uidvalidity=? AND b.generation=? AND b.uid=?",-1,&st,NULL);
   if (rc == SQLITE_OK) { bind_scope(st,1,scope); sqlite3_bind_int64(st,5,m->uid); rc = sqlite3_step(st); }
   if (rc == SQLITE_ROW) {
      const char *existing = (const char *)sqlite3_column_text(st,0), *provider = (const char *)sqlite3_column_text(st,1);
      if (!id_valid(existing) || !provider_valid(provider)) result = EFLMAIL_STORE_SCHEMA;
      else {
         memcpy(chosen,existing,sizeof chosen);
         if (provider) memcpy(previous_provider,provider,strlen(provider)+1);
      }
   } else if (rc != SQLITE_DONE) result = sql_result(rc);
   sqlite3_finalize(st); st = NULL;
   if (result) return abort_error(s,result);
   if (m->provider_id && *previous_provider && strcmp(m->provider_id,previous_provider)) return abort_error(s,EFLMAIL_STORE_INVALID);
   if (m->provider_id) {
      rc = sqlite3_prepare_v2(s->db,"SELECT id FROM messages WHERE account_id=? AND provider_id=?",-1,&st,NULL);
      if (rc == SQLITE_OK) {
         sqlite3_bind_text(st,1,scope->account_id,-1,SQLITE_TRANSIENT);
         sqlite3_bind_text(st,2,m->provider_id,-1,SQLITE_TRANSIENT); rc = sqlite3_step(st);
      }
      if (rc == SQLITE_ROW) {
         const char *existing = (const char *)sqlite3_column_text(st,0);
         if (!id_valid(existing)) result = EFLMAIL_STORE_SCHEMA; else memcpy(chosen,existing,sizeof chosen);
      } else if (rc != SQLITE_DONE) result = sql_result(rc);
      sqlite3_finalize(st); st = NULL; if (result) return abort_error(s,result);
   }
   if (!*chosen) { result = new_id(chosen); if (result) return abort_error(s,result); }
   rc = sqlite3_prepare_v2(s->db,
      "INSERT INTO messages(account_id,id,provider_id,subject,sender,date,bytes) VALUES(?,?,?,?,?,?,?) "
      "ON CONFLICT(account_id,id) DO UPDATE SET provider_id=coalesce(excluded.provider_id,messages.provider_id),"
      "subject=excluded.subject,sender=excluded.sender,date=excluded.date,bytes=excluded.bytes",-1,&st,NULL);
   if (rc == SQLITE_OK) {
      sqlite3_bind_text(st,1,scope->account_id,-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,2,chosen,-1,SQLITE_TRANSIENT);
      if (m->provider_id) sqlite3_bind_text(st,3,m->provider_id,-1,SQLITE_TRANSIENT); else sqlite3_bind_null(st,3);
      sqlite3_bind_text(st,4,m->subject,-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,5,m->sender,-1,SQLITE_TRANSIENT);
      sqlite3_bind_text(st,6,m->date,-1,SQLITE_TRANSIENT); sqlite3_bind_int64(st,7,(sqlite3_int64)m->size); rc = sqlite3_step(st);
   }
   result = sql_result(rc); sqlite3_finalize(st); st = NULL; if (result) return abort_error(s,result);
   rc = sqlite3_prepare_v2(s->db,
      "INSERT INTO memberships(account_id,mailbox_id,uidvalidity,generation,uid,message_id,flags,scan_revision) VALUES(?,?,?,?,?,?,?,?) "
      "ON CONFLICT(account_id,mailbox_id,uidvalidity,generation,uid) DO UPDATE SET message_id=excluded.message_id,flags=excluded.flags,scan_revision=excluded.scan_revision",-1,&st,NULL);
   if (rc == SQLITE_OK) {
      bind_scope(st,1,scope); sqlite3_bind_int64(st,5,m->uid); sqlite3_bind_text(st,6,chosen,-1,SQLITE_TRANSIENT);
      sqlite3_bind_int64(st,7,m->flags); sqlite3_bind_int64(st,8,(sqlite3_int64)s->batch_revision); rc = sqlite3_step(st);
   }
   result = sql_result(rc); sqlite3_finalize(st); st=NULL;
   if (!result && m->provider_id) {
      /* A fresh Gmail observation also reconciles older cached label copies. */
      rc=sqlite3_prepare_v2(s->db,"UPDATE memberships SET flags=(flags & ~1) | ? WHERE account_id=? AND message_id=?",-1,&st,NULL);
      if (rc==SQLITE_OK) {
         sqlite3_bind_int(st,1,!!(m->flags&EFLMAIL_STORE_FLAG_SEEN));
         sqlite3_bind_text(st,2,scope->account_id,-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,3,chosen,-1,SQLITE_TRANSIENT); rc=sqlite3_step(st);
      }
      result=sql_result(rc); sqlite3_finalize(st);
   }
   if (result) return abort_error(s,result);
   s->batch_count++; if (id) memcpy(id,chosen,sizeof chosen);
   return EFLMAIL_STORE_OK;
}
int eflmail_store_batch_commit(Eflmail_Store *s, uint32_t last_uid, const char *cursor, int complete)
{
   if (!owned(s)) return EFLMAIL_STORE_THREAD;
   if (!s->in_batch) return EFLMAIL_STORE_INVALID;
   if (cancelled(s)) return abort_error(s,EFLMAIL_STORE_CANCELLED);
   if (!text_valid(cursor,256,1) || (complete != 0 && complete != 1)) return abort_error(s,EFLMAIL_STORE_INVALID);
   sqlite3_stmt *st = NULL;
   if (s->batch_revision && complete) {
      int rc=sqlite3_prepare_v2(s->db,"DELETE FROM memberships WHERE account_id=? AND mailbox_id=? AND uidvalidity=? AND generation=? AND scan_revision<>?",-1,&st,NULL);
      if (rc==SQLITE_OK) { bind_scope(st,1,&s->batch_scope); sqlite3_bind_int64(st,5,(sqlite3_int64)s->batch_revision); rc=sqlite3_step(st); }
      int result=sql_result(rc); sqlite3_finalize(st); st=NULL;
      if (result) return abort_error(s,result);
   }
   int rc = sqlite3_prepare_v2(s->db,
      "UPDATE mailboxes SET last_uid=?,sync_cursor=?,headers_complete=? WHERE account_id=? AND id=? AND uidvalidity=? AND generation=?",-1,&st,NULL);
   if (rc == SQLITE_OK) {
      sqlite3_bind_int64(st,1,last_uid); sqlite3_bind_text(st,2,cursor,-1,SQLITE_TRANSIENT); sqlite3_bind_int(st,3,complete);
      bind_scope(st,4,&s->batch_scope); rc = sqlite3_step(st);
   }
   int result = sql_result(rc); sqlite3_finalize(st);
   if (result) return abort_error(s,result);
   if (!sqlite3_changes(s->db)) return abort_error(s,EFLMAIL_STORE_STALE);
   result=refresh_pins(s,s->batch_scope.account_id,s->batch_scope.mailbox_id);
   if (!result) result=retain_drafts(s,s->batch_scope.account_id);
   if (!result) result=evict_cache(s,s->batch_scope.account_id,s->cancelled);
   if (result) return abort_error(s,result);
   if (cancelled(s)) return abort_error(s,EFLMAIL_STORE_CANCELLED);
   result = execute(s,"COMMIT"); if (result) return abort_error(s,result);
   s->in_batch = 0; s->cancelled = NULL; s->batch_count = 0;
   return EFLMAIL_STORE_OK;
}
void eflmail_message_page_clear(Eflmail_Message_Page *page)
{
   for (size_t i=0;i<page->count;i++) {
      free(page->rows[i].provider_id); free(page->rows[i].subject);
      free(page->rows[i].sender); free(page->rows[i].date);
   }
   memset(page,0,sizeof *page);
}
static int messages_page(Eflmail_Store *s, const Eflmail_Store_Scope *scope,
   uint64_t revision,uint32_t before,int newer,size_t limit,Eflmail_Message_Page *out)
{
   if (!owned(s)) return EFLMAIL_STORE_THREAD;
   if (s->in_batch || !scope_valid(scope) || !out || !limit || limit>EFLMAIL_STORE_MESSAGE_PAGE) return EFLMAIL_STORE_INVALID;
   memset(out,0,sizeof *out);
   int result = execute(s,"BEGIN"); if (result) return result;
   result = current_scope(s,scope); if (result) goto done;
   if (revision) {
      Eflmail_Mailbox_State state={0}; result=state_get(s,scope->account_id,scope->mailbox_id,&state);
      if (!result && state.scan_revision!=revision) result=EFLMAIL_STORE_STALE;
      if (result) goto done;
   }
   sqlite3_stmt *st = NULL;
   char sql[1536];
   snprintf(sql,sizeof sql,"SELECT b.uid,b.flags,m.id,m.provider_id,m.subject,m.sender,m.date,m.bytes,"
      "EXISTS(SELECT 1 FROM bodies c WHERE c.account_id=m.account_id AND c.message_id=m.id),"
      "EXISTS(SELECT 1 FROM body_protection p WHERE p.account_id=m.account_id AND p.message_id=m.id),"
      "EXISTS(SELECT 1 FROM body_errors e WHERE e.account_id=m.account_id AND e.message_id=m.id) FROM memberships b "
      "JOIN messages m ON m.account_id=b.account_id AND m.id=b.message_id "
      "WHERE b.account_id=? AND b.mailbox_id=? AND b.uidvalidity=? AND b.generation=? AND b.uid%s? "
      "AND (?=0 OR b.scan_revision=?) ORDER BY b.uid %s LIMIT ?",newer ? ">" : "<",newer ? "ASC" : "DESC");
   int rc=sqlite3_prepare_v2(s->db,sql,-1,&st,NULL);
   if (rc == SQLITE_OK) {
      bind_scope(st,1,scope); sqlite3_bind_int64(st,5,newer ? before : before ? before : (sqlite3_int64)UINT32_MAX+1);
      sqlite3_bind_int64(st,6,(sqlite3_int64)revision); sqlite3_bind_int64(st,7,(sqlite3_int64)revision);
      sqlite3_bind_int(st,8,(int)limit);
      while ((rc = sqlite3_step(st)) == SQLITE_ROW) {
         Eflmail_Stored_Message *m = &out->rows[out->count++];
         const char *id = (const char *)sqlite3_column_text(st,2), *provider = (const char *)sqlite3_column_text(st,3);
         const char *subject = (const char *)sqlite3_column_text(st,4), *sender = (const char *)sqlite3_column_text(st,5), *date = (const char *)sqlite3_column_text(st,6);
         if (!id_valid(id) || !provider_valid(provider) || !subject || !sender || !date) { result = EFLMAIL_STORE_SCHEMA; break; }
         m->body_cached=sqlite3_column_int(st,8); m->body_pinned=sqlite3_column_int(st,9); m->body_blocked=sqlite3_column_int(st,10);
         m->uid = (uint32_t)sqlite3_column_int64(st,0); m->flags = (uint32_t)sqlite3_column_int64(st,1);
         memcpy(m->id,id,EFLMAIL_STORE_ID_SIZE); m->provider_id = provider ? strdup(provider) : NULL;
         m->subject = strdup(subject); m->sender = strdup(sender); m->date = strdup(date); m->size = (uint64_t)sqlite3_column_int64(st,7);
         if (!m->subject || !m->sender || !m->date || (provider && !m->provider_id)) { result = EFLMAIL_STORE_ERROR; break; }
      }
   }
   if (!result && rc != SQLITE_DONE) result = sql_result(rc);
   sqlite3_finalize(st);
   if (!result && newer) for (size_t i=0;i<out->count/2;i++) {
      Eflmail_Stored_Message temp=out->rows[i]; out->rows[i]=out->rows[out->count-1-i]; out->rows[out->count-1-i]=temp;
   }
done:
   if (!result) result = execute(s,"COMMIT");
   if (result) { execute(s,"ROLLBACK"); eflmail_message_page_clear(out); }
   return result;
}

int eflmail_store_google_account(Eflmail_Store *s,const char *email,const char *subject,char id[EFLMAIL_STORE_ID_SIZE])
{
   if (!owned(s)) return EFLMAIL_STORE_THREAD;
   if (s->in_batch || !id || !text_valid(email,254,0) || (subject && !text_valid(subject,255,0))) return EFLMAIL_STORE_INVALID;
   id[0]=0;
   int result=execute(s,"BEGIN IMMEDIATE"); if (result) return result;
   sqlite3_stmt *st=NULL;
   int rc=sqlite3_prepare_v2(s->db,"SELECT a.id,g.subject FROM accounts a LEFT JOIN google_identities g ON g.account_id=a.id "
      "WHERE a.provider=1 AND a.username=? COLLATE NOCASE",-1,&st,NULL);
   if (rc==SQLITE_OK) { sqlite3_bind_text(st,1,email,-1,SQLITE_TRANSIENT); rc=sqlite3_step(st); }
   if (rc==SQLITE_ROW) {
      const char *found=(const char *)sqlite3_column_text(st,0), *stable=(const char *)sqlite3_column_text(st,1);
      if (!id_valid(found) || !stable || (subject && strcmp(subject,stable))) result=EFLMAIL_STORE_INVALID;
      else memcpy(id,found,EFLMAIL_STORE_ID_SIZE);
      if (sqlite3_step(st)!=SQLITE_DONE) result=EFLMAIL_STORE_INVALID;
   } else if (rc==SQLITE_DONE) result=EFLMAIL_STORE_NOT_FOUND;
   else result=sql_result(rc);
   sqlite3_finalize(st); st=NULL;
   if (result==EFLMAIL_STORE_NOT_FOUND && subject) {
      Eflmail_Stored_Account account={.label=(char *)email,.username=(char *)email,.provider=EFLMAIL_PROVIDER_GMAIL,
         .imap_host="imap.gmail.com",.imap_port=993,.imap_tls=1,.smtp_host="smtp.gmail.com",.smtp_port=465,.smtp_tls=1};
      result=eflmail_store_account_add(s,&account,id);
      if (!result) {
         rc=sqlite3_prepare_v2(s->db,"INSERT INTO google_identities VALUES(?,?)",-1,&st,NULL);
         if (rc==SQLITE_OK) { sqlite3_bind_text(st,1,id,-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,2,subject,-1,SQLITE_TRANSIENT); rc=sqlite3_step(st); }
         result=sql_result(rc); sqlite3_finalize(st);
      }
   }
   if (!result) result=execute(s,"COMMIT");
   if (result) { execute(s,"ROLLBACK"); id[0]=0; }
   return result;
}

int eflmail_store_messages_page(Eflmail_Store *s,const Eflmail_Store_Scope *scope,uint32_t before,size_t limit,Eflmail_Message_Page *out)
{ return messages_page(s,scope,0,before,0,limit,out); }
int eflmail_store_history_page(Eflmail_Store *s,const Eflmail_Store_Scope *scope,uint64_t rev,uint32_t cursor,int newer,size_t limit,Eflmail_Message_Page *out)
{
   if (!rev || rev>INT64_MAX || (newer!=0 && newer!=1)) return EFLMAIL_STORE_INVALID;
   return messages_page(s,scope,rev,cursor,newer,limit,out);
}
int eflmail_store_history_start(Eflmail_Store *s,const Eflmail_Store_Scope *scope,uint64_t *revision)
{
   if (!owned(s)) return EFLMAIL_STORE_THREAD;
   if (s->in_batch || !scope_valid(scope) || !revision) return EFLMAIL_STORE_INVALID;
   int result=execute(s,"BEGIN IMMEDIATE"); if (result) return result;
   result=current_scope(s,scope);
   Eflmail_Mailbox_State state={0};
   if (!result) result=state_get(s,scope->account_id,scope->mailbox_id,&state);
   if (!result && state.scan_revision>=INT64_MAX) result=EFLMAIL_STORE_INVALID;
   if (!result) {
      sqlite3_stmt *st=NULL; int rc=sqlite3_prepare_v2(s->db,"UPDATE mailboxes SET scan_revision=scan_revision+1,last_uid=0,headers_complete=0,sync_cursor='' WHERE account_id=? AND id=?",-1,&st,NULL);
      if (rc==SQLITE_OK) { sqlite3_bind_text(st,1,scope->account_id,-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,2,scope->mailbox_id,-1,SQLITE_TRANSIENT); rc=sqlite3_step(st); }
      result=sql_result(rc); sqlite3_finalize(st);
   }
   if (!result) result=execute(s,"COMMIT");
   if (result) execute(s,"ROLLBACK"); else *revision=state.scan_revision+1;
   return result;
}
int eflmail_store_history_batch(Eflmail_Store *s,const Eflmail_Store_Scope *scope,uint64_t revision,const atomic_bool *cancel)
{
   if (!revision || revision>INT64_MAX) return EFLMAIL_STORE_INVALID;
   int result=eflmail_store_batch_begin(s,scope,cancel); if (result) return result;
   Eflmail_Mailbox_State state={0}; result=state_get(s,scope->account_id,scope->mailbox_id,&state);
   if (!result && state.scan_revision!=revision) result=EFLMAIL_STORE_STALE;
   if (result) return abort_error(s,result);
   s->batch_revision=revision; return 0;
}

int eflmail_store_imap_account(Eflmail_Store *s,const char *key,const Eflmail_Stored_Account *account,char id[EFLMAIL_STORE_ID_SIZE])
{
   if (!owned(s)) return EFLMAIL_STORE_THREAD;
   if (s->in_batch || !key || strlen(key)!=64 || strspn(key,"0123456789abcdef")!=64 || !account ||
       account->provider!=EFLMAIL_PROVIDER_IMAP || !account->username || !account->imap_host || !id) return EFLMAIL_STORE_INVALID;
   id[0]=0; int result=execute(s,"BEGIN IMMEDIATE"); if (result) return result;
   sqlite3_stmt *st=NULL; int rc=sqlite3_prepare_v2(s->db,"SELECT account_id FROM imap_profiles WHERE profile_key=?",-1,&st,NULL);
   if (rc==SQLITE_OK) { sqlite3_bind_text(st,1,key,-1,SQLITE_TRANSIENT); rc=sqlite3_step(st); }
   if (rc==SQLITE_ROW) {
      const char *found=(const char *)sqlite3_column_text(st,0);
      if (!id_valid(found)) result=EFLMAIL_STORE_SCHEMA; else memcpy(id,found,EFLMAIL_STORE_ID_SIZE);
      sqlite3_finalize(st); st=NULL;
      Eflmail_Stored_Account saved={0}; if (!result) result=eflmail_store_account_get(s,id,&saved);
      if (!result && (strcmp(saved.username,account->username) || strcasecmp(saved.imap_host,account->imap_host) ||
          saved.imap_port!=account->imap_port || saved.imap_tls!=account->imap_tls)) result=EFLMAIL_STORE_INVALID;
      eflmail_stored_account_clear(&saved);
   } else if (rc==SQLITE_DONE) {
      sqlite3_finalize(st); st=NULL;
      result=eflmail_store_account_add(s,account,id);
      if (!result) {
         rc=sqlite3_prepare_v2(s->db,"INSERT INTO imap_profiles VALUES(?,?)",-1,&st,NULL);
         if (rc==SQLITE_OK) { sqlite3_bind_text(st,1,key,-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,2,id,-1,SQLITE_TRANSIENT); rc=sqlite3_step(st); }
         result=sql_result(rc);
      }
   } else result=sql_result(rc);
   sqlite3_finalize(st);
   if (!result) result=execute(s,"COMMIT");
   if (result) { execute(s,"ROLLBACK"); id[0]=0; }
   return result;
}

/* Cache operations below are synchronous worker-side transactions. */
static int cache_end(Eflmail_Store *s,int result,const atomic_bool *cancel)
{
   if (!result && cancel && atomic_load(cancel)) result=EFLMAIL_STORE_CANCELLED;
   if (!result) result=execute(s,"COMMIT");
   if (result) execute(s,"ROLLBACK");
   return result;
}
static int cache_begin(Eflmail_Store *s,const atomic_bool *cancel)
{
   if (!owned(s)) return EFLMAIL_STORE_THREAD;
   if (s->in_batch) return EFLMAIL_STORE_INVALID;
   if (cancel && atomic_load(cancel)) return EFLMAIL_STORE_CANCELLED;
   return execute(s,"BEGIN IMMEDIATE");
}
static int account_exists(Eflmail_Store *s,const char *account)
{
   Eflmail_Stored_Account out={0}; int rc=eflmail_store_account_get(s,account,&out); eflmail_stored_account_clear(&out); return rc;
}
static int resolve_message(Eflmail_Store *s,const Eflmail_Store_Scope *scope,uint32_t uid,char id[33],uint64_t *bytes)
{
   if (!scope_valid(scope) || !uid) return EFLMAIL_STORE_INVALID;
   int result=current_scope(s,scope); if (result) return result;
   sqlite3_stmt *st=NULL; int rc=sqlite3_prepare_v2(s->db,
      "SELECT b.message_id,m.bytes FROM memberships b JOIN messages m ON m.account_id=b.account_id AND m.id=b.message_id "
      "WHERE b.account_id=? AND b.mailbox_id=? AND b.uidvalidity=? AND b.generation=? AND b.uid=?",-1,&st,NULL);
   if (rc==SQLITE_OK) { bind_scope(st,1,scope); sqlite3_bind_int64(st,5,uid); rc=sqlite3_step(st); }
   if (rc==SQLITE_ROW && id_valid((const char *)sqlite3_column_text(st,0))) {
      memcpy(id,sqlite3_column_text(st,0),33); if (bytes) *bytes=(uint64_t)sqlite3_column_int64(st,1); result=0;
   } else result=rc==SQLITE_DONE ? EFLMAIL_STORE_NOT_FOUND : rc==SQLITE_ROW ? EFLMAIL_STORE_SCHEMA : sql_result(rc);
   sqlite3_finalize(st); return result;
}
static int effective_policy(Eflmail_Store *s,const char *account,const char *mailbox,Eflmail_Offline_Policy *policy)
{
   *policy=(Eflmail_Offline_Policy){EFLMAIL_OFFLINE_DEMAND,1000};
   sqlite3_stmt *st=NULL; int rc=sqlite3_prepare_v2(s->db,
      "SELECT mode,recent FROM offline_policies WHERE account_id=? AND mailbox_id IN('',?) ORDER BY length(mailbox_id) DESC LIMIT 1",-1,&st,NULL);
   if (rc==SQLITE_OK) { sqlite3_bind_text(st,1,account,-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,2,mailbox,-1,SQLITE_TRANSIENT); rc=sqlite3_step(st); }
   if (rc==SQLITE_ROW) { policy->mode=sqlite3_column_int(st,0); policy->recent=(unsigned)sqlite3_column_int(st,1); }
   int result=(rc==SQLITE_ROW || rc==SQLITE_DONE) ? 0 : sql_result(rc); sqlite3_finalize(st); return result;
}
static int refresh_folder_pins(Eflmail_Store *s,const char *account,const char *mailbox)
{
   Eflmail_Offline_Policy policy; int result=effective_policy(s,account,mailbox,&policy); if (result) return result;
   sqlite3_stmt *st=NULL; int rc;
   if (policy.mode!=EFLMAIL_OFFLINE_ALL) {
      rc=sqlite3_prepare_v2(s->db,"DELETE FROM body_pins WHERE account_id=? AND mailbox_id=? AND kind=1",-1,&st,NULL);
      if (rc==SQLITE_OK) { sqlite3_bind_text(st,1,account,-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,2,mailbox,-1,SQLITE_TRANSIENT); rc=sqlite3_step(st); }
      result=sql_result(rc); sqlite3_finalize(st); if (result) return result;
   }
   if (policy.mode==EFLMAIL_OFFLINE_DEMAND) return 0;
   rc=sqlite3_prepare_v2(s->db,
      "INSERT OR IGNORE INTO body_pins(account_id,mailbox_id,message_id,kind) "
      "SELECT account_id,mailbox_id,message_id,1 FROM memberships WHERE account_id=? AND mailbox_id=? ORDER BY uid DESC LIMIT ?",-1,&st,NULL);
   if (rc==SQLITE_OK) {
      sqlite3_bind_text(st,1,account,-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,2,mailbox,-1,SQLITE_TRANSIENT);
      sqlite3_bind_int64(st,3,policy.mode==EFLMAIL_OFFLINE_ALL ? (sqlite3_int64)-1 : (sqlite3_int64)policy.recent); rc=sqlite3_step(st);
   }
   result=sql_result(rc); sqlite3_finalize(st); return result;
}
static int refresh_pins(Eflmail_Store *s,const char *account,const char *mailbox)
{
   if (mailbox) return refresh_folder_pins(s,account,mailbox);
   sqlite3_stmt *st=NULL; int rc=sqlite3_prepare_v2(s->db,"SELECT id FROM mailboxes WHERE account_id=? ORDER BY id",-1,&st,NULL),result=0;
   if (rc==SQLITE_OK) {
      sqlite3_bind_text(st,1,account,-1,SQLITE_TRANSIENT);
      while ((rc=sqlite3_step(st))==SQLITE_ROW) {
         char id[33]; memcpy(id,sqlite3_column_text(st,0),33); result=refresh_folder_pins(s,account,id); if (result) break;
      }
   }
   if (!result && rc!=SQLITE_DONE) result=sql_result(rc);
   sqlite3_finalize(st); return result;
}
static int budget_get(Eflmail_Store *s,const char *account,uint64_t *budget)
{
   *budget=EFLMAIL_CACHE_DEFAULT_BUDGET;
   sqlite3_stmt *st=NULL; int rc=sqlite3_prepare_v2(s->db,"SELECT budget FROM cache_settings WHERE account_id=?",-1,&st,NULL);
   if (rc==SQLITE_OK) { sqlite3_bind_text(st,1,account,-1,SQLITE_TRANSIENT); rc=sqlite3_step(st); }
   if (rc==SQLITE_ROW) *budget=(uint64_t)sqlite3_column_int64(st,0);
   int result=(rc==SQLITE_DONE || rc==SQLITE_ROW) ? 0 : sql_result(rc); sqlite3_finalize(st); return result;
}
static int evict_cache(Eflmail_Store *s,const char *account,const atomic_bool *cancel)
{
   uint64_t budget=0,used=0; int result=budget_get(s,account,&budget); if (result) return result;
   sqlite3_stmt *st=NULL; int rc=sqlite3_prepare_v2(s->db,
      "SELECT coalesce(sum(length(raw)),0) FROM bodies b WHERE account_id=? AND NOT EXISTS(SELECT 1 FROM body_protection p WHERE p.account_id=b.account_id AND p.message_id=b.message_id)",-1,&st,NULL);
   if (rc==SQLITE_OK) { sqlite3_bind_text(st,1,account,-1,SQLITE_TRANSIENT); rc=sqlite3_step(st); }
   if (rc==SQLITE_ROW) used=(uint64_t)sqlite3_column_int64(st,0);
   result=rc==SQLITE_ROW ? 0 : sql_result(rc); sqlite3_finalize(st); if (result) return result;
   while (used>budget) {
      if (cancel && atomic_load(cancel)) return EFLMAIL_STORE_CANCELLED;
      char id[33]; uint64_t bytes=0;
      rc=sqlite3_prepare_v2(s->db,"SELECT message_id,length(raw) FROM bodies b WHERE account_id=? "
         "AND NOT EXISTS(SELECT 1 FROM body_protection p WHERE p.account_id=b.account_id AND p.message_id=b.message_id) ORDER BY touched,message_id LIMIT 1",-1,&st,NULL);
      if (rc==SQLITE_OK) { sqlite3_bind_text(st,1,account,-1,SQLITE_TRANSIENT); rc=sqlite3_step(st); }
      if (rc==SQLITE_ROW) { memcpy(id,sqlite3_column_text(st,0),33); bytes=(uint64_t)sqlite3_column_int64(st,1); }
      result=rc==SQLITE_ROW ? 0 : rc==SQLITE_DONE ? EFLMAIL_STORE_QUOTA : sql_result(rc);
      sqlite3_finalize(st); if (result) return result;
      rc=sqlite3_prepare_v2(s->db,"DELETE FROM bodies WHERE account_id=? AND message_id=?",-1,&st,NULL);
      if (rc==SQLITE_OK) { sqlite3_bind_text(st,1,account,-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,2,id,-1,SQLITE_TRANSIENT); rc=sqlite3_step(st); }
      result=sql_result(rc); sqlite3_finalize(st); if (result) return result;
      used-=bytes;
   }
   return 0;
}
int eflmail_store_policy_set(Eflmail_Store *s,const char *account,const char *folder,Eflmail_Offline_Policy policy,const atomic_bool *cancel)
{
   if (!id_valid(account) || (folder && !id_valid(folder)) || policy.mode<EFLMAIL_OFFLINE_INHERIT || policy.mode>EFLMAIL_OFFLINE_ALL ||
       (!folder && policy.mode==EFLMAIL_OFFLINE_INHERIT) || policy.recent<1 || policy.recent>1000000) return EFLMAIL_STORE_INVALID;
   int result=cache_begin(s,cancel); if (result) return result;
   result=account_exists(s,account);
   if (!result && folder) { Eflmail_Mailbox_State state={0}; result=state_get(s,account,folder,&state); }
   sqlite3_stmt *st=NULL; int rc;
   if (!result) {
      rc=sqlite3_prepare_v2(s->db,"DELETE FROM body_pins WHERE account_id=? AND kind=1 AND ((?<>'' AND mailbox_id=?) OR (?='' AND NOT EXISTS(SELECT 1 FROM offline_policies f WHERE f.account_id=body_pins.account_id AND f.mailbox_id=body_pins.mailbox_id AND f.mailbox_id<>'')))",-1,&st,NULL);
      if (rc==SQLITE_OK) { sqlite3_bind_text(st,1,account,-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,2,folder ? folder : "",-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,3,folder ? folder : "",-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,4,folder ? folder : "",-1,SQLITE_TRANSIENT); rc=sqlite3_step(st); }
      result=sql_result(rc); sqlite3_finalize(st); st=NULL;
   }
   if (!result) {
      const char *sql=policy.mode==EFLMAIL_OFFLINE_INHERIT ? "DELETE FROM offline_policies WHERE account_id=? AND mailbox_id=?" :
         "INSERT INTO offline_policies VALUES(?,?,?,?) ON CONFLICT(account_id,mailbox_id) DO UPDATE SET mode=excluded.mode,recent=excluded.recent";
      rc=sqlite3_prepare_v2(s->db,sql,-1,&st,NULL);
      if (rc==SQLITE_OK) {
         sqlite3_bind_text(st,1,account,-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,2,folder ? folder : "",-1,SQLITE_TRANSIENT);
         if (policy.mode!=EFLMAIL_OFFLINE_INHERIT) { sqlite3_bind_int(st,3,policy.mode); sqlite3_bind_int(st,4,(int)policy.recent); }
         rc=sqlite3_step(st);
      }
      result=sql_result(rc); sqlite3_finalize(st);
   }
   if (!result) result=refresh_pins(s,account,folder);
   if (!result) result=evict_cache(s,account,cancel);
   return cache_end(s,result,cancel);
}
int eflmail_store_cache_budget(Eflmail_Store *s,const char *account,uint64_t bytes,const atomic_bool *cancel)
{
   if (!id_valid(account) || bytes>INT64_MAX) return EFLMAIL_STORE_INVALID;
   int result=cache_begin(s,cancel); if (result) return result;
   sqlite3_stmt *st=NULL; int rc=sqlite3_prepare_v2(s->db,"INSERT INTO cache_settings VALUES(?,?) ON CONFLICT(account_id) DO UPDATE SET budget=excluded.budget",-1,&st,NULL);
   if (rc==SQLITE_OK) { sqlite3_bind_text(st,1,account,-1,SQLITE_TRANSIENT); sqlite3_bind_int64(st,2,(sqlite3_int64)bytes); rc=sqlite3_step(st); }
   result=sql_result(rc); sqlite3_finalize(st);
   if (!result) result=evict_cache(s,account,cancel);
   return cache_end(s,result,cancel);
}
static int seen_mirror(Eflmail_Store *s,const Eflmail_Store_Scope *scope,uint32_t uid,int seen,const uint64_t *revision,const atomic_bool *cancel)
{
   if (seen!=0 && seen!=1) return EFLMAIL_STORE_INVALID;
   int result=cache_begin(s,cancel); if (result) return result;
   char id[33]; result=resolve_message(s,scope,uid,id,NULL);
   if (!result && revision) {
      Eflmail_Mailbox_State state={0};result=state_get(s,scope->account_id,scope->mailbox_id,&state);
      if (!result && state.scan_revision!=*revision) result=EFLMAIL_STORE_STALE;
   }
   if (!result) {
      sqlite3_stmt *st=NULL; int rc=sqlite3_prepare_v2(s->db,
         "UPDATE memberships SET flags=(flags & ~1) | ? WHERE account_id=? AND message_id=?",-1,&st,NULL);
      if (rc==SQLITE_OK) {
         sqlite3_bind_int(st,1,seen); sqlite3_bind_text(st,2,scope->account_id,-1,SQLITE_TRANSIENT);
         sqlite3_bind_text(st,3,id,-1,SQLITE_TRANSIENT); rc=sqlite3_step(st);
      }
      result=sql_result(rc); sqlite3_finalize(st);
   }
   return cache_end(s,result,cancel);
}
int eflmail_store_seen_set(Eflmail_Store *s,const Eflmail_Store_Scope *scope,uint32_t uid,int seen,const atomic_bool *cancel)
{ return seen_mirror(s,scope,uid,seen,NULL,cancel); }
int eflmail_store_seen_observe(Eflmail_Store *s,const Eflmail_Store_Scope *scope,uint64_t revision,uint32_t uid,int seen,const atomic_bool *cancel)
{ return seen_mirror(s,scope,uid,seen,&revision,cancel); }
int eflmail_store_body_pin(Eflmail_Store *s,const Eflmail_Store_Scope *scope,uint32_t uid,int pin,const atomic_bool *cancel)
{
   if (pin!=0 && pin!=1) return EFLMAIL_STORE_INVALID;
   int result=cache_begin(s,cancel); if (result) return result;
   char id[33]; result=resolve_message(s,scope,uid,id,NULL);
   if (!result) {
      sqlite3_stmt *st=NULL; int rc=sqlite3_prepare_v2(s->db,pin ? "INSERT OR IGNORE INTO body_pins VALUES(?,'',?,0)" :
         "DELETE FROM body_pins WHERE account_id=? AND message_id=? AND kind=0",-1,&st,NULL);
      if (rc==SQLITE_OK) { sqlite3_bind_text(st,1,scope->account_id,-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,2,id,-1,SQLITE_TRANSIENT); rc=sqlite3_step(st); }
      result=sql_result(rc); sqlite3_finalize(st);
   }
   if (!result) result=evict_cache(s,scope->account_id,cancel);
   return cache_end(s,result,cancel);
}
int eflmail_store_body_put(Eflmail_Store *s,const Eflmail_Store_Scope *scope,uint32_t uid,const void *raw,size_t length,const atomic_bool *cancel)
{
   if (!raw || !length || length>EFLMAIL_CACHE_BODY_MAX) return EFLMAIL_STORE_INVALID;
   int result=cache_begin(s,cancel); if (result) return result;
   char id[33]; uint64_t expected=0; result=resolve_message(s,scope,uid,id,&expected);
   if (!result && expected && expected!=length) result=EFLMAIL_STORE_INVALID;
   if (!result) {
      sqlite3_stmt *st=NULL; int rc=sqlite3_prepare_v2(s->db,
         "INSERT INTO bodies VALUES(?,?,?,(SELECT coalesce(max(touched),0)+1 FROM bodies WHERE account_id=?)) "
         "ON CONFLICT(account_id,message_id) DO UPDATE SET raw=excluded.raw,touched=excluded.touched",-1,&st,NULL);
      if (rc==SQLITE_OK) {
         sqlite3_bind_text(st,1,scope->account_id,-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,2,id,-1,SQLITE_TRANSIENT);
         sqlite3_bind_blob(st,3,raw,(int)length,SQLITE_TRANSIENT); sqlite3_bind_text(st,4,scope->account_id,-1,SQLITE_TRANSIENT); rc=sqlite3_step(st);
      }
      result=sql_result(rc); sqlite3_finalize(st); st=NULL;
      if (!result) {
         rc=sqlite3_prepare_v2(s->db,"DELETE FROM body_errors WHERE account_id=? AND message_id=?",-1,&st,NULL);
         if (rc==SQLITE_OK) { sqlite3_bind_text(st,1,scope->account_id,-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,2,id,-1,SQLITE_TRANSIENT); rc=sqlite3_step(st); }
         result=sql_result(rc); sqlite3_finalize(st);
      }
   }
   if (!result) result=retain_drafts(s,scope->account_id);
   if (!result) result=evict_cache(s,scope->account_id,cancel);
   /* The new unpinned item may itself exceed the quota; report that explicitly. */
   if (!result) {
      sqlite3_stmt *st=NULL; int rc=sqlite3_prepare_v2(s->db,"SELECT 1 FROM bodies WHERE account_id=? AND message_id=?",-1,&st,NULL);
      if (rc==SQLITE_OK) { sqlite3_bind_text(st,1,scope->account_id,-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,2,id,-1,SQLITE_TRANSIENT); rc=sqlite3_step(st); }
      result=rc==SQLITE_ROW ? 0 : rc==SQLITE_DONE ? EFLMAIL_STORE_QUOTA : sql_result(rc); sqlite3_finalize(st);
   }
   return cache_end(s,result,cancel);
}
int eflmail_store_body_get(Eflmail_Store *s,const Eflmail_Store_Scope *scope,uint32_t uid,void **raw,size_t *length)
{
   if (!raw || !length) return EFLMAIL_STORE_INVALID;
   *raw=NULL; *length=0;
   int result=cache_begin(s,NULL); if (result) return result;
   char id[33]; result=resolve_message(s,scope,uid,id,NULL); sqlite3_stmt *st=NULL;
   if (!result) {
      int rc=sqlite3_prepare_v2(s->db,"SELECT raw FROM bodies WHERE account_id=? AND message_id=?",-1,&st,NULL);
      if (rc==SQLITE_OK) { sqlite3_bind_text(st,1,scope->account_id,-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,2,id,-1,SQLITE_TRANSIENT); rc=sqlite3_step(st); }
      if (rc==SQLITE_ROW) {
         int n=sqlite3_column_bytes(st,0); *raw=malloc((size_t)n+1);
         if (!*raw) result=EFLMAIL_STORE_ERROR; else { memcpy(*raw,sqlite3_column_blob(st,0),(size_t)n); ((char *)*raw)[n]=0; *length=(size_t)n; }
      } else result=rc==SQLITE_DONE ? EFLMAIL_STORE_NOT_FOUND : sql_result(rc);
      sqlite3_finalize(st); st=NULL;
   }
   if (!result) {
      int rc=sqlite3_prepare_v2(s->db,"UPDATE bodies SET touched=(SELECT max(touched)+1 FROM bodies WHERE account_id=?) WHERE account_id=? AND message_id=?",-1,&st,NULL);
      if (rc==SQLITE_OK) { sqlite3_bind_text(st,1,scope->account_id,-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,2,scope->account_id,-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,3,id,-1,SQLITE_TRANSIENT); rc=sqlite3_step(st); }
      result=sql_result(rc); sqlite3_finalize(st);
   }
   result=cache_end(s,result,NULL); if (result) { free(*raw); *raw=NULL; *length=0; } return result;
}
int eflmail_store_body_error(Eflmail_Store *s,const Eflmail_Store_Scope *scope,uint32_t uid,const char *error)
{
   if (!text_valid(error,512,0)) return EFLMAIL_STORE_INVALID;
   int result=cache_begin(s,NULL); if (result) return result;
   char id[33]; result=resolve_message(s,scope,uid,id,NULL);
   if (!result) {
      sqlite3_stmt *st=NULL; int rc=sqlite3_prepare_v2(s->db,"INSERT INTO body_errors VALUES(?,?,?) ON CONFLICT(account_id,message_id) DO UPDATE SET error=excluded.error",-1,&st,NULL);
      if (rc==SQLITE_OK) { sqlite3_bind_text(st,1,scope->account_id,-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,2,id,-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,3,error,-1,SQLITE_TRANSIENT); rc=sqlite3_step(st); }
      result=sql_result(rc); sqlite3_finalize(st);
   }
   return cache_end(s,result,NULL);
}
int eflmail_store_body_retry(Eflmail_Store *s,const Eflmail_Store_Scope *scope)
{
   int result=cache_begin(s,NULL); if (result) return result;
   result=scope_valid(scope) ? current_scope(s,scope) : EFLMAIL_STORE_INVALID;
   if (!result) {
      sqlite3_stmt *st=NULL; int rc=sqlite3_prepare_v2(s->db,"DELETE FROM body_errors WHERE account_id=? AND message_id IN(SELECT message_id FROM memberships WHERE account_id=? AND mailbox_id=? AND uidvalidity=? AND generation=?)",-1,&st,NULL);
      if (rc==SQLITE_OK) { sqlite3_bind_text(st,1,scope->account_id,-1,SQLITE_TRANSIENT); bind_scope(st,2,scope); rc=sqlite3_step(st); }
      result=sql_result(rc); sqlite3_finalize(st);
   }
   return cache_end(s,result,NULL);
}
int eflmail_store_cache_stats(Eflmail_Store *s,const Eflmail_Store_Scope *scope,Eflmail_Cache_Stats *out)
{
   if (!owned(s)) return EFLMAIL_STORE_THREAD;
   if (!out || !scope_valid(scope) || s->in_batch) return EFLMAIL_STORE_INVALID;
   memset(out,0,sizeof *out); int result=execute(s,"BEGIN"); if (result) return result;
   result=current_scope(s,scope);
   if (!result) result=budget_get(s,scope->account_id,&out->budget);
   if (!result) result=effective_policy(s,scope->account_id,scope->mailbox_id,&out->policy);
   if (!result) result=effective_policy(s,scope->account_id,"",&out->account_policy);
   sqlite3_stmt *st=NULL;
   if (!result) {
      int rc=sqlite3_prepare_v2(s->db,
         "SELECT count(*),coalesce(sum(hi=0),0),coalesce(sum(lo<>hi),0),coalesce(sum(confirmed=0),0) FROM ("
         "SELECT b.message_id,min(b.flags & 1) lo,max(b.flags & 1) hi,max(b.scan_revision=m.scan_revision) confirmed FROM memberships b "
         "JOIN mailboxes m ON m.account_id=b.account_id AND m.id=b.mailbox_id "
         "AND m.uidvalidity=b.uidvalidity AND m.generation=b.generation "
         "WHERE b.account_id=? GROUP BY b.message_id)",-1,&st,NULL);
      if (rc==SQLITE_OK) { sqlite3_bind_text(st,1,scope->account_id,-1,SQLITE_TRANSIENT); rc=sqlite3_step(st); }
      if (rc==SQLITE_ROW) {
         out->account_headers=(uint64_t)sqlite3_column_int64(st,0);
         out->account_unread=(uint64_t)sqlite3_column_int64(st,1);
         out->account_flag_conflicts=(uint64_t)sqlite3_column_int64(st,2);
         out->account_unconfirmed_headers=(uint64_t)sqlite3_column_int64(st,3);
      } else result=sql_result(rc);
      sqlite3_finalize(st); st=NULL;
   }
   if (!result) {
      int rc=sqlite3_prepare_v2(s->db,"SELECT count(*),coalesce(sum(headers_complete=0),0) FROM mailboxes WHERE account_id=?",-1,&st,NULL);
      if (rc==SQLITE_OK) { sqlite3_bind_text(st,1,scope->account_id,-1,SQLITE_TRANSIENT);rc=sqlite3_step(st); }
      if (rc==SQLITE_ROW) { out->account_mailboxes=(uint64_t)sqlite3_column_int64(st,0);out->account_incomplete_mailboxes=(uint64_t)sqlite3_column_int64(st,1); }
      else result=sql_result(rc);
      sqlite3_finalize(st);st=NULL;
   }
   if (!result) {
      int rc=sqlite3_prepare_v2(s->db,
         "SELECT coalesce(sum(CASE WHEN category=0 THEN bytes ELSE 0 END),0),"
         "coalesce(sum(CASE WHEN category=1 THEN bytes ELSE 0 END),0),"
         "coalesce(sum(CASE WHEN category=2 THEN bytes ELSE 0 END),0),coalesce(sum(category=2),0) FROM ("
         "SELECT length(raw) bytes,CASE WHEN EXISTS(SELECT 1 FROM draft_bodies d WHERE d.account_id=b.account_id AND d.message_id=b.message_id) THEN 2 "
         "WHEN EXISTS(SELECT 1 FROM body_pins p WHERE p.account_id=b.account_id AND p.message_id=b.message_id) THEN 1 ELSE 0 END category FROM bodies b WHERE account_id=?)",-1,&st,NULL);
      if (rc==SQLITE_OK) { sqlite3_bind_text(st,1,scope->account_id,-1,SQLITE_TRANSIENT); rc=sqlite3_step(st); }
      if (rc==SQLITE_ROW) {
         out->evictable_bytes=(uint64_t)sqlite3_column_int64(st,0); out->pinned_bytes=(uint64_t)sqlite3_column_int64(st,1);
         out->draft_bytes=(uint64_t)sqlite3_column_int64(st,2); out->draft_count=(uint64_t)sqlite3_column_int64(st,3);
      } else result=sql_result(rc);
      sqlite3_finalize(st); st=NULL;
   }
   if (!result) {
      int rc=sqlite3_prepare_v2(s->db,
         "SELECT coalesce(sum(CASE WHEN kind=0 THEN length(raw) ELSE 0 END),0),"
         "coalesce(sum(CASE WHEN kind=1 THEN length(raw) ELSE 0 END),0),coalesce(sum(kind=0),0),coalesce(sum(kind=1),0) "
         "FROM local_payloads WHERE account_id=?",-1,&st,NULL);
      if (rc==SQLITE_OK) { sqlite3_bind_text(st,1,scope->account_id,-1,SQLITE_TRANSIENT); rc=sqlite3_step(st); }
      if (rc==SQLITE_ROW) {
         out->draft_bytes+=(uint64_t)sqlite3_column_int64(st,0); out->local_only_bytes=(uint64_t)sqlite3_column_int64(st,1);
         out->draft_count+=(uint64_t)sqlite3_column_int64(st,2); out->local_only_count=(uint64_t)sqlite3_column_int64(st,3);
      } else result=sql_result(rc);
      sqlite3_finalize(st); st=NULL;
   }
   if (!result) {
      int rc=sqlite3_prepare_v2(s->db,
         "SELECT count(*),coalesce(sum(cached),0),coalesce(sum(wanted),0),coalesce(sum(wanted AND NOT cached AND NOT blocked),0),coalesce(sum(NOT cached AND blocked),0) FROM ("
         "SELECT EXISTS(SELECT 1 FROM bodies c WHERE c.account_id=b.account_id AND c.message_id=b.message_id) cached,"
         "EXISTS(SELECT 1 FROM body_protection p WHERE p.account_id=b.account_id AND p.message_id=b.message_id) wanted,"
         "EXISTS(SELECT 1 FROM body_errors e WHERE e.account_id=b.account_id AND e.message_id=b.message_id) blocked "
         "FROM memberships b WHERE account_id=? AND mailbox_id=? AND uidvalidity=? AND generation=?)",-1,&st,NULL);
      if (rc==SQLITE_OK) { bind_scope(st,1,scope); rc=sqlite3_step(st); }
      if (rc==SQLITE_ROW) {
         out->total=(uint64_t)sqlite3_column_int64(st,0); out->available=(uint64_t)sqlite3_column_int64(st,1); out->wanted=(uint64_t)sqlite3_column_int64(st,2);
         out->pending=(uint64_t)sqlite3_column_int64(st,3); out->blocked=(uint64_t)sqlite3_column_int64(st,4);
      } else result=sql_result(rc);
      sqlite3_finalize(st);
   }
   if (!result) {
      int rc=sqlite3_prepare_v2(s->db,
         "SELECT count(*),coalesce(sum(cached),0),coalesce(sum(NOT cached AND NOT blocked),0),coalesce(sum(NOT cached AND blocked),0) FROM ("
         "SELECT DISTINCT b.message_id,EXISTS(SELECT 1 FROM bodies c WHERE c.account_id=b.account_id AND c.message_id=b.message_id) cached,"
         "EXISTS(SELECT 1 FROM body_errors e WHERE e.account_id=b.account_id AND e.message_id=b.message_id) blocked "
         "FROM memberships b WHERE account_id=? AND EXISTS(SELECT 1 FROM body_protection p WHERE p.account_id=b.account_id AND p.message_id=b.message_id))",-1,&st,NULL);
      if (rc==SQLITE_OK) { sqlite3_bind_text(st,1,scope->account_id,-1,SQLITE_TRANSIENT); rc=sqlite3_step(st); }
      if (rc==SQLITE_ROW) {
         out->account_wanted=(uint64_t)sqlite3_column_int64(st,0); out->account_available=(uint64_t)sqlite3_column_int64(st,1);
         out->account_pending=(uint64_t)sqlite3_column_int64(st,2); out->account_blocked=(uint64_t)sqlite3_column_int64(st,3);
      } else result=sql_result(rc);
      sqlite3_finalize(st);
   }
   return cache_end(s,result,NULL);
}
int eflmail_store_body_next(Eflmail_Store *s,const Eflmail_Store_Scope *scope,uint32_t *uid)
{
   if (!owned(s)) return EFLMAIL_STORE_THREAD;
   if (!uid || !scope_valid(scope) || s->in_batch) return EFLMAIL_STORE_INVALID;
   *uid=0; int result=execute(s,"BEGIN"); if (result) return result;
   result=current_scope(s,scope);
   if (!result) {
      sqlite3_stmt *st=NULL; int rc=sqlite3_prepare_v2(s->db,
         "SELECT uid FROM memberships b WHERE account_id=? AND mailbox_id=? AND uidvalidity=? AND generation=? "
         "AND EXISTS(SELECT 1 FROM body_protection p WHERE p.account_id=b.account_id AND p.message_id=b.message_id) "
         "AND NOT EXISTS(SELECT 1 FROM bodies c WHERE c.account_id=b.account_id AND c.message_id=b.message_id) "
         "AND NOT EXISTS(SELECT 1 FROM body_errors e WHERE e.account_id=b.account_id AND e.message_id=b.message_id) ORDER BY uid DESC LIMIT 1",-1,&st,NULL);
      if (rc==SQLITE_OK) { bind_scope(st,1,scope); rc=sqlite3_step(st); }
      if (rc==SQLITE_ROW) *uid=(uint32_t)sqlite3_column_int64(st,0); else result=rc==SQLITE_DONE ? EFLMAIL_STORE_NOT_FOUND : sql_result(rc);
      sqlite3_finalize(st);
   }
   return cache_end(s,result,NULL);
}

int eflmail_store_cached_page(Eflmail_Store *s,const Eflmail_Store_Scope *scope,uint32_t cursor,int newer,size_t limit,Eflmail_Message_Page *out)
{
   if (newer!=0 && newer!=1) return EFLMAIL_STORE_INVALID;
   return messages_page(s,scope,0,cursor,newer,limit,out);
}
void eflmail_mailbox_page_clear(Eflmail_Mailbox_Page *p)
{ for (size_t i=0;i<p->count;i++) free(p->rows[i].name); memset(p,0,sizeof *p); }
int eflmail_store_mailboxes_page(Eflmail_Store *s,const char *account,const char *after,Eflmail_Mailbox_Page *out)
{
   if (!owned(s)) return EFLMAIL_STORE_THREAD;
   if (s->in_batch || !id_valid(account) || (after && !id_valid(after)) || !out) return EFLMAIL_STORE_INVALID;
   memset(out,0,sizeof *out); sqlite3_stmt *st=NULL;
   int rc=sqlite3_prepare_v2(s->db,"SELECT account_id,id,uidvalidity,generation,last_uid,headers_complete,sync_cursor,scan_revision,wire_name "
      "FROM mailboxes WHERE account_id=? AND id>? ORDER BY id LIMIT 32",-1,&st,NULL),result=0;
   if (rc==SQLITE_OK) {
      sqlite3_bind_text(st,1,account,-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,2,after ? after : "",-1,SQLITE_TRANSIENT);
      while ((rc=sqlite3_step(st))==SQLITE_ROW) {
         Eflmail_Stored_Mailbox *m=&out->rows[out->count++]; result=state_read(st,&m->state);
         const char *name=(const char *)sqlite3_column_text(st,8);
         if (!result && (!text_valid(name,4096,0) || !(m->name=strdup(name)))) result=EFLMAIL_STORE_ERROR;
         if (result) break;
      }
   }
   if (!result && rc!=SQLITE_DONE) result=sql_result(rc);
   sqlite3_finalize(st); if (result) eflmail_mailbox_page_clear(out); return result;
}
int eflmail_store_mailbox_find(Eflmail_Store *s,const char *account,const char *name,Eflmail_Mailbox_State *out)
{
   if (!owned(s)) return EFLMAIL_STORE_THREAD;
   if (s->in_batch || !id_valid(account) || !text_valid(name,4096,0) || !out) return EFLMAIL_STORE_INVALID;
   memset(out,0,sizeof *out); sqlite3_stmt *st=NULL;
   int rc=sqlite3_prepare_v2(s->db,"SELECT account_id,id,uidvalidity,generation,last_uid,headers_complete,sync_cursor,scan_revision FROM mailboxes WHERE account_id=? AND wire_name=?",-1,&st,NULL);
   if (rc==SQLITE_OK) { sqlite3_bind_text(st,1,account,-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,2,!strcasecmp(name,"INBOX") ? "INBOX" : name,-1,SQLITE_TRANSIENT); rc=sqlite3_step(st); }
   int result=rc==SQLITE_ROW ? state_read(st,out) : rc==SQLITE_DONE ? EFLMAIL_STORE_NOT_FOUND : sql_result(rc);
   sqlite3_finalize(st); return result;
}

int eflmail_store_cache_clear(Eflmail_Store *s,const char *account,const atomic_bool *cancel)
{
   if (!id_valid(account)) return EFLMAIL_STORE_INVALID;
   int result=cache_begin(s,cancel); if (result) return result;
   result=account_exists(s,account);
   if (!result) {
      sqlite3_stmt *st=NULL; int rc=sqlite3_prepare_v2(s->db,
         "DELETE FROM bodies WHERE account_id=? AND NOT EXISTS(SELECT 1 FROM body_protection p WHERE p.account_id=bodies.account_id AND p.message_id=bodies.message_id)",-1,&st,NULL);
      if (rc==SQLITE_OK) { sqlite3_bind_text(st,1,account,-1,SQLITE_TRANSIENT); rc=sqlite3_step(st); }
      result=sql_result(rc); sqlite3_finalize(st);
   }
   return cache_end(s,result,cancel);
}

#include "store_submissions.inc"
#include "store_accounts.inc"

int eflmail_store_local_put(Eflmail_Store *s,const char *account,const char *id,
   Eflmail_Local_Kind kind,const void *raw,size_t length,const atomic_bool *cancel)
{
   if (!id_valid(account) || !id_valid(id) || (kind!=EFLMAIL_LOCAL_DRAFT && kind!=EFLMAIL_LOCAL_IMPORT) ||
       length>EFLMAIL_LOCAL_PAYLOAD_MAX || (length && !raw) || (kind==EFLMAIL_LOCAL_IMPORT && !length)) return EFLMAIL_STORE_INVALID;
   int result=cache_begin(s,cancel); if (result) return result;
   result=account_exists(s,account);
   if (!result && kind==EFLMAIL_LOCAL_DRAFT) result=submission_write_guard(s,account,id,raw,length);
   if (!result) {
      sqlite3_stmt *st=NULL; int rc=sqlite3_prepare_v2(s->db,
         "INSERT INTO local_payloads VALUES(?,?,?,?) ON CONFLICT(account_id,id) "
         "DO UPDATE SET raw=excluded.raw WHERE local_payloads.kind=excluded.kind",-1,&st,NULL);
      if (rc==SQLITE_OK) {
         sqlite3_bind_text(st,1,account,-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,2,id,-1,SQLITE_TRANSIENT);
         sqlite3_bind_int(st,3,kind); rc=sqlite3_bind_blob64(st,4,length ? raw : "",length,SQLITE_TRANSIENT);
         if (rc==SQLITE_OK) rc=sqlite3_step(st);
      }
      result=sql_result(rc);
      if (!result && !sqlite3_changes(s->db)) result=EFLMAIL_STORE_INVALID;
      sqlite3_finalize(st);
   }
   return cache_end(s,result,cancel);
}
int eflmail_store_local_get(Eflmail_Store *s,const char *account,const char *id,
   Eflmail_Local_Kind kind,void **raw,size_t *length)
{
   if (!owned(s)) return EFLMAIL_STORE_THREAD;
   if (s->in_batch || !id_valid(account) || !id_valid(id) || !raw || !length ||
       (kind!=EFLMAIL_LOCAL_DRAFT && kind!=EFLMAIL_LOCAL_IMPORT)) return EFLMAIL_STORE_INVALID;
   *raw=NULL; *length=0; sqlite3_stmt *st=NULL;
   int rc=sqlite3_prepare_v2(s->db,"SELECT raw FROM local_payloads WHERE account_id=? AND id=? AND kind=?",-1,&st,NULL),result=0;
   if (rc==SQLITE_OK) {
      sqlite3_bind_text(st,1,account,-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,2,id,-1,SQLITE_TRANSIENT);
      sqlite3_bind_int(st,3,kind); rc=sqlite3_step(st);
   }
   if (rc==SQLITE_ROW) {
      size_t n=(size_t)sqlite3_column_bytes(st,0); unsigned char *data=malloc(n+1);
      if (!data) result=EFLMAIL_STORE_ERROR;
      else { if (n) memcpy(data,sqlite3_column_blob(st,0),n); data[n]=0; *raw=data; *length=n; }
   } else result=rc==SQLITE_DONE ? EFLMAIL_STORE_NOT_FOUND : sql_result(rc);
   sqlite3_finalize(st); return result;
}

#include "store_search.inc"

#include "store_labels.inc"

#include "store_drafts.inc"

#include "store_directory.inc"
