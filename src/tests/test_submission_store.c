/* Synthetic journal fault/migration tests; private SQLite handle for injection. */
#define _GNU_SOURCE
#include "../store.c"
#include "../draft.h"
#include <assert.h>
#include <sys/wait.h>

static const char *one="11111111111111111111111111111111";
static const char *two="22222222222222222222222222222222";
static const char *three="33333333333333333333333333333333";
static const char *four="44444444444444444444444444444444";
static void cancel_sql(sqlite3_context *context,int argc,sqlite3_value **argv)
{
   (void)argc;(void)argv;atomic_store((atomic_bool *)sqlite3_user_data(context),1);sqlite3_result_int(context,1);
}
static void check_state(Eflmail_Store *s,const char *a,const char *d,Eflmail_Delivery_State state,const char *attempt)
{
   Eflmail_Delivery out={0};assert(!eflmail_store_submission_get(s,a,d,&out));assert(out.state==state);
   assert(!strcmp(out.attempt,attempt ? attempt : ""));
}
static void migration(const char *path)
{
   Eflmail_Store *s=NULL;assert(!eflmail_store_open(path,&s));
   char a[33];assert(!eflmail_store_google_account(s,"journal@example.invalid","journal-fixture",a));
   Eflmail_Draft d={.subject="Preserve migration",.body="Synthetic draft"};assert(!eflmail_draft_id_new(d.id));assert(!eflmail_draft_save(s,a,&d,NULL));
   assert(!execute(s,"DROP TABLE folder_directory; DROP TABLE startup_selection; DROP TABLE account_preferences; DROP TABLE submissions; PRAGMA user_version=6; CREATE TABLE submissions(conflict TEXT)"));
   assert(!eflmail_store_close(s));assert(eflmail_store_open(path,&s)!=0 && !s);
   sqlite3 *db=NULL;assert(sqlite3_open(path,&db)==SQLITE_OK);sqlite3_stmt *st=NULL;
   assert(sqlite3_prepare_v2(db,"PRAGMA user_version",-1,&st,NULL)==SQLITE_OK);
   assert(sqlite3_step(st)==SQLITE_ROW && sqlite3_column_int(st,0)==6);sqlite3_finalize(st);
   assert(sqlite3_prepare_v2(db,"SELECT count(*) FROM sqlite_master WHERE name IN('submissions_draft','submissions_lock')",-1,&st,NULL)==SQLITE_OK);
   assert(sqlite3_step(st)==SQLITE_ROW && !sqlite3_column_int(st,0));sqlite3_finalize(st);
   assert(sqlite3_exec(db,"DROP TABLE submissions",NULL,NULL,NULL)==SQLITE_OK);sqlite3_close(db);
   assert(!eflmail_store_open(path,&s));Eflmail_Draft loaded={0};assert(!eflmail_draft_load(s,a,d.id,&loaded));
   assert(!strcmp(loaded.body,d.body));eflmail_draft_clear(&loaded);check_state(s,a,d.id,EFLMAIL_DELIVERY_NONE,NULL);
   int version=0;assert(!scalar(s,"PRAGMA user_version",&version) && version==STORE_SCHEMA_VERSION);assert(!eflmail_store_close(s));unlink(path);
}
int main(void)
{
   char dir[]="/tmp/eflmail-submission-store-XXXXXX",path[512],a[33],b[33];assert(mkdtemp(dir));
   snprintf(path,sizeof path,"%s/accounts.sqlite",dir);Eflmail_Store *s=NULL;assert(!eflmail_store_open(path,&s));
   assert(!eflmail_store_google_account(s,"a@example.invalid","synthetic-a",a));
   assert(!eflmail_store_google_account(s,"b@example.invalid","synthetic-b",b));
   Eflmail_Draft d={.from="a@example.invalid",.to="to@example.invalid",.subject="Send journal",.body="Exact immutable snapshot"};
   assert(!eflmail_draft_id_new(d.id));assert(!eflmail_draft_save(s,a,&d,NULL));assert(!eflmail_draft_save(s,b,&d,NULL));
   Eflmail_Delivery out={.state=EFLMAIL_DELIVERY_ACCEPTED};
   atomic_bool cancelled=ATOMIC_VAR_INIT(1);
   assert(eflmail_draft_submission_begin(s,a,&d,one,&out,&cancelled)==EFLMAIL_STORE_CANCELLED);
   assert(out.state==EFLMAIL_DELIVERY_ACCEPTED);check_state(s,a,d.id,EFLMAIL_DELIVERY_NONE,NULL);
   d.body="Stale caller snapshot";assert(eflmail_draft_submission_begin(s,a,&d,one,&out,NULL)==EFLMAIL_STORE_STALE);
   d.body="Exact immutable snapshot";
   assert(!execute(s,"CREATE TRIGGER fail_begin BEFORE INSERT ON submissions BEGIN SELECT RAISE(ABORT,'synthetic begin failure'); END"));
   assert(eflmail_draft_submission_begin(s,a,&d,one,&out,NULL)!=0);check_state(s,a,d.id,EFLMAIL_DELIVERY_NONE,NULL);
   assert(!execute(s,"DROP TRIGGER fail_begin"));
   int pages=0;assert(!scalar(s,"PRAGMA page_count",&pages));char sql[128];snprintf(sql,sizeof sql,"PRAGMA max_page_count=%d",pages);assert(!execute(s,sql));
   /* Force SQLITE_FULL on a large journal insert without relying on disk size. */
   assert(!execute(s,"CREATE TRIGGER fill_begin AFTER INSERT ON submissions BEGIN INSERT INTO local_payloads VALUES(new.account_id,'eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee',0,zeroblob(1048576)); END"));
   assert(eflmail_draft_submission_begin(s,a,&d,one,&out,NULL)==EFLMAIL_STORE_FULL);check_state(s,a,d.id,EFLMAIL_DELIVERY_NONE,NULL);
   assert(!execute(s,"DROP TRIGGER fill_begin; PRAGMA max_page_count=1073741823"));
   /* Cancellation after INSERT but before commit rolls back the complete attempt. */
   atomic_store(&cancelled,0);assert(sqlite3_create_function(s->db,"cancel_now",0,SQLITE_UTF8,&cancelled,cancel_sql,NULL,NULL)==SQLITE_OK);
   assert(!execute(s,"CREATE TRIGGER cancel_begin AFTER INSERT ON submissions BEGIN SELECT cancel_now(); END"));
   assert(eflmail_draft_submission_begin(s,a,&d,one,&out,&cancelled)==EFLMAIL_STORE_CANCELLED);
   check_state(s,a,d.id,EFLMAIL_DELIVERY_NONE,NULL);assert(!execute(s,"DROP TRIGGER cancel_begin"));atomic_store(&cancelled,0);
   assert(!eflmail_draft_submission_begin(s,a,&d,one,&out,NULL));assert(out.state==EFLMAIL_DELIVERY_PENDING && !strcmp(out.attempt,one));
   check_state(s,b,d.id,EFLMAIL_DELIVERY_NONE,NULL);
   assert(eflmail_draft_submission_begin(s,a,&d,two,&out,NULL)==EFLMAIL_STORE_BUSY);
   d.body="Overwrite must fail";assert(eflmail_draft_save(s,a,&d,NULL)==EFLMAIL_STORE_BUSY);d.body="Exact immutable snapshot";
   assert(!eflmail_draft_save(s,a,&d,NULL)); /* an identical explicit Save is harmless */
   assert(eflmail_store_submission_finish(s,b,d.id,one,EFLMAIL_DELIVERY_ACCEPTED,NULL)==EFLMAIL_STORE_STALE);
   assert(eflmail_store_submission_finish(s,a,d.id,two,EFLMAIL_DELIVERY_ACCEPTED,NULL)==EFLMAIL_STORE_STALE);
   assert(!execute(s,"CREATE TRIGGER fail_finish BEFORE UPDATE ON submissions BEGIN SELECT RAISE(ABORT,'synthetic finish failure'); END"));
   assert(eflmail_store_submission_finish(s,a,d.id,one,EFLMAIL_DELIVERY_ACCEPTED,NULL)!=0);
   check_state(s,a,d.id,EFLMAIL_DELIVERY_PENDING,one);assert(!execute(s,"DROP TRIGGER fail_finish"));
   assert(!execute(s,"CREATE TRIGGER cancel_finish AFTER UPDATE ON submissions BEGIN SELECT cancel_now(); END"));
   assert(eflmail_store_submission_finish(s,a,d.id,one,EFLMAIL_DELIVERY_REJECTED,&cancelled)==EFLMAIL_STORE_CANCELLED);
   check_state(s,a,d.id,EFLMAIL_DELIVERY_PENDING,one);assert(!execute(s,"DROP TRIGGER cancel_finish"));atomic_store(&cancelled,0);
   assert(!eflmail_store_submission_finish(s,a,d.id,one,EFLMAIL_DELIVERY_REJECTED,&cancelled));
   check_state(s,a,d.id,EFLMAIL_DELIVERY_REJECTED,one);
   assert(!eflmail_draft_submission_begin(s,a,&d,two,&out,NULL));
   assert(eflmail_store_submission_finish(s,a,d.id,one,EFLMAIL_DELIVERY_ACCEPTED,NULL)==EFLMAIL_STORE_STALE);
   assert(!eflmail_store_submission_finish(s,a,d.id,two,EFLMAIL_DELIVERY_UNCERTAIN,NULL));
   assert(eflmail_draft_submission_begin(s,a,&d,three,&out,NULL)==EFLMAIL_STORE_BUSY);
   assert(!eflmail_store_cache_clear(s,a,NULL));assert(!eflmail_store_cache_budget(s,a,0,NULL));
   assert(!eflmail_store_close(s));assert(!eflmail_store_open(path,&s));check_state(s,a,d.id,EFLMAIL_DELIVERY_UNCERTAIN,two);
   assert(eflmail_draft_submission_begin(s,a,&d,three,&out,NULL)==EFLMAIL_STORE_BUSY);
   assert(!eflmail_draft_submission_begin(s,b,&d,three,&out,NULL));assert(!eflmail_store_submission_finish(s,b,d.id,three,EFLMAIL_DELIVERY_ACCEPTED,NULL));
   assert(eflmail_draft_submission_begin(s,b,&d,four,&out,NULL)==EFLMAIL_STORE_BUSY);
   assert(eflmail_store_submission_finish(s,b,d.id,three,EFLMAIL_DELIVERY_REJECTED,NULL)==EFLMAIL_STORE_STALE);
   Eflmail_Draft interrupted=d;assert(!eflmail_draft_id_new(interrupted.id));assert(!eflmail_draft_save(s,a,&interrupted,NULL));assert(!eflmail_store_close(s));
   /* Simulate process death after the pre-network commit; no completion runs. */
   pid_t child=fork();assert(child>=0);
   if (!child) { Eflmail_Store *worker=NULL;if (eflmail_store_open(path,&worker) || eflmail_draft_submission_begin(worker,a,&interrupted,four,&out,NULL)) _exit(1);_exit(0); }
   int status=0;assert(waitpid(child,&status,0)==child && WIFEXITED(status) && !WEXITSTATUS(status));
   assert(!eflmail_store_open(path,&s));check_state(s,a,interrupted.id,EFLMAIL_DELIVERY_PENDING,four);
   assert(eflmail_draft_submission_begin(s,a,&interrupted,one,&out,NULL)==EFLMAIL_STORE_BUSY);
   Eflmail_Draft race=d;assert(!eflmail_draft_id_new(race.id));assert(!eflmail_draft_save(s,a,&race,NULL));assert(!eflmail_store_close(s));
   int start[2],ready[2];assert(!pipe(start) && !pipe(ready));pid_t children[2];
   for (int i=0;i<2;i++) {
      children[i]=fork();assert(children[i]>=0);
      if (!children[i]) {
         close(start[1]);close(ready[0]);Eflmail_Store *worker=NULL;
         if (eflmail_store_open(path,&worker)) _exit(3);
         char byte='R';if (write(ready[1],&byte,1)!=1 || read(start[0],&byte,1)!=1) _exit(3);
         int rc=eflmail_draft_submission_begin(worker,a,&race,i ? two : one,&out,NULL);
         eflmail_store_close(worker);_exit(rc==0 ? 0 : rc==EFLMAIL_STORE_BUSY ? 2 : 3);
      }
   }
   close(start[0]);close(ready[1]);char byte;
   assert(read(ready[0],&byte,1)==1 && read(ready[0],&byte,1)==1);close(ready[0]);
   assert(write(start[1],"GG",2)==2);close(start[1]);int wins=0,blocked=0;
   for (int i=0;i<2;i++) {
      assert(waitpid(children[i],&status,0)==children[i] && WIFEXITED(status));
      wins+=WEXITSTATUS(status)==0;blocked+=WEXITSTATUS(status)==2;
   }
   assert(wins==1 && blocked==1);
   assert(!eflmail_store_open(path,&s));
   int n=0;assert(!scalar(s,"SELECT count(*) FROM submissions",&n) && n==5);
   assert(!scalar(s,"SELECT count(*) FROM submissions WHERE length(digest)=64",&n) && n==5);
   assert(!eflmail_store_close(s));unlink(path);migration(path);rmdir(dir);
   puts("Submission journal: snapshots, rejection retry, immutable locks, account isolation, concurrent claim, restart/crash, cache clear, rollback/FULL and migration passed");return 0;
}
