/* Bounded metadata-only access to the existing durable A5 local draft rows. */
int eflmail_store_local_drafts_page(Eflmail_Store *s,const char *account,const char *after,
   char (*ids)[EFLMAIL_STORE_ID_SIZE],size_t limit,size_t *count,int *has_more)
{
   if (!owned(s)) return EFLMAIL_STORE_THREAD;
   if (s->in_batch || !id_valid(account) || (after && *after && !id_valid(after)) || !ids || !count || !has_more || !limit || limit>32) return EFLMAIL_STORE_INVALID;
   *count=0; *has_more=0;
   int result=account_exists(s,account); if (result) return result;
   sqlite3_stmt *st=NULL;
   int rc=sqlite3_prepare_v2(s->db,"SELECT id FROM local_payloads WHERE account_id=? AND kind=0 AND id>? ORDER BY id LIMIT ?",-1,&st,NULL);
   if (rc==SQLITE_OK) {
      sqlite3_bind_text(st,1,account,-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,2,after ? after : "",-1,SQLITE_TRANSIENT);
      sqlite3_bind_int64(st,3,(sqlite3_int64)limit+1); rc=sqlite3_step(st);
   }
   while (rc==SQLITE_ROW) {
      const char *id=(const char *)sqlite3_column_text(st,0);
      if (!id_valid(id)) { result=EFLMAIL_STORE_SCHEMA; break; }
      if (*count==limit) { *has_more=1; break; }
      memcpy(ids[(*count)++],id,EFLMAIL_STORE_ID_SIZE); rc=sqlite3_step(st);
   }
   if (!result && rc!=SQLITE_DONE && rc!=SQLITE_ROW) result=sql_result(rc);
   sqlite3_finalize(st);
   if (result) { *count=0; *has_more=0; }
   return result;
}
