#define _GNU_SOURCE
#include "../store.c"
#include <assert.h>
int main(void)
{
   char directory[]="/tmp/eflmail-directory-XXXXXX",path[512],a[33],b[33];assert(mkdtemp(directory));
   snprintf(path,sizeof path,"%s/accounts.sqlite",directory);Eflmail_Store *store=NULL;assert(!eflmail_store_open(path,&store));
   assert(!eflmail_store_google_account(store,"alpha@example.invalid","alpha",a));
   assert(!eflmail_store_google_account(store,"beta@example.invalid","beta",b));
   const char *names[]={"INBOX","Archive & <unvisited>"},*other[]={"INBOX","Beta only"};
   assert(!eflmail_store_folder_directory_set(store,a,names,2,NULL));assert(!eflmail_store_folder_directory_set(store,b,other,2,NULL));
   Eflmail_Folder_Directory result={0};assert(!eflmail_store_folder_directory_get(store,a,&result));
   assert(result.count==2 && !strcmp(result.names[1],names[1]));eflmail_folder_directory_clear(&result);
   Eflmail_Mailbox_Page page={0};assert(!eflmail_store_mailboxes_page(store,a,NULL,&page) && !page.count);eflmail_mailbox_page_clear(&page);
   const char *duplicate[]={"INBOX","inbox"};assert(eflmail_store_folder_directory_set(store,a,duplicate,2,NULL)==EFLMAIL_STORE_INVALID);
   atomic_bool cancelled=ATOMIC_VAR_INIT(1);assert(eflmail_store_folder_directory_set(store,a,other,2,&cancelled)==EFLMAIL_STORE_CANCELLED);
   assert(!execute(store,"CREATE TRIGGER reject_directory BEFORE INSERT ON folder_directory WHEN NEW.name='Rejected' BEGIN SELECT RAISE(ABORT,'fixture');END"));
   const char *rejected[]={"INBOX","Rejected"};assert(eflmail_store_folder_directory_set(store,a,rejected,2,NULL));
   assert(!eflmail_store_folder_directory_get(store,a,&result) && result.count==2 && !strcmp(result.names[1],names[1]));eflmail_folder_directory_clear(&result);
   assert(!execute(store,"DROP TRIGGER reject_directory"));
   assert(!eflmail_store_folder_directory_get(store,b,&result) && !strcmp(result.names[1],other[1]));eflmail_folder_directory_clear(&result);
   assert(!eflmail_store_folder_directory_set(store,b,NULL,0,NULL));assert(!eflmail_store_folder_directory_get(store,b,&result) && !result.count);eflmail_folder_directory_clear(&result);
   char storage[EFLMAIL_FOLDER_DIRECTORY_MAX][32];const char *large[EFLMAIL_FOLDER_DIRECTORY_MAX];
   for (size_t i=0;i<EFLMAIL_FOLDER_DIRECTORY_MAX;i++) { snprintf(storage[i],sizeof storage[i],"Folder%zu",i);large[i]=storage[i]; }
   assert(!eflmail_store_folder_directory_set(store,b,large,EFLMAIL_FOLDER_DIRECTORY_MAX,NULL));
   assert(eflmail_store_folder_directory_set(store,b,large,EFLMAIL_FOLDER_DIRECTORY_MAX+1,NULL)==EFLMAIL_STORE_INVALID);
   assert(!eflmail_store_folder_directory_get(store,b,&result) && result.count==EFLMAIL_FOLDER_DIRECTORY_MAX);eflmail_folder_directory_clear(&result);
   /* Exact schema-8 recreation and transactional migration/rollback. */
   assert(!eflmail_store_account_choose(store,a,1,NULL));
   Eflmail_Mailbox_State box={0};assert(!eflmail_store_mailbox_observe(store,a,"INBOX",77,&box));
   const char raw[]="Subject: Preserve\r\n\r\nOriginal body";
   Eflmail_Stored_Message row={.uid=3,.size=sizeof raw-1,.subject="Preserve",.sender="peer@example.invalid",.date=""};
   assert(!eflmail_store_batch_begin(store,&box.scope,NULL));assert(!eflmail_store_batch_put(store,&row,NULL));assert(!eflmail_store_batch_commit(store,3,"",1));
   assert(!eflmail_store_body_put(store,&box.scope,3,raw,sizeof raw-1,NULL));
   assert(!execute(store,"DROP TABLE folder_directory;PRAGMA user_version=8;CREATE TABLE folder_directory(conflict TEXT)"));
   assert(!eflmail_store_close(store));assert(eflmail_store_open(path,&store)!=0 && !store);
   sqlite3 *db=NULL;assert(sqlite3_open(path,&db)==SQLITE_OK);sqlite3_stmt *st=NULL;
   assert(sqlite3_prepare_v2(db,"PRAGMA user_version",-1,&st,NULL)==SQLITE_OK && sqlite3_step(st)==SQLITE_ROW && sqlite3_column_int(st,0)==8);sqlite3_finalize(st);
   assert(sqlite3_exec(db,"DROP TABLE folder_directory",NULL,NULL,NULL)==SQLITE_OK);sqlite3_close(db);
   assert(!eflmail_store_open(path,&store));int version=0;assert(!scalar(store,"PRAGMA user_version",&version) && version==9);
   char selected[33];assert(!eflmail_store_account_selected(store,selected) && !strcmp(selected,a));
   void *saved=NULL;size_t length=0;assert(!eflmail_store_body_get(store,&box.scope,3,&saved,&length));
   assert(length==sizeof raw-1 && !memcmp(saved,raw,length));free(saved);
   assert(!eflmail_store_folder_directory_get(store,a,&result) && !result.count);eflmail_folder_directory_clear(&result);
   assert(!eflmail_store_close(store));assert(!unlink(path));assert(!rmdir(directory));return 0;
}
