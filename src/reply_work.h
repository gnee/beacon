#ifndef EFLMAIL_REPLY_WORK_H
#define EFLMAIL_REPLY_WORK_H
#include "reply.h"
typedef struct Eflmail_Reply_Work Eflmail_Reply_Work;
/* Main-loop API. Pins immutable content, snapshots identity; parses/formats on
 * worker. Completion borrowed, handle auto-freed after return. Cancel consumes
 * handle, detaches callback and releases content later on the main loop. */
Eflmail_Reply_Work *eflmail_reply_work_start(Eflmail_Content *,const char *from,Eflmail_Reply_Mode,
   void (*done)(void *,const Eflmail_Draft *,unsigned,const char *),void *);
void eflmail_reply_work_cancel(Eflmail_Reply_Work *);
int eflmail_reply_work_active(void);
#endif
