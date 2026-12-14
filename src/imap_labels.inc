/* Gmail label actions verified by canonical identity in a discovered mailbox. */
unsigned eflmail_connection_folder_role(const Eflmail_Connection *c,const char *name)
{
   if (!c || !name) return 0;
   unsigned n=0; for (Eina_List *l=c->folders;l;l=eina_list_next(l),n++) if (!strcmp(eina_list_data_get(l),name)) return c->folder_roles[n];
   return 0;
}
static const char *label_destination_name(const Eflmail_Connection *c,unsigned role)
{
   const char *name=NULL; unsigned n=0;
   for (Eina_List *l=c->folders;l;l=eina_list_next(l),n++) if (c->folder_roles[n]&role) {
      if (name || c->folder_roles[n]!=role) return NULL;
      name=eina_list_data_get(l);
   }
   return name;
}
int eflmail_connection_labels_available(const Eflmail_Connection *c,Eflmail_Label_Action action)
{
   unsigned destination=action==EFLMAIL_LABEL_TRASH ? EFLMAIL_FOLDER_TRASH : EFLMAIL_FOLDER_ALL;
   if (!c || !c->supports_gmail || !c->mailbox || !label_destination_name(c,destination)) return 0;
   unsigned role=eflmail_connection_folder_role(c,c->mailbox);
   if (role&(EFLMAIL_FOLDER_TRASH|EFLMAIL_FOLDER_JUNK|EFLMAIL_FOLDER_DRAFTS)) return 0;
   if (action==EFLMAIL_LABEL_TRASH) return strcmp(c->mailbox,label_destination_name(c,destination))!=0;
   if (action==EFLMAIL_LABEL_ARCHIVE) return 1;
   return action==EFLMAIL_LABEL_REMOVE && !role && strcasecmp(c->mailbox,"INBOX") &&
      strncmp(c->mailbox,"[Gmail]",7) && strncmp(c->mailbox,"[GoogleMail]",12);
}
static const char *label_attribute(const char *text,const char *name)
{
   int depth=0,quoted=0; const char *found=NULL; size_t length=strlen(name);
   for (const char *p=text ? text : "";*p;p++) {
      if (quoted) { if (*p=='\\' && p[1]) p++; else if (*p=='"') quoted=0; continue; }
      if (*p=='"') { quoted=1; continue; }
      if (*p=='(') { depth++; continue; }
      if (*p==')') { if (--depth<0) return NULL; continue; }
      if (depth==1 && (p==text || p[-1]=='(' || p[-1]==' ') && !strncasecmp(p,name,length) && p[length]==' ') {
         if (found) return NULL;
         found=p;
      }
   }
   return !depth && !quoted ? found : NULL;
}
static Eina_List *label_list(const char *text,int *valid)
{
   *valid=0; const char *p=label_attribute(text,"X-GM-LABELS"); Eina_List *labels=NULL;
   if (!p) return NULL;
   p+=12; if (*p++!='(') return NULL;
   for (unsigned n=0;n<=1024;n++) {
      while (*p==' ') p++;
      if (*p==')') { *valid=1; return labels; }
      if (n==1024 || !*p || *p=='{' || *p=='(') break;
      char value[8193]; size_t length=0;
      if (*p=='"') {
         p++;
         while (*p && *p!='"' && length<8192) { if (*p=='\\' && p[1]) p++; value[length++]=*p++; }
         if (*p++!='"') break;
      } else {
         while (*p && *p!=' ' && *p!=')' && length<8192) value[length++]=*p++;
      }
      if (!length || (*p!=' ' && *p!=')')) break;
      value[length]=0; labels=eina_list_append(labels,strdup(value));
   }
   char *label; EINA_LIST_FREE(labels,label) free(label); return NULL;
}
static int label_contains(Eina_List *labels,const char *value)
{
   for (Eina_List *l=labels;l;l=eina_list_next(l)) {
      const char *label=eina_list_data_get(l);
      if (value[0]=='\\' ? !strcasecmp(label,value) : !strcmp(label,value)) return 1;
   }
   return 0;
}
static int label_preflight(Eflmail_Connection *c,const char *text)
{
   const char *p=label_attribute(text,"X-GM-MSGID"); char *gmid=p ? gmail_identifier(p) : NULL;
   int valid=0,draft=0; Eina_List *labels=label_list(text,&valid);
   const char *flags=label_attribute(text,"FLAGS");
   int ok=valid && gmid && !strcmp(gmid,c->action_gmid) && flags && action_flag(flags,"FLAGS (","\\Draft",&draft) && !draft && !label_contains(labels,"\\Drafts") && !label_contains(labels,"\\Trash");
   free(gmid);
   if (ok) { char *old; EINA_LIST_FREE(c->action_labels,old) free(old); c->action_labels=labels; }
   else { char *label; EINA_LIST_FREE(labels,label) free(label); }
   return ok;
}
static void label_destination(Eflmail_Connection *c)
{
   char *name=quote(c->action_destination);
   if (!name) { action_restore(c,EFLMAIL_ACTION_UNCERTAIN); return; }
   c->action_selected_validity=0; c->action_select_invalid=0; c->action_writable=0;
   c->state=ST_ACTION_DEST_SELECT; send_line(c,"A015 EXAMINE %s\r\n",name); free(name); arm_timeout(c);
}
static int label_response(Eflmail_Connection *c,Eflmail_Imap_Response *r)
{
   if (r->kind==EFLMAIL_IMAP_UNTAGGED) {
      if (!strcasecmp(r->name,"BYE")) { transient_fail(c,"Label operation disconnected"); return 1; }
      if (c->state==ST_ACTION_DEST_SELECT && !strcasecmp(r->name,"OK")) action_observe_selection(c,r->rest);
      if (c->state==ST_ACTION_DEST_SEARCH && !strcasecmp(r->name,"SEARCH")) {
         const char *p=r->rest ? r->rest : ""; while (*p==' ') p++;
         if (*p) {
            char *end=NULL; errno=0; unsigned long long uid=strtoull(p,&end,10);
            while (*end==' ') end++;
            if (*p<'0' || *p>'9' || errno || !uid || uid>UINT32_MAX || *end || c->action_dest_matches) c->action_dest_matches=2;
            else { c->action_dest_matches=1; c->action_dest_uid=(uint32_t)uid; }
         }
      }
      if (c->state==ST_ACTION_DEST_FETCH && !strcasecmp(r->name,"FETCH")) {
         int seen=0; uint32_t uid=action_uid(r->rest,&seen);
         if (uid!=c->action_dest_uid) { if (!r->literal && label_attribute(r->rest,"FLAGS")) flags_refresh_pending(c);return 1; }
         const char *p=label_attribute(r->rest,"X-GM-MSGID"); char *gmid=p ? gmail_identifier(p) : NULL;
         int valid=0; Eina_List *labels=label_list(r->rest,&valid);
         int trash=c->action_kind==EFLMAIL_LABEL_TRASH;
         int ok=!r->literal && valid && gmid && !strcmp(gmid,c->action_gmid) &&
            (trash ? label_contains(labels,"\\Trash") && !label_contains(labels,"\\Drafts") : !label_contains(labels,c->action_target) && !label_contains(labels,"\\Trash"));
         for (Eina_List *l=c->action_labels;ok && !trash && l;l=eina_list_next(l)) {
            const char *label=eina_list_data_get(l);
            if (strcmp(label,c->action_target) && !label_contains(labels,label)) ok=0;
         }
         int draft=0; action_flag(r->rest,"FLAGS (","\\Draft",&draft);
         c->action_found=ok && (!trash || !draft);
         c->action_dest_flags=(seen ? 1u : 0)|(draft ? 2u : 0);
         char *label; EINA_LIST_FREE(labels,label) free(label); free(gmid);
      }
      return 1;
   }
   const char *tag=c->state==ST_ACTION_DEST_SELECT ? "A015" : c->state==ST_ACTION_DEST_SEARCH ? "A016" : "A017";
   if (r->kind!=EFLMAIL_IMAP_TAGGED || strcmp(r->tag,tag)) { transient_fail(c,"Invalid label verification reply"); return 1; }
   if (strcasecmp(r->name,"OK")) { action_restore(c,EFLMAIL_ACTION_UNCERTAIN); return 1; }
   if (c->state==ST_ACTION_DEST_SELECT) {
      action_observe_selection(c,r->rest);
      if (c->action_select_invalid || !c->action_selected_validity || c->action_writable!=-1) { action_restore(c,EFLMAIL_ACTION_UNCERTAIN); return 1; }
      c->action_dest_validity=c->action_selected_validity; c->action_dest_matches=0; c->action_dest_uid=0;
      c->state=ST_ACTION_DEST_SEARCH; send_line(c,"A016 UID SEARCH X-GM-MSGID %s\r\n",c->action_gmid); arm_timeout(c);
   } else if (c->state==ST_ACTION_DEST_SEARCH) {
      if (c->action_dest_matches!=1) { action_restore(c,EFLMAIL_ACTION_UNCERTAIN); return 1; }
      c->action_found=0; c->state=ST_ACTION_DEST_FETCH;
      send_line(c,"A017 UID FETCH %u (UID FLAGS X-GM-MSGID X-GM-LABELS)\r\n",c->action_dest_uid); arm_timeout(c);
   } else action_restore(c,c->action_found ? EFLMAIL_ACTION_CONFIRMED : EFLMAIL_ACTION_UNCERTAIN);
   return 1;
}
int eflmail_connection_labels(Eflmail_Connection *c,uint64_t serial,uint32_t validity,uint32_t uid,const char *gmid,Eflmail_Label_Action action)
{
   if (!eflmail_connection_seen_ready(c) || !eflmail_connection_labels_available(c,action) || serial!=c->history_serial ||
       !serial || validity!=c->uidvalidity || !uid || !gmid || !*gmid || strlen(gmid)>20 || gmid[0]=='0' || strspn(gmid,"0123456789")!=strlen(gmid) ||
       (strlen(gmid)==20 && strcmp(gmid,"18446744073709551615")>0)) return -1;
   c->action_target=strdup(action==EFLMAIL_LABEL_TRASH ? "\\Trash" : action==EFLMAIL_LABEL_ARCHIVE ? "\\Inbox" : c->mailbox);
   c->action_destination=strdup(label_destination_name(c,action==EFLMAIL_LABEL_TRASH ? EFLMAIL_FOLDER_TRASH : EFLMAIL_FOLDER_ALL));
   c->action_kind=action; memcpy(c->action_gmid,gmid,strlen(gmid)+1);
   c->action_reconcile=0;
   c->action_pending=1; c->action_cancel=0; c->action_store_sent=0;
   c->action_serial=serial; c->action_validity=validity; c->action_uid=uid;
   if (c->state==ST_READY) action_begin(c); else stop_idle(c);
   return c->state==ST_FAILED ? -1 : 0;
}
static void label_reconcile(Eflmail_Connection *c)
{
   /* Interrupted writes are never replayed: only EXAMINE/SEARCH/FETCH. */
   c->action_kind=c->verify_kind; c->verify_kind=0; c->action_reconcile=1;
   c->action_pending=1; c->action_store_sent=0; c->action_cancel=0;
   c->action_uid=c->verify_uid; c->action_validity=c->uidvalidity; c->action_serial=c->history_serial;
   memcpy(c->action_gmid,c->verify_gmid,21);
   c->action_target=c->verify_target; c->verify_target=NULL;
   c->action_destination=c->verify_destination; c->verify_destination=NULL;
   c->action_labels=c->verify_labels; c->verify_labels=NULL;
   const char *destination=label_destination_name(c,c->action_kind==EFLMAIL_LABEL_TRASH ? EFLMAIL_FOLDER_TRASH : EFLMAIL_FOLDER_ALL);
   if (!c->supports_gmail || !destination || strcmp(destination,c->action_destination)) {
      action_report(c,EFLMAIL_ACTION_UNCERTAIN);return;
   }
   label_destination(c);
}

void eflmail_connection_actions_resume(Eflmail_Connection *c)
{
   if (c && c->state==ST_READY) {
      if (c->refresh_needed && !c->queued_mailbox && c->mailbox) c->queued_mailbox=strdup(c->mailbox);
      run_queued(c);
   }
}
