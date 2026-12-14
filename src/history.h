#ifndef EFLMAIL_HISTORY_H
#define EFLMAIL_HISTORY_H
#include "connection.h"
#include "store.h"
#define EFLMAIL_HISTORY_PAGE 50
typedef struct Eflmail_History Eflmail_History;
typedef struct {
   const char *directory,*account_id,*profile_key;
   Eflmail_Stored_Account metadata;
} Eflmail_History_Config;
typedef struct {
   int read;
   uint64_t serial;
   Eflmail_Mailbox_State state;
   const Eflmail_Message_Page *page;
} Eflmail_History_Result;
/* Main-loop API, one worker plus one pending network batch. Config strings are copied, excludes
 * credentials. Callbacks borrow results. Free cancels/detaches pending work. */
Eflmail_History *eflmail_history_new(const Eflmail_History_Config *,
   void (*done)(void *,const Eflmail_History_Result *,const char *),void *);
int eflmail_history_write(Eflmail_History *,const Eflmail_History_Page *);
int eflmail_history_read(Eflmail_History *,uint32_t cursor,int newer);
int eflmail_history_busy(const Eflmail_History *);
void eflmail_history_free(Eflmail_History *);
#endif
