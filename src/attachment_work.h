#ifndef EFLMAIL_ATTACHMENT_WORK_H
#define EFLMAIL_ATTACHMENT_WORK_H
#include "message.h"
typedef struct Eflmail_Attachment_Load Eflmail_Attachment_Load;
/* Main-loop API. File I/O runs on a worker. Completion borrows a mutable result;
 * move its fields out and zero it to retain the bytes without another copy.
 * A job expires after completion; cancel detaches the callback immediately. */
Eflmail_Attachment_Load *eflmail_attachment_load(const char *path,
   void (*done)(void *,Eflmail_Attachment *,const char *),void *data);
void eflmail_attachment_load_cancel(Eflmail_Attachment_Load *);
int eflmail_attachment_load_active(void);
#endif
