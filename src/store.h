#ifndef EFLMAIL_STORE_H
#define EFLMAIL_STORE_H
#include <stddef.h>
#include <stdint.h>
#include <stdatomic.h>

#define EFLMAIL_STORE_ID_SIZE 33
#define EFLMAIL_STORE_ACCOUNT_PAGE 32
#define EFLMAIL_STORE_MESSAGE_PAGE 100
#define EFLMAIL_STORE_BATCH_MAX 100
#define EFLMAIL_STORE_CURSOR_SIZE 257

typedef struct Eflmail_Store Eflmail_Store;
typedef enum {
   EFLMAIL_STORE_OK = 0,
   EFLMAIL_STORE_INVALID = -1,
   EFLMAIL_STORE_ERROR = -2,
   EFLMAIL_STORE_NOT_FOUND = -3,
   EFLMAIL_STORE_BUSY = -4,
   EFLMAIL_STORE_IO = -5,
   EFLMAIL_STORE_FULL = -6,
   EFLMAIL_STORE_SCHEMA = -7,
   EFLMAIL_STORE_THREAD = -8,
   EFLMAIL_STORE_STALE = -9,
   EFLMAIL_STORE_CANCELLED = -10,
   EFLMAIL_STORE_QUOTA = -11
} Eflmail_Store_Result;
#define EFLMAIL_STORE_FLAG_SEEN 1u
#define EFLMAIL_STORE_FLAG_DRAFT 2u
#define EFLMAIL_LOCAL_PAYLOAD_MAX (64u * 1024u * 1024u)
typedef enum { EFLMAIL_LOCAL_DRAFT=0, EFLMAIL_LOCAL_IMPORT=1 } Eflmail_Local_Kind;
typedef enum { EFLMAIL_PROVIDER_IMAP = 0, EFLMAIL_PROVIDER_GMAIL = 1 } Eflmail_Provider;

/* Deliberately excludes passwords, OAuth tokens and configuration-file paths.
 * Input strings are borrowed. Strings returned by get/page are caller-owned. */
typedef struct {
   char id[EFLMAIL_STORE_ID_SIZE];
   char *label, *username, *imap_host, *smtp_host;
   unsigned int imap_port, smtp_port;
   int imap_tls, smtp_tls;
   Eflmail_Provider provider;
} Eflmail_Stored_Account;
typedef struct {
   Eflmail_Stored_Account rows[EFLMAIL_STORE_ACCOUNT_PAGE];
   size_t count;
} Eflmail_Account_Page;

typedef struct {
   char account_id[EFLMAIL_STORE_ID_SIZE], mailbox_id[EFLMAIL_STORE_ID_SIZE];
   uint32_t uidvalidity;
   uint64_t generation;
} Eflmail_Store_Scope;
typedef struct {
   Eflmail_Store_Scope scope;
   uint64_t scan_revision;
   uint32_t last_uid;
   int headers_complete; /* Explicit coverage, not inferred from last_uid. */
   char cursor[EFLMAIL_STORE_CURSOR_SIZE];
} Eflmail_Mailbox_State;
typedef struct {
   uint32_t uid, flags; /* Bit 0 is Seen; provider reconciliation is separate. */
   uint64_t size;
   char id[EFLMAIL_STORE_ID_SIZE];
   char *provider_id; /* Optional canonical unsigned Gmail X-GM-MSGID text. */
   char *subject, *sender, *date;
   int body_cached,body_pinned,body_blocked;
} Eflmail_Stored_Message;
typedef struct {
   Eflmail_Stored_Message rows[EFLMAIL_STORE_MESSAGE_PAGE];
   size_t count;
} Eflmail_Message_Page;

typedef struct { char *name; Eflmail_Mailbox_State state; } Eflmail_Stored_Mailbox;
typedef struct { Eflmail_Stored_Mailbox rows[32]; size_t count; } Eflmail_Mailbox_Page;
int eflmail_store_mailboxes_page(Eflmail_Store *,const char *account,const char *after,Eflmail_Mailbox_Page *);
void eflmail_mailbox_page_clear(Eflmail_Mailbox_Page *);
int eflmail_store_mailbox_find(Eflmail_Store *,const char *account,const char *name,Eflmail_Mailbox_State *);
int eflmail_store_cached_page(Eflmail_Store *,const Eflmail_Store_Scope *,uint32_t cursor,int newer,size_t limit,Eflmail_Message_Page *);

/* Synchronous worker-only API. Open/use/close on the same worker thread, never
 * on the UI/socket callback thread. No implicit default path or UI data loading.
 * Parent directory must be private and already exist. Files are created 0600;
 * nonprivate, foreign-owned, nonregular and symlink files are rejected. */
int eflmail_store_open(const char *path, Eflmail_Store **out);
int eflmail_store_close(Eflmail_Store *store);
const char *eflmail_store_result_string(int result);
int eflmail_store_account_add(Eflmail_Store *store, const Eflmail_Stored_Account *account,
                              char id[EFLMAIL_STORE_ID_SIZE]);
