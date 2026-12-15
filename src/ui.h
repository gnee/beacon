#ifndef EFLMAIL_UI_H
#define EFLMAIL_UI_H

int eflmail_ui_run(int argc, char **argv);

/* Bring the running application window back from hiding or iconification.
 * Safe to call before the window exists; used by the single-instance handler. */
void eflmail_ui_activate(void);

#endif
