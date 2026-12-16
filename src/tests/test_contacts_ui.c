#define _GNU_SOURCE
#include "../ui.c"
#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
static const char *directory,*mode;
static char account_a[33],account_b[33],profile_account[33];
static int phase,finished,ticks,paused,listener;
static unsigned rendered_frames,required_frame;
static pthread_mutex_t gate=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t ready=PTHREAD_COND_INITIALIZER;
static atomic_int entered;
static pthread_t main_thread;
static Eflmail_Compose *profile_editor;
static char *saved_to,*saved_cc,*clicked_email;
static char long_name[500];
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"Contacts UI %s phase %d line %d: %s\n",mode,phase,__LINE__,#x);abort(); } } while (0)
Eflmail_ContactBookStatus __real_eflmail_contact_book_open(const char *,const char *,Eflmail_Contact_Book **);
Eflmail_ContactBookStatus __wrap_eflmail_contact_book_open(const char *dir,const char *book,Eflmail_Contact_Book **out)
{
   CHECK(!pthread_equal(pthread_self(),main_thread));
   pthread_mutex_lock(&gate);atomic_store(&entered,1);
   while (paused) pthread_cond_wait(&ready,&gate);
   pthread_mutex_unlock(&gate);return __real_eflmail_contact_book_open(dir,book,out);
}
static void release_read(void)
{ pthread_mutex_lock(&gate);paused=0;pthread_cond_broadcast(&ready);pthread_mutex_unlock(&gate); }
static void input(Evas_Object *entry,const char *value)
{ char *safe=elm_entry_utf8_to_markup(value);elm_entry_entry_set(entry,"");elm_entry_entry_insert(entry,safe);free(safe);elm_entry_cursor_end_set(entry); }
static int is_text(Evas_Object *entry,const char *expected)
{ char *value=elm_entry_markup_to_utf8(elm_entry_entry_get(entry));int same=!strcmp(value,expected);free(value);return same; }
static void account(const char *id,const char *email)
{
   reset_account_view();eflmail_account_init(&app.account);app.account_ready=1;app.mode=UI_ACCOUNT;
   memcpy(app.storage_id,id,33);app.account.name=strdup(email);app.account.username=strdup(email);
   app.account.imap_host=strdup("127.0.0.1");app.account.imap_port=143;
   app.account.smtp_host=strdup("127.0.0.1");app.account.smtp_tls=0;app.account.password=strdup("synthetic");
   struct sockaddr_in bound={0};socklen_t n=sizeof bound;CHECK(!getsockname(listener,(struct sockaddr *)&bound,&n));app.account.smtp_port=ntohs(bound.sin_port);
}
static int manager_ready(void)
{
   int w=0,h=0;if (app.contacts) evas_object_geometry_get(app.contacts->name,NULL,NULL,&w,&h);
   return app.contacts && w>0 && h>0 && !app.contacts->busy && !app.contacts->reading && !eflmail_contact_work_busy(app.contacts->worker);
}
static void select_manager_email(const char *email)
{
   Eflmail_Contacts_UI *u=app.contacts;Elm_Object_Item *item=elm_list_first_item_get(u->list);
   for (size_t i=0;i<u->count;i++,item=elm_list_item_next(item)) if (!strcmp(u->rows[i].email,email)) { elm_list_item_selected_set(item,EINA_TRUE);return; }
   CHECK(0 && "contact absent");
}
static void rendered(void *data,Evas *canvas,void *event)
{ (void)data;(void)canvas;(void)event;rendered_frames++; }
static void click_visible(Evas_Object *widget,Evas_Object *viewport)
{
   int x=0,y=0,w=0,h=0;evas_object_geometry_get(widget,&x,&y,&w,&h);CHECK(w>0 && h>0);
   if (viewport) {
      int vx=0,vy=0,vw=0,vh=0;evas_object_geometry_get(viewport,&vx,&vy,&vw,&vh);
      int right=x+w<vx+vw ? x+w : vx+vw,bottom=y+h<vy+vh ? y+h : vy+vh;
      if (x<vx) x=vx;
      if (y<vy) y=vy;
      w=right-x;h=bottom-y;CHECK(w>0 && h>0);
   }
   Evas *canvas=evas_object_evas_get(widget);
   evas_event_feed_mouse_in(canvas,0,NULL);
   evas_event_feed_mouse_move(canvas,x+w/2,y+h/2,0,NULL);
   evas_event_feed_mouse_down(canvas,1,EVAS_BUTTON_NONE,0,NULL);evas_event_feed_mouse_up(canvas,1,EVAS_BUTTON_NONE,0,NULL);
}
static void click(Evas_Object *widget) { click_visible(widget,NULL); }
static void select_completion_email(const char *email,int keyboard)
{
   Eflmail_Contact_Completion *u=app.compose->completion;Elm_Object_Item *item=elm_list_first_item_get(u->list);
   for (size_t i=0;i<u->count;i++,item=elm_list_item_next(item)) if (!strcmp(u->rows[i].email,email)) {
      elm_list_item_selected_set(item,EINA_TRUE);
      if (keyboard) evas_object_smart_callback_call(u->list,"activated",item);
      else evas_object_smart_callback_call(u->use,"clicked",NULL);
      return;
   }
   CHECK(0 && "suggestion absent");
}
static void focus_query(Evas_Object *entry,const char *value)
{ input(entry,value);elm_object_focus_set(entry,EINA_TRUE); }
static void profile_closed(void *data) { (void)data;profile_editor=NULL; }
static Eina_Bool exercise(void *data)
{
   (void)data;CHECK(++ticks<1900);Eflmail_Contacts_UI *u=app.contacts;Eflmail_Compose *c=app.compose;
   if (!strcmp(mode,"restart")) {
      if (!phase) { account(account_a,"first@example.invalid");on_contacts_clicked(&app,NULL,NULL);phase=100; }
      else if (phase==100 && manager_ready()) { CHECK(u->count==2);eflmail_contacts_ui_request_close(u);account(account_b,"second@example.invalid");on_contacts_clicked(&app,NULL,NULL);phase=101; }
      else if (phase==101 && manager_ready()) { CHECK(u->count==1 && !strcmp(u->rows[0].email,"close@example.invalid"));elm_check_state_set(u->shared,1);evas_object_smart_callback_call(u->shared,"changed",NULL);phase=102; }
      else if (phase==102 && manager_ready()) { CHECK(u->count==1 && !strcmp(u->rows[0].email,"shared@example.invalid"));finished=1;main_close_requested(&app,NULL,NULL);return ECORE_CALLBACK_CANCEL; }
      return ECORE_CALLBACK_RENEW;
   }
   if (!phase) {
      Eflmail_Account profile;eflmail_account_init(&profile);profile.name=strdup("Synthetic profile");profile.username=strdup("profile-user");profile.imap_host=strdup("127.0.0.1");profile.smtp_host=strdup("127.0.0.1");
      profile_editor=eflmail_compose_open(app.win,&profile,profile_closed,NULL);eflmail_account_free(&profile);
      Eflmail_Stored_Account metadata={.provider=EFLMAIL_PROVIDER_IMAP,.label="Synthetic profile",.username="profile-user",.imap_host="127.0.0.1",.imap_port=993,.imap_tls=1,.smtp_host="127.0.0.1",.smtp_port=465,.smtp_tls=1};
      char *key=g_compute_checksum_for_string(G_CHECKSUM_SHA256,"synthetic-contact-profile",-1);
      CHECK(!eflmail_compose_profile_drafts_set(profile_editor,directory,key,&metadata));free(key);
      CHECK(!eflmail_compose_contacts_set(profile_editor,directory,NULL));CHECK(profile_editor->draft_busy);phase=1;
   } else if (phase==1 && profile_editor->completion && !profile_editor->draft_busy) {
      memcpy(profile_account,profile_editor->draft_account,33);CHECK(strlen(profile_account)==32);
      char database[512];snprintf(database,sizeof database,"%s/accounts.sqlite",directory);Eflmail_Store *s=NULL;CHECK(!eflmail_store_open(database,&s));
      Eflmail_Draft_Page page={0};CHECK(!eflmail_draft_list(s,profile_account,NULL,&page) && !page.count);eflmail_store_close(s);
      eflmail_compose_request_close(profile_editor);CHECK(!profile_editor);account(account_a,"first@example.invalid");on_contacts_clicked(&app,NULL,NULL);phase=2;
   } else if (phase==2 && manager_ready()) {
      CHECK(!u->count);input(u->name,"Alex & <Work>");input(u->email,"first-contact@example.invalid");
      phase=201;
   } else if (phase==201 && u->dirty) {
      CHECK(u->dirty && elm_object_disabled_get(u->shared));
      elm_check_state_set(u->shared,1);evas_object_smart_callback_call(u->shared,"changed",NULL);CHECK(!u->shared_mode && !elm_check_state_get(u->shared));
      evas_object_smart_callback_call(u->save,"clicked",NULL);CHECK(u->busy);input(u->name,long_name);phase=3;
   } else if (phase==3 && manager_ready()) {
      CHECK(u->dirty && is_text(u->name,long_name));evas_object_smart_callback_call(u->save,"clicked",NULL);phase=4;
   } else if (phase==4 && manager_ready()) {
      CHECK(!u->dirty && u->count==1);evas_object_smart_callback_call(u->new_contact,"clicked",NULL);
      input(u->name,long_name);input(u->email,"second-contact@example.invalid");evas_object_smart_callback_call(u->save,"clicked",NULL);phase=5;
   } else if (phase==5 && manager_ready()) {
      CHECK(u->count==2);evas_object_smart_callback_call(u->new_contact,"clicked",NULL);input(u->name,"Invalid retained");input(u->email,"not an email");
      main_close_requested(&app,NULL,NULL);CHECK(app.win && app.contacts==u && u->dirty && !u->busy && !app.close_after_contacts && is_text(u->email,"not an email"));
      evas_object_smart_callback_call(u->cancel,"clicked",NULL);eflmail_contacts_ui_request_close(u);CHECK(!app.contacts);on_contacts_clicked(&app,NULL,NULL);phase=6;
   } else if (phase==6 && manager_ready()) {
      CHECK(u->count==2);evas_object_smart_callback_call(u->new_contact,"clicked",NULL);input(u->name,"Delete me");input(u->email,"delete@example.invalid");evas_object_smart_callback_call(u->save,"clicked",NULL);phase=7;
   } else if (phase==7 && manager_ready()) { CHECK(u->count==3);select_manager_email("delete@example.invalid");phase=8;
   } else if (phase==8 && manager_ready()) {
      CHECK(!strcmp(u->baseline.email,"delete@example.invalid"));
      evas_object_smart_callback_call(u->remove,"clicked",NULL);CHECK(u->confirm_delete && !u->busy && u->count==3);
      evas_object_smart_callback_call(u->cancel,"clicked",NULL);CHECK(!u->confirm_delete && u->count==3);
      evas_object_smart_callback_call(u->remove,"clicked",NULL);evas_object_smart_callback_call(u->remove,"clicked",NULL);phase=9;
   } else if (phase==9 && manager_ready()) {
      CHECK(u->count==2);elm_check_state_set(u->shared,1);evas_object_smart_callback_call(u->shared,"changed",NULL);phase=10;
   } else if (phase==10 && manager_ready()) {
      CHECK(!u->count);input(u->name,"Alex Shared");input(u->email,"shared@example.invalid");evas_object_smart_callback_call(u->save,"clicked",NULL);phase=11;
   } else if (phase==11 && manager_ready()) {
      CHECK(u->count==1);eflmail_contacts_ui_request_close(u);account(account_b,"second@example.invalid");on_contacts_clicked(&app,NULL,NULL);phase=12;
   } else if (phase==12 && manager_ready()) {
      CHECK(!u->count);elm_check_state_set(u->shared,1);evas_object_smart_callback_call(u->shared,"changed",NULL);phase=13;
   } else if (phase==13 && manager_ready()) {
      CHECK(u->count==1 && !strcmp(u->rows[0].email,"shared@example.invalid"));eflmail_contacts_ui_request_close(u);account(account_a,"first@example.invalid");
      on_compose_clicked(&app,NULL,NULL);c=app.compose;CHECK(c && c->completion && !strcmp(c->draft_account,account_a));phase=130;
   } else if (phase==130) {
      int w=0,h=0;evas_object_geometry_get(c->to,NULL,NULL,&w,&h);if (w>0 && h>0) {
         elm_object_focus_set(c->to,EINA_TRUE);
         Evas *canvas=evas_object_evas_get(c->to);evas_event_callback_add(canvas,EVAS_CALLBACK_RENDER_POST,rendered,NULL);
         evas_event_feed_key_down(canvas,"a","a","A",NULL,0,NULL);evas_event_feed_key_up(canvas,"a","a","A",NULL,0,NULL);
         evas_event_feed_key_down(canvas,"l","l","l",NULL,0,NULL);evas_event_feed_key_up(canvas,"l","l","l",NULL,0,NULL);
         phase=14;
      }
   } else if (phase==14 && c->completion->count==2) {
      required_frame=rendered_frames+1;phase=140;
   } else if (phase==140 && rendered_frames>=required_frame) {
      int w=0,h=0,iw=0,ih=0;evas_object_geometry_get(c->completion->list,NULL,NULL,&w,&h);
      Evas_Object *row=elm_list_item_object_get(elm_list_first_item_get(c->completion->list));evas_object_geometry_get(row,NULL,NULL,&iw,&ih);
      /* A render already queued before the worker reply may complete first.
       * Wait for the newly packed suggestions to receive native geometry. The
       * fixture's existing deadline still detects a permanently missing list. */
      if (w<=0 || h<=0 || iw<=0 || ih<=0) {
         required_frame=rendered_frames+1;
         evas_damage_rectangle_add(evas_object_evas_get(c->to),0,0,1,1);
         return ECORE_CALLBACK_RENEW;
      }
      fprintf(stderr,"Suggestion geometry list=%dx%d first-row=%dx%d visible=%d\n",w,h,iw,ih,evas_object_visible_get(row));
      CHECK(w>0 && h>=2*ih && h<=168 && iw>0 && ih>0 && evas_object_visible_get(row));
      int window_width=0;evas_object_geometry_get(c->win,NULL,NULL,&window_width,NULL);CHECK(window_width<=1280 && w<=window_width);
      CHECK(is_text(c->to,"Al") && !c->smtp);
      /* Click the bottom visible row: it is the one a horizontal-scrollbar
       * overlay used to cover, and completion order is not guaranteed. */
      Elm_Object_Item *item=elm_list_first_item_get(c->completion->list),*bottom=item;
      int bottom_y=0;
      for (size_t i=0;i<c->completion->count;i++,item=elm_list_item_next(item)) {
         Evas_Object *row=elm_list_item_object_get(item);int y=0;evas_object_geometry_get(row,NULL,&y,NULL,NULL);
         if (y>=bottom_y) { bottom_y=y;bottom=item;free(clicked_email);clicked_email=strdup(c->completion->rows[i].email); }
      }
      CHECK(clicked_email);click_visible(elm_list_item_object_get(bottom),c->completion->list);
      phase=141;
   } else if (phase==141 && c->completion->selected>=0) {
      CHECK(is_text(c->to,"Al") && !elm_object_disabled_get(c->completion->use));click(c->completion->use);
      phase=142;
   } else if (phase==142 && !is_text(c->to,"Al")) {
      saved_to=elm_entry_markup_to_utf8(elm_entry_entry_get(c->to));CHECK(strstr(saved_to,clicked_email));CHECK(is_text(c->cc,"") && is_text(c->bcc,""));
      focus_query(c->cc,"other@example.invalid, Al, end@example.invalid");elm_entry_cursor_pos_set(c->cc,(int)strlen("other@example.invalid, Al"));evas_object_smart_callback_call(c->cc,"cursor,changed",NULL);phase=15;
   } else if (phase==15 && c->completion->count==2) {
      select_completion_email("second-contact@example.invalid",1);saved_cc=elm_entry_markup_to_utf8(elm_entry_entry_get(c->cc));
      CHECK(strstr(saved_cc,"other@example.invalid") && strstr(saved_cc,"second-contact@example.invalid") && strstr(saved_cc,"end@example.invalid") && is_text(c->to,saved_to));
      elm_check_state_set(c->completion->shared,1);evas_object_smart_callback_call(c->completion->shared,"changed",NULL);focus_query(c->bcc,"Al");phase=16;
   } else if (phase==16 && c->completion->count==1) {
      CHECK(c->completion->active==c->bcc);select_completion_email("shared@example.invalid",0);
      CHECK(is_text(c->to,saved_to) && is_text(c->cc,saved_cc) && !c->smtp);
      char *bcc=elm_entry_markup_to_utf8(elm_entry_entry_get(c->bcc));Eflmail_Recipients recipients={0};char *error=NULL;
      CHECK(!eflmail_recipients_parse("first@example.invalid",saved_to,saved_cc,bcc,&recipients,&error));CHECK(recipients.bcc.count==1 && !strstr(saved_to,"shared@example.invalid") && !strstr(saved_cc,"shared@example.invalid"));
      eflmail_recipients_clear(&recipients);free(bcc);free(error);
      c->result=-2;eflmail_compose_send_allowed(c,1);CHECK(!c->completion->enabled && elm_object_disabled_get(c->completion->shared));
      char old_book[33];memcpy(old_book,c->completion->book_id,33);elm_check_state_set(c->completion->shared,0);evas_object_smart_callback_call(c->completion->shared,"changed",NULL);CHECK(!strcmp(old_book,c->completion->book_id));
      c->result=0;eflmail_compose_send_allowed(c,1);elm_check_state_set(c->completion->shared,0);evas_object_smart_callback_call(c->completion->shared,"changed",NULL);
      paused=1;atomic_store(&entered,0);focus_query(c->to,"Al");phase=17;
   } else if (phase==17 && atomic_load(&entered)) {
      elm_check_state_set(c->completion->shared,1);evas_object_smart_callback_call(c->completion->shared,"changed",NULL);focus_query(c->bcc,"Al");release_read();phase=18;
   } else if (phase==18 && c->completion->count==1) {
      CHECK(c->completion->shared_mode && c->completion->active==c->bcc && !strcmp(c->completion->rows[0].email,"shared@example.invalid"));
      select_completion_email("shared@example.invalid",1);CHECK(is_text(c->cc,saved_cc) && is_text(c->to,"Al") && !c->smtp);
      account(account_b,"second@example.invalid");CHECK(app.compose==c && !strcmp(c->draft_account,account_a) && !strcmp(c->completion->account_id,account_a));
      on_contacts_clicked(&app,NULL,NULL);phase=19;
   } else if (phase==19 && manager_ready()) {
      CHECK(!strcmp(u->account_id,account_b) && !u->shared_mode && !u->count);
      input(u->name,"Close saved");input(u->email,"close@example.invalid");paused=1;atomic_store(&entered,0);
      finished=1;main_close_requested(&app,NULL,NULL);CHECK(app.contacts && app.compose && app.close_after_contacts);phase=20;
   } else if (phase==20 && atomic_load(&entered)) {
      CHECK(app.contacts && app.contacts->busy && app.compose && app.win);release_read();phase=21;
   }
   return ECORE_CALLBACK_RENEW;
}
int main(int argc,char **argv)
{
   strcpy(long_name,"Alex & <Work> updated ");memset(long_name+strlen(long_name),'x',400);
   CHECK(argc==3);directory=argv[1];mode=argv[2];main_thread=pthread_self();
   char database[512];snprintf(database,sizeof database,"%s/accounts.sqlite",directory);Eflmail_Store *s=NULL;CHECK(!eflmail_store_open(database,&s));
   CHECK(!eflmail_store_google_account(s,"first@example.invalid","synthetic-a",account_a));CHECK(!eflmail_store_google_account(s,"second@example.invalid","synthetic-b",account_b));eflmail_store_close(s);
   listener=socket(AF_INET,SOCK_STREAM,0);CHECK(listener>=0);struct sockaddr_in bound={.sin_family=AF_INET,.sin_addr.s_addr=htonl(INADDR_LOOPBACK)};
   CHECK(!bind(listener,(struct sockaddr *)&bound,sizeof bound) && !listen(listener,1));
   setenv("EFLMAIL_CONTACTS","1",1);setenv("EFLMAIL_RESTORE_ACCOUNTS","0",1);app.history_directory=directory;
   elm_init(1,argv);ecore_timer_add(.01,exercise,NULL);char *args[]={argv[0],"--demo",NULL};int rc=eflmail_ui_run(2,args);
   CHECK(finished && !app.contacts && !app.compose && !eflmail_contact_work_active());elm_shutdown();close(listener);free(saved_to);free(saved_cc);free(clicked_email);return rc;
}
