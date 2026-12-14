#define _GNU_SOURCE
#include "../ui.c"
#include <assert.h>
#include <fcntl.h>
#include <unistd.h>
static int phase,ticks,failures,completed;
static char directory[]="/tmp/eflmail-draft-ui-XXXXXX",account_a[33],account_b[33];
static char attachment_path[512],second_attachment_path[512];
static const unsigned char attachment_bytes[]={'D','r','a','f','t',' ',0x00,0xff,'\n','.','d','o','t'};
static const unsigned char second_attachment_bytes[]={'s','e','c','o','n','d'};
#define CHECK(x) do { if (!(x)) { failures++;fprintf(stderr,"Draft UI check %d: %s\n",__LINE__,#x); } } while (0)
#include "ui_capture.h"
#include "compose_attachment_fixture.h"
static void input(Evas_Object *e,const char *s)
{ char *markup=elm_entry_utf8_to_markup(s);elm_entry_entry_set(e,"");elm_entry_entry_insert(e,markup);free(markup); }
static int text_is(Evas_Object *e,const char *s)
{ char *text=elm_entry_markup_to_utf8(elm_entry_entry_get(e));int ok=text && !strcmp(text,s);free(text);return ok; }
static void write_attachment(const char *path,const unsigned char *data,size_t length)
{
 int fd=open(path,O_WRONLY|O_CREAT|O_TRUNC|O_CLOEXEC,0600);assert(fd>=0);
 size_t used=0;while (used<length) { ssize_t n=write(fd,data+used,length-used);assert(n>0);used+=(size_t)n; }
 assert(!close(fd));
}
static void account(const char *id,const char *email)
{
 eflmail_account_init(&app.account);app.account.name=strdup(email);app.account.username=strdup(email);app.account_ready=1;
 memcpy(app.storage_id,id,33);app.google_email=strdup(email);app.mode=UI_ACCOUNT;app.offline_mode=1;
}
static Eina_Bool exercise(void *data)
{
   if (test_attachment_waiting) return ECORE_CALLBACK_RENEW;
 (void)data;
 if (++ticks>1500 || failures) { fprintf(stderr,"Deadline phase %d\n",phase);CHECK(ticks<=1500);app.close_after_compose=0;evas_object_del(app.win);return 0; }
 Eflmail_Compose *c=app.compose;
 static int previous=-1;
 if (phase!=previous) { fprintf(stderr,"Draft phase %d busy=%d loading=%d dirty=%d popup=%d\n",phase,c ? c->draft_busy : -1,c ? c->loading : -1,c ? c->dirty : -1,c ? !!c->draft_popup : -1);previous=phase; }
 if (!phase) {
   reset_account_view();account(account_a,"first@example.invalid");app.history_directory=directory;
   on_compose_clicked(&app,NULL,NULL);c=app.compose;CHECK(c && c->drafts && !strcmp(c->draft_account,account_a));
   CHECK(elm_object_disabled_get(c->send));phase=9;ticks=0;
 } else if (phase==9 && ticks>35) {
   input(c->to,"unfinished recipient,");input(c->cc,"cc@example.invalid");input(c->bcc,"bcc@example.invalid");input(c->subject,"Café & <draft>");input(c->body,"First snapshot\n.dot");
   snprintf(attachment_path,sizeof attachment_path,"%s/draft attachment.txt",directory);
   write_attachment(attachment_path,attachment_bytes,sizeof attachment_bytes);
   char *error=NULL;CHECK(!test_attachment_add(c,attachment_path,&error) && !error);
   CHECK(c->attachment_count==1 && c->attachments[0].length==sizeof attachment_bytes &&
      !memcmp(c->attachments[0].data,attachment_bytes,sizeof attachment_bytes));
   phase=10;ticks=0;
 } else if (phase==10 && ticks>20) {
   CHECK(c->dirty);evas_object_smart_callback_call(c->save_draft,"clicked",NULL);CHECK(c->draft_busy);input(c->body,"Newer edits\nFin é");phase=1;
 } else if (phase==1 && !c->draft_busy) {
   CHECK(c->dirty && strstr(elm_object_text_get(c->status),"newer edits"));
   evas_object_smart_callback_call(c->save_draft,"clicked",NULL);input(c->body,"Final A snapshot\nFin é");
   evas_object_smart_callback_call(c->close_button,"clicked",NULL);CHECK(app.compose && c->draft_busy && c->close_after_save);phase=2;
 } else if (phase==2 && !c) {
   on_compose_clicked(&app,NULL,NULL);c=app.compose;CHECK(c && !c->dirty);evas_object_smart_callback_call(c->restore_draft,"clicked",NULL);phase=3;
 } else if (phase==3 && !c->draft_busy) { phase=31;ticks=0;
 } else if (phase==31 && ticks>20) {
   snapshot_window(c->draft_popup,"draft-picker");
   CHECK(c->draft_popup && c->draft_list);Elm_Object_Item *item=elm_list_first_item_get(c->draft_list);CHECK(item);
   char *title=item ? elm_entry_markup_to_utf8(elm_object_item_text_get(item)) : NULL;CHECK(title && strstr(title,"Café"));free(title);
   int states[]={1,-2};
   for (unsigned i=0;i<2;i++) {
      c->result=states[i];eflmail_compose_send_allowed(c,1);CHECK(elm_object_disabled_get(c->draft_list));
      evas_object_smart_callback_call(c->draft_list,"selected",item);evas_object_smart_callback_call(c->draft_more,"clicked",NULL);
      CHECK(!c->draft_busy && c->result==states[i] && text_is(c->body,""));
   }
   c->result=0;eflmail_compose_send_allowed(c,0);
   evas_object_smart_callback_call(c->draft_list,"selected",item);CHECK(c->draft_busy);
   c->result=1;eflmail_compose_send_allowed(c,1);phase=32;
 } else if (phase==32 && !c->draft_busy) {
   CHECK(c->result==1 && text_is(c->body,"") && !c->draft_popup);
   c->result=0;eflmail_compose_send_allowed(c,0);evas_object_smart_callback_call(c->restore_draft,"clicked",NULL);phase=33;
 } else if (phase==33 && !c->draft_busy) {
   Elm_Object_Item *item=elm_list_first_item_get(c->draft_list);CHECK(item);
   evas_object_smart_callback_call(c->draft_list,"selected",item);CHECK(c->draft_busy);
   c->result=-2;eflmail_compose_send_allowed(c,1);phase=34;
 } else if (phase==34 && !c->draft_busy) {
   CHECK(c->result==-2 && text_is(c->body,"") && !c->draft_popup);
   evas_object_smart_callback_call(c->restore_draft,"clicked",NULL);CHECK(!c->draft_popup);
   c->result=0;eflmail_compose_send_allowed(c,0);evas_object_smart_callback_call(c->restore_draft,"clicked",NULL);phase=35;ticks=0;
 } else if (phase==35 && !c->draft_busy && ticks>20) {
   Elm_Object_Item *item=elm_list_first_item_get(c->draft_list);CHECK(item);elm_list_item_selected_set(item,EINA_TRUE);phase=4;
 } else if (phase==4 && !c->draft_busy && !c->loading && !c->draft_popup) {
   CHECK(text_is(c->body,"Final A snapshot\nFin é") && text_is(c->to,"unfinished recipient,") && text_is(c->cc,"cc@example.invalid") && text_is(c->bcc,"bcc@example.invalid"));
   CHECK(c->attachment_count==1 && c->attachments[0].length==sizeof attachment_bytes &&
      !memcmp(c->attachments[0].data,attachment_bytes,sizeof attachment_bytes));
   CHECK(!c->dirty && !strcmp(c->draft_account,account_a));
   snprintf(second_attachment_path,sizeof second_attachment_path,"%s/second.txt",directory);
   write_attachment(second_attachment_path,second_attachment_bytes,sizeof second_attachment_bytes);
   char *error=NULL;CHECK(!test_attachment_add(c,second_attachment_path,&error) && !error);
   CHECK(c->attachment_count==2 && c->dirty);
   CHECK(!eflmail_compose_attachment_remove(c,1));
   CHECK(c->attachment_count==1 && !c->dirty);
   CHECK(c->attachments[0].length==sizeof attachment_bytes &&
      !memcmp(c->attachments[0].data,attachment_bytes,sizeof attachment_bytes));
   phase=5;ticks=0;
 } else if (phase==5 && ticks>35) {
   Evas_Coord x,y,w,h,ww,wh;evas_object_geometry_get(c->close_button,&x,&y,&w,&h);evas_object_geometry_get(c->win,NULL,NULL,&ww,&wh);CHECK(w>0 && h>0 && x>=0 && y>=0 && x+w<=ww && y+h<=wh);
   if (getenv("EFLMAIL_CAPTURE_TRACE")) {
      Display *d=XOpenDisplay(NULL);int rx=0,ry=0;Window child;
      XTranslateCoordinates(d,elm_win_xwindow_get(c->win),DefaultRootWindow(d),0,0,&rx,&ry,&child);
      fprintf(stderr,"Draft root coordinates %d,%d screen %dx%d\n",rx,ry,DisplayWidth(d,DefaultScreen(d)),DisplayHeight(d,DefaultScreen(d)));XCloseDisplay(d);
   }
   snapshot_window(c->win,"draft-restored");
   evas_object_smart_callback_call(c->restore_draft,"clicked",NULL);CHECK(c->draft_busy);
   /* The main account changes while the old account's controller is busy. */
   reset_account_view();account(account_b,"second@example.invalid");
   CHECK(app.compose==c && !strcmp(c->draft_account,account_a) && !strcmp(c->account.username,"first@example.invalid"));
   eflmail_compose_request_close(c);CHECK(!app.compose);on_compose_clicked(&app,NULL,NULL);c=app.compose;
   CHECK(c && !strcmp(c->draft_account,account_b));evas_object_smart_callback_call(c->restore_draft,"clicked",NULL);phase=6;
 } else if (phase==6 && !c->draft_busy) {
   CHECK(c->draft_popup && !elm_list_first_item_get(c->draft_list));evas_object_del(c->draft_popup);
   input(c->subject,"Second account");input(c->body,"Keep text on failure");phase=60;ticks=0;
 } else if (phase==60 && ticks>20) {
   CHECK(!chmod(directory,0755));
   evas_object_smart_callback_call(app.win,"delete,request",NULL);CHECK(app.compose && c->draft_busy);phase=7;
 } else if (phase==7 && !c->draft_busy) {
   CHECK(c->dirty && c->draft_status==EFLMAIL_STORE_IO && text_is(c->body,"Keep text on failure"));
   CHECK(!c->close_after_save && !app.close_after_compose && !elm_object_disabled_get(c->body));CHECK(strstr(elm_object_text_get(c->status),"failed"));
   CHECK(!chmod(directory,0700));
   /* Synthetic uncertain-delivery state: local retention is allowed, replay and
    * switching/restoring inside this editor remain blocked. No SMTP contacted. */
   c->result=-2;eflmail_compose_send_allowed(c,1);
   CHECK(elm_object_disabled_get(c->body) && elm_object_disabled_get(c->send));
   CHECK(elm_object_disabled_get(c->restore_draft) && elm_object_disabled_get(c->new_draft));
   evas_object_smart_callback_call(c->restore_draft,"clicked",NULL);CHECK(!c->draft_popup);
   evas_object_smart_callback_call(c->new_draft,"clicked",NULL);evas_object_smart_callback_call(c->send,"clicked",NULL);
   CHECK(c->result==-2 && !c->smtp && text_is(c->body,"Keep text on failure"));
   evas_object_smart_callback_call(c->save_draft,"clicked",NULL);
   evas_object_smart_callback_call(app.win,"delete,request",NULL);CHECK(c->close_after_save);completed=1;phase=8;
 }
 return ECORE_CALLBACK_RENEW;
}
int main(int argc,char **argv)
{
 (void)argc;assert(mkdtemp(directory));char path[512];snprintf(path,sizeof path,"%s/accounts.sqlite",directory);Eflmail_Store *s=NULL;
 assert(!eflmail_store_open(path,&s));assert(!eflmail_store_google_account(s,"first@example.invalid","First",account_a));assert(!eflmail_store_google_account(s,"second@example.invalid","Second",account_b));assert(!eflmail_store_close(s));
 setenv("ELM_ENGINE","software_x11",1);elm_init(1,argv);ecore_timer_add(.01,exercise,NULL);char *args[]={argv[0],"--demo",NULL};int rc=eflmail_ui_run(2,args);elm_shutdown();
 CHECK(completed && phase==8 && !app.compose);CHECK(!eflmail_store_open(path,&s));
 CHECK(!eflmail_store_cache_clear(s,account_a,NULL));CHECK(!eflmail_store_cache_clear(s,account_b,NULL));
 Eflmail_Draft_Page page={0};Eflmail_Draft d={0};CHECK(!eflmail_draft_list(s,account_a,NULL,&page) && page.count==1);
 CHECK(!eflmail_draft_load(s,account_a,page.ids[0],&d));CHECK(!strcmp(d.body,"Final A snapshot\nFin é") && !strcmp(d.bcc,"bcc@example.invalid"));
 CHECK(d.attachment_count==1 && d.attachments[0].length==sizeof attachment_bytes &&
    !memcmp(d.attachments[0].data,attachment_bytes,sizeof attachment_bytes));eflmail_draft_clear(&d);
 CHECK(!eflmail_draft_list(s,account_b,NULL,&page) && page.count==1);CHECK(!eflmail_draft_load(s,account_b,page.ids[0],&d));CHECK(d.body && !strcmp(d.body,"Keep text on failure") && !d.attachment_count);eflmail_draft_clear(&d);
 CHECK(!eflmail_store_close(s));unlink(path);unlink(attachment_path);unlink(second_attachment_path);rmdir(directory);return rc || failures;
}
