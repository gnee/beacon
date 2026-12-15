#ifndef EFLMAIL_AUTOCONFIG_H
#define EFLMAIL_AUTOCONFIG_H
#include "config.h"
#include <stddef.h>
typedef struct Eflmail_Autoconfig Eflmail_Autoconfig;
typedef enum { EFLMAIL_AUTOCONFIG_THUNDERBIRD=1,EFLMAIL_AUTOCONFIG_ISPDB,EFLMAIL_AUTOCONFIG_DOMAIN,EFLMAIL_AUTOCONFIG_MANUAL } Eflmail_Autoconfig_Source;
typedef struct {
   const char *directory,*thunderbird_root,*ispdb_base,*ca_file;
   const char *profile_path; /* existing registered eflmail profile, explicit password update */
   int allow_network;
   const Eflmail_Account *manual; /* optional advanced, verified implicit TLS */
} Eflmail_Autoconfig_Options;
typedef struct {
   Eflmail_Account account;const char *profile_path;
   Eflmail_Autoconfig_Source source;int oauth,updated;
} Eflmail_Autoconfig_Result;
/* Discovery/profile persistence on a bounded worker. Lookup sends no password
 * or full email address to an autoconfig service. The user's Connect action
 * creates a private application-managed profile; no IMAP/SMTP operation here.
 * Borrowed result; free safely cancels/detaches, including inside the callback. */
Eflmail_Autoconfig *eflmail_autoconfig_start(const Eflmail_Autoconfig_Options *,const char *email,const char *password,
   void (*done)(void *,const Eflmail_Autoconfig_Result *,const char *),void *);
void eflmail_autoconfig_free(Eflmail_Autoconfig *);
int eflmail_autoconfig_active(void);
/* Metadata-only synchronous helpers for workers/tests; never evaluate prefs JS
 * or read Thunderbird messages, login/keyring databases or stored passwords. */
int eflmail_autoconfig_email_valid(const char *);
int eflmail_autoconfig_account_valid(const Eflmail_Account *,const char *email);
int eflmail_autoconfig_xml(const void *,size_t,const char *email,Eflmail_Account *,int *oauth);
int eflmail_autoconfig_thunderbird(const char *root,const char *email,Eflmail_Account *,int *oauth);
#endif
