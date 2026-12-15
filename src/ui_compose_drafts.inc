#include "threading.h"
/* Native controls around the worker-only durable draft service. */
static void save_draft_clicked(void *,Evas_Object *,void *);
/* Canonical plain form of the body editor; the same derivation feeds drafts. */
static char *body_plain_capture(Eflmail_Compose *c)
{
   char *markup=eflmail_rich_normalize(elm_entry_entry_get(c->body));
   char *plain=markup ? eflmail_rich_to_plain(markup) : NULL;
   free(markup);
   return plain;
}
char *eflmail_compose_body_html(Eflmail_Compose *c,int *failed)
{
   if (failed) *failed=0;
   if (!c) { if (failed) *failed=1;return NULL; }
   char *markup=eflmail_rich_normalize(elm_entry_entry_get(c->body)),*html=NULL;
   if (!markup) { if (failed) *failed=1;return NULL; }
   if (eflmail_rich_has_formatting(markup) && !(html=eflmail_rich_to_html(markup)) && failed) *failed=1;
   free(markup);
   const Eflmail_Signature *signature=active_signature(c);
   if (signature && signature->html && *signature->html) {
      char *combined=eflmail_signature_html(signature,html,elm_entry_entry_get(c->body));free(html);html=combined;
      if (!html && failed) *failed=1;
   }
   return html;
}
static int draft_capture(Eflmail_Compose *c,Eflmail_Draft *d)
{
   memcpy(d->id,c->draft_id,33);
   d->from=elm_entry_markup_to_utf8(elm_entry_entry_get(c->from));d->to=elm_entry_markup_to_utf8(elm_entry_entry_get(c->to));
   d->cc=elm_entry_markup_to_utf8(elm_entry_entry_get(c->cc));d->bcc=elm_entry_markup_to_utf8(elm_entry_entry_get(c->bcc));
   d->subject=elm_entry_markup_to_utf8(elm_entry_entry_get(c->subject));
   d->body_markup=eflmail_rich_normalize(elm_entry_entry_get(c->body));
   d->body=d->body_markup ? eflmail_rich_to_plain(d->body_markup) : NULL;
   d->in_reply_to=strdup(c->in_reply_to ? c->in_reply_to : "");d->references=strdup(c->thread_references ? c->thread_references : "");
   d->attachments=NULL;d->attachment_count=0;
   if (!d->body || !d->body_markup || eflmail_signature_copy(&d->signature,active_signature(c)) || eflmail_attachment_list_copy(&d->attachments,&d->attachment_count,c->attachments,c->attachment_count)) {
      eflmail_draft_clear(d);return -1;
   }
   return 0;
}
static int draft_matches(Eflmail_Compose *c,const Eflmail_Draft *d)
{
   Eflmail_Draft now={0};if (draft_capture(c,&now)) return 0;
   const char *a[]={now.from,now.to,now.cc,now.bcc,now.subject,now.body,now.body_markup,now.in_reply_to,now.references};
   const char *b[]={d->from,d->to,d->cc,d->bcc,d->subject,d->body,d->body_markup,d->in_reply_to,d->references};int equal=1;
   for (unsigned i=0;i<sizeof a / sizeof *a;i++) if (!a[i] || strcmp(a[i],b[i] ? b[i] : "")) equal=0;
   if (!eflmail_attachment_list_equal(now.attachments,now.attachment_count,d->attachments,d->attachment_count)) equal=0;
   if (!eflmail_signature_equal(&now.signature,&d->signature)) equal=0;
   eflmail_draft_clear(&now);return equal;
}
static void baseline_copy(Eflmail_Compose *c,const Eflmail_Draft *d)
{
   eflmail_draft_clear(&c->baseline);memcpy(c->baseline.id,d->id,33);
   c->baseline.from=strdup(d->from ? d->from : "");c->baseline.to=strdup(d->to ? d->to : "");
   c->baseline.cc=strdup(d->cc ? d->cc : "");c->baseline.bcc=strdup(d->bcc ? d->bcc : "");
   c->baseline.subject=strdup(d->subject ? d->subject : "");c->baseline.body=strdup(d->body ? d->body : "");
   c->baseline.body_markup=strdup(d->body_markup ? d->body_markup : "");
   c->baseline.in_reply_to=strdup(d->in_reply_to ? d->in_reply_to : "");c->baseline.references=strdup(d->references ? d->references : "");
   eflmail_signature_copy(&c->baseline.signature,&d->signature);
   eflmail_attachment_list_copy(&c->baseline.attachments,&c->baseline.attachment_count,d->attachments,d->attachment_count);
}
static void cancel_prepared_send(Eflmail_Compose *c)
{
   if (!c->send_after_save) return;
   c->send_after_save=0;c->send_cancelled=1;if (c->result==1) c->result=0;eflmail_smtp_free(c->smtp);c->smtp=NULL;
}
static void draft_controls(Eflmail_Compose *c)
{
   eflmail_contact_completion_enabled(c->completion,!c->loading && !c->draft_busy && !c->close_after_save && !c->attachment_close_pending && !c->attachment_load && c->result!=1 && c->result!=2 && c->result!=-2);
   if (c->attachments_box) elm_object_disabled_set(c->attachments_box,c->attachment_load!=NULL);
   elm_object_disabled_set(c->save_draft,!c->drafts || c->attachment_load || c->draft_busy || c->result==1 || c->result==2);
   elm_object_disabled_set(c->restore_draft,!c->drafts || c->attachment_load || c->draft_busy || c->dirty || c->result==1 || c->result==-2);
   elm_object_disabled_set(c->new_draft,!c->drafts || c->attachment_load || c->draft_busy || c->dirty || c->result==1 || c->result==-2);
   elm_object_disabled_set(c->send,!c->drafts || !c->send_allowed || c->attachment_load || c->draft_busy || c->result==1 || c->result==2 || c->result==-2);
   elm_object_disabled_set(c->view_sent,!c->google_enabled || c->attachment_load || c->draft_busy || (c->result!=2 && c->result!=-2));
   elm_object_tooltip_text_set(c->send,c->result==-2 ? "Delivery outcome uncertain; sending from this editor is blocked." :
      !c->send_allowed ? "Sending is unavailable for this account or connection. Local drafts can be saved." :
      c->drafts && c->dirty ? "Your draft will be saved locally before submission." : "Submit this message to the configured server.");
   if (c->draft_list) elm_object_disabled_set(c->draft_list,c->attachment_load || c->draft_busy || c->dirty || c->result==1 || c->result==-2);
   if (c->draft_more && (c->attachment_load || c->draft_busy || c->dirty || c->result==1 || c->result==-2)) elm_object_disabled_set(c->draft_more,EINA_TRUE);
   Evas_Object *entries[]={c->from,c->to,c->cc,c->bcc,c->subject,c->body};
   for (unsigned i=0;i<6;i++) elm_object_disabled_set(entries[i],c->loading || c->attachment_close_pending || c->close_after_save || c->result==1 || c->result==2 || c->result==-2);
   if (c->attach_button) elm_object_disabled_set(c->attach_button,c->loading || c->attachment_close_pending || c->close_after_save || c->attachment_load || c->draft_busy || c->result==1 || c->result==2 || c->result==-2);
   signature_controls(c);
   format_controls(c);
}
static void draft_changed(void *data,Evas_Object *obj,void *event)
{
   Eflmail_Compose *c=data; (void)obj;(void)event;
   if (c->loading) return;
   c->revision++;if (!c->dirty) c->dirty=!draft_matches(c,&c->baseline);draft_controls(c);
}
static void compose_text(Evas_Object *entry,const char *text)
{
   char *markup=elm_entry_utf8_to_markup(text ? text : "");elm_entry_entry_set(entry,markup ? markup : "");free(markup);
}
static int compose_body_text(Eflmail_Compose *c,const char *plain,const char *markup)
{
   char *normal=markup ? eflmail_rich_normalize(markup) : eflmail_rich_from_plain(plain ? plain : "");
   if (!normal) return -1;
   elm_entry_entry_set(c->body,normal);
   free(normal);
   return 0;
}
static void draft_popup_deleted(void *data,Evas *evas,Evas_Object *obj,void *event)
{
   Eflmail_Compose *c=data;(void)evas;(void)obj;(void)event;c->draft_popup=c->draft_list=c->draft_more=NULL;
}
static void draft_chosen(void *data,Evas_Object *obj,void *event)
{
   Eflmail_Compose *c=data;(void)obj;
   Elm_Object_Item *item=event; const char *id=elm_object_item_data_get(item);
   if (!id || c->attachment_load || c->draft_busy || c->result==1 || c->result==-2) return;
   c->dirty=!draft_matches(c,&c->baseline);if (c->dirty) { draft_controls(c);return; }
   char chosen[33];memcpy(chosen,id,33);
   if (eflmail_drafts_load(c->drafts,chosen)<0) { show_status(c,"Could not start restoring the draft");return; }
   c->draft_operation=EFLMAIL_DRAFT_LOAD;c->draft_busy=c->loading=1;elm_object_disabled_set(c->draft_list,EINA_TRUE);draft_controls(c);show_status(c,"Restoring local draft…");
}
static void draft_item_deleted(void *data,Evas_Object *obj,void *event)
{ (void)obj;(void)event;free(data); }
static void draft_list_request(Eflmail_Compose *c,const char *after)
{
   if (c->attachment_load || c->draft_busy || c->dirty || c->result==1 || c->result==-2) return;
   if (eflmail_drafts_list(c->drafts,after)<0) { show_status(c,"Could not list saved drafts");return; }
   c->draft_operation=EFLMAIL_DRAFT_LIST;c->draft_busy=1;draft_controls(c);show_status(c,"Loading this account's saved drafts…");
   if (c->draft_more) elm_object_disabled_set(c->draft_more,EINA_TRUE);
}
static void draft_more_clicked(void *data,Evas_Object *obj,void *event)
{ (void)obj;(void)event;Eflmail_Compose *c=data;draft_list_request(c,c->draft_after); }
static void draft_popup_close(void *data,Evas_Object *obj,void *event)
{ (void)obj;(void)event;Eflmail_Compose *c=data;if (c->draft_popup) evas_object_del(c->draft_popup); }
static void draft_completed(void *data,const Eflmail_Draft_Result *r)
{
   Eflmail_Compose *c=data;c->draft_busy=c->loading=0;c->draft_status=r->status;
   /* Keep the native list alive until its selection dispatch has returned. */
   if (r->op==EFLMAIL_DRAFT_LOAD && c->draft_popup) evas_object_del(c->draft_popup);
   if (*r->account_id) memcpy(c->draft_account,r->account_id,33);
   if (r->op==EFLMAIL_DRAFT_SEND_BEGIN) { submission_committed(c,r);return; }
   if (r->op==EFLMAIL_DRAFT_SEND_FINISH) { submission_finished(c,r);return; }
   if (r->status) {
      cancel_prepared_send(c);c->close_after_save=0;
      char *text=NULL;asprintf(&text,"Draft operation failed: %s. Your text remains in this window.",eflmail_store_result_string(r->status));
      show_status(c,text ? text : "Draft operation failed; text retained");free(text);draft_controls(c);
      evas_object_smart_callback_call(c->win,"draft,save,error",NULL);return;
   }
   compose_contacts_ready(c);signature_ready(c);
   if (r->op==EFLMAIL_DRAFT_RESOLVE && c->close_after_save) { eflmail_compose_request_close(c);return; }
   if (r->op==EFLMAIL_DRAFT_SAVE) {
      c->dirty=!draft_matches(c,&r->draft);baseline_copy(c,&r->draft);
      show_status(c,c->dirty ? "Earlier text saved locally; newer edits still need saving." : "Draft saved locally; protected from cache clearing.");
      if (c->send_after_save && (!c->send_allowed || c->result==-2 || c->close_after_save)) cancel_prepared_send(c);
      if (c->send_after_save) {
         if (c->dirty) { cancel_prepared_send(c);show_status(c,"Text changed while saving; sending cancelled. Review and choose Send again.");draft_controls(c);return; }
         c->send_after_save=0;send_prepared(c);return;
      }
      if (c->send_cancelled) { c->send_cancelled=0;show_status(c,"Draft saved locally; pending submission cancelled. Nothing sent."); }
      if (c->result==-2) show_status(c,"Delivery outcome remains uncertain. Local draft saved; sending remains disabled.");
      if (c->close_after_save && !c->dirty) { evas_object_del(c->win);return; }
      if (c->close_after_save && c->dirty) { save_draft_clicked(c,NULL,NULL);return; }
      c->close_after_save=0;
   } else if (r->op==EFLMAIL_DRAFT_LOAD) {
      if (c->result==1 || c->result==-2) {
         show_status(c,"Saved draft not applied while sending or delivery is uncertain; current text retained.");draft_controls(c);return;
      }
      c->loading=1;const Eflmail_Draft *d=&r->draft;
      compose_text(c->from,d->from);compose_text(c->to,d->to);compose_text(c->cc,d->cc);compose_text(c->bcc,d->bcc);compose_text(c->subject,d->subject);compose_body_text(c,d->body,d->body_markup);
      free(c->in_reply_to);free(c->thread_references);c->in_reply_to=strdup(d->in_reply_to);c->thread_references=strdup(d->references);
      eflmail_attachment_list_clear(c->attachments,c->attachment_count);c->attachments=NULL;c->attachment_count=0;
      eflmail_attachment_list_copy(&c->attachments,&c->attachment_count,d->attachments,d->attachment_count);
      attachment_refresh(c);
      if (c->signature_timer) { ecore_timer_del(c->signature_timer);c->signature_timer=NULL; }
      eflmail_signature_work_free(c->signature_work);c->signature_work=NULL;c->signature_busy=0;c->signature_error=0;
      eflmail_signature_clear(&c->signature);eflmail_signature_copy(&c->signature,&d->signature);
      free(c->signature_identity);c->signature_identity=eflmail_signature_identity(d->from);c->signature_keep_snapshot=1;
      if (c->signature_include) elm_check_state_set(c->signature_include,!!d->signature.identity);
      signature_display(c);
      memcpy(c->draft_id,d->id,33);baseline_copy(c,d);c->revision++;c->dirty=0;c->loading=0;c->result=0;
      memcpy(c->attempt,r->delivery.attempt,33);c->send_committed=0;
      if (r->delivery.state==EFLMAIL_DELIVERY_ACCEPTED) {
         c->result=2;show_status(c,"This draft was accepted by SMTP. Sending it again is blocked.");
      } else if (r->delivery.state==EFLMAIL_DELIVERY_PENDING || r->delivery.state==EFLMAIL_DELIVERY_UNCERTAIN) {
         c->result=-2;show_status(c,"Previous submission interrupted or uncertain. Check delivery; sending this draft again is blocked.");
      } else show_status(c,r->delivery.state==EFLMAIL_DELIVERY_REJECTED ? "Previous submission rejected. Draft restored; review before trying again." : "Saved draft restored. No submission recorded.");
   } else if (c->draft_popup) {
      elm_list_clear(c->draft_list);
      for (size_t i=0;i<r->page.count;i++) {
         char *safe=elm_entry_utf8_to_markup(r->subjects[i] ? r->subjects[i] : "Saved draft");
         char *id=strdup(r->page.ids[i]);
         Elm_Object_Item *item=elm_list_item_append(c->draft_list,safe ? safe : "Saved draft",NULL,NULL,NULL,id);free(safe);
         elm_object_item_del_cb_set(item,draft_item_deleted);
      }
      elm_list_go(c->draft_list);
      if (r->page.count) memcpy(c->draft_after,r->page.ids[r->page.count-1],33);
      elm_object_disabled_set(c->draft_more,!r->page.has_more);
      show_status(c,r->page.count ? "Choose a saved draft for this account." : "No saved drafts for this account.");
   }
   draft_controls(c);
}
static void save_draft_clicked(void *data,Evas_Object *obj,void *event)
{
   Eflmail_Compose *c=data;(void)obj;(void)event;
   signature_refresh(c);
   if (!c->drafts || c->attachment_load || c->signature_busy || c->signature_timer || c->draft_busy || c->result==1 || c->result==2) return;
   Eflmail_Draft d={0};
   if (draft_capture(c,&d)) { show_status(c,"Could not copy attachments; draft not saved. Your text remains in this window.");return; }
   int rc=eflmail_drafts_save(c->drafts,&d);eflmail_draft_clear(&d);
   if (rc<0) { cancel_prepared_send(c);c->close_after_save=0;show_status(c,"Could not start saving the draft; text retained.");draft_controls(c);evas_object_smart_callback_call(c->win,"draft,save,error",NULL);return; }
   c->draft_operation=EFLMAIL_DRAFT_SAVE;c->draft_busy=1;c->saving_revision=c->revision;show_status(c,"Saving local draft…");draft_controls(c);
}
static void restore_draft_clicked(void *data,Evas_Object *obj,void *event)
{
   Eflmail_Compose *c=data;(void)obj;(void)event;
   if (!c->drafts || c->attachment_load || c->draft_busy || c->dirty || c->result==1 || c->result==-2) return;
   if (c->draft_popup) { elm_win_raise(c->draft_popup);return; }
   c->draft_popup=elm_win_add(c->win,"saved-drafts",ELM_WIN_DIALOG_BASIC);elm_win_title_set(c->draft_popup,"Saved drafts — selected account");elm_win_autodel_set(c->draft_popup,EINA_TRUE);
   evas_object_event_callback_add(c->draft_popup,EVAS_CALLBACK_DEL,draft_popup_deleted,c);
   Evas_Object *box=elm_box_add(c->draft_popup);evas_object_size_hint_weight_set(box,EVAS_HINT_EXPAND,EVAS_HINT_EXPAND);elm_win_resize_object_add(c->draft_popup,box);evas_object_show(box);
   c->draft_list=elm_list_add(box);evas_object_size_hint_weight_set(c->draft_list,EVAS_HINT_EXPAND,EVAS_HINT_EXPAND);evas_object_size_hint_align_set(c->draft_list,EVAS_HINT_FILL,EVAS_HINT_FILL);elm_box_pack_end(box,c->draft_list);evas_object_show(c->draft_list);
   evas_object_smart_callback_add(c->draft_list,"selected",draft_chosen,c);
   c->draft_more=elm_button_add(box);elm_object_text_set(c->draft_more,"More saved drafts");evas_object_smart_callback_add(c->draft_more,"clicked",draft_more_clicked,c);elm_box_pack_end(box,c->draft_more);evas_object_show(c->draft_more);
   Evas_Object *close=elm_button_add(box);elm_object_text_set(close,"Close list");evas_object_smart_callback_add(close,"clicked",draft_popup_close,c);elm_box_pack_end(box,close);evas_object_show(close);
   evas_object_resize(c->draft_popup,480,400);evas_object_show(c->draft_popup);c->draft_after[0]=0;draft_list_request(c,NULL);
}
static void new_draft_clicked(void *data,Evas_Object *obj,void *event)
{
   Eflmail_Compose *c=data;(void)obj;(void)event;
   if (!c->drafts || c->attachment_load || c->draft_busy || c->dirty || c->result==1 || c->result==-2) return;
   c->loading=1;compose_text(c->from,c->account.username);compose_text(c->to,"");compose_text(c->cc,"");compose_text(c->bcc,"");compose_text(c->subject,"");compose_body_text(c,"",NULL);
   eflmail_attachment_list_clear(c->attachments,c->attachment_count);c->attachments=NULL;c->attachment_count=0;attachment_refresh(c);
   c->loading=0;
   free(c->in_reply_to);free(c->thread_references);c->in_reply_to=c->thread_references=NULL;
   eflmail_draft_id_new(c->draft_id);eflmail_draft_clear(&c->baseline);draft_capture(c,&c->baseline);c->revision++;c->dirty=0;c->result=0;draft_controls(c);show_status(c,"New local draft. Previously saved drafts are retained.");c->signature_keep_snapshot=0;free(c->signature_identity);c->signature_identity=NULL;signature_refresh(c);
}
static int draft_attach(Eflmail_Compose *c,Eflmail_Drafts *d)
{
   if (!d) return -1;
   c->drafts=d;
   eflmail_draft_id_new(c->draft_id);draft_capture(c,&c->baseline);
   char *text=NULL;asprintf(&text,"Draft account: %s — retained when this window closes",c->account.username ? c->account.username : "selected account");
   char *safe=elm_entry_utf8_to_markup(text ? text : "Selected draft account");elm_object_text_set(c->identity,safe ? safe : "");free(text);free(safe);
   show_status(c,"Local drafts ready. Save explicitly, or close to save modified text.");draft_controls(c);return 0;
}
int eflmail_compose_drafts_set(Eflmail_Compose *c,const char *directory,const char *account)
{
   if (!c || c->drafts || c->dirty || c->attachment_load || c->draft_busy) return -1;
   Eflmail_Drafts *d=eflmail_drafts_new(directory,account,draft_completed,c);if (!d) return -1;
   memcpy(c->draft_account,account,33);return draft_attach(c,d);
}
int eflmail_compose_profile_drafts_set(Eflmail_Compose *c,const char *directory,const char *profile,const Eflmail_Stored_Account *metadata)
{
   if (!c || c->drafts || c->dirty || c->attachment_load || c->draft_busy) return -1;
   return draft_attach(c,eflmail_drafts_new_profile(directory,profile,metadata,draft_completed,c));
}
int eflmail_compose_prefill(Eflmail_Compose *c,const Eflmail_Draft *d)
{
   if (!c || !d || c->attachment_load || c->draft_busy || c->result==1 || c->result==-2 || !draft_matches(c,&c->baseline) ||
       !eflmail_attachment_list_valid(d->attachments,d->attachment_count) ||
       !eflmail_thread_ids_valid(d->in_reply_to,1) || !eflmail_thread_ids_valid(d->references,EFLMAIL_THREAD_IDS)) return -1;
   Eflmail_Attachment *attachments=NULL;size_t attachment_count=0;
   if (eflmail_attachment_list_copy(&attachments,&attachment_count,d->attachments,d->attachment_count)) return -1;
   c->loading=1;
   compose_text(c->from,d->from);compose_text(c->to,d->to);compose_text(c->cc,d->cc);compose_text(c->bcc,d->bcc);compose_text(c->subject,d->subject);compose_body_text(c,d->body,d->body_markup);
   free(c->in_reply_to);free(c->thread_references);c->in_reply_to=strdup(d->in_reply_to ? d->in_reply_to : "");c->thread_references=strdup(d->references ? d->references : "");
   eflmail_attachment_list_clear(c->attachments,c->attachment_count);
   c->attachments=attachments;c->attachment_count=attachment_count;attachment_refresh(c);
   c->loading=0;c->revision++;c->dirty=1;signature_refresh(c);draft_controls(c);show_status(c,"Reply/forward prepared locally. Review recipients and account before sending.");return 0;
}
void eflmail_compose_send_allowed(Eflmail_Compose *c,int allowed)
{
   if (c) {
      c->send_allowed=!!allowed;
      if (!allowed) c->send_after_begin=0;
      if (!allowed) google_cancel_refresh(c);
      if (!allowed && c->send_after_save) { cancel_prepared_send(c);show_status(c,"Pending submission cancelled; local draft save continues."); }
      draft_controls(c);
   }
}
void eflmail_compose_request_close(Eflmail_Compose *c)
{
   if (!c) return;
   signature_refresh(c);
   if (c->signature_busy || c->signature_timer) { c->signature_close_pending=1;draft_controls(c);show_status(c,"Finishing signature preparation before saving and closing…");return; }
   if (c->attachment_load) {
      c->attachment_close_pending=1;draft_controls(c);
      show_status(c,"Finishing attachment loading before saving and closing…");return;
   }
   google_cancel_refresh(c);
   cancel_prepared_send(c);
   if (c->draft_busy && (c->draft_operation==EFLMAIL_DRAFT_SEND_BEGIN || c->draft_operation==EFLMAIL_DRAFT_SEND_FINISH)) {
      c->send_after_begin=0;c->close_after_save=1;draft_controls(c);return;
   }
   if (c->send_committed && c->smtp && eflmail_smtp_outcome(c->smtp)==EFLMAIL_SMTP_PENDING) {
      c->close_after_save=1;eflmail_smtp_cancel(c->smtp);return;
   }
   if (c->drafts) c->dirty=!draft_matches(c,&c->baseline);
   if (c->drafts && c->dirty) {
      c->close_after_save=1;
      if (!c->draft_busy) save_draft_clicked(c,NULL,NULL);
      else draft_controls(c);
      return;
   }
   if (c->draft_busy && c->draft_operation==EFLMAIL_DRAFT_SAVE) { c->close_after_save=1;draft_controls(c);return; }
   evas_object_del(c->win);
}
