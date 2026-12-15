#define _GNU_SOURCE
#include "../store.c"
#include <assert.h>
int main(void)
{
   char dir[]="/tmp/eflmail-registry-store-XXXXXX",path[512],a[33],b[33],chosen[33];assert(mkdtemp(dir));
   snprintf(path,sizeof path,"%s/accounts.sqlite",dir);Eflmail_Store *s=NULL;assert(!eflmail_store_open(path,&s));
   assert(!eflmail_store_google_account(s,"registry@example.invalid","registry-subject",a));
   Eflmail_Stored_Account account={.provider=EFLMAIL_PROVIDER_IMAP,.label="Registry fixture",.username="generic@example.invalid",
      .imap_host="127.0.0.1",.imap_port=993,.imap_tls=1,.smtp_host="127.0.0.1",.smtp_port=465,.smtp_tls=1};
   const char *profile="/synthetic/private/account.conf";char *key=g_compute_checksum_for_string(G_CHECKSUM_SHA256,profile,-1);
   assert(!eflmail_store_imap_account(s,key,&account,b));g_free(key);
   Eflmail_Account_Preferences p={0};assert(!eflmail_store_account_preferences(s,a,&p) && !p.startup_online && !p.profile_path);
   assert(!eflmail_store_account_selected(s,chosen) && !*chosen);
   assert(eflmail_store_account_profile(s,a,profile,NULL)==EFLMAIL_STORE_INVALID);
   assert(eflmail_store_account_profile(s,b,"/different.conf",NULL)==EFLMAIL_STORE_INVALID);
   assert(!eflmail_store_account_profile(s,b,profile,NULL));
   assert(!eflmail_store_account_choose(s,b,1,NULL));assert(!eflmail_store_account_preferences(s,b,&p));
   assert(p.startup_online && !strcmp(p.profile_path,profile));eflmail_account_preferences_clear(&p);
   assert(!eflmail_store_account_choose(s,b,-1,NULL));assert(!eflmail_store_account_preferences(s,b,&p) && p.startup_online);eflmail_account_preferences_clear(&p);
   assert(!execute(s,"CREATE TRIGGER fail_choice BEFORE INSERT ON startup_selection BEGIN SELECT RAISE(ABORT,'synthetic failure'); END"));
   assert(eflmail_store_account_choose(s,a,1,NULL)!=0);assert(!eflmail_store_account_preferences(s,a,&p) && !p.startup_online);eflmail_account_preferences_clear(&p);
   assert(!eflmail_store_account_selected(s,chosen) && !strcmp(chosen,b));assert(!execute(s,"DROP TABLE folder_directory; DROP TRIGGER fail_choice"));
   atomic_bool cancelled=ATOMIC_VAR_INIT(1);assert(eflmail_store_account_choose(s,a,1,&cancelled)==EFLMAIL_STORE_CANCELLED);
   assert(!eflmail_store_account_choose(s,a,0,NULL));assert(!eflmail_store_cache_clear(s,a,NULL));
   assert(!eflmail_store_close(s));assert(!eflmail_store_open(path,&s));
   assert(!eflmail_store_account_selected(s,chosen) && !strcmp(chosen,a));
   assert(!eflmail_store_account_preferences(s,b,&p) && p.startup_online && !strcmp(p.profile_path,profile));eflmail_account_preferences_clear(&p);
   /* Recreate schema 7 and force a mid-upgrade conflict. No partial migration. */
   assert(!execute(s,"DROP TABLE startup_selection; DROP TABLE account_preferences; PRAGMA user_version=7; CREATE TABLE startup_selection(conflict TEXT)"));
   assert(!eflmail_store_close(s));assert(eflmail_store_open(path,&s)!=0 && !s);
   sqlite3 *db=NULL;assert(sqlite3_open(path,&db)==SQLITE_OK);sqlite3_stmt *st=NULL;
   assert(sqlite3_prepare_v2(db,"PRAGMA user_version",-1,&st,NULL)==SQLITE_OK);assert(sqlite3_step(st)==SQLITE_ROW && sqlite3_column_int(st,0)==7);sqlite3_finalize(st);
   assert(sqlite3_prepare_v2(db,"SELECT * FROM account_preferences",-1,&st,NULL)!=SQLITE_OK);sqlite3_finalize(st);
   assert(sqlite3_exec(db,"DROP TABLE startup_selection",NULL,NULL,NULL)==SQLITE_OK);sqlite3_close(db);
   assert(!eflmail_store_open(path,&s));Eflmail_Stored_Account loaded={0};assert(!eflmail_store_account_get(s,a,&loaded));
   assert(!strcmp(loaded.username,"registry@example.invalid"));eflmail_stored_account_clear(&loaded);
   assert(!eflmail_store_account_selected(s,chosen) && !*chosen);assert(!eflmail_store_close(s));unlink(path);rmdir(dir);return 0;
}
