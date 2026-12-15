#ifndef EFLMAIL_SINGLE_INSTANCE_H
#define EFLMAIL_SINGLE_INSTANCE_H

/* Per-user, per-display single-instance gate for the desktop application.
 *
 * The primary process owns an abstract Unix socket. A later launch detects it,
 * sends one activation request and exits, so the existing window can be shown
 * and raised. Abstract sockets disappear with their owner: a crash never leaves
 * a stale lock file behind. No network access and no X11/Wayland dependency are
 * involved; the display string only separates sessions of the same user.
 *
 * Call from the Ecore main loop: the activation handler is an Ecore fd handler.
 */

typedef struct _Eflmail_Instance Eflmail_Instance;

/* Invoked on the primary instance when a later launch asks for activation. */
typedef void (*Eflmail_Instance_Activate)(void *data);

/* Claim ownership for application/display.
 *
 * Returns 1 and sets *instance when this process is primary. Returns 0 when an
 * instance already answered and the activation request was sent; *instance is
 * NULL and the caller should exit. Returns -1 on invalid input or a local
 * socket failure; error, when returned, is a malloc'd string owned by the
 * caller. activate may be NULL, in which case activation requests are accepted
 * and ignored.
 */
int eflmail_instance_start(const char *application, const char *display,
   Eflmail_Instance_Activate activate, void *data, Eflmail_Instance **instance,
   char **error);

void eflmail_instance_free(Eflmail_Instance *instance);

#endif
