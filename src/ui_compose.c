#define _GNU_SOURCE
#include "ui_icons.h"
#include "ui_compose.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "attachment.h"
#include "recipients.h"
#include "rich_text.h"
#include "recipient_completion.h"
#include "signature_internal.h"

static void show_status(void *data, const char *text)
{
   Eflmail_Compose *c = data;
   char *markup = elm_entry_utf8_to_markup(text);
   elm_object_text_set(c->status, markup ? markup : "Status unavailable"); free(markup);
}
static void send_prepared(Eflmail_Compose *);
static void submission_committed(Eflmail_Compose *,const Eflmail_Draft_Result *);
static void submission_finished(Eflmail_Compose *,const Eflmail_Draft_Result *);
static void done(void *,int,const char *);
static void google_cancel_refresh(Eflmail_Compose *);
static void attachment_remove_clicked(void *,Evas_Object *,void *);
static void attachment_refresh(Eflmail_Compose *);
static void format_controls(Eflmail_Compose *);
static void compose_contacts_ready(Eflmail_Compose *);
static void signature_ready(Eflmail_Compose *);
static void signature_controls(Eflmail_Compose *);
static void signature_refresh(Eflmail_Compose *);
static void signature_display(Eflmail_Compose *);
static const Eflmail_Signature *active_signature(Eflmail_Compose *);
#include "ui_compose_drafts.inc"
#include "ui_compose_google.inc"
#include "ui_compose_signature.inc"

static void done(void *data, int ok, const char *text)
{
   Eflmail_Compose *c = data;
   c->result = ok ? 2 : eflmail_smtp_outcome(c->smtp) == EFLMAIL_SMTP_UNCERTAIN ? -2 : -1;
   show_status(c, text);
   if (c->send_committed) {
      Eflmail_Delivery_State state=ok ? EFLMAIL_DELIVERY_ACCEPTED : c->result==-2 ? EFLMAIL_DELIVERY_UNCERTAIN : EFLMAIL_DELIVERY_REJECTED;
      c->send_final_result=c->result;c->result=1;
      if (eflmail_drafts_send_finish(c->drafts,c->draft_id,c->attempt,state)<0) {
         c->result=-2;show_status(c,"Could not record delivery outcome; sending remains blocked. Check before retrying.");
      } else {
         c->draft_busy=1;c->draft_operation=EFLMAIL_DRAFT_SEND_FINISH;
         show_status(c,ok ? "SMTP accepted the message; recording the result…" : "Recording submission outcome…");
      }
   }
   draft_controls(c);
}
static void send_clicked(void *data, Evas_Object *obj, void *event)
{
   Eflmail_Compose *c = data;
   (void)obj; (void)event;
   signature_refresh(c);
   if (c->result == 1 || c->result == 2 || c->result == -2 || c->draft_busy || c->attachment_load || c->signature_busy || c->signature_timer || c->signature_error || !c->send_allowed) return;
   if (!c->account.smtp_host) { show_status(c, "Configure an account before sending"); return; }
   if (!c->drafts) { show_status(c,"Local draft storage is required before sending.");return; }
   if (eflmail_draft_id_new(c->attempt)) { show_status(c,"Could not prepare submission identity.");return; }
   c->send_committed=0;
   c->google_token_ready=0;
   eflmail_smtp_free(c->smtp); c->smtp = NULL;
   char *from = elm_entry_markup_to_utf8(elm_entry_entry_get(c->from));
   char *to = elm_entry_markup_to_utf8(elm_entry_entry_get(c->to));
   char *subject = elm_entry_markup_to_utf8(elm_entry_entry_get(c->subject));
   char *unsigned_body=body_plain_capture(c);
   char *body=unsigned_body ? eflmail_signature_plain(active_signature(c),unsigned_body) : NULL;free(unsigned_body);
   char *cc=elm_entry_markup_to_utf8(elm_entry_entry_get(c->cc)),*bcc=elm_entry_markup_to_utf8(elm_entry_entry_get(c->bcc));
   int html_failed=0;
   char *html=body ? eflmail_compose_body_html(c,&html_failed) : NULL;
   if (!body || html_failed) {
      free(from);free(to);free(cc);free(bcc);free(subject);free(body);free(html);
      show_status(c,body ? "Could not prepare the HTML alternative; nothing sent." : "Could not read the message body.");return;
   }
   char *error = NULL;
   Eflmail_Smtp_Cbs cbs = {.data = c, .status = show_status, .done = done};
   char message_id[64];snprintf(message_id,sizeof message_id,"<%s@eflmail.local>",c->attempt);
   Eflmail_Submission message={.from=from,.to=to,.cc=cc,.bcc=bcc,.subject=subject,.body=body,.html_body=html,.signature=active_signature(c),.in_reply_to=c->in_reply_to,.references=c->thread_references,.message_id=message_id,.attachments=c->attachments,.attachment_count=c->attachment_count};
   int identity_ok=1;
   if (c->google_enabled) {
      Eflmail_Recipients recipients={0};
      identity_ok=!eflmail_recipients_parse(from,to,cc,bcc,&recipients,&error);
      if (identity_ok && strcasecmp(recipients.from.address,c->account.username)) {
         identity_ok=0;error=strdup("Sender must match this draft's Google account identity");
      }
      eflmail_recipients_clear(&recipients);
   }
   if (identity_ok) c->smtp = eflmail_smtp_new_message(&c->account,&message,&cbs,&error);
   free(from); free(to);free(cc);free(bcc); free(subject); free(body); free(html);
   if (!c->smtp) { show_status(c, error ? error : "Could not prepare message"); free(error); return; }
   c->send_cancelled=0;c->send_after_save=1;save_draft_clicked(c,NULL,NULL);
   if (c->draft_busy) { c->result=1;draft_controls(c); }
}
static void send_prepared(Eflmail_Compose *c)
{
   if (!c->send_allowed || c->result==-2 || c->result==2 || c->close_after_save || !c->smtp) {
      if (c->result!=-2 && c->result!=2) { c->result=0;eflmail_smtp_free(c->smtp);c->smtp=NULL; }
      show_status(c,"Submission not started; local draft retained.");draft_controls(c);return;
   }
   if (c->google_enabled && !c->google_token_ready) { google_refresh(c);return; }
   Eflmail_Draft snapshot={0};
   if (draft_capture(c,&snapshot)) { c->result=0;show_status(c,"Could not copy attachments; submission not started.");draft_controls(c);return; }
   int rc=eflmail_drafts_send_begin(c->drafts,&snapshot,c->attempt);eflmail_draft_clear(&snapshot);
   if (rc<0) { c->result=0;show_status(c,"Could not record submission attempt. Nothing sent.");draft_controls(c);return; }
   c->result=1;c->send_after_begin=1;c->draft_busy=1;c->draft_operation=EFLMAIL_DRAFT_SEND_BEGIN;
   show_status(c,"Recording submission attempt before connecting…");draft_controls(c);
}

