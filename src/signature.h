#ifndef EFLMAIL_SIGNATURE_H
#define EFLMAIL_SIGNATURE_H
#include "attachment.h"
#include <stdatomic.h>
#define EFLMAIL_SIGNATURE_PAYLOAD_MAX (8u * 1024u * 1024u)
#define EFLMAIL_SIGNATURE_HTML_MAX (256u * 1024u)
#define EFLMAIL_SIGNATURE_ASSETS_MAX 4u
#define EFLMAIL_SIGNATURE_ASSET_MAX (2u * 1024u * 1024u)
#define EFLMAIL_SIGNATURE_TOTAL_MAX (4u * 1024u * 1024u)
typedef struct {
   char *cid;
   Eflmail_Attachment file;
} Eflmail_Signature_Asset;
typedef struct {
   char *identity,*html,*plain;
   Eflmail_Signature_Asset assets[EFLMAIL_SIGNATURE_ASSETS_MAX];
   size_t count;
} Eflmail_Signature;
void eflmail_signature_clear(Eflmail_Signature *);
/* Bounded deep copy into zeroed output; semantic validation belongs to worker
 * import/load/save boundaries, avoiding reparsing HTML on each editor change. */
int eflmail_signature_copy(Eflmail_Signature *,const Eflmail_Signature *);
int eflmail_signature_equal(const Eflmail_Signature *,const Eflmail_Signature *);
int eflmail_signature_valid(const Eflmail_Signature *);
/* Strict bounded snapshot codec, shared by profiles and drafts. No I/O. */
char *eflmail_signature_encode(const Eflmail_Signature *);
int eflmail_signature_decode(const char *,Eflmail_Signature *);
/* Worker-only import. Local regular image files are copied once. HTTPS images
 * require explicit download opt-in; verified TLS, no redirects or later fetches.
 * Output is unchanged on failure/cancellation. Error text is caller-owned. */
int eflmail_signature_import(const char *html_file,const char *identity,int download,
   const atomic_bool *,Eflmail_Signature *,char **error);
/* Worker-only profile operations, isolated by account and canonical From.
 * Existing private directory required. Atomic replacement, no source paths in
 * stored snapshots. Missing profiles load as an empty signature for identity. */
int eflmail_signature_profile_load(const char *dir,const char *account,const char *identity,Eflmail_Signature *,char **error);
int eflmail_signature_profile_save(const char *dir,const char *account,const Eflmail_Signature *,const atomic_bool *,char **error);
/* Append to a generated HTML body's closing body tag, or build a document for a
 * plain message. Returns a complete HTML document, without external images. */
char *eflmail_signature_html(const Eflmail_Signature *,const char *body_html,const char *body_markup);
char *eflmail_signature_plain(const Eflmail_Signature *,const char *body);
#endif
