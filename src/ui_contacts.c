#define _GNU_SOURCE
#include "ui_icons.h"
#include "ui_contacts.h"
#include "recipient_completion.h"
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
static void controls(Eflmail_Contacts_UI *);
static void request_page(Eflmail_Contacts_UI *,const char *);
static void save_clicked(void *,Evas_Object *,void *);
static void status(Eflmail_Contacts_UI *u,const char *text)
{ char *safe=elm_entry_utf8_to_markup(text);elm_object_text_set(u->status,safe);free(safe); }
static char *text(Evas_Object *entry)
{ return elm_entry_markup_to_utf8(elm_entry_entry_get(entry)); }
static void set_text(Evas_Object *entry,const char *value)
{ char *safe=elm_entry_utf8_to_markup(value ? value : "");elm_entry_entry_set(entry,safe);free(safe); }
static void fill(Evas_Object *o)
{ evas_object_size_hint_weight_set(o,EVAS_HINT_EXPAND,EVAS_HINT_EXPAND);evas_object_size_hint_align_set(o,EVAS_HINT_FILL,EVAS_HINT_FILL);evas_object_show(o); }
static void rows_clear(Eflmail_Contacts_UI *u)
{
   elm_list_clear(u->list);
   for (size_t i=0;i<u->count;i++) eflmail_contact_book_contact_free(&u->rows[i]);
   u->count=0;u->after[0]=0;
}
static void baseline(Eflmail_Contacts_UI *u,const Eflmail_Contact *c,int update_entries)
{
   eflmail_contact_book_contact_free(&u->baseline);u->baseline.id[0]=0;
   if (c) {
      memcpy(u->baseline.id,c->id,33);u->baseline.display_name=g_strdup(c->display_name);u->baseline.email=g_strdup(c->email);
   }
   if (update_entries) {
      u->loading=1;set_text(u->name,c ? c->display_name : "");set_text(u->email,c ? c->email : "");u->loading=0;
   }
}
static int modified(Eflmail_Contacts_UI *u)
{
   char *name=text(u->name),*email=text(u->email);
   int dirty=strcmp(name,u->baseline.display_name ? u->baseline.display_name : "") || strcmp(email,u->baseline.email ? u->baseline.email : "");
   free(name);free(email);return dirty;
}
static void edit_changed(void *data,Evas_Object *obj,void *event)
{
   (void)obj;(void)event;Eflmail_Contacts_UI *u=data;if (u->loading) return;
   u->dirty=modified(u);u->confirm_delete=0;controls(u);
}
static void controls(Eflmail_Contacts_UI *u)
{
   elm_object_disabled_set(u->shared,u->busy || u->dirty);
   elm_object_disabled_set(u->query,u->busy || u->dirty);
   elm_object_disabled_set(u->list,u->busy || u->reading || u->dirty);
   elm_object_disabled_set(u->first,u->busy || u->reading || u->dirty);
   elm_object_disabled_set(u->more,u->busy || u->reading || u->dirty || !*u->after);
   elm_object_disabled_set(u->new_contact,u->busy || u->dirty);
   elm_object_disabled_set(u->name,u->busy);elm_object_disabled_set(u->email,u->busy);
   elm_object_disabled_set(u->save,u->busy || !u->dirty);
   elm_object_disabled_set(u->cancel,u->busy || (!u->dirty && !u->confirm_delete));
   elm_object_disabled_set(u->remove,u->busy || u->dirty || !*u->baseline.id);
   elm_object_text_set(u->remove,u->confirm_delete ? "Confirm delete" : "Delete");
}
static void failed(Eflmail_Contacts_UI *u,const char *message)
{
   u->busy=0;u->close_after_save=0;status(u,message);controls(u);
   evas_object_smart_callback_call(u->win,"contacts,save,error",(void *)message);
}
static void selected(void *data,Evas_Object *obj,void *event)
{
   (void)event;Eflmail_Contacts_UI *u=evas_object_data_get(obj,"contacts-owner");size_t i=(size_t)(uintptr_t)data;
   if (!u->busy) u->dirty=modified(u);
   if (i>=u->count || u->busy || u->dirty || u->reading) return;
   Eflmail_Contact_Request q={.op=EFLMAIL_CONTACT_LOAD,.serial=++u->serial,.id=u->rows[i].id};
   u->operation_serial=q.serial;u->busy=1;u->confirm_delete=0;baseline(u,NULL,1);u->dirty=0;
   controls(u);status(u,"Loading selected contact…");
   if (eflmail_contact_work_submit(u->worker,&q)) failed(u,"Could not load the contact. Select it again to retry.");
}
static void completed(void *data,const Eflmail_Contact_Result *r)
{
   Eflmail_Contacts_UI *u=data;if (strcmp(r->book_id,u->book_id)) return;
   if (r->op==EFLMAIL_CONTACT_PAGE) {
      if (r->serial!=u->read_serial) return;
      u->reading=0;
      if (r->status) { status(u,"Contact search failed. Your saved contacts are retained; try again.");controls(u);return; }
      rows_clear(u);
      for (guint i=0;i<r->page.count;i++) {
         u->rows[i]=r->page.items[i];u->rows[i].display_name=g_strdup(r->page.items[i].display_name);u->rows[i].email=g_strdup(r->page.items[i].email);u->count++;
         char *label=g_strdup_printf("%s — %s",u->rows[i].display_name,u->rows[i].email),*safe=elm_entry_utf8_to_markup(label);
         elm_list_item_append(u->list,safe,NULL,NULL,selected,(void *)(uintptr_t)i);g_free(label);free(safe);
      }
      if (r->page.has_more && u->count) memcpy(u->after,u->rows[u->count-1].id,33);
      elm_list_go(u->list);status(u,u->dirty ? "Unsaved changes retained. Save or Cancel before browsing." :
         u->count ? "Contacts loaded. Select a row to edit it; More shows the next page." : "No matching contacts in this book.");
      controls(u);return;
   }
   if (r->serial!=u->operation_serial) return;
   u->busy=0;
   if (r->status && !(r->op==EFLMAIL_CONTACT_DELETE && r->status==EFLMAIL_CONTACT_BOOK_NOT_FOUND)) {
      failed(u,r->status==EFLMAIL_CONTACT_BOOK_BUSY ? "Contact storage is busy. Your edits are retained; retry Save explicitly." :
         "Contact operation failed. Your edits and previously saved contacts are retained.");return;
   }
   if (r->op==EFLMAIL_CONTACT_LOAD) { baseline(u,&r->contact,1);u->dirty=0;status(u,"Editing the selected contact."); }
   else if (r->op==EFLMAIL_CONTACT_SAVE) { baseline(u,&u->pending,0);u->dirty=modified(u);status(u,u->dirty ? "Saved; newer edits remain in this window." : "Contact saved."); }
   else { baseline(u,NULL,1);u->dirty=0;u->confirm_delete=0;status(u,"Contact removed."); }
   controls(u);
   if (r->op!=EFLMAIL_CONTACT_LOAD && u->changed) u->changed(u->data,u->book_id);
   if (u->close_after_save) { eflmail_contacts_ui_request_close(u);return; }
   if (r->op!=EFLMAIL_CONTACT_LOAD && !u->dirty) request_page(u,NULL);
}
static void request_page(Eflmail_Contacts_UI *u,const char *after)
{
   if (!u->busy) u->dirty=modified(u);
   if (u->busy || u->dirty) return;
   char cursor[33]={0};if (after && *after) memcpy(cursor,after,33);
   char *query=text(u->query);
   Eflmail_Contact_Request q={.op=EFLMAIL_CONTACT_PAGE,.serial=++u->serial,.after=*cursor ? cursor : NULL,.query=*query ? query : NULL,.limit=50};
   u->read_serial=q.serial;u->reading=1;controls(u);status(u,"Loading contacts…");
   if (eflmail_contact_work_submit(u->worker,&q)) { u->reading=0;status(u,"Contact search could not start. Try again.");controls(u); }
   free(query);
}
static void search(void *data,Evas_Object *obj,void *event)
{ (void)obj;(void)event;request_page(data,NULL); }
static void next_page(void *data,Evas_Object *obj,void *event)
{ (void)obj;(void)event;Eflmail_Contacts_UI *u=data;request_page(u,u->after); }
static void save_clicked(void *data,Evas_Object *obj,void *event)
{
   (void)obj;(void)event;Eflmail_Contacts_UI *u=data;if (!u->busy) u->dirty=modified(u);
   if (u->busy || !u->dirty) return;
   char *name=text(u->name),*email=text(u->email),*error=NULL;Eflmail_Mailbox mailbox={0};
   if (eflmail_contact_mailbox(name,email,&mailbox,&error)) { failed(u,error ? error : "Enter a valid contact.");free(error);free(name);free(email);return; }
   eflmail_contact_mailbox_clear(&mailbox);eflmail_contact_book_contact_free(&u->pending);
   if (*u->baseline.id) memcpy(u->pending.id,u->baseline.id,33);
   else if (!eflmail_contact_book_generate_id(u->pending.id)) { free(name);free(email);failed(u,"Could not create a contact identity.");return; }
   u->pending.display_name=name;u->pending.email=email;
   Eflmail_Contact_Request q={.op=EFLMAIL_CONTACT_SAVE,.serial=++u->serial,.contact=u->pending};
   u->operation_serial=q.serial;u->busy=1;eflmail_contact_work_cancel_pages(u->worker);u->reading=0;controls(u);status(u,"Saving contact…");
   if (eflmail_contact_work_submit(u->worker,&q)) failed(u,"Save could not start. Your edits remain available.");
}
static void cancel_clicked(void *data,Evas_Object *obj,void *event)
{
   (void)obj;(void)event;Eflmail_Contacts_UI *u=data;if (u->busy) return;
   u->loading=1;set_text(u->name,u->baseline.display_name);set_text(u->email,u->baseline.email);u->loading=0;
   u->dirty=u->confirm_delete=u->close_after_save=0;controls(u);status(u,"Changes cancelled.");
}
static void new_clicked(void *data,Evas_Object *obj,void *event)
{ (void)obj;(void)event;Eflmail_Contacts_UI *u=data;if (!u->busy) u->dirty=modified(u);if (u->busy || u->dirty) return;baseline(u,NULL,1);u->confirm_delete=0;controls(u);status(u,"Enter a name and one email address, then Save."); }
static void delete_clicked(void *data,Evas_Object *obj,void *event)
{
   (void)obj;(void)event;Eflmail_Contacts_UI *u=data;if (!u->busy) u->dirty=modified(u);if (u->busy || u->dirty || !*u->baseline.id) return;
   if (!u->confirm_delete) { u->confirm_delete=1;controls(u);status(u,"Delete this contact? Choose Confirm delete or Cancel.");return; }
   Eflmail_Contact_Request q={.op=EFLMAIL_CONTACT_DELETE,.serial=++u->serial,.id=u->baseline.id};
   u->operation_serial=q.serial;u->busy=1;eflmail_contact_work_cancel_pages(u->worker);u->reading=0;controls(u);status(u,"Deleting contact…");
   if (eflmail_contact_work_submit(u->worker,&q)) failed(u,"Delete could not start. The contact is retained.");
}
static void book_changed(void *data,Evas_Object *obj,void *event)
{
   (void)obj;(void)event;Eflmail_Contacts_UI *u=data;
   if (!u->busy) u->dirty=modified(u);
   if (u->dirty || u->busy) { elm_check_state_set(u->shared,u->shared_mode);status(u,"Save or Cancel before changing books.");return; }
   u->shared_mode=elm_check_state_get(u->shared);eflmail_contact_work_free(u->worker);u->worker=NULL;
   eflmail_contact_book_id(u->account_id,u->shared_mode,u->book_id);
   u->worker=eflmail_contact_work_new(u->directory,u->book_id,completed,u);
   rows_clear(u);baseline(u,NULL,1);u->confirm_delete=0;u->reading=0;
   char *label=g_strdup_printf("%s — %s",u->shared_mode ? "Shared contacts (all accounts)" : "Account contacts",u->account_label),*safe=elm_entry_utf8_to_markup(label);
   elm_object_text_set(u->book_label,safe);g_free(label);free(safe);
   if (!u->worker) { status(u,"Could not open this contact book.");controls(u);return; }
   request_page(u,NULL);
}
void eflmail_contacts_ui_request_close(Eflmail_Contacts_UI *u)
{
   if (!u) return;
   if (u->busy) { u->close_after_save=1;return; }
   u->dirty=modified(u);
   if (u->dirty) { u->close_after_save=1;save_clicked(u,NULL,NULL);return; }
   evas_object_del(u->win);
}
static void close_clicked(void *data,Evas_Object *obj,void *event)
{ (void)obj;(void)event;eflmail_contacts_ui_request_close(data); }
static void destroyed(void *data,Evas *evas,Evas_Object *obj,void *event)
{
   (void)evas;(void)obj;(void)event;Eflmail_Contacts_UI *u=data;
   eflmail_contact_work_free(u->worker);rows_clear(u);eflmail_contact_book_contact_free(&u->baseline);eflmail_contact_book_contact_free(&u->pending);
   void (*closed)(void *)=u->closed;void *opaque=u->data;
   free(u->directory);free(u->account_label);free(u);if (closed) closed(opaque);
}
static Evas_Object *entry(Evas_Object *box,const char *guide)
{
   Evas_Object *o=elm_entry_add(box);elm_entry_single_line_set(o,EINA_TRUE);elm_entry_scrollable_set(o,EINA_TRUE);
   elm_object_part_text_set(o,"guide",guide);evas_object_size_hint_weight_set(o,EVAS_HINT_EXPAND,0);evas_object_size_hint_align_set(o,EVAS_HINT_FILL,.5);
   elm_box_pack_end(box,o);evas_object_show(o);return o;
}
Eflmail_Contacts_UI *eflmail_contacts_ui_open(Evas_Object *parent,const char *directory,const char *account,const char *label,int shared,
   void (*closed)(void *),void (*changed)(void *,const char *),void *data)
{
   char check[33];if (!directory || directory[0]!='/' || eflmail_contact_book_id(account,0,check)) return NULL;
   Eflmail_Contacts_UI *u=calloc(1,sizeof *u);if (!u) return NULL;
   u->directory=g_strdup(directory);u->account_label=g_strdup(label ? label : "Selected account");memcpy(u->account_id,account,33);u->shared_mode=!!shared;
   u->closed=closed;u->changed=changed;u->data=data;
   u->win=elm_win_add(parent,"contacts",ELM_WIN_DIALOG_BASIC);elm_win_title_set(u->win,"Local contacts");elm_win_autodel_set(u->win,EINA_FALSE);
   evas_object_event_callback_add(u->win,EVAS_CALLBACK_DEL,destroyed,u);evas_object_smart_callback_add(u->win,"delete,request",close_clicked,u);
   Evas_Object *box=elm_box_add(u->win);fill(box);elm_win_resize_object_add(u->win,box);
   u->book_label=elm_label_add(box);elm_label_line_wrap_set(u->book_label,ELM_WRAP_WORD);elm_box_pack_end(box,u->book_label);evas_object_show(u->book_label);
   u->shared=elm_check_add(box);elm_object_text_set(u->shared,"Use shared contacts (all accounts)");elm_check_state_set(u->shared,u->shared_mode);
   evas_object_smart_callback_add(u->shared,"changed",book_changed,u);elm_box_pack_end(box,u->shared);evas_object_show(u->shared);
   u->query=entry(box,"Search by name or email; Enter to search");evas_object_smart_callback_add(u->query,"activated",search,u);
   Evas_Object *button=elm_button_add(box);elm_object_text_set(button,"Search");eflmail_action_icon_set(button,"system-search");evas_object_smart_callback_add(button,"clicked",search,u);elm_box_pack_end(box,button);evas_object_show(button);
   u->list=elm_list_add(box);fill(u->list);elm_scroller_policy_set(u->list,ELM_SCROLLER_POLICY_OFF,ELM_SCROLLER_POLICY_AUTO);evas_object_data_set(u->list,"contacts-owner",u);elm_box_pack_end(box,u->list);
   Evas_Object *pages=elm_box_add(box);elm_box_horizontal_set(pages,EINA_TRUE);elm_box_pack_end(box,pages);evas_object_show(pages);
   u->first=elm_button_add(pages);elm_object_text_set(u->first,"First");evas_object_smart_callback_add(u->first,"clicked",search,u);elm_box_pack_end(pages,u->first);evas_object_show(u->first);
   u->more=elm_button_add(pages);elm_object_text_set(u->more,"More");evas_object_smart_callback_add(u->more,"clicked",next_page,u);elm_box_pack_end(pages,u->more);evas_object_show(u->more);
   u->name=entry(box,"Display name");u->email=entry(box,"Email address");
   evas_object_smart_callback_add(u->name,"changed",edit_changed,u);evas_object_smart_callback_add(u->email,"changed",edit_changed,u);
   u->status=elm_label_add(box);elm_label_line_wrap_set(u->status,ELM_WRAP_WORD);elm_box_pack_end(box,u->status);evas_object_show(u->status);
   Evas_Object *buttons=elm_box_add(box);elm_box_horizontal_set(buttons,EINA_TRUE);elm_box_pack_end(box,buttons);evas_object_show(buttons);
   Evas_Object **targets[]={&u->new_contact,&u->save,&u->cancel,&u->remove,&button};
   const char *labels[]={"New","Save","Cancel","Delete","Close"};Evas_Smart_Cb callbacks[]={new_clicked,save_clicked,cancel_clicked,delete_clicked,close_clicked};
   const char *icons[]={"contact-new","document-save","dialog-cancel","edit-delete","window-close"};
   for (int i=0;i<5;i++) { *targets[i]=elm_button_add(buttons);eflmail_action_icon_set(*targets[i],icons[i]);elm_object_text_set(*targets[i],labels[i]);evas_object_smart_callback_add(*targets[i],"clicked",callbacks[i],u);elm_box_pack_end(buttons,*targets[i]);evas_object_show(*targets[i]); }
   book_changed(u,NULL,NULL);evas_object_resize(u->win,640,620);evas_object_show(u->win);return u;
}
