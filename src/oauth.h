#ifndef BEACON_OAUTH_H
#define BEACON_OAUTH_H
#include <stdlib.h>
#include <time.h>

/* Public Desktop OAuth client registered for Beacon. The client ID is not a
 * secret: native apps use PKCE and no client secret is required. Override it
 * with BEACON_GOOGLE_CLIENT_ID or the advanced account field. */
#define BEACON_GOOGLE_CLIENT_ID_DEFAULT \
   "517860163235-eepa0pn19ce9cd59odi70iro5cjsfuhv.apps.googleusercontent.com"

static inline const char *eflmail_google_client_id(void)
{
   const char *value=getenv("BEACON_GOOGLE_CLIENT_ID");
   return (value && *value) ? value : BEACON_GOOGLE_CLIENT_ID_DEFAULT;
}

typedef struct Eflmail_OAuth Eflmail_OAuth;
typedef struct {
   const char *client_id, *client_secret, *login_hint;
   const char *authorize_url, *token_url, *userinfo_url, *revoke_url, *ca_file;
   double request_timeout, authorization_timeout;
} Eflmail_OAuth_Config;
typedef struct {
   char *access_token, *refresh_token, *subject, *email;
   time_t expires_at;
} Eflmail_OAuth_Result;
/* Callbacks run on Ecore; result/error are borrowed. Defer freeing until callback
 * returns. Free detaches and cancels work. No tokens/response bodies are logged.
 * Endpoint overrides are for fixtures/adapters; production UI uses Google defaults.
 * Plain HTTP is accepted only for literal IPv4 loopback endpoints. */
void eflmail_oauth_google_config(Eflmail_OAuth_Config *config);
Eflmail_OAuth *eflmail_oauth_authorize(const Eflmail_OAuth_Config *config, int open_browser,
   void (*done)(void *, const Eflmail_OAuth_Result *, const char *), void *data, char **error);
Eflmail_OAuth *eflmail_oauth_refresh(const Eflmail_OAuth_Config *config, const char *refresh_token,
   void (*done)(void *, const Eflmail_OAuth_Result *, const char *), void *data, char **error);
Eflmail_OAuth *eflmail_oauth_revoke(const Eflmail_OAuth_Config *config, const char *token,
   void (*done)(void *, const Eflmail_OAuth_Result *, const char *), void *data, char **error);
const char *eflmail_oauth_authorization_url(const Eflmail_OAuth *flow);
void eflmail_oauth_cancel(Eflmail_OAuth *flow);
void eflmail_oauth_free(Eflmail_OAuth *flow);
void eflmail_oauth_result_clear(Eflmail_OAuth_Result *result);
#endif
