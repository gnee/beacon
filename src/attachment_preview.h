#ifndef EFLMAIL_ATTACHMENT_PREVIEW_H
#define EFLMAIL_ATTACHMENT_PREVIEW_H
#include "message.h"
#include <stddef.h>

/* Automatic inline previews for ordinary image attachments.
 *
 * Images already referenced by a message's HTML (Content-ID) are left to the
 * message itself. This module selects the remaining raster images that the
 * protected HTML surface can render and builds a small, escaped section to
 * append after the body. It never fetches, executes or opens anything.
 *
 * Limits keep one message from turning the reader into an image browser:
 * 16 images, 8 MiB per image and 32 MiB in total. SVG is intentionally not
 * accepted because it is active content; PDF and office documents need an
 * external viewer and are never embedded here.
 */
#define EFLMAIL_PREVIEW_COUNT_MAX 16u
#define EFLMAIL_PREVIEW_IMAGE_MAX (8u * 1024u * 1024u)
#define EFLMAIL_PREVIEW_TOTAL_MAX (32u * 1024u * 1024u)

typedef struct {
   size_t attachment;        /* index in Eflmail_Content.attachments */
   char *cid;                /* CID to place in the generated HTML */
   const char *type;         /* borrowed media type */
   const unsigned char *data;/* borrowed payload */
   size_t length;
} Eflmail_Preview_Image;

typedef struct {
   Eflmail_Preview_Image *images;
   size_t count;
   char *html;               /* owned escaped snippet, NULL when count is 0 */
} Eflmail_Preview;

/* Types accepted by the protected renderer. Exposed for the JSON image list. */
int eflmail_attachment_image_supported(const Eflmail_Attachment *attachment);

/* Whether at least one image attachment could be previewed under the limits.
 * Used to enable the HTML view for a plain-text message that has images. */
int eflmail_attachment_preview_available(const Eflmail_Content *content);

/* Build previews for images not already referenced by html. html may be NULL.
 * Return 0 on success (possibly with count 0) and -1 on invalid input. */
int eflmail_attachment_preview_build(const Eflmail_Content *content,
   const char *html, Eflmail_Preview *out, char **error);

/* Find the chosen preview for an attachment index, or NULL. */
const Eflmail_Preview_Image *eflmail_attachment_preview_find(
   const Eflmail_Preview *preview, size_t attachment);

/* Release owned CID strings and HTML. Safe on a zeroed structure. */
void eflmail_attachment_preview_clear(Eflmail_Preview *preview);

#endif
