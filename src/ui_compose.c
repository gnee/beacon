#define _GNU_SOURCE
#include "ui_compose.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "recipients.h"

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
#include "ui_compose_drafts.inc"
#include "ui_compose_google.inc"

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
   if (c->result == 1 || c->result == 2 || c->result == -2 || c->draft_busy || !c->send_allowed) return;
   if (!c->account.smtp_host) { show_status(c, "Configure an account before sending"); return; }
   if (!c->drafts) { show_status(c,"Local draft storage is required before sending.");return; }
   if (eflmail_draft_id_new(c->attempt)) { show_status(c,"Could not prepare submission identity.");return; }
   c->send_committed=0;
   c->google_token_ready=0;
   eflmail_smtp_free(c->smtp); c->smtp = NULL;
   char *from = elm_entry_markup_to_utf8(elm_entry_entry_get(c->from));
   char *to = elm_entry_markup_to_utf8(elm_entry_entry_get(c->to));
   char *subject = elm_entry_markup_to_utf8(elm_entry_entry_get(c->subject));
   char *body = elm_entry_markup_to_utf8(elm_entry_entry_get(c->body));
   char *cc=elm_entry_markup_to_utf8(elm_entry_entry_get(c->cc)),*bcc=elm_entry_markup_to_utf8(elm_entry_entry_get(c->bcc));
   char *error = NULL;
   Eflmail_Smtp_Cbs cbs = {.data = c, .status = show_status, .done = done};
   char message_id[64];snprintf(message_id,sizeof message_id,"<%s@eflmail.local>",c->attempt);
   Eflmail_Submission message={.from=from,.to=to,.cc=cc,.bcc=bcc,.subject=subject,.body=body,.in_reply_to=c->in_reply_to,.references=c->thread_references,.message_id=message_id};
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
   free(from); free(to);free(cc);free(bcc); free(subject); free(body);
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
   Eflmail_Draft snapshot={0};draft_capture(c,&snapshot);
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
   if (c->draft_popup) evas_object_del(c->draft_popup);
   if (c->google_cleanup) ecore_job_del(c->google_cleanup);
   eflmail_google_free(c->google);google_settings_clear(c);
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
   c->subject = entry(box, "Subject", 1);
   c->body = entry(box, "Plain-text message", 0);
   if (a && a->username) { char *text = elm_entry_utf8_to_markup(a->username); elm_entry_entry_set(c->from, text); free(text); }
   c->status = elm_label_add(box);elm_label_line_wrap_set(c->status,ELM_WRAP_WORD);evas_object_size_hint_weight_set(c->status,EVAS_HINT_EXPAND,0);evas_object_size_hint_align_set(c->status,EVAS_HINT_FILL,.5); evas_object_show(c->status); elm_box_pack_end(box, c->status);
   show_status(c, a ? "Ready" : "Offline composition — configure an account to send");
   Evas_Object *buttons = elm_box_add(box); elm_box_horizontal_set(buttons, EINA_TRUE);
   evas_object_show(buttons); elm_box_pack_end(box, buttons);
   c->send = elm_button_add(buttons); elm_object_text_set(c->send, "Send");
   evas_object_smart_callback_add(c->send, "clicked", send_clicked, c);
   evas_object_show(c->send); elm_box_pack_end(buttons, c->send);
   c->view_sent=elm_button_add(buttons);elm_object_text_set(c->view_sent,"Check Sent");
   evas_object_smart_callback_add(c->view_sent,"clicked",view_sent_clicked,c);
   elm_box_pack_end(buttons,c->view_sent);evas_object_show(c->view_sent);
   c->save_draft=elm_button_add(buttons);elm_object_text_set(c->save_draft,"Save draft");
   evas_object_smart_callback_add(c->save_draft,"clicked",save_draft_clicked,c);elm_box_pack_end(buttons,c->save_draft);evas_object_show(c->save_draft);
   c->restore_draft=elm_button_add(buttons);elm_object_text_set(c->restore_draft,"Restore…");
   evas_object_smart_callback_add(c->restore_draft,"clicked",restore_draft_clicked,c);elm_box_pack_end(buttons,c->restore_draft);evas_object_show(c->restore_draft);
   c->new_draft=elm_button_add(buttons);elm_object_text_set(c->new_draft,"New draft");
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
