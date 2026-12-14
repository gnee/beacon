/* Local header search: no MIME/body reads, cache touches or network requests. */
static char *search_fold(const char *text)
{
   char *input=g_utf8_normalize(text,-1,G_NORMALIZE_ALL_COMPOSE);
   char *fold=input ? g_utf8_casefold(input,-1) : NULL; g_free(input);
   if (!fold) return NULL;
   char *normal=g_utf8_normalize(fold,-1,G_NORMALIZE_ALL_COMPOSE); g_free(fold); return normal;
}
static void search_contains(sqlite3_context *context,int argc,sqlite3_value **argv)
{
   (void)argc; const char *text=(const char *)sqlite3_value_text(argv[0]);
   if (!text || !g_utf8_validate(text,sqlite3_value_bytes(argv[0]),NULL)) { sqlite3_result_error(context,"Invalid stored UTF-8",-1); return; }
   char *fold=search_fold(text);
   sqlite3_result_int(context,fold && strstr(fold,sqlite3_user_data(context))!=NULL); g_free(fold);
}
static int search_cancelled(void *data)
{ const atomic_bool *flag=data; return flag && atomic_load(flag); }
int eflmail_store_header_search(Eflmail_Store *s,const Eflmail_Store_Scope *scope,const char *query,
   uint32_t before,uint64_t revision,size_t limit,const atomic_bool *cancel,Eflmail_Header_Search *out)
{
   if (!owned(s)) return EFLMAIL_STORE_THREAD;
   if (!out) return EFLMAIL_STORE_INVALID;
   memset(out,0,sizeof *out);
   if (s->in_batch || !scope_valid(scope) || !query || !*query || strlen(query)>512 ||
       !g_utf8_validate(query,-1,NULL) || !limit || limit>EFLMAIL_STORE_MESSAGE_PAGE || revision>INT64_MAX) return EFLMAIL_STORE_INVALID;
   if (search_cancelled((void *)cancel)) return EFLMAIL_STORE_CANCELLED;
   char *fold=search_fold(query); if (!fold) return EFLMAIL_STORE_ERROR;
   int rc=sqlite3_create_function_v2(s->db,"eflmail_search_contains",1,SQLITE_UTF8|SQLITE_DETERMINISTIC|SQLITE_DIRECTONLY,
      fold,search_contains,NULL,NULL,NULL);
   int result=sql_result(rc); sqlite3_stmt *st=NULL;
   if (result) { g_free(fold); return result; }
   sqlite3_progress_handler(s->db,500,search_cancelled,(void *)cancel);
   result=execute(s,"BEGIN"); if (result) goto finish;
   result=current_scope(s,scope); if (result) goto done;
   result=state_get(s,scope->account_id,scope->mailbox_id,&out->state); if (result) goto done;
   if (before && out->state.scan_revision!=revision) { result=EFLMAIL_STORE_STALE; goto done; }
   rc=sqlite3_prepare_v2(s->db,"SELECT COUNT(*),COALESCE(SUM(b.scan_revision=?),0),"
      "COALESCE(SUM(EXISTS(SELECT 1 FROM bodies c WHERE c.account_id=b.account_id AND c.message_id=b.message_id)),0) "
      "FROM memberships b WHERE b.account_id=? AND b.mailbox_id=? AND b.uidvalidity=? AND b.generation=?",-1,&st,NULL);
   if (rc==SQLITE_OK) {
      sqlite3_bind_int64(st,1,(sqlite3_int64)out->state.scan_revision); bind_scope(st,2,scope); rc=sqlite3_step(st);
   }
   if (rc==SQLITE_ROW) {
      out->stored_headers=(uint64_t)sqlite3_column_int64(st,0);
      out->confirmed_headers=(uint64_t)sqlite3_column_int64(st,1);
      out->cached_bodies=(uint64_t)sqlite3_column_int64(st,2);
   } else result=sql_result(rc);
   sqlite3_finalize(st); st=NULL; if (result) goto done;
   rc=sqlite3_prepare_v2(s->db,"SELECT b.uid,b.flags,m.id,m.provider_id,m.subject,m.sender,m.date,m.bytes,"
      "EXISTS(SELECT 1 FROM bodies c WHERE c.account_id=m.account_id AND c.message_id=m.id),"
      "EXISTS(SELECT 1 FROM body_protection p WHERE p.account_id=m.account_id AND p.message_id=m.id),"
      "EXISTS(SELECT 1 FROM body_errors e WHERE e.account_id=m.account_id AND e.message_id=m.id) "
      "FROM memberships b JOIN messages m ON m.account_id=b.account_id AND m.id=b.message_id "
      "WHERE b.account_id=? AND b.mailbox_id=? AND b.uidvalidity=? AND b.generation=? AND b.uid<? "
      "AND (eflmail_search_contains(m.subject) OR eflmail_search_contains(m.sender)) ORDER BY b.uid DESC LIMIT ?",-1,&st,NULL);
   if (rc==SQLITE_OK) {
      bind_scope(st,1,scope); sqlite3_bind_int64(st,5,before ? before : (sqlite3_int64)UINT32_MAX+1);
      sqlite3_bind_int(st,6,(int)limit+1);
      while ((rc=sqlite3_step(st))==SQLITE_ROW) {
         if (out->page.count==limit) { out->has_more=1; break; }
         Eflmail_Stored_Message *m=&out->page.rows[out->page.count++];
         const char *id=(const char *)sqlite3_column_text(st,2),*provider=(const char *)sqlite3_column_text(st,3);
         const char *subject=(const char *)sqlite3_column_text(st,4),*sender=(const char *)sqlite3_column_text(st,5),*date=(const char *)sqlite3_column_text(st,6);
         if (!id_valid(id) || !provider_valid(provider) || !subject || !sender || !date) { result=EFLMAIL_STORE_SCHEMA; break; }
         memcpy(m->id,id,33); m->uid=(uint32_t)sqlite3_column_int64(st,0); m->flags=(uint32_t)sqlite3_column_int64(st,1);
         m->subject=strdup(subject); m->sender=strdup(sender); m->date=strdup(date); m->provider_id=provider ? strdup(provider) : NULL;
         m->size=(uint64_t)sqlite3_column_int64(st,7); m->body_cached=sqlite3_column_int(st,8);
         m->body_pinned=sqlite3_column_int(st,9); m->body_blocked=sqlite3_column_int(st,10);
         if (!m->subject || !m->sender || !m->date || (provider && !m->provider_id)) { result=EFLMAIL_STORE_ERROR; break; }
      }
   }
   if (!result && rc!=SQLITE_DONE && !(rc==SQLITE_ROW && out->has_more)) result=sql_result(rc);
done:
   sqlite3_finalize(st); st=NULL;
   if (search_cancelled((void *)cancel)) result=EFLMAIL_STORE_CANCELLED;
   sqlite3_progress_handler(s->db,0,NULL,NULL);
   if (!result) result=execute(s,"COMMIT");
   if (result) execute(s,"ROLLBACK");
finish:
   sqlite3_progress_handler(s->db,0,NULL,NULL);
   sqlite3_create_function_v2(s->db,"eflmail_search_contains",1,SQLITE_UTF8,NULL,NULL,NULL,NULL,NULL); g_free(fold);
   if (result) { eflmail_message_page_clear(&out->page); memset(out,0,sizeof *out); }
   return result;
}
