/* Explicit UID-scoped \Seen operation. Normal browsing remains EXAMINE/PEEK.
 * One in-flight action, never persisted/replayed as a network write. */
static int action_flag(const char *text,const char *list,const char *flag,int *found)
{
   *found=0; const char *p=text ? strcasestr(text,list) : NULL;
   if (!p || (p!=text && p[-1]!=' ' && p[-1]!='(')) return 0;
   p+=strlen(list);
   while (*p && *p!=')') {
      while (*p==' ' || *p=='\t') p++;
      const char *start=p; while (*p && *p!=')' && *p!=' ' && *p!='\t') p++;
      if ((size_t)(p-start)==strlen(flag) && !strncasecmp(start,flag,p-start)) *found=1;
   }
   return *p==')';
}
static uint32_t action_uid(const char *text,int *seen)
{
   /* UID is a top-level FETCH attribute, never a keyword inside FLAGS. */
   int depth=0,quoted=0,found=0,flags=0; uint32_t uid=0;
   *seen=0;
   for (const char *p=text ? text : "";*p;p++) {
      if (quoted) {
         if (*p=='\\' && p[1]) p++;
         else if (*p=='"') quoted=0;
         continue;
      }
      if (*p=='"') { quoted=1; continue; }
      if (*p=='(') { depth++; continue; }
      if (*p==')') { if (--depth<0) return 0; continue; }
      if (depth==1 && (p==text || p[-1]=='(' || p[-1]==' ') && !strncasecmp(p,"FLAGS (",7)) {
         if (flags || !action_flag(p,"FLAGS (","\\Seen",seen)) return 0;
         flags=1;
      }
      if (depth==1 && (p==text || p[-1]=='(' || p[-1]==' ') && !strncasecmp(p,"UID ",4)) {
         if (found || p[4]<'0' || p[4]>'9') return 0;
         char *end=NULL; errno=0; unsigned long long value=strtoull(p+4,&end,10);
         if (errno || !value || value>UINT32_MAX || (*end!=' ' && *end!=')')) return 0;
         uid=(uint32_t)value; found=1; p=end-1;
      }
   }
   return !depth && !quoted && found && flags ? uid : 0;
}
static void label_destination(Eflmail_Connection *);
static int label_response(Eflmail_Connection *,Eflmail_Imap_Response *);
static int label_preflight(Eflmail_Connection *,const char *);
static const char *label_attribute(const char *,const char *);
static int label_contains(Eina_List *,const char *);
static void label_reconcile(Eflmail_Connection *);
static void action_report(Eflmail_Connection *c,Eflmail_Action_Result result)
{
   uint64_t serial=c->action_serial; uint32_t uid=c->action_uid; int seen=c->action_seen;
   int kind=c->action_kind;
   Eflmail_Label_Result report={.serial=serial,.uid=uid,.action=(Eflmail_Label_Action)kind,.result=result,
      .provider_id=c->action_gmid,.removed_folder=kind==EFLMAIL_LABEL_TRASH ? c->mailbox : c->action_target,.destination=c->action_destination,
      .destination_validity=c->action_dest_validity,.destination_uid=c->action_dest_uid,.flags=c->action_dest_flags,.reconciliation=c->action_reconcile};
   if (kind && c->state==ST_FAILED && c->action_store_sent && !c->action_reconcile) {
      free(c->verify_target); free(c->verify_destination);
      char *old; EINA_LIST_FREE(c->verify_labels,old) free(old);
      c->verify_kind=kind; c->verify_uid=uid; memcpy(c->verify_gmid,c->action_gmid,21);
      c->verify_target=strdup(c->action_target); c->verify_destination=strdup(c->action_destination);
      c->verify_labels=c->action_labels; c->action_labels=NULL;
   }
   char *target=c->action_target,*destination=c->action_destination,*label;
   c->action_target=c->action_destination=NULL;
   EINA_LIST_FREE(c->action_labels,label) free(label);
   c->action_pending=0; c->action_uid=0; c->action_store_sent=0; c->action_kind=0; c->action_reconcile=0;
   if (kind) { if (c->cbs.on_labels) c->cbs.on_labels(c->cbs.user_data,&report); }
   else if (c->cbs.on_seen) c->cbs.on_seen(c->cbs.user_data,serial,uid,seen,result);
   free(target); free(destination);
}
static void action_observe_selection(Eflmail_Connection *c,const char *text)
{
   if (!text) return;
   const char *p=text;
   while ((p=strcasestr(p,"[UIDVALIDITY "))) {
      p+=13; char *end=NULL; errno=0; unsigned long long value=strtoull(p,&end,10);
      if (!*p || *p<'0' || *p>'9' || errno || end==p || *end!=']' || !value || value>UINT32_MAX ||
          (c->action_selected_validity && c->action_selected_validity!=value)) c->action_select_invalid=1;
      else c->action_selected_validity=(uint32_t)value;
      if (end==p) break;
      p=end;
   }
   if (strcasestr(text,"[READ-ONLY]")) c->action_writable=-1;
   else if (strcasestr(text,"[READ-WRITE]") && c->action_writable>=0) c->action_writable=1;
   int allowed=0;
   if (action_flag(text,"[PERMANENTFLAGS (","\\Seen",&allowed)) c->action_permanent=allowed;
}
static void action_restore(Eflmail_Connection *c,Eflmail_Action_Result result)
{
   c->action_result=result;
   char *name=quote(c->mailbox); if (!name) { transient_fail(c,"Could not restore read-only folder"); return; }
   c->action_selected_validity=0; c->action_select_invalid=0; c->action_writable=0;
   c->state=ST_ACTION_RESTORE; send_line(c,"A014 EXAMINE %s\r\n",name); free(name); arm_timeout(c);
}
static void action_begin(Eflmail_Connection *c)
{
   if (c->action_cancel || c->queued_mailbox || c->refresh_needed || c->history_serial!=c->action_serial || c->uidvalidity!=c->action_validity) {
      action_report(c,EFLMAIL_ACTION_CANCELLED); run_queued(c); return;
   }
   char *name=quote(c->mailbox); if (!name) { action_report(c,EFLMAIL_ACTION_FAILED); run_queued(c); return; }
   if (c->monitor) ecore_timer_del(c->monitor);
   c->monitor=NULL; c->action_selected_validity=0; c->action_select_invalid=0; c->action_writable=0; c->action_permanent=0;
   c->state=ST_ACTION_SELECT; send_line(c,"A010 SELECT %s\r\n",name); free(name); arm_timeout(c);
   set_status(c,c->action_kind==EFLMAIL_LABEL_TRASH ? "Moving message to Trash…" : c->action_kind ? "Updating message location…" : "Updating read state…");
}
static void action_fetch(Eflmail_Connection *c,int verify)
{
   c->action_found=0; c->state=verify ? ST_ACTION_VERIFY : ST_ACTION_FETCH;
   send_line(c,"%s UID FETCH %u (UID FLAGS%s)\r\n",verify ? "A013" : "A011",c->action_uid,c->action_kind ? " X-GM-MSGID X-GM-LABELS" : ""); arm_timeout(c);
}
static int action_response(Eflmail_Connection *c,Eflmail_Imap_Response *r)
{
   if (c->state<ST_ACTION_SELECT || c->state>ST_ACTION_RESTORE) return 0;
   if (c->state>=ST_ACTION_DEST_SELECT && c->state<=ST_ACTION_DEST_FETCH) return label_response(c,r);
   if (r->kind==EFLMAIL_IMAP_UNTAGGED) {
      if (!strcasecmp(r->name,"BYE")) { transient_fail(c,"Server closed the read-state operation"); return 1; }
      if (!strcasecmp(r->name,"OK") && (c->state==ST_ACTION_SELECT || c->state==ST_ACTION_RESTORE)) action_observe_selection(c,r->rest);
      if (!strcasecmp(r->name,"EXISTS") && r->number>=0 && (unsigned long)r->number<=UINT32_MAX) {
         if ((unsigned long)r->number!=c->exists) c->refresh_needed=1;
         c->exists=(unsigned long)r->number;
      }
      if (!strcasecmp(r->name,"EXPUNGE")) c->refresh_needed=1;
      if (!strcasecmp(r->name,"FETCH") && (c->state==ST_ACTION_FETCH || c->state==ST_ACTION_VERIFY)) {
         int seen=0;
         if (action_uid(r->rest,&seen)!=c->action_uid) {
            if (!r->literal && label_attribute(r->rest,"FLAGS")) flags_refresh_pending(c);
            return 1;
         }
         if (r->literal) {
            transient_fail(c,"Invalid read-state verification"); return 1;
         }
         if (c->action_kind && !label_preflight(c,r->rest)) { c->action_found=0; return 1; }
         c->action_found=1; c->action_observed=seen;
      }
      else if (!strcasecmp(r->name,"FETCH") && !r->literal && label_attribute(r->rest,"FLAGS")) flags_refresh_pending(c);
      return 1;
   }
   if (r->kind!=EFLMAIL_IMAP_TAGGED) { transient_fail(c,"Invalid read-state response"); return 1; }
   const char *tag=c->state==ST_ACTION_SELECT ? "A010" : c->state==ST_ACTION_FETCH ? "A011" :
      c->state==ST_ACTION_STORE ? "A012" : c->state==ST_ACTION_VERIFY ? "A013" : "A014";
   if (strcmp(r->tag,tag)) { transient_fail(c,"Unexpected read-state command reply"); return 1; }
   if (c->state==ST_ACTION_SELECT || c->state==ST_ACTION_RESTORE) {
      action_observe_selection(c,r->rest);
      if (strcasecmp(r->name,"OK") || c->action_select_invalid || c->action_selected_validity!=c->action_validity) {
         transient_fail(c,"Folder identity or access changed during read-state update"); return 1;
      }
      if (c->state==ST_ACTION_RESTORE) {
         if (c->action_writable!=-1) { transient_fail(c,"Read-only folder restoration not confirmed"); return 1; }
         Eflmail_Action_Result result=c->action_result;
         c->state=ST_READY; cancel_timeout(c);
         int label_action=c->action_kind;
         /* A dirty snapshot is refreshed on the next monitor turn. Let the
          * result callback close/cancel first, without starting an unread reply
          * in a session that the caller has just finished. Explicit navigation
          * already queued by the caller retains its usual priority. */
         action_report(c,result);
         if (!label_action) run_queued(c); /* label UI mirrors, then explicitly reloads */
         return 1;
      }
      if (c->action_cancel || c->queued_mailbox || c->refresh_needed) action_restore(c,EFLMAIL_ACTION_CANCELLED);
      else if (c->action_writable!=1 || (!c->action_kind && !c->action_permanent)) action_restore(c,EFLMAIL_ACTION_FAILED);
      else action_fetch(c,0);
   } else if (c->state==ST_ACTION_FETCH) {
      if (c->action_cancel || c->queued_mailbox) action_restore(c,EFLMAIL_ACTION_CANCELLED);
      else if (strcasecmp(r->name,"OK") || !c->action_found) action_restore(c,EFLMAIL_ACTION_FAILED);
      else if (c->action_kind) {
         int present=label_contains(c->action_labels,c->action_target);
         if (present==(c->action_kind==EFLMAIL_LABEL_TRASH)) label_destination(c);
         else {
            char *label=quote(c->action_target);
            if (!label) { action_restore(c,EFLMAIL_ACTION_FAILED); return 1; }
            c->action_store_sent=1; c->state=ST_ACTION_STORE;
            send_line(c,"A012 UID STORE %u %cX-GM-LABELS (%s)\r\n",c->action_uid,c->action_kind==EFLMAIL_LABEL_TRASH ? '+' : '-',label); free(label); arm_timeout(c);
         }
      }
      else if (c->action_observed==c->action_seen) action_restore(c,EFLMAIL_ACTION_CONFIRMED);
      else {
         c->action_store_sent=1; c->state=ST_ACTION_STORE;
         send_line(c,"A012 UID STORE %u %cFLAGS.SILENT (\\Seen)\r\n",c->action_uid,c->action_seen ? '+' : '-'); arm_timeout(c);
      }
   } else if (c->state==ST_ACTION_STORE) {
      if (strcasecmp(r->name,"OK")) action_restore(c,EFLMAIL_ACTION_FAILED);
      else if (c->action_kind) label_destination(c);
      else action_fetch(c,1);
   } else if (c->state==ST_ACTION_VERIFY) {
      action_restore(c,!strcasecmp(r->name,"OK") && c->action_found && c->action_observed==c->action_seen ?
         EFLMAIL_ACTION_CONFIRMED : EFLMAIL_ACTION_UNCERTAIN);
   }
   return 1;
}
int eflmail_connection_set_seen(Eflmail_Connection *c,uint64_t serial,uint32_t validity,uint32_t uid,int seen)
{
   if (!c || !c->svr || !c->mailbox || !serial || serial!=c->history_serial || !validity || validity!=c->uidvalidity || !uid ||
       (seen!=0 && seen!=1) || c->action_pending || c->history_wait || c->refresh_needed || c->queued_mailbox || c->queued_uid ||
       (c->state!=ST_READY && c->state!=ST_IDLE_START && c->state!=ST_IDLE_ACTIVE && c->state!=ST_IDLE_STOP)) return -1;
   c->action_pending=1; c->action_cancel=0; c->action_store_sent=0;
   c->action_uid=uid; c->action_serial=serial; c->action_validity=validity; c->action_seen=seen;
   if (c->state==ST_READY) action_begin(c); else stop_idle(c);
   return c->state==ST_FAILED ? -1 : 0;
}
int eflmail_connection_seen_busy(const Eflmail_Connection *c) { return c && c->action_pending; }
int eflmail_connection_seen_ready(const Eflmail_Connection *c)
{
   return c && c->svr && c->mailbox && c->uidvalidity && !c->action_pending && !c->history_wait &&
      !c->refresh_needed && !c->queued_mailbox && !c->queued_uid && (c->state==ST_READY ||
      c->state==ST_IDLE_START || c->state==ST_IDLE_ACTIVE || c->state==ST_IDLE_STOP);
}

#include "imap_labels.inc"
