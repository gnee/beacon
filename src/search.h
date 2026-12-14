#ifndef EFLMAIL_SEARCH_H
#define EFLMAIL_SEARCH_H
#include "store.h"
typedef struct Eflmail_Search Eflmail_Search;
/* One cancellable local read on a worker; strings/scope copied. Callback borrows
 * result and runs once on the main loop, then job destroys itself. Cancel keeps
 * completion; detach cancels and suppresses callbacks after closing/changing UI. */
Eflmail_Search *eflmail_search_start(const char *directory,const Eflmail_Store_Scope *,const char *query,
   uint32_t before,uint64_t revision,void (*done)(void *,const Eflmail_Header_Search *,int),void *data);
void eflmail_search_cancel(Eflmail_Search *);
void eflmail_search_detach(Eflmail_Search *);
/* Main-loop count, including detached jobs, for draining before Ecore shutdown. */
unsigned eflmail_search_active(void);
#endif
