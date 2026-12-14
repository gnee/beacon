#define _GNU_SOURCE
#include "../ui.c"
#include <assert.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <fcntl.h>
#include "compose_attachment_fixture.h"
static int phase,ticks,failed,finished,listener;
static char directory[]="/tmp/eflmail-compose-guard-XXXXXX",identity[33],attachment_path[512];
static const unsigned char attachment_bytes[]={'g','u','a','r','d',' ',0x00,0xff,'\n','.','d','o','t'};
#define CHECK(x) do { if (!(x)) { failed=1;fprintf(stderr,"Compose guard %d: %s\n",__LINE__,#x); } } while (0)
static void input(Evas_Object *e,const char *s)
{ char *m=elm_entry_utf8_to_markup(s);elm_entry_entry_set(e,m);free(m); }
static void write_attachment(void)
{
 int fd=open(attachment_path,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC,0600);CHECK(fd>=0);if (fd<0) return;
 size_t used=0;while (used<sizeof attachment_bytes) {
   ssize_t n=write(fd,attachment_bytes+used,sizeof attachment_bytes-used);CHECK(n>0);if (n<=0) break;used+=(size_t)n;
 }
 CHECK(!close(fd));
}
static Eina_Bool exercise(void *data)
{
   if (test_attachment_waiting) return ECORE_CALLBACK_RENEW;
 (void)data;if (++ticks>1000 || failed) { CHECK(ticks<=1000);app.close_after_compose=0;evas_object_del(app.win);return 0; }
 Eflmail_Compose *c=app.compose;
 if (!phase) {
   reset_account_view();eflmail_account_init(&app.account);app.account_ready=1;app.mode=UI_ACCOUNT;app.history_directory=directory;memcpy(app.storage_id,identity,33);
   struct sockaddr_in address={0};socklen_t n=sizeof address;CHECK(!getsockname(listener,(struct sockaddr *)&address,&n));
   app.account.username=strdup("sender@example.invalid");app.account.password=strdup("synthetic");app.account.smtp_host=strdup("127.0.0.1");app.account.smtp_port=ntohs(address.sin_port);app.account.smtp_tls=0;
   on_compose_clicked(&app,NULL,NULL);c=app.compose;CHECK(c && c->drafts && c->send_allowed);
   input(c->to,"recipient@example.invalid");input(c->subject,"Do not submit after offline transition");input(c->body,"Retain the prepared snapshot");
   snprintf(attachment_path,sizeof attachment_path,"%s/guard notes.txt",directory);write_attachment();
   evas_object_smart_callback_call(c->attach_button,"file,chosen",attachment_path);
   CHECK(c->attachment_load && elm_object_disabled_get(c->send));
   CHECK(!test_attachment_wait(c,NULL));
   CHECK(c->attachment_count==1 && c->attachments[0].length==sizeof attachment_bytes &&
      !memcmp(c->attachments[0].data,attachment_bytes,sizeof attachment_bytes) && c->dirty);
   char *error=NULL;
   CHECK(test_attachment_add(c,directory,&error)<0 && error && strstr(error,"regular file"));
   free(error);CHECK(c->attachment_count==1);
   evas_object_smart_callback_call(c->send,"clicked",NULL);CHECK(c->draft_busy && c->send_after_save && c->smtp && c->result==1);
   error=NULL;
   CHECK(test_attachment_add(c,attachment_path,&error)<0 && error &&
      strstr(error,"cannot be changed"));free(error);
   CHECK(eflmail_compose_attachment_remove(c,0)<0 && c->attachment_count==1);
   /* Production Work offline entry point, while the editor is already open. */
   cache_open();CHECK(app.offline_mode && !c->send_allowed && !c->send_after_save && !c->smtp && c->result==0);phase=1;
 } else if (phase==1 && !c->draft_busy && !eflmail_offline_busy(app.body_cache)) {
   CHECK(!c->dirty && !c->smtp && !c->send_allowed && elm_object_disabled_get(c->send));
   int client=accept(listener,NULL,NULL);CHECK(client<0 && (errno==EAGAIN || errno==EWOULDBLOCK));if (client>=0) close(client);
   app.offline_mode=0;eflmail_compose_send_allowed(c,1);input(c->body,"Late authorization snapshot");
   evas_object_smart_callback_call(c->send,"clicked",NULL);CHECK(c->draft_busy && c->send_after_save && c->smtp);
   /* Inject the permission gate without the setter's eager cancellation to
    * independently exercise the completion's final authorization check. */
   c->send_allowed=0;phase=2;
 } else if (phase==2 && !c->draft_busy) {
   CHECK(!c->smtp && !c->send_after_save && c->result==0 && !c->dirty);
   int client=accept(listener,NULL,NULL);CHECK(client<0 && (errno==EAGAIN || errno==EWOULDBLOCK));if (client>=0) close(client);
   eflmail_compose_send_allowed(c,1);input(c->body,"Snapshot selected for submission");
   evas_object_smart_callback_call(c->send,"clicked",NULL);CHECK(c->draft_busy && c->send_after_save);
   /* Programmatic edits can race a save even while native inputs are locked. */
   input(c->body,"Edits made after explicit Send");phase=3;
 } else if (phase==3 && !c->draft_busy) {
   CHECK(!c->smtp && c->result==0 && c->dirty);
   int client=accept(listener,NULL,NULL);CHECK(client<0 && (errno==EAGAIN || errno==EWOULDBLOCK));if (client>=0) close(client);
   evas_object_smart_callback_call(c->save_draft,"clicked",NULL);CHECK(c->draft_busy);phase=4;
 } else if (phase==4 && !c->draft_busy) {
   CHECK(!c->dirty && !c->smtp);
   /* An authorization update must not erase a result from an already-started
    * uncertain SMTP operation. This state is injected, no SMTP was started. */
   c->result=-2;eflmail_compose_send_allowed(c,0);CHECK(c->result==-2 && elm_object_disabled_get(c->send));
   eflmail_compose_request_close(c);CHECK(!app.compose);finished=1;evas_object_del(app.win);return 0;
 }
 return ECORE_CALLBACK_RENEW;
}
int main(int argc,char **argv)
{
 (void)argc;assert(mkdtemp(directory));char path[512];snprintf(path,sizeof path,"%s/accounts.sqlite",directory);
 listener=socket(AF_INET,SOCK_STREAM,0);assert(listener>=0);struct sockaddr_in a={.sin_family=AF_INET,.sin_addr.s_addr=htonl(INADDR_LOOPBACK)};
 assert(!bind(listener,(struct sockaddr *)&a,sizeof a));assert(!listen(listener,1));assert(fcntl(listener,F_SETFL,O_NONBLOCK)>=0);
 Eflmail_Store *s=NULL;assert(!eflmail_store_open(path,&s));
 Eflmail_Stored_Account account={.label="Compose guard fixture",.username="sender@example.invalid",.imap_host="127.0.0.1",.imap_port=143,.smtp_host="127.0.0.1",.smtp_port=25,.provider=EFLMAIL_PROVIDER_IMAP};
 assert(!eflmail_store_account_add(s,&account,identity));assert(!eflmail_store_close(s));
 setenv("ELM_ENGINE","software_x11",1);elm_init(1,argv);ecore_timer_add(.01,exercise,NULL);char *args[]={argv[0],"--demo",NULL};int rc=eflmail_ui_run(2,args);elm_shutdown();
 CHECK(finished);assert(!eflmail_store_open(path,&s));Eflmail_Draft_Page page={0};Eflmail_Draft d={0};CHECK(!eflmail_draft_list(s,identity,NULL,&page) && page.count==1);
 CHECK(!eflmail_draft_load(s,identity,page.ids[0],&d));CHECK(d.body && !strcmp(d.body,"Edits made after explicit Send"));
 CHECK(d.attachment_count==1 && d.attachments[0].length==sizeof attachment_bytes &&
    !memcmp(d.attachments[0].data,attachment_bytes,sizeof attachment_bytes));eflmail_draft_clear(&d);
 eflmail_store_close(s);close(listener);unlink(path);unlink(attachment_path);rmdir(directory);return rc || failed;
}
