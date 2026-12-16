#ifndef EFLMAIL_UI_MAIL_TABLE_H
#define EFLMAIL_UI_MAIL_TABLE_H
#include <Elementary.h>
#include "ui_icons.h"
typedef struct {
   const char *subject,*correspondent,*date;
   int seen,attachment_state; /* -1 unknown, 0 none, 1 present */
} Eflmail_Mail_Row;
/* Native, non-interactive row content for a full-style selectable genlist item.
 * Strings are copied into widgets; the model is borrowed only during creation. */
Evas_Object *eflmail_mail_row_add(Evas_Object *,const Eflmail_Mail_Row *);
Evas_Object *eflmail_mail_header_add(Evas_Object *);
char *eflmail_mail_date_label(const char *);
#endif
