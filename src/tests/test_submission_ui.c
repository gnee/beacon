/* Native durable-send integration. Synthetic accounts and loopback only. */
#define _GNU_SOURCE
#include "../ui_compose.h"
#include <Ecore_Con.h>
#include <sqlite3.h>
#include <assert.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include "compose_attachment_fixture.h"

static Evas_Object *parent;
static Eflmail_Compose *composer;
static Eflmail_Account account;
static char identity[33],draft_id[33];
static const char *directory,*mode;
static int phase,ticks,failed,finished,retried;
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"Submission UI %s phase %d line %d: %s\n",mode,phase,__LINE__,#x);failed=1; } } while (0)
static void closed(void *data) { (void)data;composer=NULL; }
static void input(Evas_Object *entry,const char *text)
{ char *markup=elm_entry_utf8_to_markup(text);elm_entry_entry_set(entry,markup);free(markup); }
static void open_composer(void)
{
   composer=eflmail_compose_open(parent,&account,closed,NULL);CHECK(composer);
   CHECK(!eflmail_compose_drafts_set(composer,directory,identity));
}
static int restored_result(void)
{
   if (!strcmp(mode,"begin-failure") || !strcmp(mode,"cancel-before-data")) return 0;
   if (!strcmp(mode,"success") || !strcmp(mode,"reject-retry")) return 2;
   return -2;
}
static Eina_Bool control(void *data,Ecore_Fd_Handler *handler)
{
   (void)data;char byte=0;assert(read(ecore_main_fd_handler_fd_get(handler),&byte,1)==1);
   if (byte=='X') _exit(0); /* process interruption after DATA, before result */
   assert(byte=='C' && composer);eflmail_compose_request_close(composer);return ECORE_CALLBACK_RENEW;
}
static Eina_Bool exercise(void *data)
{
   if (test_attachment_waiting) return ECORE_CALLBACK_RENEW;
   (void)data;
   if (++ticks>1200 || failed) { CHECK(ticks<=1200);if (composer) evas_object_del(composer->win);evas_object_del(parent);return ECORE_CALLBACK_CANCEL; }
   Eflmail_Compose *c=composer;
   if (!phase) {
      open_composer();c=composer;
      input(c->to,"to@example.invalid");input(c->cc,"cc@example.invalid");input(c->bcc,"hidden@example.invalid");
      input(c->subject,"Durable attempt");input(c->body,"Synthetic durable submission\n.dot");
      /* Formatted bodies are submitted as HTML plus a plain alternative. */
      elm_entry_select_all(c->body);CHECK(!eflmail_compose_format(c,"b"));
      if (!strcmp(mode,"success")) {
         static const unsigned char bytes[]={'s','u','b','m','i','s','s','i','o','n',' ',0x00,0xff,'\n','.','d','o','t'};
         char path[512];snprintf(path,sizeof path,"%s/submission notes.txt",directory);
         int fd=open(path,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC,0600);CHECK(fd>=0);
         if (fd>=0) { CHECK(write(fd,bytes,sizeof bytes)==(ssize_t)sizeof bytes);CHECK(!close(fd)); }
         char *error=NULL;CHECK(!test_attachment_add(c,path,&error) && !error);
         CHECK(c->attachment_count==1 && c->attachments[0].length==sizeof bytes &&
            !memcmp(c->attachments[0].data,bytes,sizeof bytes));
      }
      memcpy(draft_id,c->draft_id,33);evas_object_smart_callback_call(c->send,"clicked",NULL);
      CHECK(c->draft_busy && c->send_after_save);phase=1;
   } else if (phase==1 && !c) {
      CHECK(!strcmp(mode,"cancel-before-data") || !strcmp(mode,"cancel-after-data"));phase=2;
   } else if (phase==1 && !c->draft_busy && c->result!=1) {
      int expected=!strcmp(mode,"success") || (!strcmp(mode,"reject-retry") && retried) ? 2 :
         !strcmp(mode,"reject-retry") ? -1 : -2;
      CHECK(c->result==expected && !c->dirty);
      eflmail_compose_request_close(c);CHECK(!composer);phase=2;
   } else if (phase==2) {
      open_composer();c=composer;evas_object_smart_callback_call(c->restore_draft,"clicked",NULL);phase=3;
   } else if (phase==3 && !c->draft_busy && c->draft_list) {
      Elm_Object_Item *item=elm_list_first_item_get(c->draft_list);CHECK(item && !elm_list_item_next(item));
      if (item) elm_list_item_selected_set(item,EINA_TRUE);
      phase=4;
   } else if (phase==4 && !c->draft_busy && !c->draft_popup) {
      int expected=!strcmp(mode,"reject-retry") && !retried ? 0 : restored_result();
      CHECK(!strcmp(c->draft_id,draft_id) && c->result==expected && !c->dirty && !c->smtp);
      CHECK(elm_object_disabled_get(c->send)==(expected==2 || expected==-2));
      char *body=elm_entry_markup_to_utf8(elm_entry_entry_get(c->body));
      CHECK(body && !strcmp(body,"Synthetic durable submission\n.dot"));free(body);
      if (!strcmp(mode,"reject-retry") && !retried) {
         retried=1;evas_object_smart_callback_call(c->send,"clicked",NULL);CHECK(c->draft_busy);phase=1;return ECORE_CALLBACK_RENEW;
      }
      if (expected==2 || expected==-2) {
         /* A programmatic callback cannot bypass the persisted native gate. */
         evas_object_smart_callback_call(c->send,"clicked",NULL);CHECK(!c->smtp && !c->draft_busy && c->result==expected);
      }
      eflmail_compose_request_close(c);CHECK(!composer);finished=1;evas_object_del(parent);return ECORE_CALLBACK_CANCEL;
   }
   return ECORE_CALLBACK_RENEW;
}
int main(int argc,char **argv)
{
   if (argc!=4) return 2;
   directory=argv[1];mode=argv[3];char path[512];snprintf(path,sizeof path,"%s/accounts.sqlite",directory);
   Eflmail_Store *store=NULL;assert(!eflmail_store_open(path,&store));
   if (!strcmp(mode,"restore-pending")) {
      Eflmail_Account_Page page={0};assert(!eflmail_store_accounts_page(store,NULL,1,&page) && page.count==1);
      memcpy(identity,page.rows[0].id,33);eflmail_account_page_clear(&page);
      Eflmail_Draft_Page drafts={0};assert(!eflmail_draft_list(store,identity,NULL,&drafts) && drafts.count==1);
      memcpy(draft_id,drafts.ids[0],33);phase=2;
   } else {
      Eflmail_Stored_Account metadata={.label="Synthetic submission",.provider=EFLMAIL_PROVIDER_IMAP,.username="sender@example.invalid",
         .imap_host="127.0.0.1",.imap_port=143,.smtp_host="127.0.0.1",.smtp_port=atoi(argv[2])};
      assert(!eflmail_store_account_add(store,&metadata,identity));
   }
   assert(!eflmail_store_close(store));
   if (!strcmp(mode,"begin-failure") || !strcmp(mode,"finish-failure")) {
      sqlite3 *db=NULL;assert(sqlite3_open(path,&db)==SQLITE_OK);
      assert(sqlite3_exec(db,!strcmp(mode,"begin-failure") ?
         "CREATE TRIGGER fail_begin BEFORE INSERT ON submissions BEGIN SELECT RAISE(ABORT,'synthetic begin failure'); END" :
         "CREATE TRIGGER fail_finish BEFORE UPDATE ON submissions BEGIN SELECT RAISE(ABORT,'synthetic finish failure'); END",NULL,NULL,NULL)==SQLITE_OK);
      sqlite3_close(db);
   }
   account=(Eflmail_Account){.smtp_host="127.0.0.1",.smtp_port=atoi(argv[2]),.username="sender@example.invalid",.password="synthetic"};
   setenv("ELM_ENGINE","software_x11",1);elm_init(1,argv);ecore_con_init();
   elm_policy_set(ELM_POLICY_QUIT,ELM_POLICY_QUIT_LAST_WINDOW_CLOSED);
   parent=elm_win_util_standard_add("submission-test","Submission fixture");evas_object_resize(parent,800,600);evas_object_show(parent);
   int fd=socket(AF_UNIX,SOCK_STREAM,0);assert(fd>=0);
   struct sockaddr_un address={.sun_family=AF_UNIX};
   assert(snprintf(address.sun_path,sizeof address.sun_path,"%s/control.sock",directory)<(int)sizeof address.sun_path);
   assert(!connect(fd,(struct sockaddr *)&address,sizeof address));
   Ecore_Fd_Handler *handler=ecore_main_fd_handler_add(fd,ECORE_FD_READ,control,NULL,NULL,NULL);
   ecore_timer_add(.01,exercise,NULL);elm_run();ecore_main_fd_handler_del(handler);
   CHECK(finished && !eflmail_drafts_active());close(fd);ecore_con_shutdown();elm_shutdown();return failed ? 1 : 0;
}
