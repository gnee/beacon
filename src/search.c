#include "search.h"
#include <Ecore.h>
#include <glib.h>
#include <sys/stat.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
static unsigned active_jobs;
struct Eflmail_Search {
   char *directory,*query; Eflmail_Store_Scope scope; uint32_t before; uint64_t revision;
   atomic_bool cancelled; Eflmail_Header_Search result; int error;
   void (*done)(void *,const Eflmail_Header_Search *,int); void *data;
};
static void work(void *data,Ecore_Thread *thread)
{
   (void)thread; Eflmail_Search *j=data; struct stat st;
   if (atomic_load(&j->cancelled)) { j->error=EFLMAIL_STORE_CANCELLED; return; }
   if (lstat(j->directory,&st) || !S_ISDIR(st.st_mode) || st.st_uid!=getuid() || (st.st_mode&0077)) { j->error=EFLMAIL_STORE_IO; return; }
   char *path=g_build_filename(j->directory,"accounts.sqlite",NULL); Eflmail_Store *store=NULL;
   /* Searching never creates a new database or reads a configuration/keyring. */
   if (lstat(path,&st) || !S_ISREG(st.st_mode)) j->error=EFLMAIL_STORE_NOT_FOUND;
   else j->error=eflmail_store_open(path,&store);
   g_free(path);
   if (store) {
      j->error=eflmail_store_header_search(store,&j->scope,j->query,j->before,j->revision,50,&j->cancelled,&j->result);
      eflmail_store_close(store);
   }
}
static void complete(void *data,Ecore_Thread *thread)
{
   (void)thread; Eflmail_Search *j=data;
   active_jobs--;
   if (atomic_load(&j->cancelled)) j->error=EFLMAIL_STORE_CANCELLED;
   if (j->done) j->done(j->data,j->error ? NULL : &j->result,j->error);
   eflmail_message_page_clear(&j->result.page); g_free(j->directory); g_free(j->query); free(j);
}
Eflmail_Search *eflmail_search_start(const char *directory,const Eflmail_Store_Scope *scope,const char *query,
   uint32_t before,uint64_t revision,void (*done)(void *,const Eflmail_Header_Search *,int),void *data)
{
   if (!scope || !query || !*query || strlen(query)>512 || !g_utf8_validate(query,-1,NULL) || !done) return NULL;
   Eflmail_Search *j=calloc(1,sizeof *j); if (!j) return NULL;
   j->directory=directory ? g_strdup(directory) : g_build_filename(g_get_user_data_dir(),"eflmail",NULL);
   j->query=g_strdup(query); j->scope=*scope; j->before=before; j->revision=revision; j->done=done; j->data=data;
   atomic_init(&j->cancelled,0);
   active_jobs++;
   if (!ecore_thread_run(work,complete,complete,j)) {
      j->done=NULL; complete(j,NULL); return NULL;
   }
   return j;
}
void eflmail_search_cancel(Eflmail_Search *j) { if (j) atomic_store(&j->cancelled,1); }
void eflmail_search_detach(Eflmail_Search *j) { if (j) { j->done=NULL; atomic_store(&j->cancelled,1); } }
unsigned eflmail_search_active(void) { return active_jobs; }