int eflmail_store_account_get(Eflmail_Store *store, const char *id, Eflmail_Stored_Account *out);
int eflmail_store_account_rename(Eflmail_Store *store, const char *id, const char *label);
int eflmail_store_accounts_page(Eflmail_Store *store, const char *after_id, size_t limit,
                                Eflmail_Account_Page *out);
/* Stable private profile-key mapping; never contains a password or raw path.
 * A changed IMAP principal at the same profile key fails closed. */
int eflmail_store_imap_account(Eflmail_Store *,const char *profile_key,
   const Eflmail_Stored_Account *,char id[EFLMAIL_STORE_ID_SIZE]);
/* Atomic metadata creation/lookup with immutable, unique Google subject binding.
 * subject=NULL only looks up an already bound account by email. A changed subject
 * or an ambiguous/unbound legacy address fails closed; no secret is stored here. */
int eflmail_store_google_account(Eflmail_Store *,const char *email,const char *subject,
   char id[EFLMAIL_STORE_ID_SIZE]);
void eflmail_stored_account_clear(Eflmail_Stored_Account *account);
void eflmail_account_page_clear(Eflmail_Account_Page *page);
typedef struct { char *profile_path;int startup_online; } Eflmail_Account_Preferences;
/* Registry metadata only; never opens profiles or accesses protected grants.
 * An absent preference is offline by default. Choose online=-1 preserves the
 * account's setting. Profile references bind to an existing IMAP profile hash. */
int eflmail_store_account_preferences(Eflmail_Store *,const char *id,Eflmail_Account_Preferences *);
int eflmail_store_account_profile(Eflmail_Store *,const char *id,const char *absolute_path,const atomic_bool *);
int eflmail_store_account_choose(Eflmail_Store *,const char *id,int online,const atomic_bool *);
int eflmail_store_account_selected(Eflmail_Store *,char id[33]);
void eflmail_account_preferences_clear(Eflmail_Account_Preferences *);
#define EFLMAIL_FOLDER_DIRECTORY_MAX 512u
typedef struct { char **names;size_t count; } Eflmail_Folder_Directory;
/* Account-scoped LIST inventory. Independent from cached mailbox epochs/content;
 * bounded and atomically replaced, with rollback on cancellation/invalid input. */
int eflmail_store_folder_directory_set(Eflmail_Store *,const char *id,const char *const *,size_t,const atomic_bool *);
int eflmail_store_folder_directory_get(Eflmail_Store *,const char *id,Eflmail_Folder_Directory *);
void eflmail_folder_directory_clear(Eflmail_Folder_Directory *);
/* Observing a new UIDVALIDITY invalidates memberships/checkpoints atomically,
 * increments generation and retains detached local messages. Unknown/zero
 * UIDVALIDITY cannot be persisted. Only INBOX is case-normalized. */
int eflmail_store_mailbox_observe(Eflmail_Store *store, const char *account_id,
   const char *wire_name, uint32_t uidvalidity, Eflmail_Mailbox_State *out);
int eflmail_store_mailbox_get(Eflmail_Store *store, const char *account_id,
   const char *mailbox_id, Eflmail_Mailbox_State *out);
/* All rows plus checkpoint commit together. One batch per handle, at most 100
 * puts. A failed put aborts the entire batch. The cancellation flag, if supplied,
 * must outlive the batch; only atomic flag updates may come from another thread.
 * Cancellation observed before COMMIT rolls back; once COMMIT begins its result
 * is authoritative. Close rolls back an unfinished batch. */
int eflmail_store_batch_begin(Eflmail_Store *store, const Eflmail_Store_Scope *scope,
   const atomic_bool *cancelled);
int eflmail_store_batch_put(Eflmail_Store *store, const Eflmail_Stored_Message *message,
   char message_id[EFLMAIL_STORE_ID_SIZE]);
int eflmail_store_batch_commit(Eflmail_Store *store, uint32_t last_uid,
   const char *cursor, int headers_complete);
int eflmail_store_batch_abort(Eflmail_Store *store);
/* Descending UID keyset page. before_uid=0 starts at newest; use the last
 * returned UID for the next page. Scope is checked inside the read snapshot.
 * Clear returned owned strings before reusing a page structure. */
int eflmail_store_messages_page(Eflmail_Store *store, const Eflmail_Store_Scope *scope,
   uint32_t before_uid, size_t limit, Eflmail_Message_Page *out);
/* A scan retains old records until reconciliation completes. Pages filter only
 * the current scan, so interrupted/unconfirmed headers are never called fresh.
 * New scans invalidate old page requests without changing UIDVALIDITY. */
