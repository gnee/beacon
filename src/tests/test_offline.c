#include "../offline.h"
#include <Ecore.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <assert.h>
static const char raw[]="Subject: Synthetic\r\n\r\nOffline synthetic body";
static const char *key="aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
static Eflmail_Offline *client;
static Eflmail_Offline_Config config;
static Eflmail_Store_Scope scope;
static int phase,failed,completed;
static char account_id[33];
static void submit(Eflmail_Cache_Operation op,uint32_t uid)
{
   Eflmail_Offline_Request q={.op=op,.scope=scope,.serial=9,.uid=uid,.mailbox="INBOX",.raw=raw,.length=op==EFLMAIL_CACHE_PUT ? sizeof raw-1 : 0,
      .policy={EFLMAIL_OFFLINE_ALL,1000},.budget=0};
   if (eflmail_offline_submit(client,&q)) { failed=1; ecore_main_loop_quit(); }
}
static void done(void *data,const Eflmail_Offline_Result *r,const char *error)
{
   (void)data;
   if (error || r->status || strcmp(r->account.id,account_id)) { fprintf(stderr,"Offline error: %s\n",error ? error : "identity"); failed=1; ecore_main_loop_quit(); return; }
   assert(r->op==EFLMAIL_CACHE_OPEN || (r->stats.draft_bytes==5 && r->stats.local_only_bytes==7 && r->stats.draft_count==1 && r->stats.local_only_count==1));
   switch (phase++) {
      case 0: assert(r->folders.count==1 && !strcmp(r->folders.rows[0].name,"INBOX")); submit(EFLMAIL_CACHE_SELECT,0); break;
      case 1:
         scope=r->state.scope; assert(r->page.count==2 && !r->page.rows[0].body_cached && r->page.rows[1].body_cached);
         submit(EFLMAIL_CACHE_GET,1); submit(EFLMAIL_CACHE_PUT,2); break; /* One pending raw write behind read. */
      case 2: assert(!r->missing && r->text && strstr(r->text,"Offline synthetic body")); break;
      case 3: assert(r->op==EFLMAIL_CACHE_PUT && r->stats.available==2); submit(EFLMAIL_CACHE_POLICY,0); break;
      case 4: assert(r->stats.wanted==2 && !r->stats.pending); submit(EFLMAIL_CACHE_BUDGET,0); break;
      case 5: assert(r->stats.pinned_bytes==2*(sizeof raw-1) && !r->stats.evictable_bytes); submit(EFLMAIL_CACHE_GET,2); break;
      case 6: assert(!r->missing && r->text && strstr(r->text,"Offline synthetic body")); completed=1; ecore_main_loop_quit(); break;
      default: failed=1; ecore_main_loop_quit();
   }
}
static Eina_Bool deadline(void *data) { (void)data; failed=1; ecore_main_loop_quit(); return ECORE_CALLBACK_CANCEL; }
int main(void)
{
   char tmp[]="/tmp/eflmail-offline-XXXXXX"; assert(mkdtemp(tmp)); char path[256]; snprintf(path,sizeof path,"%s/accounts.sqlite",tmp);
   Eflmail_Store *store=NULL; assert(!eflmail_store_open(path,&store));
   config=(Eflmail_Offline_Config){.directory=tmp,.profile_key=key,.metadata={.label="Synthetic",.username="fixture",
      .provider=EFLMAIL_PROVIDER_IMAP,.imap_host="imap.example.invalid",.imap_port=993,.imap_tls=1,.smtp_host="smtp.example.invalid",.smtp_port=465,.smtp_tls=1}};
   assert(!eflmail_store_imap_account(store,key,&config.metadata,account_id)); Eflmail_Mailbox_State state={0};
   assert(!eflmail_store_mailbox_observe(store,account_id,"INBOX",1,&state)); scope=state.scope;
   assert(!eflmail_store_batch_begin(store,&scope,NULL));
   for (uint32_t uid=1;uid<=2;uid++) { Eflmail_Stored_Message m={.uid=uid,.size=sizeof raw-1,.subject="Synthetic",.sender="fixture",.date=""}; assert(!eflmail_store_batch_put(store,&m,NULL)); }
   assert(!eflmail_store_batch_commit(store,2,"",1)); assert(!eflmail_store_body_put(store,&scope,1,raw,sizeof raw-1,NULL)); assert(!eflmail_store_local_put(store,account_id,"11111111111111111111111111111111",EFLMAIL_LOCAL_DRAFT,"draft",5,NULL));
   assert(!eflmail_store_local_put(store,account_id,"22222222222222222222222222222222",EFLMAIL_LOCAL_IMPORT,"import!",7,NULL)); assert(!eflmail_store_close(store));
   ecore_init(); client=eflmail_offline_new(&config,done,NULL); assert(client); submit(EFLMAIL_CACHE_OPEN,0);
   Ecore_Timer *timer=ecore_timer_add(5,deadline,NULL); ecore_main_loop_begin(); ecore_timer_del(timer);
   eflmail_offline_free(client); ecore_shutdown(); unlink(path); rmdir(tmp);
   return failed || !completed;
}
