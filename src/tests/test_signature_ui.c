#define _GNU_SOURCE
#include "../ui_compose.h"
#include "../encoding.h"
#include <assert.h>
#include <glib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <fcntl.h>
#include <stdarg.h>
static Eflmail_Compose *c;
static Evas_Object *parent;
static char *directory,*html_file;
static char account[33],draft[33];
static int phase,ticks,finished,paused=1,heartbeats;
static pthread_t main_thread;
static pthread_mutex_t gate=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t available=PTHREAD_COND_INITIALIZER;
static atomic_int entered,fixture_io=1;
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"Signature UI phase %d line %d: %s\n",phase,__LINE__,#x);abort(); } } while (0)
int __real_openat64(int,const char *,int,...);
int __wrap_openat64(int dir,const char *path,int flags,...)
{
   mode_t mode=0;if (flags&O_CREAT) { va_list args;va_start(args,flags);mode=va_arg(args,int);va_end(args); }
   if (!atomic_load(&fixture_io)) {
      CHECK(!pthread_equal(main_thread,pthread_self()));pthread_mutex_lock(&gate);atomic_store(&entered,1);
      while (paused) pthread_cond_wait(&available,&gate);
      pthread_mutex_unlock(&gate);
   }
   return __real_openat64(dir,path,flags,mode);
}
static void hold(void)
{ pthread_mutex_lock(&gate);paused=1;atomic_store(&entered,0);pthread_mutex_unlock(&gate); }
static void release(void)
{ pthread_mutex_lock(&gate);paused=0;pthread_cond_broadcast(&available);pthread_mutex_unlock(&gate); }
static void input(Evas_Object *entry,const char *value)
{ char *markup=elm_entry_utf8_to_markup(value);elm_entry_entry_set(entry,"");elm_entry_entry_insert(entry,markup);free(markup);elm_entry_cursor_end_set(entry); }
static int idle(void) { return !c->signature_busy && !c->signature_timer && !c->draft_busy; }
static void closed(void *data) { (void)data;c=NULL; }
static void editor(void)
{
   Eflmail_Account profile={.username="me@example.invalid",.smtp_host="127.0.0.1",.smtp_port=9};
   c=eflmail_compose_open(parent,&profile,closed,NULL);CHECK(c);
   CHECK(!eflmail_compose_drafts_set(c,directory,account));CHECK(!eflmail_compose_signatures_set(c,directory));
}
static Eina_Bool step(void *data)
{
   (void)data;CHECK(++ticks<1700);
   if (!phase) { editor();phase=100; }
   else if (phase==100 && atomic_load(&entered)) {
      CHECK(c->signature_busy && c);if (++heartbeats>=8) { release();phase=1; }
   }
   else if (phase==1 && idle()) {
      CHECK(!c->dirty && c->signature_include);input(c->body,"Keep my own paragraphs");
      char *error=NULL;CHECK(!eflmail_compose_signature_import(c,html_file,0,&error) && !error);CHECK(c->signature_busy && elm_object_disabled_get(c->send));phase=2;
   } else if (phase==2 && idle()) {
      CHECK(c->signature.html && strstr(c->signature.html,"Professional") && c->signature.count==2);
      evas_object_smart_callback_call(c->signature_settings,"clicked",NULL);CHECK(c->signature_dialog && c->signature_images);
      Eina_List *images=elm_box_children_get(c->signature_images);CHECK(eina_list_count(images)==2);eina_list_free(images);evas_object_del(c->signature_dialog);
      char *body=elm_entry_markup_to_utf8(elm_entry_entry_get(c->body));CHECK(!strcmp(body,"Keep my own paragraphs"));free(body);
      int failed=0;char *html=eflmail_compose_body_html(c,&failed);CHECK(html && !failed && strstr(html,"Professional"));free(html);
      input(c->from,"other@example.invalid");phase=3;
   } else if (phase==3 && idle() && c->signature_identity && !strcmp(c->signature_identity,"other@example.invalid")) {
      CHECK(!*c->signature.html);char *body=elm_entry_markup_to_utf8(elm_entry_entry_get(c->body));CHECK(!strcmp(body,"Keep my own paragraphs"));free(body);
      input(c->from,"me@example.invalid");phase=4;
   } else if (phase==4 && idle() && c->signature_identity && !strcmp(c->signature_identity,"me@example.invalid")) {
      CHECK(strstr(c->signature.html,"Professional"));
      int failed=0;char *html=eflmail_compose_body_html(c,&failed);char *first=strstr(html,"Professional");CHECK(first && !strstr(first+1,"Professional"));free(html);
      CHECK(g_file_set_contents(html_file,"<img src='https://invalid.invalid/no-fetch.png'>",-1,NULL));char *error=NULL;
      CHECK(!eflmail_compose_signature_import(c,html_file,0,&error));phase=5;
   } else if (phase==5 && idle()) {
      CHECK(strstr(c->signature.html,"Professional") && !c->signature_error);CHECK(strstr(elm_object_text_get(c->status),"HTTPS"));
      memcpy(draft,c->draft_id,33);eflmail_compose_request_close(c);phase=6;
   } else if (phase==6 && !c) {
      /* The saved draft retains its signature after profile replacement. */
      Eflmail_Store *store=NULL;char *path=g_build_filename(directory,"accounts.sqlite",NULL);CHECK(!eflmail_store_open(path,&store));free(path);
      Eflmail_Draft saved={0};CHECK(!eflmail_draft_load(store,account,draft,&saved));CHECK(!strcmp(saved.body,"Keep my own paragraphs") && strstr(saved.signature.html,"Professional") && saved.signature.count==2);eflmail_draft_clear(&saved);eflmail_store_close(store);
      atomic_store(&fixture_io,1);Eflmail_Signature changed={.identity="me@example.invalid",.html="<div>New profile</div>",.plain="New profile"};char *error=NULL;CHECK(!eflmail_signature_profile_save(directory,account,&changed,NULL,&error));atomic_store(&fixture_io,0);
      editor();phase=7;
   } else if (phase==7 && idle()) {
      CHECK(strstr(c->signature.html,"New profile"));
      /* Reload the exact original saved snapshot via the native Restore path. */
      CHECK(!c->dirty);evas_object_smart_callback_call(c->restore_draft,"clicked",NULL);CHECK(c->draft_popup);phase=71;
   } else if (phase==71 && idle() && c->draft_list && elm_list_items_get(c->draft_list)) {
      Elm_Object_Item *item=elm_list_first_item_get(c->draft_list);
      while (item && strcmp(elm_object_item_data_get(item),draft)) item=elm_list_item_next(item);
      CHECK(item);elm_list_item_selected_set(item,1);CHECK(c->draft_busy);phase=8;
   } else if (phase==8 && idle()) {
      CHECK(strstr(c->signature.html,"Professional") && c->signature.count==2 && !c->dirty);CHECK(!strcmp(c->draft_id,draft));
      elm_check_state_set(c->signature_include,0);evas_object_smart_callback_call(c->signature_include,"changed",NULL);
      elm_check_state_set(c->signature_include,1);evas_object_smart_callback_call(c->signature_include,"changed",NULL);CHECK(!c->signature_busy && !c->signature_timer && strstr(c->signature.html,"Professional"));
      input(c->body,"More edits retained");phase=9;
   } else if (phase==9 && idle()) {
      evas_object_smart_callback_call(c->signature_settings,"clicked",NULL);CHECK(c->signature_dialog && c->signature_clear);
      hold();evas_object_smart_callback_call(c->signature_clear,"clicked",NULL);CHECK(c->signature_busy);
      eflmail_compose_request_close(c);CHECK(c->signature_close_pending && c);phase=10;
   } else if (phase==10 && atomic_load(&entered)) {
      CHECK(c && c->signature_busy && c->signature_close_pending);release();phase=11;
   } else if (phase==11 && !c) {
      finished=1;evas_object_del(parent);elm_exit();return ECORE_CALLBACK_CANCEL;
   }
   return ECORE_CALLBACK_RENEW;
}
int main(int argc,char **argv)
{
   main_thread=pthread_self();elm_init(argc,argv);directory=g_dir_make_tmp("eflmail-signature-ui-XXXXXX",NULL);CHECK(directory);html_file=g_build_filename(directory,"signature.html",NULL);
   const char *encoded[]={"iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mP8/x8AAwMCAO+jRZkAAAAASUVORK5CYII=","R0lGODlhAQABAIAAAAAAAP///ywAAAAAAQABAAACAUwAOw=="};
   const char *files[]={"logo.png","mark.gif"};
   for (unsigned i=0;i<2;i++) { unsigned char *data=NULL;size_t n=0;CHECK(!eflmail_base64_decode(encoded[i],strlen(encoded[i]),&data,&n));char *file=g_build_filename(directory,files[i],NULL);CHECK(g_file_set_contents(file,(const char *)data,n,NULL));free(data);free(file); }
   CHECK(g_file_set_contents(html_file,"<table><tr><td>Professional</td><td><img width='174' height='65' src='logo.png'><img width='88' height='88' src='mark.gif'><a href='https://example.invalid'>Link</a></td></tr></table>",-1,NULL));
   char *path=g_build_filename(directory,"accounts.sqlite",NULL);Eflmail_Store *store=NULL;CHECK(!eflmail_store_open(path,&store));CHECK(!eflmail_store_google_account(store,"me@example.invalid","synthetic",account));eflmail_store_close(store);free(path);
   atomic_store(&fixture_io,0);parent=elm_win_util_standard_add("signature-test","Signature");evas_object_show(parent);ecore_timer_add(.01,step,NULL);elm_run();
   while (eflmail_signature_work_active() || eflmail_drafts_active()) ecore_main_loop_iterate_may_block(1);
   CHECK(finished);elm_shutdown();GDir *dir=g_dir_open(directory,0,NULL);const char *name;while ((name=g_dir_read_name(dir))) { path=g_build_filename(directory,name,NULL);unlink(path);free(path); }g_dir_close(dir);rmdir(directory);free(directory);free(html_file);return 0;
}