static void submission_committed(Eflmail_Compose *c,const Eflmail_Draft_Result *r)
{
   int permitted=c->send_after_begin && c->send_allowed && !c->close_after_save && c->smtp &&
      !strcmp(r->delivery.attempt,c->attempt) && draft_matches(c,&r->draft) &&
      (!c->google_enabled || (c->google_token_ready && c->google_expiry>time(NULL)+30));
   c->send_after_begin=0;
   if (r->status) {
      /* Even an apparent failure may follow a commit whose acknowledgement was
       * lost. Reload the persisted state before permitting another attempt. */
      c->result=-2;eflmail_smtp_free(c->smtp);c->smtp=NULL;
      show_status(c,"Could not confirm submission record. Nothing sent from this window; reopen the saved draft to check its state.");
      c->close_after_save=0;draft_controls(c);return;
   }
   c->send_committed=1;
   if (!permitted) {
      c->send_final_result=0;
      if (eflmail_drafts_send_finish(c->drafts,c->draft_id,c->attempt,EFLMAIL_DELIVERY_REJECTED)<0) {
         c->result=-2;show_status(c,"Submission cancelled before connecting; could not clear the attempt lock.");
      } else { c->draft_busy=1;c->draft_operation=EFLMAIL_DRAFT_SEND_FINISH;show_status(c,"Submission cancelled before connecting; recording cancellation…"); }
      draft_controls(c);return;
   }
   c->result=1;draft_controls(c);eflmail_smtp_start(c->smtp,15,c->google_enabled ? c->google_options.oauth.ca_file : NULL);
}
static void submission_finished(Eflmail_Compose *c,const Eflmail_Draft_Result *r)
{
   if (r->status) {
      c->result=-2;c->close_after_save=0;
      show_status(c,"Could not record delivery outcome; sending remains blocked. Check before retrying.");
   } else {
      c->result=c->send_final_result;c->send_committed=0;
      show_status(c,c->result==2 ? (c->google_enabled ? "Gmail SMTP accepted the message. Gmail stores the Sent copy; use Check Sent to view it." : "Message accepted by SMTP server. Sending this draft again is blocked.") :
         c->result==-2 ? "Delivery status unknown; sending this draft again is blocked." :
         c->result==-1 ? "SMTP submission rejected. Local draft retained; review before trying again." : "Submission cancelled before connecting. Nothing sent.");
      if (c->close_after_save) {
         if (draft_matches(c,&c->baseline)) { evas_object_del(c->win);return; }
         if (c->result==2 || c->result==-2) {
            c->close_after_save=0;
            show_status(c,"Changed text remains in this window. The submitted draft is protected from replacement.");
            draft_controls(c);return;
         }
         c->dirty=1;save_draft_clicked(c,NULL,NULL);return;
      }
   }
   draft_controls(c);
}

