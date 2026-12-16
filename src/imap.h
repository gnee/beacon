#ifndef EFLMAIL_IMAP_H
#define EFLMAIL_IMAP_H

#include <stddef.h>

typedef enum
{
   EFLMAIL_IMAP_TAGGED,    /* "A001 OK ..." — server reply to a command */
   EFLMAIL_IMAP_UNTAGGED,  /* "* 12 EXISTS" — server-initiated data */
   EFLMAIL_IMAP_CONT,      /* "+ ..." — continuation request */
   EFLMAIL_IMAP_MALFORMED  /* line did not match any known shape */
} Eflmail_Imap_Kind;

typedef struct Eflmail_Imap_Parser Eflmail_Imap_Parser;

typedef struct
{
   Eflmail_Imap_Kind kind;
   char *tag;          /* owned; TAGGED only, else NULL */
   long number;        /* UNTAGGED: response number, -1 when absent */
   char *name;         /* owned; e.g. "OK", "EXISTS"; NULL when absent */
   char *rest;         /* owned; remainder of the line, NULL when empty */
   char *literal;      /* owned; literal payload once fully received */
   size_t literal_len; /* byte count of literal */
} Eflmail_Imap_Response;

Eflmail_Imap_Parser *eflmail_imap_parser_new(size_t max_buffer);
void eflmail_imap_parser_free(Eflmail_Imap_Parser *p);

/* Append received bytes; 0 on success, -1 once the bounded buffer
   overflows (a partial line longer than max_buffer arrives). */
int eflmail_imap_parser_feed(Eflmail_Imap_Parser *p, const char *data,
                             size_t len);

/* Pop the next completed response; 1 when one was returned, 0 when the
   queue is empty. The caller owns the strings and must call
   eflmail_imap_response_free(). */
int eflmail_imap_parser_next(Eflmail_Imap_Parser *p,
                             Eflmail_Imap_Response *out);
void eflmail_imap_response_free(Eflmail_Imap_Response *r);

/* Owned display label: decode IMAP modified UTF-7 to UTF-8. Invalid encodings
 * remain unchanged. Never use the label as a protocol name or storage key. */
char *eflmail_imap_mailbox_label(const char *name);

#endif