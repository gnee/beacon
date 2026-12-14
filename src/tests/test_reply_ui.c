#define _GNU_SOURCE
#include "../ui.c"
#include <assert.h>
static int phase,ticks,failed,finished;static char dir[]="/tmp/eflmail-reply-ui-XXXXXX",a_id[33],b_id[33];
#define CHECK(x) do { if (!(x)) { failed=1;fprintf(stderr,"Reply UI phase %d line %d: %s\n",phase,__LINE__,#x); } } while (0)
#include "ui_capture.h"
static void input(Evas_Object *e,const char *s)
{ char *m=elm_entry_utf8_to_markup(s);elm_entry_entry_set(e,m);free(m); }
static int text_is(Evas_Object *e,const char *s)
{ char *p=elm_entry_markup_to_utf8(elm_entry_entry_get(e));int ok=p && !strcmp(p,s);free(p);return ok; }
static int text_has(Evas_Object *e,const char *s)
{ char *p=elm_entry_markup_to_utf8(elm_entry_entry_get(e));int ok=p && strstr(p,s);free(p);return ok; }
static void account(const char *id,const char *user,int google)
{
 reset_account_view();eflmail_account_init(&app.account);app.account.name=strdup(google ? "Account A fixture" : "Account B fixture");app.account.username=strdup(user);app.account_ready=1;app.mode=UI_ACCOUNT;app.offline_mode=1;app.history_directory=dir;memcpy(app.storage_id,id,33);
 if (google) app.google_email=strdup(user);
 show_workspace(1);elm_object_text_set(app.account_button,"Account…");conn_on_status(&app,"Synthetic account fixture — offline");
}
static void source(unsigned uid,int html,const char *own)
{
 char raw[4096];snprintf(raw,sizeof raw,"From: Author <author@example.invalid>\r\nReply-To: Help <reply@example.invalid>\r\nTo: %s, other@example.invalid\r\nCc: other@example.invalid, carbon@example.invalid\r\nBcc: hidden@example.invalid\r\nSubject: %s\r\nDate: Synthetic date\r\nMessage-ID: <parent%u@fixture.invalid>\r\nReferences: <root@fixture.invalid>\r\nContent-Type: %s\r\n\r\n%s",own,html ? "HTML source" : "Synthetic café",uid,
 html ? "multipart/mixed; boundary=b" : "text/plain; charset=UTF-8",
 html ? "--b\r\nContent-Type: text/html; charset=UTF-8\r\n\r\n<p>Hello &amp; café</p><script>NEVER_COPY_SCRIPT</script><img src='https://images.example.invalid/pixel' alt='Logo'>\r\n--b\r\nContent-Type: text/plain\r\nContent-Disposition: attachment; filename=original.txt\r\n\r\nAttachment data\r\n--b--\r\n" : "Original text\r\n.dot\r\nFin é");
 char *error=NULL;Eflmail_Content *c=eflmail_message_parse(raw,strlen(raw),&error);CHECK(c && !error);free(error);
 app.selected_uid=uid;app.requested_uid=0;content_set(uid,c);eflmail_content_unref(c);elm_entry_entry_set(app.reader,"Synthetic loaded source");reply_controls();
}
static Eina_Bool exercise(void *data)
{
 (void)data;if (++ticks>1700 || failed) { CHECK(ticks<=1700);app.close_after_compose=0;evas_object_del(app.win);return 0; }
 Eflmail_Compose *c=app.compose;
 if (!phase) {
   account(a_id,"a@example.invalid",1);source(42,0,"a@example.invalid");
   evas_object_smart_callback_call(app.reply_button,"clicked",NULL);CHECK(app.reply_job);
   account(b_id,"mail-login",0);phase=1;
 } else if (phase==1 && !eflmail_reply_work_active()) {
   CHECK(!app.compose);account(a_id,"a@example.invalid",1);source(42,0,"a@example.invalid");
   evas_object_smart_callback_call(app.reader_more,"clicked",NULL);CHECK(evas_object_visible_get(app.reader_advanced));evas_object_resize(app.win,800,480);phase=2;ticks=0;
 } else if (phase==2 && ticks>30) {
   Evas_Coord x,w,ww;evas_object_geometry_get(app.reply_button,&x,NULL,&w,NULL);evas_object_geometry_get(app.win,NULL,NULL,&ww,NULL);CHECK(w>0 && x>=0 && x+w<=ww);
   snapshot_window(app.win,"reply-reader");evas_object_smart_callback_call(app.reply_all_button,"clicked",NULL);CHECK(app.reply_job && elm_object_disabled_get(app.reply_button));phase=3;
 } else if (phase==3 && c) {
   CHECK(!strcmp(c->draft_account,a_id) && text_is(c->from,"a@example.invalid") && text_has(c->to,"reply@example.invalid"));
   CHECK(text_has(c->cc,"other@example.invalid") && text_has(c->cc,"carbon@example.invalid") && !text_has(c->cc,"a@example.invalid") && !text_has(c->cc,"hidden@example.invalid") && text_is(c->bcc,""));
   CHECK(text_is(c->subject,"Re: Synthetic café") && text_has(c->body,"> Original text\n> .dot\n> Fin é"));
   CHECK(!strcmp(c->in_reply_to,"<parent42@fixture.invalid>") && strstr(c->thread_references,"<root@fixture.invalid>"));CHECK(c->dirty && elm_object_disabled_get(c->send));phase=4;ticks=0;
 } else if (phase==4 && ticks>30) {
   snapshot_window(c->win,"reply-all-composer");eflmail_compose_request_close(c);phase=5;
 } else if (phase==5 && !c) {
   on_compose_clicked(&app,NULL,NULL);CHECK(app.compose);evas_object_smart_callback_call(app.compose->restore_draft,"clicked",NULL);phase=51;ticks=0;
 } else if (phase==51 && c && !c->draft_busy && ticks>20) {
   Elm_Object_Item *item=elm_list_first_item_get(c->draft_list);CHECK(item);elm_list_item_selected_set(item,EINA_TRUE);phase=52;
 } else if (phase==52 && c && !c->draft_busy && !c->draft_popup) {
   CHECK(!c->dirty && !strcmp(c->in_reply_to,"<parent42@fixture.invalid>") && strstr(c->thread_references,"<root@fixture.invalid>") && text_has(c->cc,"carbon@example.invalid"));eflmail_compose_request_close(c);phase=53;
 } else if (phase==53 && !c) {
   evas_object_smart_callback_call(app.reply_button,"clicked",NULL);CHECK(app.reply_job);phase=6;
 } else if (phase==6 && c) {
   CHECK(text_has(c->to,"reply@example.invalid") && text_is(c->cc,"") && !strcmp(c->in_reply_to,"<parent42@fixture.invalid>"));eflmail_compose_request_close(c);phase=7;
 } else if (phase==7 && !c) {
   source(43,1,"a@example.invalid");evas_object_smart_callback_call(app.reader_more,"clicked",NULL);evas_object_smart_callback_call(app.forward_button,"clicked",NULL);CHECK(app.reply_job);phase=8;
 } else if (phase==8 && c) {
   CHECK(text_is(c->to,"") && text_is(c->cc,"") && text_is(c->bcc,"") && !*c->in_reply_to && !*c->thread_references);
   CHECK(text_is(c->subject,"Fwd: HTML source") && text_has(c->body,"Hello & café") && !text_has(c->body,"NEVER_COPY_SCRIPT") && text_has(c->body,"Attachments are not included"));
   CHECK(strstr(elm_object_text_get(app.content_notice),"attachments are not included"));eflmail_compose_request_close(c);phase=9;
 } else if (phase==9 && !c) {
   account(b_id,"mail-login",0);source(44,0,"b@example.invalid");evas_object_smart_callback_call(app.reader_more,"clicked",NULL);evas_object_smart_callback_call(app.reply_all_button,"clicked",NULL);CHECK(app.reply_popup && !app.reply_job);phase=10;ticks=0;
 } else if (phase==10 && ticks>20) {
   CHECK(app.reply_source);account(a_id,"a@example.invalid",1);CHECK(!app.reply_popup && !app.reply_source && !app.reply_job);
   account(b_id,"mail-login",0);source(44,0,"b@example.invalid");evas_object_smart_callback_call(app.reply_all_button,"clicked",NULL);CHECK(app.reply_popup);phase=101;ticks=0;
 } else if (phase==101 && ticks>20) {
   Evas_Coord ew,eh,lw,lh;evas_object_geometry_get(app.reply_from_entry,NULL,NULL,&ew,&eh);evas_object_geometry_get(app.reply_from_label,NULL,NULL,&lw,&lh);CHECK(ew>100 && eh>15 && lw>100 && lh>15);
   snapshot_window(app.reply_popup,"reply-from-identity");input(app.reply_from_entry,"not-an-address");reply_from_use(NULL,NULL,NULL);CHECK(app.reply_popup && !app.reply_job && strstr(elm_object_text_get(app.reply_from_status),"valid From address"));
   input(app.reply_from_entry,"Alias <b@example.invalid>");reply_from_use(NULL,NULL,NULL);CHECK(app.reply_job && !app.reply_popup);phase=11;
 } else if (phase==11 && c) {
   CHECK(!strcmp(c->draft_account,b_id) && text_has(c->from,"b@example.invalid") && !text_has(c->cc,"b@example.invalid") && !strcmp(c->in_reply_to,"<parent44@fixture.invalid>"));eflmail_compose_request_close(c);phase=12;
 } else if (phase==12 && !c) {
   evas_object_smart_callback_call(app.reply_button,"clicked",NULL);CHECK(app.reply_job);on_compose_clicked(&app,NULL,NULL);CHECK(app.compose);input(app.compose->body,"Keep current editor text");phase=13;
 } else if (phase==13 && !app.reply_job) {
   CHECK(app.compose && text_is(app.compose->body,"Keep current editor text") && !app.compose->in_reply_to);
   CHECK(strstr(elm_object_text_get(app.content_notice),"another editor is open"));eflmail_compose_request_close(app.compose);phase=14;
 } else if (phase==14 && !c) {
   evas_object_smart_callback_call(app.reply_button,"clicked",NULL);CHECK(app.reply_job);finished=1;evas_object_smart_callback_call(app.win,"delete,request",NULL);return 0;
 }
 return ECORE_CALLBACK_RENEW;
}
int main(int argc,char **argv)
{
 (void)argc;assert(mkdtemp(dir));char path[512];snprintf(path,sizeof path,"%s/accounts.sqlite",dir);Eflmail_Store *s=NULL;assert(!eflmail_store_open(path,&s));
 assert(!eflmail_store_google_account(s,"a@example.invalid","synthetic-a",a_id));
 Eflmail_Stored_Account b={.label="Account B fixture",.username="mail-login",.imap_host="imap.example.invalid",.imap_port=993,.imap_tls=1,.smtp_host="smtp.example.invalid",.smtp_port=465,.smtp_tls=1,.provider=EFLMAIL_PROVIDER_IMAP};assert(!eflmail_store_account_add(s,&b,b_id));assert(!eflmail_store_close(s));
 setenv("ELM_ENGINE","software_x11",1);elm_init(1,argv);ecore_timer_add(.01,exercise,NULL);char *args[]={argv[0],"--demo",NULL};int rc=eflmail_ui_run(2,args);elm_shutdown();CHECK(finished && !eflmail_reply_work_active() && !app.compose);
 assert(!eflmail_store_open(path,&s));Eflmail_Draft_Page page={0};Eflmail_Draft d={0};CHECK(!eflmail_draft_list(s,a_id,NULL,&page) && page.count==3);
 int replies=0,forwards=0;for(size_t i=0;i<page.count;i++){CHECK(!eflmail_draft_load(s,a_id,page.ids[i],&d));if (!strcmp(d.subject,"Fwd: HTML source")) { forwards++;CHECK(!*d.in_reply_to && !*d.references); }else { replies++;CHECK(!strcmp(d.in_reply_to,"<parent42@fixture.invalid>") && strstr(d.references,"<root@fixture.invalid>")); }CHECK(!*d.bcc);eflmail_draft_clear(&d);}CHECK(replies==2 && forwards==1);
 CHECK(!eflmail_draft_list(s,b_id,NULL,&page) && page.count==2);int aliases=0,edits=0;for(size_t i=0;i<page.count;i++){CHECK(!eflmail_draft_load(s,b_id,page.ids[i],&d));if (!strcmp(d.body,"Keep current editor text")) edits++;else { aliases++;CHECK(strstr(d.from,"b@example.invalid") && !strcmp(d.in_reply_to,"<parent44@fixture.invalid>")); }eflmail_draft_clear(&d);}CHECK(aliases==1 && edits==1);
 assert(!eflmail_store_close(s));unlink(path);rmdir(dir);return rc || failed;
}
