#define _GNU_SOURCE
#include "../accounts.h"
#include <Ecore.h>
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
static int calls,status;static Eflmail_Accounts_Operation op;static char id[33],selected[33];
static int online;static size_t count;static pthread_t main_thread;
static Eflmail_Accounts *controller;static int destroy_callback;
static void done(void *data,const Eflmail_Accounts_Result *r)
{
   (void)data;assert(pthread_equal(pthread_self(),main_thread));calls++;status=r->status;op=r->op;
   memcpy(id,r->id,33);memcpy(selected,r->selected.id,33);count=r->page.count;online=r->selected_preferences.startup_online;
   if (op==EFLMAIL_ACCOUNTS_PROFILE) {
      if (!status) assert(r->profile.password && !strcmp(r->profile.password,"synthetic-confidential"));
      else assert(!r->profile.password);
   }
   if (destroy_callback) { destroy_callback=0;eflmail_accounts_free(controller);controller=NULL; }
}
static void drain(void)
{
   double until=ecore_time_get()+5;
   while (eflmail_accounts_active() && ecore_time_get()<until) ecore_main_loop_iterate_may_block(EINA_FALSE);
   assert(!eflmail_accounts_active());
}
static void write_profile(const char *path,const char *user)
{
   FILE *file=fopen(path,"w");assert(file);fprintf(file,"name=Registry\nusername=%s\nimap_host=127.0.0.1\nsmtp_host=127.0.0.1\npassword=synthetic-confidential\n",user);fclose(file);assert(!chmod(path,0600));
}
int main(void)
{
   main_thread=pthread_self();ecore_init();char dir[]="/tmp/eflmail-registry-worker-XXXXXX",path[512],profile[512];assert(mkdtemp(dir));
   snprintf(path,sizeof path,"%s/accounts.sqlite",dir);snprintf(profile,sizeof profile,"%s/account.conf",dir);
   controller=eflmail_accounts_new(dir,done,NULL);Eflmail_Accounts_Request q={.op=EFLMAIL_ACCOUNTS_LIST};
   assert(!eflmail_accounts_submit(controller,&q));drain();assert(!status && !count && access(path,F_OK));
   write_profile(profile,"generic@example.invalid");
   q=(Eflmail_Accounts_Request){.op=EFLMAIL_ACCOUNTS_REGISTER,.path=profile,
      .metadata={.provider=EFLMAIL_PROVIDER_IMAP,.label="Registry",.username="generic@example.invalid",.imap_host="127.0.0.1",.imap_port=993,.imap_tls=1,
      .smtp_host="127.0.0.1",.smtp_port=465,.smtp_tls=1}};
   assert(!eflmail_accounts_submit(controller,&q));drain();assert(!status && strlen(id)==32);char account[33];memcpy(account,id,33);
   q=(Eflmail_Accounts_Request){.op=EFLMAIL_ACCOUNTS_LIST};assert(!eflmail_accounts_submit(controller,&q));drain();
   if (status || count!=1 || strcmp(selected,account) || !online) fprintf(stderr,"Registry list: status=%d count=%zu selected=%s account=%s online=%d\n",status,count,selected,account,online);
   assert(!status && count==1 && !strcmp(selected,account) && online);
   /* Explicit offline survives profile re-registration and selection changes. */
   q=(Eflmail_Accounts_Request){.op=EFLMAIL_ACCOUNTS_CHOOSE,.id=account,.online=0};
   assert(!eflmail_accounts_submit(controller,&q));drain();assert(!status && !online);
   q=(Eflmail_Accounts_Request){.op=EFLMAIL_ACCOUNTS_REGISTER,.path=profile,
      .metadata={.provider=EFLMAIL_PROVIDER_IMAP,.label="Registry",.username="generic@example.invalid",.imap_host="127.0.0.1",.imap_port=993,.imap_tls=1,
      .smtp_host="127.0.0.1",.smtp_port=465,.smtp_tls=1}};
   assert(!eflmail_accounts_submit(controller,&q));drain();assert(!status);
   q=(Eflmail_Accounts_Request){.op=EFLMAIL_ACCOUNTS_LIST};
   assert(!eflmail_accounts_submit(controller,&q));drain();assert(!status && !online);
   q=(Eflmail_Accounts_Request){.op=EFLMAIL_ACCOUNTS_CHOOSE,.id=account,.online=1};assert(!eflmail_accounts_submit(controller,&q));drain();assert(!status && online);
   q=(Eflmail_Accounts_Request){.op=EFLMAIL_ACCOUNTS_PROFILE,.id=account};assert(!eflmail_accounts_submit(controller,&q));drain();assert(!status);
   write_profile(profile,"different@example.invalid");assert(!eflmail_accounts_submit(controller,&q));drain();assert(status==EFLMAIL_STORE_STALE);
   assert(!unlink(profile) && !mkfifo(profile,0600));
   q.op=EFLMAIL_ACCOUNTS_LIST;assert(!eflmail_accounts_submit(controller,&q));drain();assert(!status && count==1); /* LIST must never open the FIFO. */
   q.op=EFLMAIL_ACCOUNTS_PROFILE;assert(!eflmail_accounts_submit(controller,&q));drain();assert(status==EFLMAIL_STORE_IO);assert(!unlink(profile));
   write_profile(profile,"generic@example.invalid");assert(!chmod(profile,0644));assert(!eflmail_accounts_submit(controller,&q));drain();assert(status==EFLMAIL_STORE_IO);
   assert(!unlink(profile) && !symlink("missing",profile));assert(!eflmail_accounts_submit(controller,&q));drain();assert(status==EFLMAIL_STORE_IO);
   assert(!unlink(profile));write_profile(profile,"generic@example.invalid");
   eflmail_accounts_free(controller);controller=eflmail_accounts_new(dir,done,NULL);
   q.op=EFLMAIL_ACCOUNTS_LIST;assert(!eflmail_accounts_submit(controller,&q));drain();assert(!status && online && !strcmp(selected,account));
   int before=calls;assert(!eflmail_accounts_submit(controller,&q));eflmail_accounts_free(controller);controller=NULL;drain();assert(calls==before);
   controller=eflmail_accounts_new(dir,done,NULL);destroy_callback=1;assert(!eflmail_accounts_submit(controller,&q));drain();assert(!controller);
   /* Bounded paging; selection may be outside the first page. */
   Eflmail_Store *s=NULL;assert(!eflmail_store_open(path,&s));
   for (int i=0;i<34;i++) { char email[80],sub[80];snprintf(email,sizeof email,"fixture%d@example.invalid",i);snprintf(sub,sizeof sub,"subject%d",i);assert(!eflmail_store_google_account(s,email,sub,id)); }
   Eflmail_Account_Preferences defaults={0};
   assert(!eflmail_store_account_preferences(s,id,&defaults) && defaults.startup_online);
   eflmail_account_preferences_clear(&defaults);
   assert(!eflmail_store_account_choose(s,id,-1,NULL));
   assert(!eflmail_store_account_preferences(s,id,&defaults) && defaults.startup_online);
   eflmail_account_preferences_clear(&defaults);
   assert(!eflmail_store_account_choose(s,id,0,NULL));char last[33];memcpy(last,id,33);assert(!eflmail_store_close(s));
   controller=eflmail_accounts_new(dir,done,NULL);assert(!eflmail_accounts_submit(controller,&q));drain();assert(!status && count==EFLMAIL_STORE_ACCOUNT_PAGE && !strcmp(selected,last));
   before=calls;assert(!eflmail_accounts_submit(controller,&q));for (int i=0;i<8;i++) assert(!eflmail_accounts_submit(controller,&q));assert(eflmail_accounts_submit(controller,&q)<0);
   eflmail_accounts_free(controller);drain();assert(calls==before);
   FILE *file=fopen(path,"rb");assert(file);char bytes[65536];size_t n=fread(bytes,1,sizeof bytes,file);fclose(file);assert(!memmem(bytes,n,"synthetic-confidential",22));
   unlink(profile);unlink(path);rmdir(dir);ecore_shutdown();return 0;
}
