#ifndef EFLMAIL_CONFIG_H
#define EFLMAIL_CONFIG_H

/* Account configuration model and parser.
 *
 * Configuration is a simple "key = value" text file; '#' starts a comment.
 * Passwords are NOT stored in the repository: the password may appear as a
 * "password" key or come from the EFLMAIL_PASSWORD environment variable.
 */

typedef struct
{
   char *name;       /* account label, e.g. "personal" (required)          */
   char *imap_host;  /* IMAP server hostname (required)                    */
   int imap_port;    /* IMAP port, default 993                              */
   int imap_tls;     /* 1 = use TLS with verification (default 1)          */

   char *smtp_host;  /* SMTP server hostname (required)                    */
   int smtp_port;    /* SMTP port, default 465                              */
   int smtp_tls;     /* 1 = use TLS with verification (default 1)          */

   char *username;   /* login, e.g. user@example.org (required)            */
   char *password;   /* caller-owned; parser may fill it, app may override */
} Eflmail_Account;

/* Initialize an account with defaults (ports/TLS filled in). */
void eflmail_account_init(Eflmail_Account *acc);

/* Free all heap strings owned by @acc. */
void eflmail_account_free(Eflmail_Account *acc);

/* Parse configuration text.
 *
 * Returns 0 on success, -1 on error; on error *@err is set to a malloc'd
 * message (caller frees). Duplicate keys: last occurrence wins.
 * Unknown keys are ignored. Required keys: name, imap_host, smtp_host,
 * username. Recognized optional keys: imap_port, imap_tls, smtp_port,
 * smtp_tls, password, password_base64 (managed profiles; exact literal bytes).
 */
int eflmail_config_parse_text(const char *text, Eflmail_Account *acc,
                              char **err);

/* Parse a file at @path (same rules as eflmail_config_parse_text). */
int eflmail_config_parse_file(const char *path, Eflmail_Account *acc,
                              char **err);

#endif /* EFLMAIL_CONFIG_H */