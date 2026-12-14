#ifndef EFLMAIL_ACCOUNTS_H
#define EFLMAIL_ACCOUNTS_H
#include "store.h"
#include "config.h"
typedef struct Eflmail_Accounts Eflmail_Accounts;
typedef enum { EFLMAIL_ACCOUNTS_LIST,EFLMAIL_ACCOUNTS_CHOOSE,EFLMAIL_ACCOUNTS_REGISTER,EFLMAIL_ACCOUNTS_PROFILE } Eflmail_Accounts_Operation;
typedef struct {
   Eflmail_Accounts_Operation op;uint64_t serial;
   const char *id,*after,*path;int online;
   Eflmail_Stored_Account metadata;
} Eflmail_Accounts_Request;
typedef struct {
   Eflmail_Accounts_Operation op;uint64_t serial;int status;
   char id[33];
   Eflmail_Account_Page page;
   Eflmail_Account_Preferences preferences[EFLMAIL_STORE_ACCOUNT_PAGE];
   Eflmail_Stored_Account selected;
   Eflmail_Account_Preferences selected_preferences;
   Eflmail_Account profile; /* PROFILE only; borrowed credentials, wiped on release. */
} Eflmail_Accounts_Result;
/* Main-loop API; all database/profile I/O on one worker. LIST never loads a
 * configuration file, keyring or network. At most eight queued requests.
 * Explicit directory must exist and be private; NULL is XDG application data.
 * Callbacks borrow results, may submit another request or free the controller. */
Eflmail_Accounts *eflmail_accounts_new(const char *directory,void (*done)(void *,const Eflmail_Accounts_Result *),void *);
int eflmail_accounts_submit(Eflmail_Accounts *,const Eflmail_Accounts_Request *);
int eflmail_accounts_busy(const Eflmail_Accounts *);
void eflmail_accounts_free(Eflmail_Accounts *);
int eflmail_accounts_active(void);
#endif
