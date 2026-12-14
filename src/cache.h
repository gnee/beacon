#ifndef EFLMAIL_CACHE_H
#define EFLMAIL_CACHE_H
#include "store.h"
#define EFLMAIL_CACHE_DEFAULT_BUDGET UINT64_C(1000000000)
#define EFLMAIL_CACHE_BODY_MAX (64u*1024u*1024u)
typedef enum { EFLMAIL_OFFLINE_INHERIT=-1,EFLMAIL_OFFLINE_DEMAND=0,EFLMAIL_OFFLINE_RECENT=1,EFLMAIL_OFFLINE_ALL=2 } Eflmail_Offline_Mode;
typedef struct { Eflmail_Offline_Mode mode; unsigned int recent; } Eflmail_Offline_Policy;
typedef struct {
   uint64_t budget,evictable_bytes,pinned_bytes,total,available,wanted,pending,blocked;
   uint64_t draft_bytes,local_only_bytes,draft_count,local_only_count;
   uint64_t account_wanted,account_available,account_pending,account_blocked;
   uint64_t account_headers,account_unread,account_flag_conflicts;
   uint64_t account_mailboxes,account_incomplete_mailboxes,account_unconfirmed_headers;
   Eflmail_Offline_Policy policy,account_policy;
} Eflmail_Cache_Stats;
/* Worker-only, like store.h. Account defaults: demand, 1 GB evictable budget.
 * Drafts/local-only imports use durable storage, never eviction candidates.
 * Cached IMAP Draft bodies are retained independently of optional pins.
 * Pins are not counted against that budget and never automatically evicted.
 * folder=NULL sets account default; folder="" is not accepted. RECENT protects
 * latest N UIDs, not untrusted Date headers; INHERIT removes a folder override. */
int eflmail_store_policy_set(Eflmail_Store *,const char *account,const char *folder,Eflmail_Offline_Policy,const atomic_bool *);
int eflmail_store_cache_budget(Eflmail_Store *,const char *account,uint64_t bytes,const atomic_bool *);
int eflmail_store_cache_clear(Eflmail_Store *,const char *account,const atomic_bool *);
int eflmail_store_body_pin(Eflmail_Store *,const Eflmail_Store_Scope *,uint32_t uid,int pin,const atomic_bool *);
int eflmail_store_body_put(Eflmail_Store *,const Eflmail_Store_Scope *,uint32_t uid,const void *raw,size_t length,const atomic_bool *);
int eflmail_store_body_get(Eflmail_Store *,const Eflmail_Store_Scope *,uint32_t uid,void **raw,size_t *length);
int eflmail_store_body_error(Eflmail_Store *,const Eflmail_Store_Scope *,uint32_t uid,const char *error);
int eflmail_store_body_retry(Eflmail_Store *,const Eflmail_Store_Scope *);
int eflmail_store_cache_stats(Eflmail_Store *,const Eflmail_Store_Scope *,Eflmail_Cache_Stats *);
/* Returns next wanted, uncached UID with no recorded failure, or NOT_FOUND.
 * Completed messages are the resume checkpoint; partial bytes are never stored. */
int eflmail_store_body_next(Eflmail_Store *,const Eflmail_Store_Scope *,uint32_t *uid);
#endif
