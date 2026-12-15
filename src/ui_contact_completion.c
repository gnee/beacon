#define _GNU_SOURCE
#include "ui_contact_completion.h"
#include "recipient_completion.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
static void schedule(Eflmail_Contact_Completion *);
static void status(Eflmail_Contact_Completion *u,const char *value)
{ if (u->status) { char *safe=elm_entry_utf8_to_markup(value);elm_object_text_set(u->status,safe);free(safe); } }
static size_t cursor(Evas_Object *entry,const char *plain)
{
   int pos=elm_entry_cursor_pos_get(entry);glong length=g_utf8_strlen(plain,-1);
   if (pos<0) pos=0;
   if (pos>length) pos=(int)length;
   return (size_t)(g_utf8_offset_to_pointer(plain,pos)-plain);
}
static void rows_clear(Eflmail_Contact_Completion *u)
{
   if (u->list) { elm_list_clear(u->list);if (u->showing) elm_box_unpack(u->panel,u->list);evas_object_hide(u->list); }
   if (u->use) { if (u->showing) elm_box_unpack(u->panel,u->use);evas_object_hide(u->use);elm_object_disabled_set(u->use,EINA_TRUE); }
   for (size_t i=0;i<u->count;i++) eflmail_contact_book_contact_free(&u->rows[i]);
   u->count=0;u->selected=-1;u->showing=0;
}
static void invalidate(Eflmail_Contact_Completion *u,int forget)
{
   if (u->timer) { ecore_timer_del(u->timer);u->timer=NULL; }
   u->revision++;eflmail_contact_work_cancel_pages(u->worker);rows_clear(u);
   free(u->snapshot);u->snapshot=NULL;if (forget) u->active=NULL;
}
static int current(Eflmail_Contact_Completion *u)
{
   if (!u->enabled || !u->active || !u->snapshot || elm_object_disabled_get(u->active)) return 0;
   char *plain=elm_entry_markup_to_utf8(elm_entry_entry_get(u->active));
   int equal=plain && !strcmp(plain,u->snapshot) && cursor(u->active,plain)==u->cursor;
   free(plain);return equal;
}
static void use_contact(void *data,Evas_Object *obj,void *event)
{
   (void)obj;(void)event;Eflmail_Contact_Completion *u=data;
   if (!current(u) || u->selected<0 || (size_t)u->selected>=u->count) { invalidate(u,0);status(u,"The recipient changed. Type again to refresh suggestions.");return; }
   Eflmail_Contact *contact=&u->rows[u->selected];char *value=NULL,*error=NULL;size_t next=0;
   if (eflmail_completion_apply(u->snapshot,u->cursor,contact->display_name,contact->email,&value,&next,&error)) {
      status(u,error ? error : "This contact cannot be inserted. Correct it in Contacts.");free(error);return;
   }
   Evas_Object *entry=u->active;u->writing=1;
   char *safe=elm_entry_utf8_to_markup(value);elm_entry_entry_set(entry,safe);free(safe);
   elm_entry_cursor_pos_set(entry,(int)g_utf8_strlen(value,(gssize)next));elm_object_focus_set(entry,EINA_TRUE);
   free(value);invalidate(u,0);u->writing=0;status(u,"Recipient inserted. No message was sent.");
}
static void selected(void *data,Evas_Object *obj,void *event)
{
   (void)event;Eflmail_Contact_Completion *u=evas_object_data_get(obj,"completion-owner");
   size_t i=(size_t)(uintptr_t)data;if (i>=u->count || !current(u)) return;
   u->selected=(int)i;elm_object_disabled_set(u->use,EINA_FALSE);
}
static void completed(void *data,const Eflmail_Contact_Result *r)
{
   Eflmail_Contact_Completion *u=data;
   if (r->serial!=u->revision || strcmp(r->book_id,u->book_id) || !current(u)) return;
   rows_clear(u);
   if (r->status) { status(u,"Contact suggestions are unavailable. Manage this book in Contacts, or type the address.");return; }
   for (size_t i=0;i<r->page.count && i<10;i++) {
      u->rows[i]=r->page.items[i];u->rows[i].display_name=g_strdup(r->page.items[i].display_name);u->rows[i].email=g_strdup(r->page.items[i].email);u->count++;
      char *label=g_strdup_printf("%s — %s",u->rows[i].display_name,u->rows[i].email),*safe=elm_entry_utf8_to_markup(label);
      elm_list_item_append(u->list,safe,NULL,NULL,selected,(void *)(uintptr_t)i);g_free(label);free(safe);
   }
   if (u->count) {
      elm_box_pack_end(u->panel,u->list);elm_box_pack_end(u->panel,u->use);u->showing=1;elm_list_go(u->list);evas_object_show(u->list);evas_object_show(u->use);
      status(u,r->page.has_more ? "More matches exist; narrow the search. Select a row, then Use contact or Enter." :
         "Select a row, then Use contact or Enter. Names may match more than one address.");
   } else status(u,"No matching contact in the selected book. You can type the address.");
}
static Eina_Bool search(void *data)
{
   Eflmail_Contact_Completion *u=data;u->timer=NULL;
   if (!u->enabled || !u->active || elm_object_disabled_get(u->active)) return ECORE_CALLBACK_CANCEL;
   char *plain=elm_entry_markup_to_utf8(elm_entry_entry_get(u->active));
   if (!plain) return ECORE_CALLBACK_CANCEL;
   size_t position=cursor(u->active,plain);Eflmail_Completion_Context context={0};
   if (eflmail_completion_context(plain,position,&context)) { free(plain);status(u,"Correct the recipient fragment to search contacts.");return ECORE_CALLBACK_CANCEL; }
   if (g_utf8_strlen(context.query,-1)<2) {
      free(plain);eflmail_completion_context_clear(&context);status(u,"Type at least two characters to find a contact.");return ECORE_CALLBACK_CANCEL;
   }
   free(u->snapshot);u->snapshot=plain;u->cursor=position;
   Eflmail_Contact_Request q={.op=EFLMAIL_CONTACT_PAGE,.serial=u->revision,.limit=10,.query=context.query};
   status(u,"Finding contacts…");
   if (eflmail_contact_work_submit(u->worker,&q)) status(u,"Contact search is busy. Keep typing to refresh, or type the address.");
   eflmail_completion_context_clear(&context);return ECORE_CALLBACK_CANCEL;
}
static void schedule(Eflmail_Contact_Completion *u)
{
   invalidate(u,0);
   if (u->enabled && u->active && !elm_object_disabled_get(u->active)) u->timer=ecore_timer_add(.18,search,u);
}
static void focused(void *data,Evas_Object *obj,void *event)
{
   (void)event;Eflmail_Contact_Completion *u=data;if (!u->enabled || u->writing) return;
   u->active=obj;
   elm_object_text_set(u->use,obj==u->fields[0] ? "Use contact in To" : obj==u->fields[1] ? "Use contact in Cc" : "Use contact in Bcc");
   schedule(u);
}
static void modified(void *data,Evas_Object *obj,void *event)
{
   (void)event;Eflmail_Contact_Completion *u=data;
   if (!u->writing && u->enabled) {
      if (!u->active && elm_object_focus_get(obj)) u->active=obj;
      if (obj==u->active) schedule(u);
   }
}
static void dismissed(void *data,Evas_Object *obj,void *event)
{ (void)obj;(void)event;Eflmail_Contact_Completion *u=data;if (!u->writing) invalidate(u,1); }
static void field_deleted(void *data,Evas *evas,Evas_Object *obj,void *event)
{
   (void)evas;(void)event;Eflmail_Contact_Completion *u=data;
   for (unsigned i=0;i<3;i++) { if (u->fields[i]==obj) u->fields[i]=NULL;if (u->dismiss_fields[i]==obj) u->dismiss_fields[i]=NULL; }
   if (u->active==obj) invalidate(u,1);
}
static void key_down(void *data,Evas *evas,Evas_Object *obj,void *event)
{
   (void)evas;(void)obj;Eflmail_Contact_Completion *u=data;Evas_Event_Key_Down *key=event;
   if (!strcmp(key->keyname,"Escape")) { invalidate(u,1);key->event_flags|=EVAS_EVENT_FLAG_ON_HOLD; }
}
static void book_changed(void *data,Evas_Object *obj,void *event)
{
   (void)obj;(void)event;Eflmail_Contact_Completion *u=data;
   if (!u->enabled) { elm_check_state_set(u->shared,u->shared_mode);return; }
   invalidate(u,0);u->shared_mode=elm_check_state_get(u->shared);
   eflmail_contact_work_free(u->worker);eflmail_contact_book_id(u->account_id,u->shared_mode,u->book_id);
   u->worker=eflmail_contact_work_new(u->directory,u->book_id,completed,u);
   char *label=g_strdup_printf("%s — %s",u->shared_mode ? "Shared contacts (all accounts)" : "Account contacts",u->account_label),*safe=elm_entry_utf8_to_markup(label);
   elm_object_text_set(u->scope,safe);g_free(label);free(safe);schedule(u);
}
static void panel_deleted(void *data,Evas *evas,Evas_Object *obj,void *event)
{
   (void)evas;(void)obj;(void)event;Eflmail_Contact_Completion *u=data;
   u->panel=u->scope=u->status=u->list=u->use=u->shared=NULL;u->enabled=0;invalidate(u,1);
}
void eflmail_contact_completion_enabled(Eflmail_Contact_Completion *u,int enabled)
{
   if (!u || u->enabled==!!enabled) return;
   u->enabled=!!enabled;if (!enabled) invalidate(u,1);
   if (u->shared) elm_object_disabled_set(u->shared,!enabled);
}
void eflmail_contact_completion_dismiss_on(Eflmail_Contact_Completion *u,Evas_Object *obj,unsigned slot)
{
   if (!u || slot>=3 || !obj) return;
   u->dismiss_fields[slot]=obj;evas_object_smart_callback_add(obj,"focused",dismissed,u);evas_object_event_callback_add(obj,EVAS_CALLBACK_DEL,field_deleted,u);
}
void eflmail_contact_completion_refresh(Eflmail_Contact_Completion *u,const char *book)
{ if (u && book && !strcmp(book,u->book_id) && (u->snapshot || u->timer)) schedule(u); }
void eflmail_contact_completion_free(Eflmail_Contact_Completion *u)
{
   if (!u) return;
   u->enabled=0;invalidate(u,1);eflmail_contact_work_free(u->worker);
   for (unsigned i=0;i<3;i++) {
      Evas_Object *field=u->fields[i],*dismiss=u->dismiss_fields[i];
      if (field) {
         evas_object_smart_callback_del_full(field,"focused",focused,u);evas_object_smart_callback_del_full(field,"changed",modified,u);evas_object_smart_callback_del_full(field,"cursor,changed",modified,u);
         evas_object_event_callback_del_full(field,EVAS_CALLBACK_DEL,field_deleted,u);evas_object_event_callback_del_full(field,EVAS_CALLBACK_KEY_DOWN,key_down,u);
      }
      if (dismiss) { evas_object_smart_callback_del_full(dismiss,"focused",dismissed,u);evas_object_event_callback_del_full(dismiss,EVAS_CALLBACK_DEL,field_deleted,u); }
   }
   if (u->panel) { evas_object_event_callback_del_full(u->panel,EVAS_CALLBACK_DEL,panel_deleted,u);evas_object_del(u->panel); }
   free(u->directory);free(u->account_label);free(u->snapshot);free(u);
}
Eflmail_Contact_Completion *eflmail_contact_completion_new(Evas_Object *parent,const char *directory,const char *account,const char *label,Evas_Object *to,Evas_Object *cc,Evas_Object *bcc)
{
   char check[33];if (!parent || !directory || directory[0]!='/' || !to || !cc || !bcc || eflmail_contact_book_id(account,0,check)) return NULL;
   Eflmail_Contact_Completion *u=calloc(1,sizeof *u);if (!u) return NULL;
   u->directory=g_strdup(directory);u->account_label=g_strdup(label ? label : "Selected account");memcpy(u->account_id,account,33);u->enabled=1;u->selected=-1;
   u->panel=elm_box_add(parent);evas_object_size_hint_weight_set(u->panel,EVAS_HINT_EXPAND,0);evas_object_size_hint_align_set(u->panel,EVAS_HINT_FILL,.5);elm_box_pack_end(parent,u->panel);evas_object_show(u->panel);
   evas_object_event_callback_add(u->panel,EVAS_CALLBACK_DEL,panel_deleted,u);
   u->shared=elm_check_add(u->panel);elm_object_text_set(u->shared,"Use shared contacts (all accounts)");elm_box_pack_end(u->panel,u->shared);evas_object_show(u->shared);evas_object_smart_callback_add(u->shared,"changed",book_changed,u);
   u->scope=elm_label_add(u->panel);elm_label_line_wrap_set(u->scope,ELM_WRAP_WORD);elm_box_pack_end(u->panel,u->scope);evas_object_show(u->scope);
   u->status=elm_label_add(u->panel);elm_label_line_wrap_set(u->status,ELM_WRAP_WORD);elm_box_pack_end(u->panel,u->status);evas_object_show(u->status);
   /* Reserve row height rather than a legacy minimum that the theme replaces.
    * Do not request content width: long names must not widen the composer. */
   u->list=elm_list_add(u->panel);elm_scroller_content_min_limit(u->list,EINA_FALSE,EINA_TRUE);
   /* Long names stay clipped instead of creating a horizontal scrollbar over
    * the last visible row; that bar could swallow a click on a suggestion. */
   elm_scroller_policy_set(u->list,ELM_SCROLLER_POLICY_OFF,ELM_SCROLLER_POLICY_AUTO);
   evas_object_size_hint_max_set(u->list,-1,168);evas_object_size_hint_weight_set(u->list,EVAS_HINT_EXPAND,0);evas_object_size_hint_align_set(u->list,EVAS_HINT_FILL,.5);evas_object_data_set(u->list,"completion-owner",u);
   evas_object_smart_callback_add(u->list,"activated",use_contact,u);evas_object_event_callback_add(u->list,EVAS_CALLBACK_KEY_DOWN,key_down,u);
   u->use=elm_button_add(u->panel);elm_object_text_set(u->use,"Use selected contact");evas_object_smart_callback_add(u->use,"clicked",use_contact,u);elm_object_disabled_set(u->use,EINA_TRUE);
   u->fields[0]=to;u->fields[1]=cc;u->fields[2]=bcc;
   for (unsigned i=0;i<3;i++) {
      evas_object_smart_callback_add(u->fields[i],"focused",focused,u);evas_object_smart_callback_add(u->fields[i],"changed",modified,u);evas_object_smart_callback_add(u->fields[i],"cursor,changed",modified,u);
      evas_object_event_callback_add(u->fields[i],EVAS_CALLBACK_DEL,field_deleted,u);evas_object_event_callback_add(u->fields[i],EVAS_CALLBACK_KEY_DOWN,key_down,u);
   }
   book_changed(u,NULL,NULL);status(u,"Type in To, Cc or Bcc to search the selected book.");
   for (unsigned i=0;i<3;i++) if (elm_object_focus_get(u->fields[i])) focused(u,u->fields[i],NULL);
   return u;
}
