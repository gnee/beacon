#ifndef EFLMAIL_RECIPIENTS_H
#define EFLMAIL_RECIPIENTS_H
#include <stddef.h>
#define EFLMAIL_RECIPIENT_MAX 100
#define EFLMAIL_ADDRESS_FIELD_MAX 16384
/* Owned UTF-8 display names, ASCII SMTP addresses. Local-part case is preserved;
 * domain case/IDN normalized. No heuristic dot/plus/alias collapsing. */
typedef struct { char *name,*address; } Eflmail_Mailbox;
typedef struct { Eflmail_Mailbox rows[EFLMAIL_RECIPIENT_MAX];size_t count; } Eflmail_Address_List;
typedef struct {
   Eflmail_Mailbox from;
   Eflmail_Address_List to,cc,bcc;
   char *envelope[EFLMAIL_RECIPIENT_MAX];size_t count;
} Eflmail_Recipients;
/* Outputs zeroed, assigned only on success. Error strings owned, contain no input
 * data. Blank fields allowed; malformed/unsupported syntax fails as a whole.
 * Supports dot-atom mailboxes, quoted/unquoted display names, bounded comments,
 * comma/semicolon-separated lists. Groups, address literals and SMTPUTF8 local
 * parts are rejected rather than guessed. Sending validation, not draft saving. */
int eflmail_address_list_parse(const char *,Eflmail_Address_List *,char **error);
int eflmail_address_list_add(Eflmail_Address_List *,const Eflmail_Mailbox *,char **error);
void eflmail_address_list_clear(Eflmail_Address_List *);
int eflmail_recipients_parse(const char *from,const char *to,const char *cc,const char *bcc,Eflmail_Recipients *,char **error);
void eflmail_recipients_clear(Eflmail_Recipients *);
/* Native compose text vs folded RFC header value. Never call display strings
 * wire headers; the header function encodes names, validates envelope addresses. */
char *eflmail_address_list_format(const Eflmail_Address_List *);
char *eflmail_address_list_header(const Eflmail_Address_List *);
#endif
