#ifndef EFLMAIL_MESSAGE_H
#define EFLMAIL_MESSAGE_H
#include <stddef.h>
#define EFLMAIL_BODY_LIMIT (4 * 1024 * 1024)
#define EFLMAIL_BODY_MAX (64 * 1024 * 1024)
#define EFLMAIL_MIME_PARTS 128
#define EFLMAIL_MIME_DEPTH 16
typedef struct {
   char *name, *type, *cid;
   unsigned char *data;
   size_t length;
   int inline_part;
} Eflmail_Attachment;
typedef struct {
   char *from,*to,*cc,*reply_to,*subject,*date,*message_id,*in_reply_to,*references;
   int ambiguous; /* duplicate routing/thread fields: viewable, no guessed reply */
} Eflmail_Message_Headers;
typedef struct Eflmail_Content {
   unsigned int references;
   Eflmail_Message_Headers headers;
   char *text, *html;
   Eflmail_Attachment *attachments;
   size_t count;
} Eflmail_Content;
Eflmail_Content *eflmail_message_parse(const void *, size_t, char **error);
Eflmail_Content *eflmail_content_ref(Eflmail_Content *);
void eflmail_content_unref(Eflmail_Content *);
/* Save without overwriting or following symlinks, with private permissions. */
int eflmail_attachment_save(const Eflmail_Attachment *, const char *path, char **error);
/* All returned strings are owned by the caller. Errors are English and contain
 * no message data. The plain-text convenience API reports HTML-only content explicitly. */
char *eflmail_message_decode(const char *raw, size_t length, char **error);
char *eflmail_header_decode(const char *value);
#endif
