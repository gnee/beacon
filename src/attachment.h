#ifndef EFLMAIL_ATTACHMENT_H
#define EFLMAIL_ATTACHMENT_H
#include "message.h"
/* Bounded outgoing attachments (compose/send). Received parsing keeps its own
 * larger limits in message.c; these limits apply to files chosen for sending
 * and to durable draft payloads. */
#define EFLMAIL_ATTACHMENT_MAX 10u
#define EFLMAIL_ATTACHMENT_FILE_MAX (8u * 1024u * 1024u)
#define EFLMAIL_ATTACHMENT_TOTAL_MAX (10u * 1024u * 1024u)
#define EFLMAIL_ATTACHMENT_NAME_MAX 180u
#define EFLMAIL_ATTACHMENT_TYPE_MAX 120u
/* Read one regular, non-symlink file, sanitize its display name and detect a
 * simple media type from its extension. Zeroed on entry; clear on success and
 * on error. Errors are caller-owned English text with no file contents. */
int eflmail_attachment_file_read(const char *, Eflmail_Attachment *, char **);
void eflmail_attachment_clear(Eflmail_Attachment *);
int eflmail_attachment_name_valid(const char *);
int eflmail_attachment_type_valid(const char *);
int eflmail_attachment_valid(const Eflmail_Attachment *);
int eflmail_attachment_list_valid(const Eflmail_Attachment *, size_t);
int eflmail_attachment_list_copy(Eflmail_Attachment **, size_t *, const Eflmail_Attachment *, size_t);
void eflmail_attachment_list_clear(Eflmail_Attachment *, size_t);
int eflmail_attachment_list_equal(const Eflmail_Attachment *, size_t, const Eflmail_Attachment *, size_t);
/* RFC 2231/5987 percent encoding of a UTF-8 filename (no charset prefix). */
char *eflmail_attachment_mime_parameter(const char *);
char *eflmail_attachment_type_for_name(const char *);
#endif