static void destroyed(void *data, Evas *evas, Evas_Object *obj, void *event)
{
   Eflmail_Compose *c = data;
   (void)evas; (void)obj; (void)event;
   if (c->signature_dialog) evas_object_del(c->signature_dialog);
   if (c->signature_timer) ecore_timer_del(c->signature_timer);
   eflmail_signature_work_free(c->signature_work);eflmail_signature_clear(&c->signature);free(c->signature_directory);free(c->signature_identity);
   eflmail_contact_completion_free(c->completion);c->completion=NULL;free(c->contacts_directory);
   if (c->draft_popup) evas_object_del(c->draft_popup);
   if (c->link_dialog) evas_object_del(c->link_dialog);
   if (c->google_cleanup) ecore_job_del(c->google_cleanup);
   eflmail_google_free(c->google);google_settings_clear(c);
   eflmail_attachment_list_clear(c->attachments,c->attachment_count);
   eflmail_attachment_load_cancel(c->attachment_load);c->attachment_load=NULL;
   eflmail_drafts_free(c->drafts);eflmail_draft_clear(&c->baseline);free(c->in_reply_to);free(c->thread_references);
   eflmail_smtp_free(c->smtp); eflmail_account_free(&c->account);
   if (c->closed) c->closed(c->data);
   free(c);
}
static void close_clicked(void *data, Evas_Object *obj, void *event)
{ (void)obj; (void)event; eflmail_compose_request_close(data); }
static void view_sent_clicked(void *data,Evas_Object *obj,void *event)
{
   (void)obj;(void)event;Eflmail_Compose *c=data;
   if (c->google_enabled && !c->draft_busy && (c->result==2 || c->result==-2))
      evas_object_smart_callback_call(c->win,"submission,view,sent",NULL);
}
static Evas_Object *entry(Evas_Object *box, const char *label, int single)
{
   Evas_Object *l = elm_label_add(box); elm_object_text_set(l, label);
   evas_object_show(l); elm_box_pack_end(box, l);
   Evas_Object *e = elm_entry_add(box);
   elm_entry_single_line_set(e, single); elm_entry_scrollable_set(e, EINA_TRUE);
   evas_object_size_hint_weight_set(e, EVAS_HINT_EXPAND, single ? 0 : EVAS_HINT_EXPAND);
   evas_object_size_hint_align_set(e, EVAS_HINT_FILL, EVAS_HINT_FILL);
   evas_object_show(e); elm_box_pack_end(box, e);
   return e;
}
static void contacts_manage(void *data,Evas_Object *obj,void *event)
{ (void)obj;(void)event;Eflmail_Compose *c=data;evas_object_smart_callback_call(c->win,"contacts,manage",c); }
static void compose_contacts_ready(Eflmail_Compose *c)
{
   if (!c->contacts_directory || c->completion || strlen(c->draft_account)!=32) return;
   if (*c->contacts_expected && strcmp(c->contacts_expected,c->draft_account)) { show_status(c,"Contact account binding differs from the draft. Contacts remain disabled.");return; }
   if (c->contacts_pending) { evas_object_del(c->contacts_pending);c->contacts_pending=NULL; }
   if (!c->contacts_manage) {
      c->contacts_manage=elm_button_add(c->contacts_box);elm_object_text_set(c->contacts_manage,"Contacts…");eflmail_action_icon_set(c->contacts_manage,"address-book-new");
      evas_object_smart_callback_add(c->contacts_manage,"clicked",contacts_manage,c);elm_box_pack_end(c->contacts_box,c->contacts_manage);evas_object_show(c->contacts_manage);
   }
   c->completion=eflmail_contact_completion_new(c->contacts_box,c->contacts_directory,c->draft_account,c->account.username,c->to,c->cc,c->bcc);
   if (!c->completion) { show_status(c,"Contact suggestions could not be initialized. You can type addresses.");return; }
   eflmail_contact_completion_dismiss_on(c->completion,c->from,0);eflmail_contact_completion_dismiss_on(c->completion,c->subject,1);eflmail_contact_completion_dismiss_on(c->completion,c->body,2);
   draft_controls(c);
}
int eflmail_compose_contacts_set(Eflmail_Compose *c,const char *directory,const char *account)
{
   char check[33];
   if (!c || !c->drafts || !directory || directory[0]!='/' || c->contacts_directory ||
       (account && *account && eflmail_contact_book_id(account,0,check))) return -1;
   if (account && *account && *c->draft_account && strcmp(account,c->draft_account)) return -1;
   c->contacts_directory=g_strdup(directory);if (account && *account) memcpy(c->contacts_expected,account,33);
   evas_object_show(c->contacts_box);
   compose_contacts_ready(c);
   if (!c->completion && !*c->draft_account) {
      c->contacts_pending=elm_label_add(c->contacts_box);elm_object_text_set(c->contacts_pending,"Preparing contacts for the draft's original account…");elm_box_pack_end(c->contacts_box,c->contacts_pending);evas_object_show(c->contacts_pending);
      if (c->drafts && !eflmail_drafts_busy(c->drafts)) {
         c->draft_busy=1;c->draft_operation=EFLMAIL_DRAFT_RESOLVE;draft_controls(c);
         if (eflmail_drafts_resolve(c->drafts)) { c->draft_busy=0;draft_controls(c);return -1; }
      }
   }
   return 0;
}
static void format_size(char *out,size_t size,size_t capacity)
{
   if (size < 1024) snprintf(out,capacity,"%zu B",size);
   else if (size < 1024u*1024u) snprintf(out,capacity,"%.1f KiB",(double)size/1024.0);
   else snprintf(out,capacity,"%.1f MiB",(double)size/(1024.0*1024.0));
}
static void attachment_refresh(Eflmail_Compose *c)
{
   if (!c->attachments_box) return;
   elm_box_clear(c->attachments_box);
   for (size_t i=0;i<c->attachment_count;i++) {
      const Eflmail_Attachment *a=&c->attachments[i];
      char size[32],text[512];
      format_size(size,a->length,sizeof size);
      snprintf(text,sizeof text,"%s (%s)",a->name ? a->name : "Attachment",size);
      char *markup=elm_entry_utf8_to_markup(text);
      Evas_Object *row=elm_box_add(c->attachments_box);
      elm_box_horizontal_set(row,EINA_TRUE);
      evas_object_size_hint_weight_set(row,EVAS_HINT_EXPAND,0);evas_object_size_hint_align_set(row,EVAS_HINT_FILL,EVAS_HINT_FILL);
      Evas_Object *label=elm_label_add(row);
      elm_label_line_wrap_set(label,ELM_WRAP_WORD);
      elm_object_text_set(label,markup ? markup : "Attachment");free(markup);
      evas_object_size_hint_weight_set(label,EVAS_HINT_EXPAND,0);evas_object_size_hint_align_set(label,EVAS_HINT_FILL,.5);
      evas_object_show(label);elm_box_pack_end(row,label);
      Evas_Object *remove=elm_button_add(row);
      elm_object_text_set(remove,"Remove");
      evas_object_data_set(remove,"eflmail-attachment-index",(void *)(uintptr_t)(i+1));
      evas_object_smart_callback_add(remove,"clicked",attachment_remove_clicked,c);
      evas_object_show(remove);elm_box_pack_end(row,remove);
      evas_object_show(row);elm_box_pack_end(c->attachments_box,row);
   }
   evas_object_show(c->attachments_box);
}
static void attach_chosen(void *data,Evas_Object *obj,void *event)
{
   Eflmail_Compose *c=data;(void)obj;
   const char *path=event;
   if (!path) return;
   char *error=NULL;
   if (eflmail_compose_attachment_add(c,path,&error))
      show_status(c,error ? error : "Could not attach the file.");
   free(error);
}
static void attachment_loaded(void *data,Eflmail_Attachment *a,const char *error)
{
   Eflmail_Compose *c=data;c->attachment_load=NULL;c->attachment_status=-1;
   int close_requested=c->attachment_close_pending;c->attachment_close_pending=0;
   size_t total=0;
   for (size_t i=0;i<c->attachment_count;i++) total+=c->attachments[i].length;
   if (error) show_status(c,error);
   else if (a->length>EFLMAIL_ATTACHMENT_TOTAL_MAX-total)
      show_status(c,"Attachments exceed the 10 MiB total limit");
   else {
      Eflmail_Attachment *next=realloc(c->attachments,(c->attachment_count+1)*sizeof *next);
      if (!next) show_status(c,"Out of memory adding attachment.");
      else {
         char *text=NULL;char size[32];format_size(size,a->length,sizeof size);
         asprintf(&text,"Attached %s (%s)",a->name ? a->name : "Attachment",size);
         c->attachments=next;c->attachments[c->attachment_count++]=*a;
         memset(a,0,sizeof *a);c->attachment_status=0;
         attachment_refresh(c);c->revision++;c->dirty=!draft_matches(c,&c->baseline);
         show_status(c,text ? text : "Attachment added.");free(text);
      }
   }
   draft_controls(c);
   if (close_requested && !c->attachment_status) eflmail_compose_request_close(c);
}
int eflmail_compose_attachment_add(Eflmail_Compose *c,const char *path,char **error)
{
   if (error) *error=NULL;
   if (!c || !path) return -1;
   if (c->attachment_load || c->draft_busy || c->loading || c->close_after_save || c->result==1 || c->result==2 || c->result==-2) {
      if (error) *error=strdup("Attachments cannot be changed while saving, sending or restoring a draft");
      show_status(c,"Attachments cannot be changed now.");
      return -1;
   }
   if (c->attachment_count>=EFLMAIL_ATTACHMENT_MAX) {
      if (error) *error=strdup("At most 10 attachments are allowed");
      show_status(c,"At most 10 attachments are allowed.");
      return -1;
   }
   c->attachment_load=eflmail_attachment_load(path,attachment_loaded,c);
   if (!c->attachment_load) {
      if (error) *error=strdup("Could not start attachment loading");
      show_status(c,"Could not start attachment loading.");
      return -1;
   }
   c->attachment_status=1;draft_controls(c);show_status(c,"Loading attachment…");
   return 0;
}
int eflmail_compose_attachment_remove(Eflmail_Compose *c,size_t index)
{
   if (!c || index>=c->attachment_count) return -1;
   if (c->attachment_load || c->draft_busy || c->loading || c->close_after_save || c->result==1 || c->result==2 || c->result==-2) {
      show_status(c,"Attachments cannot be changed now.");return -1;
   }
   eflmail_attachment_clear(&c->attachments[index]);
   memmove(&c->attachments[index],&c->attachments[index+1],(c->attachment_count-index-1)*sizeof *c->attachments);
   c->attachment_count--;
   if (!c->attachment_count) { free(c->attachments);c->attachments=NULL; }
   attachment_refresh(c);
   c->revision++;c->dirty=!draft_matches(c,&c->baseline);draft_controls(c);
   show_status(c,"Attachment removed.");
   return 0;
}
static void attachment_remove_clicked(void *data,Evas_Object *obj,void *event)
{
   Eflmail_Compose *c=data;(void)event;
   uintptr_t encoded=(uintptr_t)evas_object_data_get(obj,"eflmail-attachment-index");
   if (encoded) eflmail_compose_attachment_remove(c,encoded-1);
}
static int format_locked(Eflmail_Compose *c)
{
   return c->draft_busy || c->loading || c->close_after_save || c->attachment_close_pending ||
      c->attachment_load || c->result==1 || c->result==2 || c->result==-2;
}
static void format_controls(Eflmail_Compose *c)
{
   Evas_Object *buttons[]={c->bold_button,c->italic_button,c->underline_button,c->link_button,c->unlink_button};
   for (unsigned i=0;i<sizeof buttons / sizeof *buttons;i++)
      if (buttons[i]) elm_object_disabled_set(buttons[i],c->loading || c->close_after_save ||
         c->attachment_close_pending || c->attachment_load || c->result==1 || c->result==2 || c->result==-2);
}
static char *selected_markup(Eflmail_Compose *c)
{
   const char *selection=elm_entry_selection_get(c->body);
   return selection && *selection ? eflmail_rich_normalize(selection) : NULL;
}
/* Wrap the selection, or unwrap it when it already carries exactly this pair. */
static int wrap_selection(Eflmail_Compose *c,const char *open,const char *close)
{
   char *selection=selected_markup(c);
   if (!selection) { show_status(c,"Select text in the message first.");return -1; }
   size_t n=strlen(selection),o=strlen(open),cl=strlen(close);
   char *insert=NULL;
   if (n>o+cl && !strncmp(selection,open,o) && !strcmp(selection+n-cl,close)) insert=strndup(selection+o,n-o-cl);
   else if (asprintf(&insert,"%s%s%s",open,selection,close)<0) insert=NULL;
   free(selection);
   if (!insert) { show_status(c,"Out of memory applying formatting.");return -1; }
   elm_entry_entry_insert(c->body,insert);
   free(insert);
   show_status(c,"Formatting applied.");return 0;
}
static char *attribute_escape(const char *text)
{
   char *out=malloc(strlen(text)*6+1);
   if (!out) return NULL;
   char *p=out;
   for (;*text;text++) {
      if (*text=='&') { memcpy(p,"&amp;",5);p+=5; }
      else if (*text=='"') { memcpy(p,"&quot;",6);p+=6; }
      else if (*text=='\'') { memcpy(p,"&apos;",6);p+=6; }
      else *p++=*text;
   }
   *p=0;return out;
}
int eflmail_compose_format(Eflmail_Compose *c,const char *tag)
{
   /* Elementary's default theme styles <b>, <em> and <link>; the canonical
    * markup form therefore uses exactly these tags. */
   static const char *const names[]={"b","i","u"},*const open[]={"<b>","<em>","<link>"},
      *const close[]={"</b>","</em>","</link>"};
   if (!c || !tag) return -1;
   int which=-1;
   for (unsigned i=0;i<sizeof names / sizeof *names;i++) if (!strcmp(tag,names[i])) which=(int)i;
   if (which<0) return -1;
   if (format_locked(c)) { show_status(c,"Formatting cannot be changed now.");return -1; }
   return wrap_selection(c,open[which],close[which]);
}
int eflmail_compose_link(Eflmail_Compose *c,const char *url)
{
   static const char open[]="<a href=\"";
   if (!c) return -1;
   if (format_locked(c)) { show_status(c,"Links cannot be changed now.");return -1; }
   char *selection=selected_markup(c);
   if (!url) {
      size_t n=selection ? strlen(selection) : 0;
      const char *label=selection ? strchr(selection+sizeof open-1,'>') : NULL;
      if (!label || n<sizeof open-1+4 || (size_t)(label-selection)>=n-4 || strcmp(selection+n-4,"</a>")) {
         free(selection);show_status(c,"Select exactly one link to remove it.");return -1;
      }
      char *inner=strndup(label+1,n-4-(size_t)(label-selection)-1);
      elm_entry_entry_insert(c->body,inner ? inner : "");free(inner);free(selection);
      show_status(c,"Link removed.");return 0;
   }
   if (!eflmail_rich_url_valid(url)) { free(selection);show_status(c,"Links accept http, https or mailto addresses only.");return -1; }
   char *escaped=attribute_escape(url),*text=selection ? NULL : eflmail_rich_from_plain(url),*insert=NULL;
   if (escaped && (selection || text)) asprintf(&insert,"<a href=\"%s\">%s</a>",escaped,selection ? selection : text);
   free(escaped);free(text);free(selection);
   if (!insert) { show_status(c,"Out of memory inserting the link.");return -1; }
   elm_entry_entry_insert(c->body,insert);free(insert);
   show_status(c,"Link inserted.");return 0;
}
static int format_space(char c)
{ return c==' ' || c=='\t' || c=='\r' || c=='\n'; }
static void link_dialog_deleted(void *data,Evas *evas,Evas_Object *obj,void *event)
{ Eflmail_Compose *c=data;(void)evas;(void)obj;(void)event;c->link_dialog=NULL; }
static void link_cancel(void *data,Evas_Object *obj,void *event)
{ Eflmail_Compose *c=data;(void)obj;(void)event;if (c->link_dialog) evas_object_del(c->link_dialog); }
static void link_apply(void *data,Evas_Object *obj,void *event)
{
   Eflmail_Compose *c=data;(void)obj;(void)event;
   if (!c->link_dialog) return;
   Evas_Object *entry=evas_object_data_get(c->link_dialog,"eflmail-link-entry");
   char *url=elm_entry_markup_to_utf8(elm_entry_entry_get(entry));
   char *end=url ? url+strlen(url) : NULL;
   while (end && end>url && format_space(end[-1])) *--end=0;
   char *start=url;
   while (start && format_space(*start)) start++;
   if (start && *start && !eflmail_compose_link(c,start) && c->link_dialog) evas_object_del(c->link_dialog);
   free(url);
}
static void link_clicked(void *data,Evas_Object *obj,void *event)
{
   Eflmail_Compose *c=data;(void)obj;(void)event;
   if (format_locked(c)) { show_status(c,"Links cannot be changed now.");return; }
   if (c->link_dialog) { elm_win_raise(c->link_dialog);return; }
   Evas_Object *dialog=elm_win_add(c->win,"compose-link",ELM_WIN_DIALOG_BASIC);
   if (!dialog) { show_status(c,"Could not open the link dialog.");return; }
   elm_win_title_set(dialog,"Insert link — Eflmail");elm_win_autodel_set(dialog,EINA_TRUE);
   c->link_dialog=dialog;
   evas_object_event_callback_add(dialog,EVAS_CALLBACK_DEL,link_dialog_deleted,c);
   Evas_Object *box=elm_box_add(dialog);evas_object_size_hint_weight_set(box,EVAS_HINT_EXPAND,EVAS_HINT_EXPAND);
   elm_win_resize_object_add(dialog,box);evas_object_show(box);
   Evas_Object *label=elm_label_add(box);elm_object_text_set(label,"Link address (http, https or mailto)");
   elm_box_pack_end(box,label);evas_object_show(label);
   Evas_Object *entry=elm_entry_add(box);elm_entry_single_line_set(entry,EINA_TRUE);elm_entry_scrollable_set(entry,EINA_FALSE);
   evas_object_size_hint_weight_set(entry,EVAS_HINT_EXPAND,0);evas_object_size_hint_align_set(entry,EVAS_HINT_FILL,0.5);
   evas_object_data_set(dialog,"eflmail-link-entry",entry);elm_box_pack_end(box,entry);evas_object_show(entry);
   Evas_Object *buttons=elm_box_add(box);elm_box_horizontal_set(buttons,EINA_TRUE);elm_box_pack_end(box,buttons);evas_object_show(buttons);
   Evas_Object *ok=elm_button_add(buttons);elm_object_text_set(ok,"Insert link");
   evas_object_smart_callback_add(ok,"clicked",link_apply,c);evas_object_data_set(dialog,"eflmail-link-ok",ok);
   elm_box_pack_end(buttons,ok);evas_object_show(ok);
   Evas_Object *cancel=elm_button_add(buttons);elm_object_text_set(cancel,"Cancel");
   evas_object_smart_callback_add(cancel,"clicked",link_cancel,c);elm_box_pack_end(buttons,cancel);evas_object_show(cancel);
   evas_object_resize(dialog,440,150);evas_object_show(dialog);elm_object_focus_set(entry,EINA_TRUE);
}
static void bold_clicked(void *data,Evas_Object *obj,void *event)
{ (void)obj;(void)event;eflmail_compose_format(data,"b"); }
static void italic_clicked(void *data,Evas_Object *obj,void *event)
{ (void)obj;(void)event;eflmail_compose_format(data,"i"); }
static void underline_clicked(void *data,Evas_Object *obj,void *event)
{ (void)obj;(void)event;eflmail_compose_format(data,"u"); }
static void unlink_clicked(void *data,Evas_Object *obj,void *event)
{ (void)obj;(void)event;eflmail_compose_link(data,NULL); }
static Evas_Object *format_button(Evas_Object *box,const char *text,Evas_Smart_Cb clicked,Eflmail_Compose *c)
{
   Evas_Object *button=elm_button_add(box);elm_object_text_set(button,text);
   evas_object_smart_callback_add(button,"clicked",clicked,c);
   evas_object_size_hint_weight_set(button,0,0);evas_object_size_hint_align_set(button,0,0.5);
   evas_object_show(button);elm_box_pack_end(box,button);return button;
}
Eflmail_Compose *eflmail_compose_open(Evas_Object *parent, const Eflmail_Account *a,
                                      void (*closed)(void *), void *data)
{
   Eflmail_Compose *c = calloc(1, sizeof *c);
   if (!c) return NULL;
   eflmail_account_init(&c->account);
   if (a) {
      c->account.smtp_host = a->smtp_host ? strdup(a->smtp_host) : NULL;
      c->account.smtp_port = a->smtp_port; c->account.smtp_tls = a->smtp_tls;
      c->account.username = a->username ? strdup(a->username) : NULL;
      c->account.password = strdup(a->password ? a->password : "");
   }
   c->closed = closed; c->data = data;c->send_allowed=a && a->smtp_host;
   c->win = elm_win_add(parent, "compose", ELM_WIN_BASIC);
   elm_win_title_set(c->win, "Compose — Eflmail"); elm_win_autodel_set(c->win, EINA_FALSE);
   evas_object_smart_callback_add(c->win,"delete,request",close_clicked,c);
   evas_object_event_callback_add(c->win, EVAS_CALLBACK_DEL, destroyed, c);
   Evas_Object *box = elm_box_add(c->win);
   evas_object_size_hint_weight_set(box, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
   elm_win_resize_object_add(c->win, box); evas_object_show(box);
   c->identity=elm_label_add(box);elm_label_line_wrap_set(c->identity,ELM_WRAP_WORD);
   evas_object_size_hint_align_set(c->identity,EVAS_HINT_FILL,.5);elm_box_pack_end(box,c->identity);evas_object_show(c->identity);
   c->from = entry(box, "From (selected account identity)", 1);
   c->to = entry(box, "To (comma-separated addresses)", 1);
   c->cc=entry(box,"Cc",1);c->bcc=entry(box,"Bcc (hidden recipients)",1);
   c->contacts_box=elm_box_add(box);evas_object_size_hint_align_set(c->contacts_box,EVAS_HINT_FILL,.5);elm_box_pack_end(box,c->contacts_box);
   c->subject = entry(box, "Subject", 1);
   c->body = entry(box, "Message (bold, italic, underline and links supported)", 0);
   c->format_box=elm_box_add(box);elm_box_horizontal_set(c->format_box,EINA_TRUE);
   evas_object_size_hint_weight_set(c->format_box,EVAS_HINT_EXPAND,0);evas_object_size_hint_align_set(c->format_box,EVAS_HINT_FILL,0);
   evas_object_show(c->format_box);elm_box_pack_end(box,c->format_box);
   c->bold_button=format_button(c->format_box,"Bold",bold_clicked,c);
   c->italic_button=format_button(c->format_box,"Italic",italic_clicked,c);
   c->underline_button=format_button(c->format_box,"Underline",underline_clicked,c);
   c->link_button=format_button(c->format_box,"Link…",link_clicked,c);
   c->unlink_button=format_button(c->format_box,"Remove link",unlink_clicked,c);
   c->signature_box=elm_box_add(box);evas_object_size_hint_align_set(c->signature_box,EVAS_HINT_FILL,.5);elm_box_pack_end(box,c->signature_box);
   Evas_Object *attach_label=elm_label_add(box);
   elm_object_text_set(attach_label,"Attachments (10 files maximum, 10 MiB total)");
   evas_object_size_hint_align_set(attach_label,EVAS_HINT_FILL,.5);
   evas_object_show(attach_label);elm_box_pack_end(box,attach_label);
   Evas_Object *attach_row=elm_box_add(box);elm_box_horizontal_set(attach_row,EINA_TRUE);
   evas_object_show(attach_row);elm_box_pack_end(box,attach_row);
   c->attach_button=elm_fileselector_button_add(attach_row);
   elm_object_text_set(c->attach_button,"Attach file…");eflmail_action_icon_set(c->attach_button,"mail-attachment");
   elm_fileselector_button_inwin_mode_set(c->attach_button,EINA_TRUE);
   elm_fileselector_button_window_title_set(c->attach_button,"Choose an attachment");
   evas_object_smart_callback_add(c->attach_button,"file,chosen",attach_chosen,c);
   evas_object_show(c->attach_button);elm_box_pack_end(attach_row,c->attach_button);
   c->attachments_box=elm_box_add(box);
   evas_object_size_hint_align_set(c->attachments_box,EVAS_HINT_FILL,EVAS_HINT_FILL);
   evas_object_show(c->attachments_box);elm_box_pack_end(box,c->attachments_box);
   if (a && a->username) { char *text = elm_entry_utf8_to_markup(a->username); elm_entry_entry_set(c->from, text); free(text); }
   c->status = elm_label_add(box);elm_label_line_wrap_set(c->status,ELM_WRAP_WORD);evas_object_size_hint_weight_set(c->status,EVAS_HINT_EXPAND,0);evas_object_size_hint_align_set(c->status,EVAS_HINT_FILL,.5); evas_object_show(c->status); elm_box_pack_end(box, c->status);
   show_status(c, a ? "Ready" : "Offline composition — configure an account to send");
   Evas_Object *buttons = elm_box_add(box); elm_box_horizontal_set(buttons, EINA_TRUE);
   evas_object_show(buttons); elm_box_pack_end(box, buttons);
   c->send = elm_button_add(buttons); elm_object_text_set(c->send, "Send");eflmail_action_icon_set(c->send,"mail-send");
   evas_object_smart_callback_add(c->send, "clicked", send_clicked, c);
   evas_object_show(c->send); elm_box_pack_end(buttons, c->send);
   c->view_sent=elm_button_add(buttons);elm_object_text_set(c->view_sent,"Check Sent");eflmail_action_icon_set(c->view_sent,"mail-sent");
   evas_object_smart_callback_add(c->view_sent,"clicked",view_sent_clicked,c);
   elm_box_pack_end(buttons,c->view_sent);evas_object_show(c->view_sent);
   c->save_draft=elm_button_add(buttons);elm_object_text_set(c->save_draft,"Save draft");eflmail_action_icon_set(c->save_draft,"document-save");
   evas_object_smart_callback_add(c->save_draft,"clicked",save_draft_clicked,c);elm_box_pack_end(buttons,c->save_draft);evas_object_show(c->save_draft);
   c->restore_draft=elm_button_add(buttons);elm_object_text_set(c->restore_draft,"Restore…");eflmail_action_icon_set(c->restore_draft,"document-open");
   evas_object_smart_callback_add(c->restore_draft,"clicked",restore_draft_clicked,c);elm_box_pack_end(buttons,c->restore_draft);evas_object_show(c->restore_draft);
   c->new_draft=elm_button_add(buttons);elm_object_text_set(c->new_draft,"New draft");eflmail_action_icon_set(c->new_draft,"document-new");
   evas_object_smart_callback_add(c->new_draft,"clicked",new_draft_clicked,c);elm_box_pack_end(buttons,c->new_draft);evas_object_show(c->new_draft);
   Evas_Object *close = elm_button_add(buttons);c->close_button=close; elm_object_text_set(close, "Close");
   evas_object_smart_callback_add(close, "clicked", close_clicked, c);
   evas_object_show(close); elm_box_pack_end(buttons, close);
   Evas_Object *inputs[]={c->from,c->to,c->cc,c->bcc,c->subject,c->body};
   for (unsigned i=0;i<6;i++) evas_object_smart_callback_add(inputs[i],"changed",draft_changed,c);
   draft_controls(c);
   evas_object_resize(c->win, 760, 680); evas_object_show(c->win);
   return c;
}
