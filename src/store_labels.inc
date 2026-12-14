int eflmail_store_label_apply(Eflmail_Store *s,const Eflmail_Label_Mirror *q,const atomic_bool *cancel)
{
   if (!owned(s)) return EFLMAIL_STORE_THREAD;
   if (!q || !scope_valid(&q->source) || !q->uid || !provider_valid(q->provider_id) || !q->provider_id ||
       !text_valid(q->removed_folder,8192,0) || !text_valid(q->destination,8192,0) || !q->destination_uid || !q->destination_validity ||
       (q->trash!=0 && q->trash!=1) || (q->trash && ((q->flags&EFLMAIL_STORE_FLAG_DRAFT) || !strcmp(q->destination,q->removed_folder)))) return EFLMAIL_STORE_INVALID;
   Eflmail_Mailbox_State dest={0};
   int result=cache_begin(s,cancel); if (result) return result;
   char id[33]={0}; result=current_scope(s,&q->source);
   sqlite3_stmt *st=NULL; int rc;
   if (!result && q->trash) {
      Eflmail_Stored_Account account={0};result=eflmail_store_account_get(s,q->source.account_id,&account);
      if (!result && account.provider!=EFLMAIL_PROVIDER_GMAIL) result=EFLMAIL_STORE_INVALID;
      eflmail_stored_account_clear(&account);
   }
   if (!result) {
      rc=sqlite3_prepare_v2(s->db,"SELECT id FROM messages WHERE account_id=? AND provider_id=?",-1,&st,NULL);
      if (rc==SQLITE_OK) { sqlite3_bind_text(st,1,q->source.account_id,-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,2,q->provider_id,-1,SQLITE_TRANSIENT); rc=sqlite3_step(st); }
      if (rc==SQLITE_ROW && id_valid((const char *)sqlite3_column_text(st,0))) memcpy(id,sqlite3_column_text(st,0),33);
      else result=rc==SQLITE_DONE ? EFLMAIL_STORE_STALE : rc==SQLITE_ROW ? EFLMAIL_STORE_SCHEMA : sql_result(rc);
      sqlite3_finalize(st); st=NULL;
   }
   if (!result && q->trash) {
      char source_id[33]={0};int source_result=resolve_message(s,&q->source,q->uid,source_id,NULL);
      if (source_result!=EFLMAIL_STORE_NOT_FOUND) {
         if (source_result) result=source_result;
         else if (strcmp(source_id,id)) result=EFLMAIL_STORE_STALE;
      }
      if (!result) result=retain_drafts(s,q->source.account_id);
   }
   if (!result) result=mailbox_observe_in_transaction(s,q->source.account_id,q->destination,q->destination_validity,&dest);
   if (!result && q->trash) {
      rc=sqlite3_prepare_v2(s->db,"UPDATE mailboxes SET headers_complete=0 WHERE account_id=? AND (id=? OR id=? OR id IN(SELECT mailbox_id FROM memberships WHERE account_id=? AND message_id=?))",-1,&st,NULL);
      if (rc==SQLITE_OK) { sqlite3_bind_text(st,1,q->source.account_id,-1,SQLITE_TRANSIENT);sqlite3_bind_text(st,2,q->source.mailbox_id,-1,SQLITE_TRANSIENT);sqlite3_bind_text(st,3,dest.scope.mailbox_id,-1,SQLITE_TRANSIENT);sqlite3_bind_text(st,4,q->source.account_id,-1,SQLITE_TRANSIENT);sqlite3_bind_text(st,5,id,-1,SQLITE_TRANSIENT);rc=sqlite3_step(st); }
      result=sql_result(rc);sqlite3_finalize(st);st=NULL;
   }
   if (!result) {
      const char *sql=q->trash ? "DELETE FROM memberships WHERE account_id=? AND message_id=?" :
         "DELETE FROM memberships WHERE account_id=? AND message_id=? AND mailbox_id IN(SELECT id FROM mailboxes WHERE account_id=? AND wire_name=?)";
      rc=sqlite3_prepare_v2(s->db,sql,-1,&st,NULL);
      if (rc==SQLITE_OK) { sqlite3_bind_text(st,1,q->source.account_id,-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,2,id,-1,SQLITE_TRANSIENT); if (!q->trash) { sqlite3_bind_text(st,3,q->source.account_id,-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,4,!strcasecmp(q->removed_folder,"INBOX") ? "INBOX" : q->removed_folder,-1,SQLITE_TRANSIENT); } rc=sqlite3_step(st); }
      result=sql_result(rc); sqlite3_finalize(st); st=NULL;
   }
   if (!result) {
      rc=sqlite3_prepare_v2(s->db,"INSERT INTO memberships(account_id,mailbox_id,uidvalidity,generation,uid,message_id,flags,scan_revision) VALUES(?,?,?,?,?,?,?,?) "
         "ON CONFLICT(account_id,mailbox_id,uidvalidity,generation,uid) DO UPDATE SET flags=excluded.flags,scan_revision=excluded.scan_revision WHERE message_id=excluded.message_id",-1,&st,NULL);
      if (rc==SQLITE_OK) { bind_scope(st,1,&dest.scope); sqlite3_bind_int64(st,5,q->destination_uid); sqlite3_bind_text(st,6,id,-1,SQLITE_TRANSIENT); sqlite3_bind_int64(st,7,q->flags); sqlite3_bind_int64(st,8,(sqlite3_int64)dest.scan_revision); rc=sqlite3_step(st); }
      result=sql_result(rc); if (!result && sqlite3_changes(s->db)!=1) result=EFLMAIL_STORE_STALE;
      sqlite3_finalize(st); st=NULL;
   }
   if (!result) {
      rc=sqlite3_prepare_v2(s->db,"UPDATE memberships SET flags=(flags & ~1) | ? WHERE account_id=? AND message_id=?",-1,&st,NULL);
      if (rc==SQLITE_OK) { sqlite3_bind_int(st,1,!!(q->flags&1)); sqlite3_bind_text(st,2,q->source.account_id,-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,3,id,-1,SQLITE_TRANSIENT); rc=sqlite3_step(st); }
      result=sql_result(rc); sqlite3_finalize(st); st=NULL;
   }
   if (!result) {
      rc=sqlite3_prepare_v2(s->db,"UPDATE mailboxes SET headers_complete=0 WHERE account_id=? AND (id=? OR wire_name=?)",-1,&st,NULL);
      if (rc==SQLITE_OK) { sqlite3_bind_text(st,1,q->source.account_id,-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,2,dest.scope.mailbox_id,-1,SQLITE_TRANSIENT); sqlite3_bind_text(st,3,!strcasecmp(q->removed_folder,"INBOX") ? "INBOX" : q->removed_folder,-1,SQLITE_TRANSIENT); rc=sqlite3_step(st); }
      result=sql_result(rc); sqlite3_finalize(st);
   }
   if (!result) result=retain_drafts(s,q->source.account_id);
   return cache_end(s,result,cancel);
}
