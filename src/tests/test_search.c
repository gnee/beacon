#include "../store.h"
#include "../cache.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static const char raw[]="Subject: Synthetic cached body\r\n\r\nOnlyInStoredBody";
static void seed(Eflmail_Store *store,Eflmail_Mailbox_State *box,unsigned count)
{
   for (unsigned first=1;first<=count;first+=100) {
      assert(!eflmail_store_history_batch(store,&box->scope,box->scan_revision,NULL));
      for (unsigned uid=first;uid<first+100 && uid<=count;uid++) {
         Eflmail_Stored_Message m={.uid=uid,.subject=uid==1 ? "Ancien ÉTÉ Straße %_" : "Common history",.sender="Synthetic <fixture@example.invalid>",.date="",.size=uid==2 ? sizeof raw-1 : 100};
         assert(!eflmail_store_batch_put(store,&m,NULL));
      }
      assert(!eflmail_store_batch_commit(store,first+99,"",first+99>=count));
   }
   assert(!eflmail_store_mailbox_get(store,box->scope.account_id,box->scope.mailbox_id,box));
}
int main(void)
{
   char directory[]="/tmp/eflmail-search-XXXXXX",path[512],account[33],other[33]; assert(mkdtemp(directory));
   snprintf(path,sizeof path,"%s/accounts.sqlite",directory); Eflmail_Store *s=NULL; assert(!eflmail_store_open(path,&s));
   assert(!eflmail_store_google_account(s,"fixture@example.invalid","synthetic",account));
   assert(!eflmail_store_google_account(s,"other@example.invalid","other",other));
   Eflmail_Mailbox_State box={0},second={0},foreign={0};
   assert(!eflmail_store_mailbox_observe(s,account,"INBOX",1,&box));
   assert(!eflmail_store_history_start(s,&box.scope,&box.scan_revision)); seed(s,&box,200);
   assert(!eflmail_store_mailbox_observe(s,account,"Other",1,&second));
   assert(!eflmail_store_history_start(s,&second.scope,&second.scan_revision)); seed(s,&second,100);
   assert(!eflmail_store_mailbox_observe(s,other,"INBOX",1,&foreign));
   assert(!eflmail_store_history_start(s,&foreign.scope,&foreign.scan_revision)); seed(s,&foreign,100);
   assert(!eflmail_store_body_put(s,&box.scope,2,raw,sizeof raw-1,NULL));
   assert(!eflmail_store_body_pin(s,&box.scope,2,1,NULL));
   Eflmail_Message_Page newest={0}; assert(!eflmail_store_messages_page(s,&box.scope,0,50,&newest));
   assert(newest.count==50 && newest.rows[49].uid==151); eflmail_message_page_clear(&newest);
   Eflmail_Header_Search r={0};
   assert(!eflmail_store_header_search(s,&box.scope,"e\314\201te\314\201 STRASSE",0,0,50,NULL,&r));
   assert(r.page.count==1 && r.page.rows[0].uid==1 && !r.page.rows[0].body_cached && !r.has_more);
   assert(r.stored_headers==200 && r.confirmed_headers==200 && r.cached_bodies==1 && r.state.headers_complete);
   eflmail_message_page_clear(&r.page);
   assert(!eflmail_store_header_search(s,&box.scope,"%_",0,0,50,NULL,&r)); assert(r.page.count==1); eflmail_message_page_clear(&r.page);
   assert(!eflmail_store_header_search(s,&box.scope,"' OR 1=1 --",0,0,50,NULL,&r)); assert(!r.page.count);
   assert(!eflmail_store_header_search(s,&box.scope,"OnlyInStoredBody",0,0,50,NULL,&r));
   assert(!r.page.count && r.cached_bodies==1); /* Explicitly outside this slice. */
   uint32_t cursor=0; unsigned total=0; uint64_t revision=box.scan_revision;
   do {
      assert(!eflmail_store_header_search(s,&box.scope,"FIXTURE@EXAMPLE.INVALID",cursor,revision,50,NULL,&r));
      assert(r.stored_headers==200 && r.page.count==50);
      for (size_t i=0;i<r.page.count;i++) {
         assert(r.page.rows[i].uid==200-total++);
         if (r.page.rows[i].uid==2) assert(r.page.rows[i].body_cached && r.page.rows[i].body_pinned);
      }
      cursor=r.page.rows[r.page.count-1].uid; int more=r.has_more;
      eflmail_message_page_clear(&r.page); if (!more) break;
   } while (1);
   assert(total==200 && cursor==1);
   assert(!eflmail_store_history_start(s,&box.scope,&box.scan_revision));
   assert(eflmail_store_header_search(s,&box.scope,"Common",150,revision,50,NULL,&r)==EFLMAIL_STORE_STALE);
   assert(!r.page.count && !r.stored_headers);
   assert(!eflmail_store_header_search(s,&box.scope,"ancien",0,0,50,NULL,&r));
   assert(r.page.count==1 && r.stored_headers==200 && !r.confirmed_headers && !r.state.headers_complete); eflmail_message_page_clear(&r.page);
   atomic_bool cancel=1;
   assert(eflmail_store_header_search(s,&box.scope,"Common",0,0,50,&cancel,&r)==EFLMAIL_STORE_CANCELLED);
   assert(!r.page.count && !r.stored_headers);
   assert(eflmail_store_header_search(s,&box.scope,"",0,0,50,NULL,&r)==EFLMAIL_STORE_INVALID);
   assert(eflmail_store_header_search(s,&box.scope,"\377",0,0,50,NULL,&r)==EFLMAIL_STORE_INVALID);
   Eflmail_Store_Scope stale=box.scope;
   assert(!eflmail_store_mailbox_observe(s,account,"INBOX",2,&box));
   assert(eflmail_store_header_search(s,&stale,"Common",0,0,50,NULL,&r)==EFLMAIL_STORE_STALE);
   assert(!eflmail_store_close(s)); unlink(path); rmdir(directory); puts("Local header history, Unicode/literals, pagination, scope/revision, partial coverage and cancellation passed"); return 0;
}
