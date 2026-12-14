#ifndef EFLMAIL_CONTACT_WORK_H
#define EFLMAIL_CONTACT_WORK_H
#include "contact_book.h"
#include <stdint.h>

typedef struct Eflmail_Contact_Work Eflmail_Contact_Work;
typedef enum {
   EFLMAIL_CONTACT_PAGE, EFLMAIL_CONTACT_LOAD,
   EFLMAIL_CONTACT_SAVE, EFLMAIL_CONTACT_DELETE
} Eflmail_Contact_Operation;
typedef struct {
   Eflmail_Contact_Operation op;
   uint64_t serial;
   const char *id,*after,*query;
   guint limit;
   Eflmail_Contact contact; /* SAVE: borrowed input, copied by submit. */
} Eflmail_Contact_Request;
typedef struct {
   Eflmail_Contact_Operation op;
   uint64_t serial;
   Eflmail_ContactBookStatus status;
   char book_id[33],id[33];
   Eflmail_Contact contact; /* LOAD only. */
   Eflmail_ContactPage page; /* PAGE only. */
} Eflmail_Contact_Result;

/* Main-loop API, no constructor I/O. Both an absolute directory and a book id
 * are mandatory; no default path, account mapping or sharing policy is chosen.
 * One worker and at most eight queued requests per controller. All SQLite I/O,
 * including open/close, runs on the worker. Results are borrowed for callback
 * duration. Callbacks may submit or free their controller.
 * Submit returns 0 for an accepted, copied request; -1 rejects it without
 * changing accepted work (invalid input, queue full or allocation failure).
 * Storage status and commit success are reported only through the result.
 *
 * PAGE is latest-wins: submitting a page cancels/suppresses earlier active and
 * queued pages, while preserving all accepted LOAD/SAVE/DELETE requests in FIFO
 * order. serial is copied verbatim for the UI's own selection/generation guard.
 * Free detaches callbacks and cancels outstanding work; a write already committed
 * stays committed. No operation is retried automatically. */
Eflmail_Contact_Work *eflmail_contact_work_new(const char *directory,const char *book_id,
   void (*done)(void *,const Eflmail_Contact_Result *),void *data);
int eflmail_contact_work_submit(Eflmail_Contact_Work *,const Eflmail_Contact_Request *);
void eflmail_contact_work_cancel_pages(Eflmail_Contact_Work *);
int eflmail_contact_work_busy(const Eflmail_Contact_Work *);
void eflmail_contact_work_free(Eflmail_Contact_Work *);
int eflmail_contact_work_active(void);
#endif
