#ifndef EFLMAIL_UI_COMPOSE_H
#define EFLMAIL_UI_COMPOSE_H
#include <Elementary.h>
#include "smtp.h"
#include "draft_work.h"
#include "google.h"
#include "attachment_work.h"
#include "ui_contact_completion.h"
#include "signature_work.h"
typedef struct {
   Evas_Object *win, *from, *to, *subject, *body, *status, *send;
   Evas_Object *cc,*bcc,*save_draft,*restore_draft,*new_draft,*close_button,*identity;
   Evas_Object *draft_popup,*draft_list,*draft_more;
   Evas_Object *attach_button,*attachments_box;
   Evas_Object *format_box,*bold_button,*italic_button,*underline_button,*link_button,*unlink_button,*link_dialog;
   Eflmail_Attachment *attachments;
   size_t attachment_count;
   Eflmail_Attachment_Load *attachment_load;
   int attachment_status,attachment_close_pending;
   Eflmail_Drafts *drafts;
   Evas_Object *contacts_box,*contacts_pending,*contacts_manage;
   Eflmail_Contact_Completion *completion;
   char *contacts_directory;char contacts_expected[33];
   Eflmail_Signature signature;
   Eflmail_Signature_Work *signature_work;
   Ecore_Timer *signature_timer;
   Evas_Object *signature_settings,*signature_dialog,*signature_context,*signature_images;
   Evas_Object *signature_box,*signature_include,*signature_import,*signature_download,*signature_clear,*signature_preview,*signature_label;
   char *signature_directory,*signature_identity;
   int signature_importing,signature_busy,signature_error,signature_close_pending,signature_keep_snapshot;
   Eflmail_Draft baseline;
   char *in_reply_to,*thread_references;
   char draft_id[33],draft_after[33],draft_account[33];
   uint64_t revision,saving_revision;
   int send_after_save,send_cancelled;
   char attempt[33];
   int send_after_begin,send_committed,send_final_result;
   int dirty,draft_busy,loading,close_after_save,send_allowed,draft_status,draft_operation;
   Eflmail_Account account;
   Eflmail_Smtp *smtp;
   Eflmail_Google_Options google_options;
   Eflmail_Google *google;
   Ecore_Job *google_cleanup;
   time_t google_expiry;
   int google_enabled,google_pending,google_token_ready;
   Evas_Object *view_sent;
   int result;
   void (*closed)(void *data);
   void *data;
} Eflmail_Compose;
Eflmail_Compose *eflmail_compose_open(Evas_Object *parent, const Eflmail_Account *account,
                                      void (*closed)(void *), void *data);
int eflmail_compose_drafts_set(Eflmail_Compose *,const char *directory,const char *account_id);
int eflmail_compose_profile_drafts_set(Eflmail_Compose *,const char *directory,const char *profile_key,const Eflmail_Stored_Account *);
/* Pinned draft account; NULL id waits for profile resolution. No account switch
 * can rebind this composer to another account's contacts. */
int eflmail_compose_contacts_set(Eflmail_Compose *,const char *directory,const char *account_id);
/* Import is explicit and asynchronous, including any opt-in HTTPS acquisition.
 * Signatures stay separate from body edits, pinned to saved account and From. */
int eflmail_compose_signatures_set(Eflmail_Compose *,const char *directory);
int eflmail_compose_signature_import(Eflmail_Compose *,const char *html_file,int download,char **error);
/* Bind before editing to this composer's explicit saved Google account. Copies
 * endpoint/directory settings; the protected grant supplies client credentials.
 * Every explicit Send refreshes its own token. Does not authorize a live send. */
int eflmail_compose_google_set(Eflmail_Compose *,const Eflmail_Google_Options *);
/* Prefill a new, unchanged editor. Never starts SMTP or overwrites an active,
 * uncertain or edited composition. The account/id binding remains unchanged. */
int eflmail_compose_prefill(Eflmail_Compose *,const Eflmail_Draft *);
/* Explicit attachment actions used by the native file selector and tests.
 * Add returns 0 when a bounded worker read is scheduled; completion updates
 * attachment_status (1 pending, 0 success, -1 failure) and the visible status. Errors returned through
 * char ** concern scheduling only. Save/send wait for completion. Successful
 * add/remove marks the composition dirty; no message is sent. */
int eflmail_compose_attachment_add(Eflmail_Compose *,const char *,char **);
int eflmail_compose_attachment_remove(Eflmail_Compose *,size_t);
/* Apply or toggle bold, italic or underline ("b", "i", "u") on the current body
 * selection. Returns -1 with a status message when nothing is selected or the
 * editor is locked. No message is sent. */
int eflmail_compose_format(Eflmail_Compose *,const char *tag);
/* Link the current selection to an http, https or mailto URL, inserting the URL
 * as text when nothing is selected; a NULL url removes a selected link. */
int eflmail_compose_link(Eflmail_Compose *,const char *url);
/* Complete HTML alternative for the current body, NULL for unformatted text.
 * *failed is set when formatted text could not be converted. Caller frees. */
char *eflmail_compose_body_html(Eflmail_Compose *c,int *failed);
void eflmail_compose_send_allowed(Eflmail_Compose *,int allowed);
/* Normal user close saves modified text before deleting the window. */
void eflmail_compose_request_close(Eflmail_Compose *);
#endif
