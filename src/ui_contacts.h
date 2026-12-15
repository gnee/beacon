#ifndef EFLMAIL_UI_CONTACTS_H
#define EFLMAIL_UI_CONTACTS_H
#include <Elementary.h>
#include "contact_work.h"
typedef struct {
   Evas_Object *win,*query,*list,*name,*email,*save,*remove,*new_contact,*cancel,*more,*first,*shared,*status,*book_label;
   Eflmail_Contact_Work *worker;
   Eflmail_Contact rows[50],baseline,pending;
   size_t count;
   char *directory,*account_label;
   char account_id[33],book_id[33],after[33];
   uint64_t serial,read_serial,operation_serial;
   int busy,reading,dirty,loading,close_after_save,confirm_delete,shared_mode;
   void (*closed)(void *);
   void (*changed)(void *,const char *book_id);
   void *data;
} Eflmail_Contacts_UI;
/* Account identity is pinned for the window lifetime; shared affects only book
 * selection. Dirty edits must be saved/cancelled before switching books. */
Eflmail_Contacts_UI *eflmail_contacts_ui_open(Evas_Object *,const char *directory,
   const char *account_id,const char *label,int shared,
   void (*closed)(void *),void (*changed)(void *,const char *),void *data);
void eflmail_contacts_ui_request_close(Eflmail_Contacts_UI *);
#endif
