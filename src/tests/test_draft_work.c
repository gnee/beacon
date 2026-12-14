#include "../draft_work.h"
#include "../attachment.h"
#include <Ecore.h>
#include <assert.h>
#include <pthread.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
static pthread_t main_thread;
static int calls,status;static Eflmail_Draft_Operation op;
static Eflmail_Draft loaded;
static Eflmail_Draft_Page page;static char resolved_account[33];
static Eflmail_Delivery delivery;
static Eflmail_Drafts *reentrant; static int chain;
static void done(void *data,const Eflmail_Draft_Result *r)
{
   (void)data;assert(pthread_equal(pthread_self(),main_thread));calls++;status=r->status;op=r->op;
   if (!status && op==EFLMAIL_DRAFT_LOAD) {
      loaded=r->draft;loaded.from=strdup(r->draft.from);loaded.to=strdup(r->draft.to);loaded.cc=strdup(r->draft.cc);
      loaded.bcc=strdup(r->draft.bcc);loaded.subject=strdup(r->draft.subject);loaded.body=strdup(r->draft.body);loaded.body_markup=strdup(r->draft.body_markup);loaded.in_reply_to=strdup(r->draft.in_reply_to);loaded.references=strdup(r->draft.references);
      loaded.attachments=NULL;loaded.attachment_count=0;
      assert(!eflmail_attachment_list_copy(&loaded.attachments,&loaded.attachment_count,
         r->draft.attachments,r->draft.attachment_count));
   }
   memcpy(resolved_account,r->account_id,33);page=r->page;delivery=r->delivery;
   if (chain==1) { chain=2; assert(!eflmail_drafts_list(reentrant,NULL)); }
   else if (chain==2) { chain=3; eflmail_drafts_free(reentrant); reentrant=NULL; }
}
static void drain(void)
{
   double until=ecore_time_get()+5;
   while (eflmail_drafts_active() && ecore_time_get()<until) ecore_main_loop_iterate_may_block(EINA_FALSE);
   assert(!eflmail_drafts_active());
}
int main(void)
{
   main_thread=pthread_self();ecore_init();
   char dir[]="/tmp/eflmail-draft-worker-XXXXXX",path[512],id[33];assert(mkdtemp(dir));snprintf(path,sizeof path,"%s/accounts.sqlite",dir);
   Eflmail_Store *s=NULL;assert(!eflmail_store_open(path,&s));assert(!eflmail_store_google_account(s,"worker@example.invalid","Synthetic",id));assert(!eflmail_store_close(s));
   Eflmail_Drafts *d=eflmail_drafts_new(dir,id,done,NULL);assert(d);assert(!eflmail_drafts_new(dir,"bad",done,NULL));
   char text[]="Snapshot before caller modification";
   static unsigned char attachment_bytes[]={0x10,0x00,0xff,0x7f};
   Eflmail_Attachment attachments[]={
      {.name="worker café.bin",.type="application/octet-stream",.data=attachment_bytes,.length=sizeof attachment_bytes},
   };
   Eflmail_Draft draft={.body=text,.subject="Draft worker",.attachments=attachments,.attachment_count=1};assert(!eflmail_draft_id_new(draft.id));
   assert(!eflmail_drafts_save(d,&draft));assert(eflmail_drafts_busy(d));assert(eflmail_drafts_load(d,draft.id)<0);
   text[0]='X';attachment_bytes[0]=0x99;drain();assert(calls==1 && !status && op==EFLMAIL_DRAFT_SAVE && !eflmail_drafts_busy(d));
   eflmail_drafts_free(d);d=eflmail_drafts_new(dir,id,done,NULL);assert(!eflmail_drafts_load(d,draft.id));drain();
   assert(calls==2 && !status && !strcmp(loaded.body,"Snapshot before caller modification"));
   assert(loaded.attachment_count==1 && !strcmp(loaded.attachments[0].name,"worker café.bin") &&
      loaded.attachments[0].length==sizeof attachment_bytes &&
      !memcmp(loaded.attachments[0].data,"\x10\x00\xff\x7f",sizeof attachment_bytes));
   eflmail_draft_clear(&loaded);
   attachment_bytes[0]=0x10;
   assert(!eflmail_drafts_list(d,NULL));drain();assert(calls==3 && !status && page.count==1 && !strcmp(page.ids[0],draft.id));
   /* Missing ids / unavailable storage report errors on the main loop. */
   assert(!eflmail_drafts_load(d,"ffffffffffffffffffffffffffffffff"));drain();assert(calls==4 && status==EFLMAIL_STORE_NOT_FOUND);
   assert(!chmod(dir,0755));assert(!eflmail_drafts_load(d,draft.id));drain();assert(calls==5 && status==EFLMAIL_STORE_IO);assert(!chmod(dir,0700));
   /* Closing a window may detach pending loads: no callback to freed UI data. */
   assert(!eflmail_drafts_load(d,draft.id));eflmail_drafts_free(d);drain();assert(calls==5);
   /* Completion may submit the next request, then destroy its own controller. */
   reentrant=eflmail_drafts_new(dir,id,done,NULL);chain=1;
   assert(!eflmail_drafts_list(reentrant,NULL));drain();assert(chain==3 && !reentrant && calls==7 && !status);
   /* Configured accounts can save before mailbox synchronization or headers. */
   char profile[65];memset(profile,'a',64);profile[64]=0;
   char username[]="configured@example.invalid";
   Eflmail_Stored_Account metadata={.label="Draft before headers",.username=username,.imap_host="imap.example.invalid",.imap_port=993,.imap_tls=1,
      .smtp_host="smtp.example.invalid",.smtp_port=465,.smtp_tls=1,.provider=EFLMAIL_PROVIDER_IMAP};
   d=eflmail_drafts_new_profile(dir,profile,&metadata,done,NULL);assert(d);username[0]='X';
   assert(!eflmail_drafts_save(d,&draft));drain();assert(!status && strlen(resolved_account)==32);char profile_account[33];memcpy(profile_account,resolved_account,33);eflmail_drafts_free(d);
   username[0]='c';d=eflmail_drafts_new_profile(dir,profile,&metadata,done,NULL);assert(!eflmail_drafts_list(d,NULL));drain();
   assert(!status && page.count==1 && !strcmp(profile_account,resolved_account));eflmail_drafts_free(d);
   metadata.username="changed@example.invalid";d=eflmail_drafts_new_profile(dir,profile,&metadata,done,NULL);assert(!eflmail_drafts_list(d,NULL));drain();
   assert(status==EFLMAIL_STORE_INVALID && !*resolved_account);eflmail_drafts_free(d);
   /* Journal requests share the same bounded worker and account binding. */
   d=eflmail_drafts_new(dir,id,done,NULL);draft.body="Snapshot before caller modification";
   assert(!eflmail_drafts_save(d,&draft));drain();assert(!status);
   char attempt[33];assert(!eflmail_draft_id_new(attempt));
   assert(!eflmail_drafts_send_begin(d,&draft,attempt));assert(eflmail_drafts_send_begin(d,&draft,attempt)<0);
   drain();assert(!status && op==EFLMAIL_DRAFT_SEND_BEGIN && delivery.state==EFLMAIL_DELIVERY_PENDING && !strcmp(delivery.attempt,attempt));
   eflmail_drafts_free(d);d=eflmail_drafts_new(dir,id,done,NULL);
   assert(!eflmail_drafts_load(d,draft.id));drain();assert(!status && delivery.state==EFLMAIL_DELIVERY_PENDING);eflmail_draft_clear(&loaded);
   assert(!eflmail_drafts_send_finish(d,draft.id,attempt,EFLMAIL_DELIVERY_REJECTED));drain();assert(!status);
   assert(!eflmail_draft_id_new(attempt));assert(!eflmail_drafts_send_begin(d,&draft,attempt));drain();assert(!status);
   assert(!eflmail_drafts_send_finish(d,draft.id,attempt,EFLMAIL_DELIVERY_UNCERTAIN));drain();assert(!status);
   assert(!eflmail_drafts_load(d,draft.id));drain();assert(!status && delivery.state==EFLMAIL_DELIVERY_UNCERTAIN);eflmail_draft_clear(&loaded);
   assert(!eflmail_drafts_send_begin(d,&draft,attempt));drain();assert(status==EFLMAIL_STORE_BUSY);eflmail_drafts_free(d);
   assert(!eflmail_store_open(path,&s));assert(!eflmail_draft_load(s,id,draft.id,&loaded));assert(!strcmp(loaded.body,"Snapshot before caller modification"));
   assert(loaded.attachment_count==1 && !memcmp(loaded.attachments[0].data,"\x10\x00\xff\x7f",sizeof attachment_bytes));
   eflmail_draft_clear(&loaded);assert(!eflmail_store_close(s));unlink(path);rmdir(dir);ecore_shutdown();return 0;
}
