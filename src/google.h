#ifndef EFLMAIL_GOOGLE_H
#define EFLMAIL_GOOGLE_H
#include "oauth.h"
typedef struct Eflmail_Google Eflmail_Google;
typedef enum { EFLMAIL_GOOGLE_AUTHORIZE, EFLMAIL_GOOGLE_CONNECT, EFLMAIL_GOOGLE_REVOKE } Eflmail_Google_Action;
typedef struct {
   Eflmail_OAuth_Config oauth;
   const char *directory; /* Private existing directory, or NULL for XDG default. */
   int open_browser;
   /* Optional existing Google account ID: worker reuses only the application's
    * OAuth client registration when adding another account, never its grant. */
   const char *client_source_id;
} Eflmail_Google_Options;
typedef struct {
   char account_id[33];
   const char *email, *access_token;
   time_t expires_at;
   int revoked;
} Eflmail_Google_Result;
/* One explicit account operation. Main-loop API; callbacks borrow result/error.
 * Free cancels and detaches callbacks, including during pending keyring work.
 * CONNECT/REVOKE use the requested email to load this application's registry.
 * Endpoint/directory overrides support isolated tests; production uses defaults.
 * Overlapping operations for one account/directory fail closed, including while
 * a detached worker finishes, so refresh cannot undo rotation/revocation. */
Eflmail_Google *eflmail_google_start(const Eflmail_Google_Options *,Eflmail_Google_Action,
   void (*done)(void *,const Eflmail_Google_Result *,const char *),void *,char **error);
const char *eflmail_google_authorization_url(const Eflmail_Google *);
void eflmail_google_free(Eflmail_Google *);
/* Main-loop count, including detached cancelling work; drain before shutdown. */
int eflmail_google_active(void);
#endif
