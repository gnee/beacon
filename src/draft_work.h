#ifndef EFLMAIL_DRAFT_WORK_H
#define EFLMAIL_DRAFT_WORK_H
#include "draft.h"
typedef struct Eflmail_Drafts Eflmail_Drafts;
typedef enum { EFLMAIL_DRAFT_SAVE,EFLMAIL_DRAFT_LOAD,EFLMAIL_DRAFT_LIST,
   EFLMAIL_DRAFT_SEND_BEGIN,EFLMAIL_DRAFT_SEND_FINISH,EFLMAIL_DRAFT_RESOLVE } Eflmail_Draft_Operation;
typedef struct {
   Eflmail_Draft_Operation op;
   int status;
   char account_id[33];
   Eflmail_Draft draft;
   Eflmail_Delivery delivery; /* LOAD includes persisted latest attempt; BEGIN/FINISH identify this attempt. */
   Eflmail_Draft_Page page;
   const char *subjects[EFLMAIL_DRAFT_PAGE_SIZE]; /* bounded list previews, borrowed */
} Eflmail_Draft_Result;
/* Main-loop API, one bounded request at a time. Explicit existing account id;
 * directory NULL uses the normal application data directory. No credential or
 * transport access. Completion data borrowed until callback returns. */
Eflmail_Drafts *eflmail_drafts_new(const char *directory,const char *account_id,
   void (*done)(void *,const Eflmail_Draft_Result *),void *);
/* Explicit configured IMAP identity before any mailbox headers exist. Metadata
 * excludes secrets; resolve/create the A5 profile binding on the worker. */
Eflmail_Drafts *eflmail_drafts_new_profile(const char *directory,const char *profile_key,
   const Eflmail_Stored_Account *,void (*done)(void *,const Eflmail_Draft_Result *),void *);
int eflmail_drafts_save(Eflmail_Drafts *,const Eflmail_Draft *);
int eflmail_drafts_send_begin(Eflmail_Drafts *,const Eflmail_Draft *,const char *attempt);
int eflmail_drafts_send_finish(Eflmail_Drafts *,const char *draft,const char *attempt,Eflmail_Delivery_State);
int eflmail_drafts_load(Eflmail_Drafts *,const char *id);
int eflmail_drafts_list(Eflmail_Drafts *,const char *after_id);
/* Resolve the pinned account/profile identity without loading draft payloads. */
int eflmail_drafts_resolve(Eflmail_Drafts *);
int eflmail_drafts_busy(const Eflmail_Drafts *);
/* Detaches callback and cancels pending work. A commit already completed is
 * retained. Callbacks never run after free. Drain active workers before Ecore
 * shutdown (the UI must resolve unsaved drafts before explicit quit). */
void eflmail_drafts_free(Eflmail_Drafts *);
int eflmail_drafts_active(void);
#endif
