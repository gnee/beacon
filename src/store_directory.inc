/* Folder names are not mailbox observations: never invent a UIDVALIDITY. */
void eflmail_folder_directory_clear(Eflmail_Folder_Directory *directory)
{
   if (!directory) return;
   for (size_t i=0;i<directory->count;i++) free(directory->names[i]);
   free(directory->names);memset(directory,0,sizeof *directory);
}
int eflmail_store_folder_directory_set(Eflmail_Store *s,const char *account,const char *const *names,size_t count,const atomic_bool *cancel)
{
   if (!id_valid(account) || count>EFLMAIL_FOLDER_DIRECTORY_MAX || (count && !names)) return EFLMAIL_STORE_INVALID;
   for (size_t i=0;i<count;i++) {
      if (!text_valid(names[i],4096,0)) return EFLMAIL_STORE_INVALID;
      for (size_t j=0;j<i;j++) if (!strcmp(names[i],names[j]) || (!strcasecmp(names[i],"INBOX") && !strcasecmp(names[j],"INBOX"))) return EFLMAIL_STORE_INVALID;
   }
   int result=cache_begin(s,cancel);if (result) return result;
   result=account_exists(s,account);sqlite3_stmt *st=NULL;int rc;
   if (!result) {
      rc=sqlite3_prepare_v2(s->db,"DELETE FROM folder_directory WHERE account_id=?",-1,&st,NULL);
      if (rc==SQLITE_OK) { sqlite3_bind_text(st,1,account,-1,SQLITE_TRANSIENT);rc=sqlite3_step(st); }
      result=sql_result(rc);sqlite3_finalize(st);st=NULL;
   }
   if (!result) {
      rc=sqlite3_prepare_v2(s->db,"INSERT INTO folder_directory(account_id,position,name) VALUES(?,?,?)",-1,&st,NULL);
      result=sql_result(rc);
      for (size_t i=0;!result && i<count;i++) {
         if (cancel && atomic_load(cancel)) { result=EFLMAIL_STORE_CANCELLED;break; }
         sqlite3_reset(st);sqlite3_clear_bindings(st);sqlite3_bind_text(st,1,account,-1,SQLITE_TRANSIENT);
         sqlite3_bind_int(st,2,(int)i);sqlite3_bind_text(st,3,names[i],-1,SQLITE_TRANSIENT);result=sql_result(sqlite3_step(st));
      }
      sqlite3_finalize(st);
   }
   return cache_end(s,result,cancel);
}
int eflmail_store_folder_directory_get(Eflmail_Store *s,const char *account,Eflmail_Folder_Directory *out)
{
   if (!owned(s)) return EFLMAIL_STORE_THREAD;
   if (!id_valid(account) || !out) return EFLMAIL_STORE_INVALID;
   memset(out,0,sizeof *out);int result=account_exists(s,account);if (result) return result;
   sqlite3_stmt *st=NULL;int rc=sqlite3_prepare_v2(s->db,"SELECT name FROM folder_directory WHERE account_id=? ORDER BY position LIMIT 513",-1,&st,NULL);
   if (rc!=SQLITE_OK) return sql_result(rc);
   sqlite3_bind_text(st,1,account,-1,SQLITE_TRANSIENT);
   out->names=calloc(EFLMAIL_FOLDER_DIRECTORY_MAX,sizeof *out->names);
   if (!out->names) { sqlite3_finalize(st);return EFLMAIL_STORE_ERROR; }
   while ((rc=sqlite3_step(st))==SQLITE_ROW) {
      const char *name=(const char *)sqlite3_column_text(st,0);
      if (out->count==EFLMAIL_FOLDER_DIRECTORY_MAX || !text_valid(name,4096,0)) { result=EFLMAIL_STORE_SCHEMA;break; }
      char *copy=strdup(name);if (!copy) { result=EFLMAIL_STORE_ERROR;break; }
      out->names[out->count++]=copy;
   }
   if (!result) result=sql_result(rc);
   sqlite3_finalize(st);if (result) eflmail_folder_directory_clear(out);return result;
}
