void eflmail_account_preferences_clear(Eflmail_Account_Preferences *p)
{ if (p) { free(p->profile_path);memset(p,0,sizeof *p); } }
int eflmail_store_account_preferences(Eflmail_Store *s,const char *id,Eflmail_Account_Preferences *out)
{
   if (!owned(s)) return EFLMAIL_STORE_THREAD;
   if (s->in_batch || !id_valid(id) || !out) return EFLMAIL_STORE_INVALID;
   sqlite3_stmt *st=NULL;int rc=sqlite3_prepare_v2(s->db,
      "SELECT p.profile_path,coalesce(p.startup_online,0) FROM accounts a LEFT JOIN account_preferences p ON p.account_id=a.id WHERE a.id=?",-1,&st,NULL);
   if (rc==SQLITE_OK) { sqlite3_bind_text(st,1,id,-1,SQLITE_TRANSIENT);rc=sqlite3_step(st); }
   int result=0;Eflmail_Account_Preferences p={0};
   if (rc==SQLITE_ROW) {
      p.startup_online=sqlite3_column_int(st,1);
      if (p.startup_online!=0 && p.startup_online!=1) result=EFLMAIL_STORE_SCHEMA;
      if (sqlite3_column_type(st,0)!=SQLITE_NULL) {
         const char *path=(const char *)sqlite3_column_text(st,0);
         if (!text_valid(path,4096,0) || path[0]!='/') result=EFLMAIL_STORE_SCHEMA;
         else if (!(p.profile_path=strdup(path))) result=EFLMAIL_STORE_ERROR;
      }
   } else result=rc==SQLITE_DONE ? EFLMAIL_STORE_NOT_FOUND : sql_result(rc);
   sqlite3_finalize(st);if (result) eflmail_account_preferences_clear(&p);else *out=p;return result;
}
int eflmail_store_account_selected(Eflmail_Store *s,char id[33])
{
   if (!owned(s)) return EFLMAIL_STORE_THREAD;
   if (s->in_batch || !id) return EFLMAIL_STORE_INVALID;
   sqlite3_stmt *st=NULL;int rc=sqlite3_prepare_v2(s->db,"SELECT account_id FROM startup_selection WHERE singleton=1",-1,&st,NULL);
   if (rc==SQLITE_OK) rc=sqlite3_step(st);
   int result=0;char selected[33]={0};
   if (rc==SQLITE_ROW) {
      const char *value=(const char *)sqlite3_column_text(st,0);
      if (!id_valid(value)) result=EFLMAIL_STORE_SCHEMA;else memcpy(selected,value,33);
   } else if (rc!=SQLITE_DONE) result=sql_result(rc);
   sqlite3_finalize(st);if (!result) memcpy(id,selected,33);return result;
}
int eflmail_store_account_profile(Eflmail_Store *s,const char *id,const char *path,const atomic_bool *cancel)
{
   if (!id_valid(id) || !text_valid(path,4096,0) || path[0]!='/') return EFLMAIL_STORE_INVALID;
   int result=cache_begin(s,cancel);if (result) return result;
   char *key=g_compute_checksum_for_string(G_CHECKSUM_SHA256,path,-1);
   sqlite3_stmt *st=NULL;int rc=key ? sqlite3_prepare_v2(s->db,
      "SELECT 1 FROM imap_profiles p JOIN accounts a ON a.id=p.account_id WHERE p.account_id=? AND p.profile_key=? AND a.provider=0",-1,&st,NULL) : SQLITE_NOMEM;
   if (rc==SQLITE_OK) { sqlite3_bind_text(st,1,id,-1,SQLITE_TRANSIENT);sqlite3_bind_text(st,2,key,-1,SQLITE_TRANSIENT);rc=sqlite3_step(st); }
   result=rc==SQLITE_ROW ? 0 : rc==SQLITE_DONE ? EFLMAIL_STORE_INVALID : sql_result(rc);
   sqlite3_finalize(st);g_free(key);st=NULL;
   if (!result) {
      rc=sqlite3_prepare_v2(s->db,"INSERT INTO account_preferences(account_id,profile_path) VALUES(?,?) ON CONFLICT(account_id) DO UPDATE SET profile_path=excluded.profile_path",-1,&st,NULL);
      if (rc==SQLITE_OK) { sqlite3_bind_text(st,1,id,-1,SQLITE_TRANSIENT);sqlite3_bind_text(st,2,path,-1,SQLITE_TRANSIENT);rc=sqlite3_step(st); }
      result=sql_result(rc);sqlite3_finalize(st);
   }
   return cache_end(s,result,cancel);
}
int eflmail_store_account_choose(Eflmail_Store *s,const char *id,int online,const atomic_bool *cancel)
{
   if (!id_valid(id) || online < -1 || online>1) return EFLMAIL_STORE_INVALID;
   int result=cache_begin(s,cancel);if (result) return result;
   result=account_exists(s,id);sqlite3_stmt *st=NULL;
   if (!result) {
      int rc=sqlite3_prepare_v2(s->db,"INSERT INTO account_preferences(account_id,startup_online) VALUES(?,?) "
         "ON CONFLICT(account_id) DO UPDATE SET startup_online=CASE WHEN ?<0 THEN account_preferences.startup_online ELSE excluded.startup_online END",-1,&st,NULL);
      if (rc==SQLITE_OK) {
         sqlite3_bind_text(st,1,id,-1,SQLITE_TRANSIENT);sqlite3_bind_int(st,2,online<0 ? 0 : online);sqlite3_bind_int(st,3,online);rc=sqlite3_step(st);
      }
      result=sql_result(rc);sqlite3_finalize(st);st=NULL;
   }
   if (!result) {
      int rc=sqlite3_prepare_v2(s->db,"INSERT INTO startup_selection VALUES(1,?) ON CONFLICT(singleton) DO UPDATE SET account_id=excluded.account_id",-1,&st,NULL);
      if (rc==SQLITE_OK) { sqlite3_bind_text(st,1,id,-1,SQLITE_TRANSIENT);rc=sqlite3_step(st); }
      result=sql_result(rc);sqlite3_finalize(st);
   }
   return cache_end(s,result,cancel);
}
