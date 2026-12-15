/* Per-editor OAuth lifetime; no shared main-window connection/token state. */
static void google_settings_clear(Eflmail_Compose *c)
{
   Eflmail_OAuth_Config *o=&c->google_options.oauth;
   free((char *)o->authorize_url);free((char *)o->token_url);free((char *)o->userinfo_url);
   free((char *)o->revoke_url);free((char *)o->ca_file);free((char *)c->google_options.directory);
   memset(&c->google_options,0,sizeof c->google_options);
}
int eflmail_compose_google_set(Eflmail_Compose *c,const Eflmail_Google_Options *options)
{
   if (!c || !options || !c->drafts || !*c->draft_account || !c->account.username || c->dirty || c->result ||
       c->google_enabled || c->draft_busy || c->account.smtp_tls!=1) return -1;
   c->google_options.oauth.request_timeout=options->oauth.request_timeout;
   c->google_options.oauth.authorization_timeout=options->oauth.authorization_timeout;
#define COPY(field) do { if (options->oauth.field && !(c->google_options.oauth.field=strdup(options->oauth.field))) goto failed; } while (0)
   COPY(authorize_url);COPY(token_url);COPY(userinfo_url);COPY(revoke_url);COPY(ca_file);
#undef COPY
   if (options->directory && !(c->google_options.directory=strdup(options->directory))) goto failed;
   c->google_options.oauth.login_hint=c->account.username;
   c->google_enabled=1;return 0;
failed:
   google_settings_clear(c);return -1;
}
static void google_released(void *data)
{
   Eflmail_Compose *c=data;c->google_cleanup=NULL;
   eflmail_google_free(c->google);c->google=NULL;
   if (c->close_after_save && !c->draft_busy && !c->send_committed) eflmail_compose_request_close(c);
}
static void google_cancel_refresh(Eflmail_Compose *c)
{
   if (!c->google_pending) return;
   if (c->google_cleanup) { ecore_job_del(c->google_cleanup);c->google_cleanup=NULL; }
   eflmail_google_free(c->google);c->google=NULL;c->google_pending=c->google_token_ready=0;
   eflmail_smtp_free(c->smtp);c->smtp=NULL;c->result=0;
   show_status(c,"Submission cancelled before connecting. Local draft retained.");
}
static void google_refreshed(void *data,const Eflmail_Google_Result *result,const char *error)
{
   Eflmail_Compose *c=data;c->google_pending=0;
   /* Release the borrowed token after the callback returns, including errors. */
   c->google_cleanup=ecore_job_add(google_released,c);
   int valid=!error && result && !result->revoked && result->access_token && *result->access_token &&
      result->email && !strcasecmp(result->email,c->account.username) &&
      !strcmp(result->account_id,c->draft_account) && result->expires_at>time(NULL)+60;
   if (!valid || !c->send_allowed || c->close_after_save || !draft_matches(c,&c->baseline)) {
      c->result=0;eflmail_smtp_free(c->smtp);c->smtp=NULL;
      show_status(c,error ? error : !valid ? "OAuth account or token lifetime mismatch. Nothing sent." :
         "Submission cancelled before connecting. Review the saved draft before sending again.");
      draft_controls(c);return;
   }
   const Eflmail_Signature *signature=&c->baseline.signature;
   char *plain=eflmail_signature_plain(signature,c->baseline.body),*unsigned_html=eflmail_rich_has_formatting(c->baseline.body_markup) ? eflmail_rich_to_html(c->baseline.body_markup) : NULL;
   if (eflmail_rich_has_formatting(c->baseline.body_markup) && !unsigned_html) { free(plain);c->result=0;show_status(c,"Could not prepare formatted OAuth submission.");draft_controls(c);return; }
   char *html=eflmail_signature_html(signature,unsigned_html,c->baseline.body_markup);free(unsigned_html);
   if (!plain || (signature->identity && *signature->html && !html)) { free(plain);free(html);c->result=0;show_status(c,"Could not prepare signature for OAuth submission.");draft_controls(c);return; }
   Eflmail_Submission message={.from=c->baseline.from,.to=c->baseline.to,.cc=c->baseline.cc,.bcc=c->baseline.bcc,
      .subject=c->baseline.subject,.body=plain,.html_body=html,.signature=signature,.in_reply_to=c->baseline.in_reply_to,.references=c->baseline.references,
      .attachments=c->baseline.attachments,.attachment_count=c->baseline.attachment_count};
   char id[64];snprintf(id,sizeof id,"<%s@eflmail.local>",c->attempt);message.message_id=id;
   Eflmail_Smtp_Cbs cb={.data=c,.status=show_status,.done=done};char *failure=NULL;
   eflmail_smtp_free(c->smtp);
   c->smtp=eflmail_smtp_new_oauth_message(&c->account,result->access_token,&message,&cb,&failure);
   free(plain);free(html);
   if (!c->smtp) {
      c->result=0;show_status(c,failure ? failure : "Could not prepare OAuth submission");free(failure);draft_controls(c);return;
   }
   c->google_expiry=result->expires_at;c->google_token_ready=1;send_prepared(c);
}
static void google_refresh(Eflmail_Compose *c)
{
   if (c->google_pending) return;
   if (c->google_cleanup) { ecore_job_del(c->google_cleanup);c->google_cleanup=NULL; }
   eflmail_google_free(c->google);c->google=NULL;
   char *error=NULL;c->google_pending=1;c->result=1;
   show_status(c,"Refreshing authorization for this draft's Google account…");draft_controls(c);
   c->google=eflmail_google_start(&c->google_options,EFLMAIL_GOOGLE_CONNECT,google_refreshed,c,&error);
   if (!c->google) {
      c->google_pending=0;c->result=0;show_status(c,error ? error : "Could not refresh Google authorization");free(error);draft_controls(c);
   }
}
