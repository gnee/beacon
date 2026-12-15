#ifndef EFLMAIL_DRAFT_H
#define EFLMAIL_DRAFT_H
#include "store.h"
#include "message.h"
#include "rich_text.h"
#include "signature.h"
/* Worker-only local drafts. No SMTP, IMAP, credential or body-cache access.
 * Recipient fields preserve unfinished input; sending validation is separate.
 * Attachments are bounded binary data persisted in the same atomic draft row. */
#define EFLMAIL_DRAFT_TEXT_MAX (8u * 1024u * 1024u)
#define EFLMAIL_DRAFT_PAGE_SIZE 32u
typedef struct {
   char id[EFLMAIL_STORE_ID_SIZE];
   char *from,*to,*cc,*bcc,*subject,*body;
   /* Canonical Entry markup for the body. NULL means derive it from the plain
    * body when saving; loaded drafts always provide it. */
   char *body_markup;
   char *in_reply_to,*references;
   Eflmail_Attachment *attachments;
   size_t attachment_count;
   Eflmail_Signature signature; /* Immutable signature snapshot, separate from body edits. */
} Eflmail_Draft;
typedef struct {
   char ids[EFLMAIL_DRAFT_PAGE_SIZE][EFLMAIL_STORE_ID_SIZE];
   size_t count;
   int has_more;
} Eflmail_Draft_Page;
/* New identity only; does not write or replace an existing saved draft. */
int eflmail_draft_id_new(char id[EFLMAIL_STORE_ID_SIZE]);
/* Input strings borrowed, NULL means empty. Versioned UTF-8 plain text plus validated thread ids, no
 * account secrets. Save is atomic under the account/id pair. Loaded strings
 * caller-owned; clear after use. Output must be zeroed; stays unchanged on error.
 * Loading unknown versions / unsupported fields fails without rewriting. */
int eflmail_draft_save(Eflmail_Store *,const char *account,const Eflmail_Draft *,const atomic_bool *);
/* Claim exactly this previously saved version-2 snapshot before any network.
 * Does not save/overwrite a changed draft. Locked attempts survive restart. */
int eflmail_draft_submission_begin(Eflmail_Store *,const char *account,const Eflmail_Draft *,
   const char *attempt,Eflmail_Delivery *,const atomic_bool *);
int eflmail_draft_load(Eflmail_Store *,const char *account,const char *id,Eflmail_Draft *out);
void eflmail_draft_clear(Eflmail_Draft *);
/* Stable id pagination, at most 32 identities (no payloads). Only this account's
 * local drafts; neither imported messages nor server Drafts membership. */
int eflmail_draft_list(Eflmail_Store *,const char *account,const char *after_id,Eflmail_Draft_Page *out);
#endif
