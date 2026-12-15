#ifndef EFLMAIL_UI_CONTACT_COMPLETION_H
#define EFLMAIL_UI_CONTACT_COMPLETION_H
#include <Elementary.h>
#include "contact_work.h"
typedef struct {
   Evas_Object *panel,*scope,*status,*list,*use,*shared,*active,*fields[3],*dismiss_fields[3];
   Eflmail_Contact_Work *worker;
   Eflmail_Contact rows[10];size_t count;
   char *directory,*account_label,*snapshot;
   char account_id[33],book_id[33];
   size_t cursor;uint64_t revision;
   Ecore_Timer *timer;
   int selected,enabled,writing,shared_mode,showing;
} Eflmail_Contact_Completion;
Eflmail_Contact_Completion *eflmail_contact_completion_new(Evas_Object *box,
   const char *directory,const char *account_id,const char *label,
   Evas_Object *to,Evas_Object *cc,Evas_Object *bcc);
void eflmail_contact_completion_enabled(Eflmail_Contact_Completion *,int);
void eflmail_contact_completion_dismiss_on(Eflmail_Contact_Completion *,Evas_Object *,unsigned slot);
void eflmail_contact_completion_refresh(Eflmail_Contact_Completion *,const char *book_id);
void eflmail_contact_completion_free(Eflmail_Contact_Completion *);
#endif
