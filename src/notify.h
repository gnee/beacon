#ifndef EFLMAIL_NOTIFY_H
#define EFLMAIL_NOTIFY_H
#include <stdint.h>

/* Persistent new-mail notification gate.
 *
 * The caller supplies stable message identity. A message is notified once per
 * account/mailbox/UIDVALIDITY/UID (or message id when UID is unavailable).
 * Initial synchronization and reconnection messages must be passed with
 * initial_sync != 0: they are remembered but never displayed, and they stay
 * in memory so a header backfill does not rewrite the state file per message;
 * call eflmail_notify_settle() once when the backfill ends to persist the
 * batch (free() also performs a best-effort save). A short bounded history is
 * persisted atomically in the state directory, so a restart or reconnect
 * cannot notify the same message again.
 *
 * Delivery is the freedesktop.org notification service. The default display is
 * silent, identifies the account, sender and subject, and opens the message via
 * the supplied callback when the notification is activated. No network access,
 * sound, image download or message body is involved.
 */

#ifndef EFLMAIL_NOTIFY_SEEN_MAX
#define EFLMAIL_NOTIFY_SEEN_MAX 4096u
#endif
#if EFLMAIL_NOTIFY_SEEN_MAX < 1
#error "EFLMAIL_NOTIFY_SEEN_MAX must be positive"
#endif

typedef struct _Eflmail_Notify Eflmail_Notify;

typedef struct {
   const char *account_id;    /* stable storage account id, required */
   const char *account_label; /* human-readable account label, optional */
   const char *mailbox;       /* canonical mailbox name, required */
   uint32_t uidvalidity;      /* 0 only when the provider supplies none */
   const char *uid;           /* decimal UID; required unless message_id is set */
   const char *message_id;    /* optional fallback identity and trace value */
   const char *sender;        /* From display text */
   const char *subject;       /* message subject */
} Eflmail_Notify_Message;

/* Called on notification activation with borrowed strings. uid is the supplied
 * UID, or message_id when the provider had no UID. */
typedef void (*Eflmail_Notify_Open)(void *data, const char *account_id,
   const char *mailbox, const char *uid);

/* Test/embedding hook. Return 0 when the notification was accepted, -1 on
 * immediate failure. id is optional and may be left at 0. */
typedef int (*Eflmail_Notify_Deliver)(void *data,
   const Eflmail_Notify_Message *message, unsigned *id);

/* Existing private state directory. Error text, when returned, is caller-owned
 * and must be freed with g_free(). Call arrival/free from the Ecore main loop:
 * the default transport uses Eldbus callbacks and signal handlers there. */
Eflmail_Notify *eflmail_notify_new(const char *state_directory,
   Eflmail_Notify_Open open, void *open_data, char **error);
void eflmail_notify_free(Eflmail_Notify *notify);

/* Remember the message and, unless this is an initial-sync event or a known
 * duplicate, show one notification. Returns 1 when delivered, 0 when recorded
 * silently/suppressed, and -1 on invalid input or a state/delivery failure.
 * A failed delivery stays recorded to avoid retry storms. */
int eflmail_notify_arrival(Eflmail_Notify *notify,
   const Eflmail_Notify_Message *message, int initial_sync, char **error);

/* Replace the freedesktop.org transport, for tests or an embedding host. Pass
 * NULL to restore the default transport. */
void eflmail_notify_set_deliver(Eflmail_Notify *notify,
   Eflmail_Notify_Deliver deliver, void *data);

/* Persist the history recorded by initial-sync arrivals, once per backfill.
 * Returns 0 when nothing was pending or the save succeeded, -1 otherwise. */
int eflmail_notify_settle(Eflmail_Notify *notify, char **error);

#endif
