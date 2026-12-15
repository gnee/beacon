#ifndef EFLMAIL_TRAY_H
#define EFLMAIL_TRAY_H

/* Persistent system-tray icon using the freedesktop.org XEmbed tray protocol.
 *
 * The module claims nothing globally: it asks the running tray manager (for
 * example Enlightenment's systray) to dock one small icon window. It draws a
 * simple envelope locally, needs no theme or icon file, performs no network
 * access and installs its event handler in the Ecore main loop.
 *
 * A missing manager is reported by returning NULL with an error; the caller
 * keeps its no-tray fallback. Callbacks run on the Ecore main loop.
 */

typedef struct _Eflmail_Tray Eflmail_Tray;

/* Left click on the icon; coordinates are relative to the root window. */
typedef void (*Eflmail_Tray_Activate)(void *data, int x_root, int y_root);

/* The tray manager disappeared or destroyed the icon window. */
typedef void (*Eflmail_Tray_Closed)(void *data);

/* Returns NULL when no tray manager owns the current screen session, when X11
 * is unavailable or when the icon cannot be created. error, when returned, is
 * a malloc'd string owned by the caller. */
Eflmail_Tray *eflmail_tray_new(Eflmail_Tray_Activate activate,
   Eflmail_Tray_Closed closed, void *data, char **error);

/* 1 once the manager has reparented the icon into its tray, 0 before that. */
int eflmail_tray_embedded(const Eflmail_Tray *tray);

void eflmail_tray_free(Eflmail_Tray *tray);

#endif
