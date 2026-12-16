#ifndef BEACON_OFFLINE_H
#define BEACON_OFFLINE_H
#include "cache.h"
#include "message.h"
typedef struct Eflmail_Offline Eflmail_Offline;
typedef struct {
   const char *directory,*account_id,*profile_key,*google_email;
   Eflmail_Stored_Account metadata;
} Eflmail_Offline_Config;
typedef enum { BEACON_CACHE_OPEN,BEACON_CACHE_SELECT,BEACON_CACHE_PAGE,BEACON_CACHE_GET,
   BEACON_CACHE_PUT,BEACON_CACHE_ERROR,BEACON_CACHE_STATS,BEACON_CACHE_POLICY,BEACON_CACHE_BUDGET,
   BEACON_CACHE_PIN,BEACON_CACHE_RETRY,BEACON_CACHE_CLEAR,BEACON_CACHE_SEEN,BEACON_CACHE_LABEL,BEACON_CACHE_OBSERVED_SEEN,BEACON_CACHE_DIRECTORY } Eflmail_Cache_Operation;
typedef struct {
   Eflmail_Cache_Operation op;
   const char *const *directory_names;size_t directory_count;uint64_t directory_revision;
   Eflmail_Store_Scope scope; uint64_t serial,scan_revision;
   const char *mailbox,*after_folder;
   uint32_t uid,cursor; int newer,account_policy,pin,seen;
   Eflmail_Offline_Policy policy; uint64_t budget;
   Eflmail_Label_Mirror labels;
   const void *raw; size_t length; const char *error;
} Eflmail_Offline_Request;
typedef struct {
   Eflmail_Cache_Operation op; uint64_t serial,directory_revision;
   Eflmail_Folder_Directory directory;
   uint32_t uid,next_uid;
   int status,missing,seen;
   Eflmail_Stored_Account account;
   Eflmail_Mailbox_State state;
   Eflmail_Mailbox_Page folders;
   Eflmail_Message_Page page;
   Eflmail_Cache_Stats stats;
   const char *text;
   Eflmail_Content *content; /* borrowed until callback returns */
} Eflmail_Offline_Result;
/* Main-loop API. Result/error borrowed, including errors with operation context.
 * One worker plus one pending raw write; config/request data are copied. Decode
 * and all SQLite I/O run on the worker. No network/keyring API is called here. */
Eflmail_Offline *eflmail_offline_new(const Eflmail_Offline_Config *,
   void (*done)(void *,const Eflmail_Offline_Result *,const char *),void *);
int eflmail_offline_submit(Eflmail_Offline *,const Eflmail_Offline_Request *);
int eflmail_offline_busy(const Eflmail_Offline *);
void eflmail_offline_free(Eflmail_Offline *);
#endif
