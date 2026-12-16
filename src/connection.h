#ifndef EFLMAIL_CONNECTION_H
#define EFLMAIL_CONNECTION_H
#include <stdint.h>
#include <stddef.h>
#include "message.h"

/* Non-blocking IMAP session driven by Ecore_Con.
 *
 * The connection performs, in order: TCP(+TLS) connect, wait for the server
 * greeting (* OK -> send LOGIN, * PREAUTH -> skip LOGIN), wait for the tagged
 * LOGIN response (OK -> send LIST, NO/BAD -> report failure), then collect
 * UNTAGGED LIST replies until the tagged LIST response (OK -> report the
 * folder list). All work happens on the Ecore main loop; nothing blocks.
 */

typedef struct _Eflmail_Connection Eflmail_Connection;

typedef struct
{
   unsigned long uid;
   unsigned long size;
   int seen;
   char *subject;
   char *from;
   char *date;
   char *provider_id; /* Optional unsigned Gmail X-GM-MSGID decimal text. */
   int draft; /* IMAP \Draft, not inferred from a localized mailbox name. */
} Eflmail_Message;

typedef struct {
   const Eflmail_Message *messages; int count;
   const char *mailbox; uint32_t uidvalidity;
   uint64_t serial; unsigned long first_sequence,last_sequence,total;
   int first,complete;
} Eflmail_History_Page;

typedef enum {
   EFLMAIL_ACTION_CONFIRMED=0, EFLMAIL_ACTION_FAILED,
   EFLMAIL_ACTION_UNCERTAIN, EFLMAIL_ACTION_CANCELLED
} Eflmail_Action_Result;
typedef enum { EFLMAIL_LABEL_ARCHIVE=1,EFLMAIL_LABEL_REMOVE=2,EFLMAIL_LABEL_TRASH=3 } Eflmail_Label_Action;
enum { EFLMAIL_FOLDER_ALL=1,EFLMAIL_FOLDER_TRASH=2,EFLMAIL_FOLDER_JUNK=4,EFLMAIL_FOLDER_DRAFTS=8,EFLMAIL_FOLDER_SENT=16 };
typedef struct {
   uint64_t serial; uint32_t uid;
   Eflmail_Label_Action action; Eflmail_Action_Result result;
   int reconciliation;
   const char *provider_id,*removed_folder,*destination;
   uint32_t destination_validity,destination_uid,flags;
} Eflmail_Label_Result;

typedef struct
{
   void *user_data;

   /* Human-readable status line ("Connecting…", "Disconnected", …). */
   void (*on_status)(void *user_data, const char *status);

   /* Authentication finished: ok != 0 on success; on failure @error is a
    * message valid until the next callback. */
   void (*on_login)(void *user_data, int ok, const char *error);

   /* Folder listing arrived: @names holds @count strings, valid until the
    * next callback. */
   void (*on_folders)(void *user_data, const char **names, int count);

   /* Last 50 messages in the selected folder; strings owned by the session
    * until the next select/free. Bodies are not retrieved here. */
   void (*on_messages)(void *user_data, const Eflmail_Message *messages, int count);
   /* Body/error is session-owned; copy it to retain past the callback. */
   void (*on_content)(void *,unsigned long,Eflmail_Content *); /* borrowed, may retain */
   void (*on_body)(void *user_data, unsigned long uid, const char *body, const char *error);
   /* Exact bounded RFC822 bytes, before decode. Borrowed; copy to a worker.
    * Errors carry no partial bytes; decoded in-memory hits do not emit this. */
   void (*on_raw_body)(void *,uint64_t serial,unsigned long uid,const void *,size_t,const char *);
   void (*on_mailbox_change)(void *user_data, unsigned long message_count);
   /* Selection identity arrives before message metadata, including empty folders.
    * 0 means the server supplied no UIDVALIDITY: never persist by UID in that
    * case. Strings are borrowed; enqueue copied values to the storage worker. */
   /* Opt-in history: one <=50 header batch; acknowledge with history_next
    * after storage commits. Borrowed data; copy before returning. */
   void (*on_history)(void *,const Eflmail_History_Page *);
   void (*on_mailbox_selected)(void *user_data, const char *mailbox, uint32_t uidvalidity);
   /* Explicit read/unread only. Confirmation follows UID flag verification and
    * restoration of read-only selection. Transport loss never replays a write. */
   void (*on_seen)(void *,uint64_t serial,uint32_t uid,int seen,Eflmail_Action_Result);
   void (*on_labels)(void *,const Eflmail_Label_Result *);
   /* Unsolicited UID-scoped Seen observation in the selected session. No write
    * permission is implied. Return 0 when queued locally; nonzero or no callback
    * requests a coalesced read-only header refresh. No sequence-number guessing. */
   int (*on_flags)(void *,uint64_t serial,uint32_t uid,int seen);
} Eflmail_Connection_Cbs;

