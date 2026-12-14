#ifndef EFLMAIL_OAUTH_H
#define EFLMAIL_OAUTH_H
#include <time.h>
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
