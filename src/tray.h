#ifndef EFLMAIL_TRAY_H
#define EFLMAIL_TRAY_H

/* Notification-area icon with two transports, chosen automatically:
 * org.kde.StatusNotifierItem over the session bus when a StatusNotifier
 * watcher with a registered host exists (Enlightenment, GNOME, KDE), and the
 * freedesktop.org XEmbed system tray protocol otherwise. No theme lookup,
 * icon file or network access is involved. */

typedef struct _Eflmail_Tray Eflmail_Tray;

/* Right click (XEmbed) or an explicit SNI ContextMenu/Activate call: open the
 * native fallback menu. SNI hosts can render com.canonical.dbusmenu directly. */
typedef void (*Eflmail_Tray_Activate)(void *data,int x_root,int y_root);
/* dbusmenu "Show / Hide" entry and the XEmbed left click: show or hide the
 * application window. */
typedef void (*Eflmail_Tray_Toggle)(void *data);
/* dbusmenu "Quit" entry: end the application through the close barriers. */
typedef void (*Eflmail_Tray_Quit)(void *data);
/* The manager or watcher went away after having shown the icon. */
typedef void (*Eflmail_Tray_Closed)(void *data);

/* Start showing the icon. With a session bus the StatusNotifier registration
 * completes asynchronously from the Ecore main loop: embedded() turns 1 when
 * the watcher confirms, and a later refusal falls back to XEmbed or reports
 * closed. Without a bus the XEmbed manager must answer immediately, or NULL
 * is returned with a malloc'd error owned by the caller. */
Eflmail_Tray *eflmail_tray_new(Eflmail_Tray_Activate activate,
   Eflmail_Tray_Toggle toggle,Eflmail_Tray_Quit quit,Eflmail_Tray_Closed closed,
   void *data,char **error);
/* 1 once a manager or watcher shows the icon. */
int eflmail_tray_embedded(const Eflmail_Tray *tray);
void eflmail_tray_free(Eflmail_Tray *tray);

#endif
