#ifndef EFLMAIL_SECRETS_H
#define EFLMAIL_SECRETS_H
#include <gio/gio.h>
typedef struct { char *client_id, *client_secret, *refresh_token, *subject, *email; } Eflmail_Secret;
/* Synchronous: worker only. No fallback to a file or environment storage.
 * Account ID is an opaque local ID, never a username/token. Caller frees errors. */
int eflmail_secret_put(const char *account_id,const Eflmail_Secret *value,GCancellable *cancel,char **error);
int eflmail_secret_get(const char *account_id,Eflmail_Secret *value,GCancellable *cancel,char **error);
int eflmail_secret_remove(const char *account_id,GCancellable *cancel,char **error);
void eflmail_secret_clear(Eflmail_Secret *value);
#endif
