#ifndef EFLMAIL_RECIPIENT_COMPLETION_H
#define EFLMAIL_RECIPIENT_COMPLETION_H
#include "recipients.h"
typedef struct { size_t start,end;char *query; } Eflmail_Completion_Context;
/* Cursor and boundaries are UTF-8 byte offsets, never markup offsets. The
 * current comma/semicolon-separated fragment may be unfinished; quote/comment/
 * angle state prevents separators in a display name from splitting a mailbox. */
int eflmail_completion_context(const char *,size_t,Eflmail_Completion_Context *);
void eflmail_completion_context_clear(Eflmail_Completion_Context *);
/* Validate one bare contact email with the actual recipient parser, then apply
 * the separate display name. No contact matching key is a delivery address. */
int eflmail_contact_mailbox(const char *name,const char *email,Eflmail_Mailbox *,char **error);
void eflmail_contact_mailbox_clear(Eflmail_Mailbox *);
/* Replace only the current fragment, validate the entire resulting field and
 * return a new string/cursor. Existing duplicates are canonicalized away;
 * other fields are never accessed. Outputs stay unchanged on error. */
int eflmail_completion_apply(const char *,size_t,const char *name,const char *email,
   char **out,size_t *cursor,char **error);
int eflmail_contact_book_id(const char *account_id,int shared,char out[33]);
#endif