int eflmail_store_history_start(Eflmail_Store *,const Eflmail_Store_Scope *,uint64_t *revision);
int eflmail_store_history_batch(Eflmail_Store *,const Eflmail_Store_Scope *,uint64_t revision,const atomic_bool *);
/* cursor=0 means newest; newer=1 returns the adjacent newer page, descending. */
int eflmail_store_history_page(Eflmail_Store *,const Eflmail_Store_Scope *,uint64_t revision,
   uint32_t cursor,int newer,size_t limit,Eflmail_Message_Page *);
void eflmail_message_page_clear(Eflmail_Message_Page *page);
/* Persist an already verified server \Seen value; never sends/queues a server
 * action. Update the account-local canonical message across memberships (Gmail
 * labels), preserving Draft/other flags and all body/protection data. */
int eflmail_store_seen_set(Eflmail_Store *,const Eflmail_Store_Scope *,uint32_t uid,int seen,const atomic_bool *);
/* A delayed local observation must not overwrite a newer header scan, even
 * when UIDVALIDITY/generation is unchanged. Check revision in the transaction. */
int eflmail_store_seen_observe(Eflmail_Store *,const Eflmail_Store_Scope *,uint64_t scan_revision,uint32_t uid,int seen,const atomic_bool *);
typedef struct {
   Eflmail_Store_Scope source; uint32_t uid;
   const char *provider_id,*removed_folder,*destination;
   uint32_t destination_validity,destination_uid,flags;
   int trash; /* Verified Gmail Trash: retire cached views, never delete payloads. */
} Eflmail_Label_Mirror;
/* Apply only verified provider location metadata. Destination epoch observation,
 * membership/flag updates and draft retention are one transaction. Failure or
 * cancellation before commit preserves source/destination and protected data.
 * Reconciliation may be idempotent when source membership has already vanished
 * but account-local provider identity is still verified. No server command. */
int eflmail_store_label_apply(Eflmail_Store *,const Eflmail_Label_Mirror *,const atomic_bool *);
/* Local sender/subject search across ALL stored headers in one folder, including
 * unconfirmed rows from an interrupted scan. Bodies/server-only mail excluded.
 * Literal Unicode-normalized case-insensitive substring, 1..512 UTF-8 bytes.
 * A continuation must supply the previous scan revision; changed scans fail
 * stale. Each page/coverage is one read snapshot. Worker-only, cancellable. */
typedef struct {
   Eflmail_Message_Page page;
   Eflmail_Mailbox_State state;
   uint64_t stored_headers,confirmed_headers,cached_bodies;
   int has_more;
} Eflmail_Header_Search;
int eflmail_store_header_search(Eflmail_Store *,const Eflmail_Store_Scope *,const char *query,
   uint32_t before_uid,uint64_t revision,size_t limit,const atomic_bool *,Eflmail_Header_Search *);
typedef enum {
   EFLMAIL_DELIVERY_NONE, EFLMAIL_DELIVERY_PENDING, EFLMAIL_DELIVERY_REJECTED,
   EFLMAIL_DELIVERY_ACCEPTED, EFLMAIL_DELIVERY_UNCERTAIN
} Eflmail_Delivery_State;
typedef struct {
   char attempt[33];
   Eflmail_Delivery_State state;
} Eflmail_Delivery;
/* Worker-only durable journal, separate from evictable cache. Pending is a
 * conservative replay lock, including after process death. A new attempt is
 * allowed only when all earlier attempts were durably rejected. Begin verifies
 * exact saved draft bytes under the writer lock; output changes only on commit.
 * attempt is a new random id, also usable as <attempt@eflmail.local> Message-ID.
 * No credentials, SMTP access, automatic retries or recovery sends. */
int eflmail_store_submission_begin(Eflmail_Store *,const char *account,const char *draft,
   const char *attempt,const void *expected,size_t,Eflmail_Delivery *,const atomic_bool *);
int eflmail_store_submission_finish(Eflmail_Store *,const char *account,const char *draft,
   const char *attempt,Eflmail_Delivery_State,const atomic_bool *);
int eflmail_store_submission_get(Eflmail_Store *,const char *account,const char *draft,Eflmail_Delivery *);
/* Durable user data, never subject to cache budget/pins. Worker-only, stable
 * 32-hex id; kind cannot change on update. Opaque payloads without credentials,
 * bounded to 64 MiB. Draft may be empty; import must contain bytes. Get returns
 * caller-owned bytes plus a NUL sentinel. Locked submitted drafts reject changed
 * bytes but allow identical saves. No profile/source mailbox file is read. */
int eflmail_store_local_put(Eflmail_Store *,const char *account,const char *id,
   Eflmail_Local_Kind,const void *,size_t,const atomic_bool *);
int eflmail_store_local_get(Eflmail_Store *,const char *account,const char *id,
   Eflmail_Local_Kind,void **,size_t *);
/* Worker-only, bounded ids from durable drafts (imports excluded). */
int eflmail_store_local_drafts_page(Eflmail_Store *,const char *account,const char *after_id,
   char (*ids)[EFLMAIL_STORE_ID_SIZE],size_t limit,size_t *count,int *has_more);
#endif