/* Create a connection. @use_tls enables TLS with verification (never
 * disabled). Returns NULL on allocation failure. */
Eflmail_Connection *eflmail_connection_new(const char *host, int port,
                                           int use_tls, const char *user,
                                           const char *password,
                                           const Eflmail_Connection_Cbs *cbs);

/* Configure before start. Every greeting/reconnect requests a fresh token on the
 * Ecore loop. Supply it with oauth_token; NULL aborts authentication. No password
 * fallback. TLS required except literal 127.0.0.1 for loopback fixtures. */
int eflmail_connection_oauth_set(Eflmail_Connection *,void (*needed)(void *),void *);
int eflmail_connection_oauth_token(Eflmail_Connection *,const char *token);

/* Start the connection on the Ecore main loop. Returns 0 on success, -1 if
 * it could not be started (the status callback reports why). */
int eflmail_connection_start(Eflmail_Connection *conn);

/* Select a folder and fetch bounded metadata asynchronously. Returns -1 if
 * busy/disconnected or the mailbox is invalid. No message bodies fetched. */
int eflmail_connection_select(Eflmail_Connection *conn, const char *mailbox);

/* Opt in before start to the existing bounded exponential reconnect policy for
 * transient failures before the first login. Auth/certificate rejections remain
 * terminal; this never replays mailbox mutations or SMTP submission. */
int eflmail_connection_startup_retry_set(Eflmail_Connection *,int enabled);
int eflmail_connection_history_set(Eflmail_Connection *,int enabled);
int eflmail_connection_history_next(Eflmail_Connection *);
void eflmail_connection_history_stop(Eflmail_Connection *);
/* A persisted page may refer to a UID outside the current wire batch. Bind the
 * request to this exact selected mailbox/session serial, never just a UID. */
int eflmail_connection_fetch_large(Eflmail_Connection *,uint64_t serial,unsigned long uid);
int eflmail_connection_fetch_raw_body(Eflmail_Connection *,uint64_t serial,unsigned long uid);
int eflmail_connection_fetch_scoped_body(Eflmail_Connection *,uint64_t serial,unsigned long uid);
int eflmail_connection_set_seen(Eflmail_Connection *,uint64_t serial,uint32_t uidvalidity,uint32_t uid,int seen);
int eflmail_connection_seen_busy(const Eflmail_Connection *);
/* Authenticated transport, including fetch/IDLE work; false while reconnecting. */
int eflmail_connection_online(const Eflmail_Connection *);
int eflmail_connection_seen_ready(const Eflmail_Connection *);
void eflmail_connection_actions_resume(Eflmail_Connection *);
unsigned eflmail_connection_folder_role(const Eflmail_Connection *,const char *name);
int eflmail_connection_labels_available(const Eflmail_Connection *,Eflmail_Label_Action);
int eflmail_connection_labels(Eflmail_Connection *,uint64_t serial,uint32_t validity,uint32_t uid,const char *provider_id,Eflmail_Label_Action);

/* Fetch one body with BODY.PEEK, using an eight-entry cache scoped to the
 * selected mailbox. Returns -1 if busy or UID not in the metadata list. */
int eflmail_connection_fetch_body(Eflmail_Connection *conn, unsigned long uid);

/* Monitor timings, before start. Defaults: renew IDLE after 25 minutes,
 * NOOP fallback every 30 seconds; reconnect starts at 1 second, doubles to
 * 60 seconds, and stops after five consecutive failures. */
int eflmail_connection_monitor_options_set(Eflmail_Connection *conn, double idle,
                                           double poll, double reconnect);

/* Configure before start: per-operation timeout and optional PEM trust anchors.
 * NULL ca_file uses EFL's system trust store. Verification stays enabled. */
int eflmail_connection_options_set(Eflmail_Connection *conn, double timeout,
                                    const char *ca_file);

/* Callbacks run on the Ecore loop. Defer freeing the connection until after
 * the callback returns. */
/* Free the connection and its Ecore_Con server. */
void eflmail_connection_free(Eflmail_Connection *conn);

#endif /* EFLMAIL_CONNECTION_H */
