/* Durable local send attempts. All checks/mutations run on the owning worker. */
static int submission_read(Eflmail_Store *s,const char *account,const char *draft,Eflmail_Delivery *out)
{
   sqlite3_stmt *st=NULL;
   int rc=sqlite3_prepare_v2(s->db,
      "SELECT a.attempt,a.state FROM local_payloads d LEFT JOIN submissions a "
      "ON a.account_id=d.account_id AND a.draft_id=d.id WHERE d.account_id=? AND d.id=? AND d.kind=0 "
      "ORDER BY a.seq DESC LIMIT 1",-1,&st,NULL);
   if (rc==SQLITE_OK) {
      sqlite3_bind_text(st,1,account,-1,SQLITE_TRANSIENT);sqlite3_bind_text(st,2,draft,-1,SQLITE_TRANSIENT);
      rc=sqlite3_step(st);
   }
   int result=0;Eflmail_Delivery record={0};
   if (rc==SQLITE_ROW) {
      if (sqlite3_column_type(st,0)!=SQLITE_NULL) {
         const char *attempt=(const char *)sqlite3_column_text(st,0);int state=sqlite3_column_int(st,1);
         if (!id_valid(attempt) || state<1 || state>4) result=EFLMAIL_STORE_SCHEMA;
         else { memcpy(record.attempt,attempt,33);record.state=state; }
      }
   } else result=rc==SQLITE_DONE ? EFLMAIL_STORE_NOT_FOUND : sql_result(rc);
   sqlite3_finalize(st);if (!result) *out=record;return result;
}
int eflmail_store_submission_get(Eflmail_Store *s,const char *account,const char *draft,Eflmail_Delivery *out)
{
   if (!owned(s)) return EFLMAIL_STORE_THREAD;
   if (s->in_batch || !id_valid(account) || !id_valid(draft) || !out) return EFLMAIL_STORE_INVALID;
   return submission_read(s,account,draft,out);
}
static int submission_write_guard(Eflmail_Store *s,const char *account,const char *draft,const void *raw,size_t n)
{
   sqlite3_stmt *st=NULL;int rc=sqlite3_prepare_v2(s->db,
      "SELECT 1 FROM submissions a JOIN local_payloads d ON d.account_id=a.account_id AND d.id=a.draft_id "
      "WHERE a.account_id=? AND a.draft_id=? AND a.state IN(1,3,4) AND d.raw<>? LIMIT 1",-1,&st,NULL);
   if (rc==SQLITE_OK) {
      sqlite3_bind_text(st,1,account,-1,SQLITE_TRANSIENT);sqlite3_bind_text(st,2,draft,-1,SQLITE_TRANSIENT);
      rc=sqlite3_bind_blob64(st,3,n ? raw : "",n,SQLITE_TRANSIENT);if (rc==SQLITE_OK) rc=sqlite3_step(st);
   }
   int result=rc==SQLITE_ROW ? EFLMAIL_STORE_BUSY : rc==SQLITE_DONE ? 0 : sql_result(rc);
   sqlite3_finalize(st);return result;
}
int eflmail_store_submission_begin(Eflmail_Store *s,const char *account,const char *draft,
   const char *attempt,const void *expected,size_t length,Eflmail_Delivery *out,const atomic_bool *cancel)
{
   if (!id_valid(account) || !id_valid(draft) || !id_valid(attempt) || !expected || !length ||
       length>EFLMAIL_LOCAL_PAYLOAD_MAX || !out) return EFLMAIL_STORE_INVALID;
   int result=cache_begin(s,cancel);if (result) return result;
   Eflmail_Delivery previous={0};result=submission_read(s,account,draft,&previous);
   if (!result && previous.state!=EFLMAIL_DELIVERY_NONE && previous.state!=EFLMAIL_DELIVERY_REJECTED)
      result=EFLMAIL_STORE_BUSY;
   sqlite3_stmt *st=NULL;
   if (!result) {
      int rc=sqlite3_prepare_v2(s->db,"SELECT raw FROM local_payloads WHERE account_id=? AND id=? AND kind=0",-1,&st,NULL);
      if (rc==SQLITE_OK) {
         sqlite3_bind_text(st,1,account,-1,SQLITE_TRANSIENT);sqlite3_bind_text(st,2,draft,-1,SQLITE_TRANSIENT);rc=sqlite3_step(st);
      }
      if (rc!=SQLITE_ROW) result=rc==SQLITE_DONE ? EFLMAIL_STORE_NOT_FOUND : sql_result(rc);
      else if ((size_t)sqlite3_column_bytes(st,0)!=length || memcmp(sqlite3_column_blob(st,0),expected,length)) result=EFLMAIL_STORE_STALE;
      sqlite3_finalize(st);st=NULL;
   }
   if (!result) {
      char *digest=g_compute_checksum_for_data(G_CHECKSUM_SHA256,expected,length);
      int rc=digest ? sqlite3_prepare_v2(s->db,"INSERT INTO submissions(account_id,draft_id,attempt,state,digest) VALUES(?,?,?,1,?)",-1,&st,NULL) : SQLITE_NOMEM;
      if (rc==SQLITE_OK) {
         sqlite3_bind_text(st,1,account,-1,SQLITE_TRANSIENT);sqlite3_bind_text(st,2,draft,-1,SQLITE_TRANSIENT);
         sqlite3_bind_text(st,3,attempt,-1,SQLITE_TRANSIENT);sqlite3_bind_text(st,4,digest,-1,SQLITE_TRANSIENT);rc=sqlite3_step(st);
      }
      result=sql_result(rc);sqlite3_finalize(st);g_free(digest);
   }
   result=cache_end(s,result,cancel);
   if (!result) { memcpy(out->attempt,attempt,33);out->state=EFLMAIL_DELIVERY_PENDING; }
   return result;
}
int eflmail_store_submission_finish(Eflmail_Store *s,const char *account,const char *draft,
   const char *attempt,Eflmail_Delivery_State state,const atomic_bool *cancel)
{
   if (!id_valid(account) || !id_valid(draft) || !id_valid(attempt) || state<EFLMAIL_DELIVERY_REJECTED || state>EFLMAIL_DELIVERY_UNCERTAIN)
      return EFLMAIL_STORE_INVALID;
   int result=cache_begin(s,cancel);if (result) return result;
   sqlite3_stmt *st=NULL;int rc=sqlite3_prepare_v2(s->db,
      "UPDATE submissions SET state=? WHERE account_id=? AND draft_id=? AND attempt=? AND state=1",-1,&st,NULL);
   if (rc==SQLITE_OK) {
      sqlite3_bind_int(st,1,state);sqlite3_bind_text(st,2,account,-1,SQLITE_TRANSIENT);
      sqlite3_bind_text(st,3,draft,-1,SQLITE_TRANSIENT);sqlite3_bind_text(st,4,attempt,-1,SQLITE_TRANSIENT);rc=sqlite3_step(st);
   }
   result=sql_result(rc);if (!result && sqlite3_changes(s->db)!=1) result=EFLMAIL_STORE_STALE;
   sqlite3_finalize(st);return cache_end(s,result,cancel);
}
