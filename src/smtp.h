#ifndef EFLMAIL_SMTP_H
#define EFLMAIL_SMTP_H
#include "config.h"
#include "message.h"
#include "signature.h"
typedef struct Eflmail_Smtp Eflmail_Smtp;
typedef enum {
   EFLMAIL_SMTP_NOT_STARTED,
   EFLMAIL_SMTP_PENDING,
   EFLMAIL_SMTP_REJECTED,
   EFLMAIL_SMTP_ACCEPTED,
   EFLMAIL_SMTP_UNCERTAIN
} Eflmail_Smtp_Outcome;
typedef struct {
   void *data;
   void (*status)(void *data, const char *text);
   void (*done)(void *data, int accepted, const char *text);
} Eflmail_Smtp_Cbs;
typedef struct {
   const char *from,*to,*cc,*bcc,*subject,*body,*in_reply_to,*references;
   const char *message_id; /* Optional stable single RFC Message-ID for a durable attempt. */
   /* Optional complete UTF-8 HTML document. When present the message carries a
    * multipart/alternative with the plain body first and this HTML second. */
   const char *html_body;
   const Eflmail_Signature *signature; /* Validated immutable CID assets. */
   /* Bounded outgoing attachments; copied while the message is built. The
    * plain-text body remains the first part of a multipart/mixed message. */
   const Eflmail_Attachment *attachments;
   size_t attachment_count;
} Eflmail_Submission;
/* Structured recipients are deduplicated To, then Cc, then Bcc. Every intended
 * recipient must be accepted before DATA. Bcc enters only the SMTP envelope,
 * never message headers. Copies data; no network before start. */
Eflmail_Smtp *eflmail_smtp_new_message(const Eflmail_Account *,const Eflmail_Submission *,const Eflmail_Smtp_Cbs *,char **error);
/* Explicit XOAUTH2; requires verified implicit TLS and From equal to username.
 * Copies an access token in memory only, never uses account.password, and never
 * falls back to another mechanism. Caller supplies a fresh token before start.
 * No provider-specific Sent APPEND or automatic retry is performed. */
Eflmail_Smtp *eflmail_smtp_new_oauth_message(const Eflmail_Account *,const char *access_token,
   const Eflmail_Submission *,const Eflmail_Smtp_Cbs *,char **error);
Eflmail_Smtp_Outcome eflmail_smtp_outcome(const Eflmail_Smtp *);
/* Completes once; after DATA might have been queued, cancellation is uncertain.
 * Before start, cancellation reports rejection. Free only detaches callbacks. */
void eflmail_smtp_cancel(Eflmail_Smtp *);
/* Compatibility single-recipient input, plain-text submission with implicit TLS and AUTH PLAIN.
 * Copies inputs. No network activity until start. Error is caller-owned.
 * Callbacks run on Ecore; defer free until after they return. No automatic retry. */
Eflmail_Smtp *eflmail_smtp_new(const Eflmail_Account *account, const char *from,
   const char *to, const char *subject, const char *body,
   const Eflmail_Smtp_Cbs *cbs, char **error);
int eflmail_smtp_start(Eflmail_Smtp *smtp, double timeout, const char *ca_file);
void eflmail_smtp_free(Eflmail_Smtp *smtp);
#endif
