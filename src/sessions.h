#ifndef BEACON_SESSIONS_H
#define BEACON_SESSIONS_H
#include "config.h"
#include "connection.h"
#define BEACON_SESSIONS_MAX 8u
typedef struct Eflmail_Sessions Eflmail_Sessions;
typedef struct {
   char id[33],label[513];
   uint64_t generation;
   int running,oauth; /* running owns a started transport, not proof of login */
} Eflmail_Session_Info;
typedef struct {
   double timeout,idle,poll,reconnect; /* zero uses existing transport defaults */
   const char *ca_file;
   int oauth,history,retry_initial; /* history must be chosen before the transport starts */
} Eflmail_Session_Options;
typedef enum {
   BEACON_SESSION_STATUS,BEACON_SESSION_LOGIN,BEACON_SESSION_FOLDERS,
   BEACON_SESSION_MESSAGES,BEACON_SESSION_CONTENT,BEACON_SESSION_BODY,
   BEACON_SESSION_RAW_BODY,BEACON_SESSION_MAILBOX_CHANGE,BEACON_SESSION_HISTORY,
   BEACON_SESSION_SELECTED,BEACON_SESSION_SEEN,BEACON_SESSION_LABELS,
   BEACON_SESSION_FLAGS,BEACON_SESSION_TOKEN_NEEDED,BEACON_SESSION_STOPPED,
   BEACON_SESSION_FOCUSED
} Eflmail_Session_Event_Type;
typedef struct {
   Eflmail_Session_Event_Type type;
   const char *account_id;
   uint64_t generation,serial;
   const char *text,*error,*mailbox;
   int ok,count,seen;
   unsigned long uid,total;
   uint32_t validity;
   const char **folders;
   const Eflmail_Message *messages;
   Eflmail_Content *content;
   const void *raw;size_t length;
   const Eflmail_History_Page *page;
   const Eflmail_Label_Result *labels;
   Eflmail_Action_Result outcome;
} Eflmail_Session_Event;
/* Main-loop owner (Ecore initialized), no I/O at construction or add. Uses the existing verified-TLS
 * Ecore transport; no parallel credential store. Borrowed event data is valid
 * only during callback (content can be retained using content_ref). The callback
 * returns 0 for FLAGS accepted by storage; otherwise request read-only resync.
 * It may stop/remove accounts or free the owner; transport destruction is deferred. */
Eflmail_Sessions *eflmail_sessions_new(int (*event)(void *,const Eflmail_Session_Event *),void *);
int eflmail_sessions_add(Eflmail_Sessions *,const char *account_id,const char *label);
int eflmail_sessions_get(const Eflmail_Sessions *,const char *account_id,Eflmail_Session_Info *);
size_t eflmail_sessions_count(const Eflmail_Sessions *);
/* The caller resolves the persistent id/configuration pairing. First start
 * pins host/port/TLS/user/auth method for this slot. Password/token
 * rotation is allowed; rebinding an id to a different principal is refused. */
int eflmail_sessions_start(Eflmail_Sessions *,const char *account_id,const Eflmail_Account *,const Eflmail_Session_Options *);
/* Offline retains the slot; remove detaches it. Neither affects other accounts.
 * A stopped transport is released after its callback returns; restart is allowed
 * after STOPPED. Stopping cannot reverse a server mutation; callers retain
 * outcome journals and reconcile uncertainty separately. All events from a stopped/removed generation are suppressed. */
int eflmail_sessions_offline(Eflmail_Sessions *,const char *account_id);
int eflmail_sessions_remove(Eflmail_Sessions *,const char *account_id);
/* Presentation focus only, including offline accounts: never selects a mailbox,
 * accesses credentials or disconnects another account. No implicit replacement
 * focus when the focused slot is removed. */
int eflmail_sessions_focus(Eflmail_Sessions *,const char *account_id);
const char *eflmail_sessions_focused(const Eflmail_Sessions *);
/* Generation-bound non-owning transport access for explicit folder/body/action
 * requests. Never free this pointer or retain it after a callback/owner change. */
Eflmail_Connection *eflmail_sessions_connection(Eflmail_Sessions *,const char *account_id,uint64_t generation);
/* TOKEN_NEEDED.serial is a unique request id, renewed on every greeting.
 * Supply it with the generation: late/duplicate refresh results are refused. */
int eflmail_sessions_oauth_token(Eflmail_Sessions *,const char *account_id,uint64_t generation,uint64_t request_id,const char *token);
void eflmail_sessions_free(Eflmail_Sessions *);
/* Drain deferred frees while Ecore is still initialized. */
int eflmail_sessions_pending(void);
#endif
