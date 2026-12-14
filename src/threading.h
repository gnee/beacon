#ifndef EFLMAIL_THREADING_H
#define EFLMAIL_THREADING_H
#include <stddef.h>
#define EFLMAIL_THREAD_MAX 16384
#define EFLMAIL_THREAD_IDS 100
/* Strict bounded modern msg-id lists. ASCII, opaque/case preserved. Empty valid.
 * No comments/obsolete phrases or input line folding: normalize incoming FWS
 * before this API. Return canonical owned single-space lists or NULL on error. */
char *eflmail_thread_ids_copy(const char *,size_t maximum);
int eflmail_thread_ids_valid(const char *,size_t maximum);
/* Parent Message-ID -> In-Reply-To. References inherits parent's References,
 * or its single In-Reply-To when References absent, then appends the parent.
 * Malformed incoming fields are ignored safely (warning bit 1); very old middle
 * ancestors may be trimmed to fit bounds (bit 2), retaining root and newest.
 * Outputs owned; never inserts raw unvalidated text into an outgoing header. */
int eflmail_thread_reply(const char *parent,const char *references,const char *in_reply_to,
   char **reply,char **chain,unsigned *warnings);
#endif
