#ifndef EFLMAIL_UI_PREFERENCES_H
#define EFLMAIL_UI_PREFERENCES_H
/* Non-secret application view preference; all disk I/O runs on a worker. */
typedef enum { EFLMAIL_LAYOUT_STACKED=0,EFLMAIL_LAYOUT_COLUMNS=1 } Eflmail_Layout;
typedef struct Eflmail_Ui_Preferences Eflmail_Ui_Preferences;
typedef void (*Eflmail_Ui_Preferences_Done)(void *,Eflmail_Layout,int saving,const char *error);
Eflmail_Ui_Preferences *eflmail_ui_preferences_new(const char *directory,Eflmail_Ui_Preferences_Done,void *);
int eflmail_ui_preferences_save(Eflmail_Ui_Preferences *,Eflmail_Layout);
int eflmail_ui_preferences_busy(const Eflmail_Ui_Preferences *);
unsigned eflmail_ui_preferences_active(void);
void eflmail_ui_preferences_free(Eflmail_Ui_Preferences *);
#endif
