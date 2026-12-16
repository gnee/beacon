#define EFLMAIL_TESTING
#include "../ui.c"
#include <assert.h>
#include <sys/stat.h>
#include "../secrets.h"
#include <pthread.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
static const char *directory,*scenario;static char ids[3][33];
static int phase,ticks,finished,layout_render_pending,layout_rendered,settings_checked,keyboard_focus_requested;
static double settings_shown_at;
static Eflmail_Calendar_Ui *shared_calendar;
static Eflmail_Content *layout_content;static unsigned layout_uid;
static void layout_render_done(void *data,Evas *canvas,void *event)
{ (void)data;(void)canvas;(void)event;layout_rendered=1; }
static int network_imap=993,network_smtp=465;static Eflmail_Connection *original_connections[3];
static int network_mode(void) { return strcmp(scenario,"first") && strcmp(scenario,"restart"); }
static Eflmail_App *account_view(unsigned i) { return multi_find(ids[i]); }
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"Multi UI %s phase%d line%d: %s\n",scenario,phase,__LINE__,#x);abort(); } } while (0)
static void seed_box(Eflmail_Store *store,const char *id,unsigned i)
{
   Eflmail_Mailbox_State box={0};CHECK(!eflmail_store_mailbox_observe(store,id,"INBOX",100+i,&box));
   char subject[64],body[1024];snprintf(subject,sizeof subject,"Cached account %u",i);
   int n=snprintf(body,sizeof body,"Subject: %s\r\nContent-Type: multipart/mixed; boundary=account\r\n\r\n"
      "--account\r\nContent-Type: text/plain\r\n\r\nPrivate cached body %u\r\n"
      "--account\r\nContent-Type: application/octet-stream\r\nContent-Disposition: attachment; filename=account-%u.bin\r\n\r\n"
      "Private attachment %u\r\n--account--\r\n",subject,i,i,i);
   CHECK(n>0 && (size_t)n<sizeof body);
   Eflmail_Stored_Message row={.uid=901,.flags=0,.size=(size_t)n,.subject=subject,.sender="fixture@example.invalid",.date=""};
   CHECK(!eflmail_store_batch_begin(store,&box.scope,NULL));CHECK(!eflmail_store_batch_put(store,&row,NULL));CHECK(!eflmail_store_batch_commit(store,901,"",1));
   CHECK(!eflmail_store_body_put(store,&box.scope,901,body,(size_t)n,NULL));
}
static void seed(void)
{
   char path[512],profile[512];snprintf(path,sizeof path,"%s/accounts.sqlite",directory);snprintf(profile,sizeof profile,"%s/generic.conf",directory);
   Eflmail_Store *store=NULL;CHECK(!eflmail_store_open(path,&store));
   CHECK(!eflmail_store_google_account(store,"alpha@example.invalid","alpha",ids[0]));
   CHECK(!eflmail_store_google_account(store,"beta@example.invalid","beta",ids[1]));
   Eflmail_Stored_Account account={.provider=EFLMAIL_PROVIDER_IMAP,.label="Generic TLS fixture",.username="generic@example.invalid",
      .imap_host="localhost",.imap_port=network_imap,.imap_tls=1,.smtp_host="localhost",.smtp_port=network_smtp,.smtp_tls=1};
   char *key=g_compute_checksum_for_string(G_CHECKSUM_SHA256,profile,-1);CHECK(!eflmail_store_imap_account(store,key,&account,ids[2]));free(key);
   CHECK(!eflmail_store_account_profile(store,ids[2],profile,NULL));
   for (unsigned i=0;i<3;i++) {
      seed_box(store,ids[i],i);const char *names[]={"INBOX","Messages envoy&AOk-s <notes>"};
      CHECK(!eflmail_store_folder_directory_set(store,ids[i],names,2,NULL));
   }
   if (network_mode()) {
      /* Google accounts have no override; the generic seed completes registration. */
      CHECK(!eflmail_store_account_choose(store,ids[2],1,NULL));
      CHECK(!eflmail_store_account_choose(store,ids[1],-1,NULL));
      FILE *file=fopen(profile,"w");CHECK(file);
      fprintf(file,"name=Generic TLS fixture\nusername=%s\npassword=generic-secret\nimap_host=localhost\nimap_port=%d\nimap_tls=true\nsmtp_host=localhost\nsmtp_port=%d\nsmtp_tls=true\n",!strcmp(scenario,"changed-profile") ? "changed@example.invalid" : "generic@example.invalid",network_imap,network_smtp);
      CHECK(!fclose(file) && !chmod(profile,0600));
   } else {
      for (unsigned i=0;i<3;i++) CHECK(!eflmail_store_account_choose(store,ids[i],0,NULL));
      if (!strcmp(scenario,"first")) CHECK(!eflmail_store_account_choose(store,ids[1],0,NULL));
   }
   CHECK(!eflmail_store_close(store));
}
static void choose_layout(Eflmail_Layout mode)
{
   const Eina_List *items=elm_hoversel_items_get(layout_selector);CHECK(eina_list_count(items)==2);
   const Eina_List *node;Elm_Object_Item *item;
   EINA_LIST_FOREACH(items,node,item) if ((Eflmail_Layout)(intptr_t)elm_object_item_data_get(item)==mode) {
      CHECK(strstr(elm_object_item_text_get(item),mode==EFLMAIL_LAYOUT_COLUMNS ? "Three columns" : "List above reader"));
      layout_chosen(elm_object_item_data_get(item),layout_selector,NULL);return;
   }
   CHECK(0);
}
static int layout_geometry(Eflmail_App *a,Eflmail_Layout mode)
{
   int hx,hy,hw,hh,rx,ry,rw,rh;evas_object_geometry_get(a->history_box,&hx,&hy,&hw,&hh);evas_object_geometry_get(a->reader_box,&rx,&ry,&rw,&rh);
   if ((phase==10 || phase==11) && ticks%200==0) fprintf(stderr,"Layout mode%d horizontal%d history%d,%d %dx%d reader%d,%d %dx%d ratio%.3f parts%p/%p\n",layout_mode,elm_panes_horizontal_get(a->message_panes),hx,hy,hw,hh,rx,ry,rw,rh,elm_panes_content_left_size_get(a->message_panes),elm_object_part_content_get(a->message_panes,"left"),elm_object_part_content_get(a->message_panes,"right"));
   if (hw<80 || hh<80 || rw<80 || rh<80) return 0;
   return mode==EFLMAIL_LAYOUT_COLUMNS ? hx+hw<=rx && abs(hy-ry)<=1 : hy+hh<=ry && abs(hx-rx)<=1;
}
static void snapshot_to(const char *path)
{
   if (!path) return;
   Display *display=XOpenDisplay(NULL);CHECK(display);Window win=elm_win_xwindow_get(app.win);
   XWindowAttributes attr;CHECK(XGetWindowAttributes(display,win,&attr));
   XImage *image=XGetImage(display,win,0,0,(unsigned)attr.width,(unsigned)attr.height,AllPlanes,ZPixmap);CHECK(image);
   FILE *file=fopen(path,"wb");CHECK(file);fprintf(file,"P6\n%d %d\n255\n",attr.width,attr.height);
   for (int y=0;y<attr.height;y++) for (int x=0;x<attr.width;x++) {
      unsigned long pixel=XGetPixel(image,x,y);unsigned char rgb[]={(pixel>>16)&255,(pixel>>8)&255,pixel&255};CHECK(fwrite(rgb,1,3,file)==3);
   }
   CHECK(!fclose(file));XDestroyImage(image);XCloseDisplay(display);
}
static void snapshot(void) { snapshot_to(getenv("EFLMAIL_MULTI_SCREENSHOT")); }
static int ready(Eflmail_App *a)
{
   return a && a->account_node && a->offline_mode && !a->offline_opening && !eflmail_offline_busy(a->body_cache) &&
      a->live_count==2 && a->message_count==1 && a->history_state.scope.generation;
}
static void select_view(unsigned i)
{
   Eflmail_App *a=account_view(i);CHECK(a && a->account_node);
   Evas_Object *row=elm_object_item_track(a->account_node);int width=0,height=0;
   if (row) evas_object_geometry_get(row,NULL,NULL,&width,&height);
   CHECK(width>0 && height>0);elm_object_item_untrack(a->account_node);elm_genlist_item_selected_set(a->account_node,EINA_TRUE);
}
static int online_ready(Eflmail_App *a)
{
   return a && a->conn && !a->offline_mode && a->history_state.headers_complete && a->message_count && !a->cache_directory_pending &&
      !eflmail_history_busy(a->history) && strstr(a->connection_status,"IDLE");
}
static void input(Evas_Object *entry,const char *text)
{ char *safe=elm_entry_utf8_to_markup(text);elm_entry_entry_set(entry,safe);free(safe); }
static Eina_Bool exercise_network(void *data)
{
   (void)data;
   if (++ticks>=1800) for (unsigned i=0;i<3;i++) {
      Eflmail_App *v=account_view(i);if (v) fprintf(stderr,"View%u online=%d complete=%d messages=%d history-busy=%d status=%s error=%s\n",i,!v->offline_mode,v->history_state.headers_complete,v->message_count,eflmail_history_busy(v->history),v->connection_status,v->connection_error);
   }
   CHECK(ticks<1800);
   Eflmail_App *a=account_view(0),*b=account_view(1),*generic=account_view(2);
   int failed=!strcmp(scenario,"missing-grant") ? 1 : !strcmp(scenario,"changed-profile") ? 2 : -1;
   if (!phase && multi.count==3 && !multi.loading && online_ready(a) && (strcmp(scenario,"reconnect") || a->successful_logins>=2) &&
       (failed==1 ? ready(b) && *b->connection_error : online_ready(b)) &&
       (failed==2 ? ready(generic) && *generic->connection_error : online_ready(generic))) {
      for (unsigned i=0;i<3;i++) {
         Eflmail_App *v=account_view(i);original_connections[i]=v->conn;
         CHECK(multi_online(v)==((int)i!=failed));
         Evas_Object *dot=multi_row_icon(&(Account_Row){.owner=v,.folder=-1},multi.tree,"elm.swallow.icon");
         CHECK(dot && strstr(elm_object_text_get(elm_object_content_get(dot)),(int)i==failed ? "#e15b64" : "#38b65c"));evas_object_del(dot);
      }
      CHECK(a->conn!=b->conn && a->conn!=generic->conn && (!b->conn || b->conn!=generic->conn));
      if (failed>=0) { select_view((unsigned)failed);phase=20; }
      else { select_view(0);phase=1; }
   } else if (phase==20 && focused_app==account_view((unsigned)failed) && app.content) {
      CHECK(strstr(app.content->text,failed==1 ? "Private cached body 1" : "Private cached body 2"));
      CHECK(a->conn==original_connections[0] && (failed==1 ? generic->conn==original_connections[2] : b->conn==original_connections[1]));
      finished=1;main_close_requested(current_app,NULL,NULL);return ECORE_CALLBACK_CANCEL;
   } else if (phase==1 && focused_app==a && a->content && !a->requested_uid) {
      CHECK(strstr(a->content->text,"Network body alpha"));
      on_reply_clicked((void *)(intptr_t)EFLMAIL_REPLY,NULL,NULL);phase=2;
   } else if (phase==2 && a->compose && !a->compose->draft_busy) {
      CHECK(!strcmp(a->compose->draft_account,ids[0]) && !strcmp(a->compose->account.username,"alpha@example.invalid"));
      CHECK(a->compose->in_reply_to && strstr(a->compose->in_reply_to,"alpha"));
      select_view(2);on_compose_clicked(generic,NULL,NULL);CHECK(generic->compose && !generic->compose->google_enabled);
      input(generic->compose->to,"sink@example.invalid");input(generic->compose->subject,"Explicit generic TLS sink");input(generic->compose->body,"Generic account owns this send");
      select_view(1);phase=3;
   } else if (phase==3 && generic->compose && !generic->compose->draft_busy && b->content) {
      CHECK(focused_app==b && strstr(b->content->text,"Network body beta"));
      CHECK(!strcmp(generic->compose->draft_account,ids[2]) && !strcmp(generic->compose->account.username,"generic@example.invalid"));
      for (unsigned i=0;i<3;i++) CHECK(account_view(i)->conn==original_connections[i]);
      CHECK(a->compose->send_allowed);evas_object_smart_callback_call(generic->compose->send,"clicked",NULL);phase=4;
   } else if (phase==4 && generic->compose && !generic->compose->draft_busy && generic->compose->result==2) {
      CHECK(focused_app==b && !strcmp(a->compose->draft_account,ids[0]));
      Evas_Object *toggle=multi_row_icon(&(Account_Row){.owner=generic,.folder=-1},multi.tree,"elm.swallow.icon");
      CHECK(toggle && !strcmp(elm_object_widget_type_get(toggle),"Elm_Button"));
      evas_object_smart_callback_call(toggle,"clicked",NULL);evas_object_del(toggle);CHECK(!generic->conn && a->conn==original_connections[0] && b->conn==original_connections[1]);CHECK(!multi_online(generic) && multi_online(a) && multi_online(b));phase=5;
   } else if (phase==5 && b->history_state.headers_complete && b->message_count==2 && ready(generic)) {
      CHECK(a->compose && a->compose->send_allowed && !strcmp(a->compose->draft_account,ids[0]));
      CHECK(strstr(b->live_messages[1].subject,"beta") && focused_app==b);
      Evas_Object *toggle=multi_row_icon(&(Account_Row){.owner=generic,.folder=-1},multi.tree,"elm.swallow.icon");
      evas_object_smart_callback_call(toggle,"clicked",NULL);evas_object_del(toggle);phase=6;
   } else if (phase==6 && online_ready(generic)) {
      CHECK(generic->successful_logins==2 && a->conn==original_connections[0] && b->conn==original_connections[1]);
      CHECK(focused_app==b && a->compose->send_allowed);
      finished=1;main_close_requested(b,NULL,NULL);return ECORE_CALLBACK_CANCEL;
   }
   return ECORE_CALLBACK_RENEW;
}
static void *seed_secrets(void *data)
{
   (void)data;
   for (unsigned i=0;i<2;i++) {
      if (i==1 && !strcmp(scenario,"missing-grant")) continue;
      Eflmail_Secret secret={.email=i ? "beta@example.invalid" : "alpha@example.invalid",.subject=i ? "beta" : "alpha",
         .client_id="multi-fixture",.refresh_token=i ? "refresh-beta" : "refresh-alpha"};
      char *error=NULL;CHECK(!eflmail_secret_put(ids[i],&secret,NULL,&error) && !error);
   }
   return NULL;
}
static Eina_Bool exercise(void *data)
{
   (void)data;CHECK(++ticks<1400);
   Eflmail_App *a=account_view(0),*b=account_view(1),*generic=account_view(2);
   if (!phase && multi.count==3 && !multi.loading && ready(a) && ready(b) && ready(generic) && focused_app->content && !eflmail_ui_preferences_busy(layout_preferences)) {
      if (!layout_render_pending) {
         Evas *canvas=evas_object_evas_get(app.win);evas_event_callback_add(canvas,EVAS_CALLBACK_RENDER_POST,layout_render_done,NULL);
         layout_render_pending=1;evas_damage_rectangle_add(canvas,0,0,1,1);return ECORE_CALLBACK_RENEW;
      }
      if (!layout_rendered) return ECORE_CALLBACK_RENEW;
      CHECK(!a->conn && !b->conn && !generic->conn && !eflmail_google_active());
      if (!settings_checked) {
         /* The minimal fixture WM deliberately does not assign input focus.
          * Give this private client focus and let EFL receive its FocusIn. */
         if (!keyboard_focus_requested) {
            Display *display=XOpenDisplay(NULL);CHECK(display);
            XSetInputFocus(display,elm_win_xwindow_get(app.win),RevertToParent,CurrentTime);
            XSync(display,False);XCloseDisplay(display);keyboard_focus_requested=1;
            return ECORE_CALLBACK_RENEW;
         }
         if (!elm_win_focus_get(app.win)) return ECORE_CALLBACK_RENEW;
         /* Row focus must still move between folders/accounts with native input
          * focus even though connection indicators are not separate tab stops. */
         Elm_Object_Item *focus_folder=eina_list_data_get(elm_genlist_item_subitems_get(a->account_node));
         CHECK(focus_folder);elm_object_focus_set(multi.tree,EINA_TRUE);
         elm_object_item_focus_set(focus_folder,EINA_TRUE);
         CHECK(elm_object_item_focus_get(focus_folder));
         elm_object_item_focus_set(b->account_node,EINA_TRUE);
         CHECK(elm_object_item_focus_get(b->account_node));
         CHECK(settings_button && settings_menu && !evas_object_visible_get(settings_menu));
         evas_object_smart_callback_call(settings_button,"clicked",NULL);
         CHECK(evas_object_visible_get(settings_menu));
         layout_rendered=0;evas_damage_rectangle_add(evas_object_evas_get(app.win),0,0,1,1);
         settings_shown_at=ecore_time_get();phase=30;return ECORE_CALLBACK_RENEW;
      }
      CHECK(focused_app==(!strcmp(scenario,"restart") ? generic : b));
      CHECK(current_app==focused_app && app.view_visible);
      CHECK(layout_mode==(!strcmp(scenario,"restart") ? EFLMAIL_LAYOUT_COLUMNS : EFLMAIL_LAYOUT_STACKED));
      CHECK(!evas_object_visible_get(multi.banner) && !evas_object_visible_get(app.status_label));
      int wx,ww,ix,iw;evas_object_geometry_get(app.mail_layout,&wx,NULL,&ww,NULL);
      evas_object_geometry_get(app.message_panes,&ix,NULL,&iw,NULL);
      CHECK(abs(ix-wx)<=1 && abs(iw-ww)<=1); /* No duplicate folder column. */
      Eina_List *packed=elm_box_children_get(multi.banner_box);CHECK(!eina_list_data_find(packed,multi.banner));eina_list_free(packed);
      for (unsigned i=0;i<3;i++) {
         Eflmail_App *v=account_view(i);CHECK(!multi_online(v));
         CHECK(!evas_object_visible_get(v->folder_list));
         Evas_Object *dot=elm_object_item_part_content_get(v->account_node,"elm.swallow.icon");CHECK(dot && strstr(elm_object_text_get(elm_object_content_get(dot)),"#e15b64"));
         CHECK(elm_panes_horizontal_get(v->message_panes)==(layout_mode==EFLMAIL_LAYOUT_STACKED));
      }
      CHECK(app.live_attachment_state[0]==1);
      Evas_Object *table_row=elm_object_item_part_content_get(elm_genlist_first_item_get(app.messages),"elm.swallow.content");CHECK(table_row);
      Eina_List *cells=elm_grid_children_get(table_row);CHECK(eina_list_count(cells)==5);eina_list_free(cells);
      CHECK(a->account_node!=b->account_node && a->body_cache!=b->body_cache && a->folder_list!=b->folder_list);
      CHECK(a->history_state.scope.uidvalidity!=b->history_state.scope.uidvalidity);
      CHECK(elm_genlist_item_expanded_get(a->account_node) && elm_genlist_item_subitems_count(a->account_node)==2);
      CHECK(!strcmp(a->live_folders[1],"Messages envoy&AOk-s <notes>"));
      const Eina_List *folder_items=elm_list_items_get(a->folder_list);
      CHECK(strstr(elm_object_item_text_get(eina_list_nth(folder_items,1)),"Messages envoyés"));
      Account_Row *sent_row=elm_object_item_data_get(eina_list_nth(elm_genlist_item_subitems_get(a->account_node),1));
      char *sent_label=multi_row_text(sent_row,multi.tree,"elm.text");
      CHECK(sent_label && !strcmp(sent_label,"Messages envoyés &lt;notes&gt;"));free(sent_label);
      int tw=0,th=0,mw=0,mh=0;evas_object_geometry_get(multi.tree,NULL,NULL,&tw,&th);evas_object_geometry_get(app.messages,NULL,NULL,&mw,&mh);
      if (!(tw>150 && th>200 && mw>150 && mh>100)) fprintf(stderr,"Layout tree%dx%d messages%dx%d\n",tw,th,mw,mh);
      CHECK(tw>150 && th>200 && mw>150 && mh>100);snapshot();
      layout_content=b->content;layout_uid=(unsigned)b->selected_uid;
      if (!strcmp(scenario,"first")) { choose_layout(EFLMAIL_LAYOUT_COLUMNS);phase=10; }
      else { select_view(0);phase=1; }
   } else if (phase==30 && layout_rendered && ecore_time_get()-settings_shown_at>.3) {
      int ww,wh,bx,bw;evas_object_geometry_get(app.win,NULL,NULL,&ww,&wh);
      evas_object_geometry_get(settings_button,&bx,NULL,&bw,NULL);CHECK(bx+bw>=ww-10);
      Evas_Object *controls[]={primary_app.account_button,primary_app.saved_control,layout_selector};
      for (unsigned i=0;i<3;i++) {
         int x,y,w,h;evas_object_geometry_get(controls[i],&x,&y,&w,&h);
         CHECK(evas_object_visible_get(controls[i]) && w>20 && h>10 && x>=0 && y>=0 && x+w<=ww && y+h<=wh);
      }
      snapshot_to(getenv("EFLMAIL_SETTINGS_SCREENSHOT"));
      evas_object_smart_callback_call(settings_button,"clicked",NULL);CHECK(!evas_object_visible_get(settings_menu));
      /* Cancelling a queued profile load cannot connect later. */
      Evas_Object *toggle=multi_row_icon(&(Account_Row){.owner=generic,.folder=-1},multi.tree,"elm.swallow.icon");
      evas_object_smart_callback_call(toggle,"clicked",NULL);CHECK(generic->load_pending);
      evas_object_smart_callback_call(toggle,"clicked",NULL);CHECK(!generic->load_pending && !generic->conn);
      evas_object_del(toggle);settings_checked=1;phase=0;
      evas_event_callback_del_full(evas_object_evas_get(app.win),EVAS_CALLBACK_RENDER_POST,layout_render_done,NULL);
      layout_render_pending=0;layout_rendered=0;
   } else if (phase==10 && layout_geometry(b,EFLMAIL_LAYOUT_COLUMNS)) {
      CHECK(b->content==layout_content && b->selected_uid==layout_uid && current_app==b);
      for (unsigned i=0;i<3;i++) CHECK(!elm_panes_horizontal_get(account_view(i)->message_panes));
      snapshot();choose_layout(EFLMAIL_LAYOUT_STACKED);phase=11;
   } else if (phase==11 && layout_geometry(b,EFLMAIL_LAYOUT_STACKED)) {
      CHECK(b->content==layout_content && b->selected_uid==layout_uid && current_app==b);
      for (unsigned i=0;i<3;i++) CHECK(elm_panes_horizontal_get(account_view(i)->message_panes));
      choose_layout(EFLMAIL_LAYOUT_COLUMNS);phase=12;
   } else if (phase==12 && layout_geometry(b,EFLMAIL_LAYOUT_COLUMNS) && !eflmail_ui_preferences_busy(layout_preferences)) {
      CHECK(b->content==layout_content && b->selected_uid==layout_uid);select_view(0);phase=1;
   } else if (phase==1 && focused_app==a && a->content) {
      CHECK(strstr(a->content->text,"Private cached body 0"));CHECK(!b->content || !strstr(b->content->text,"Private cached body 0"));
      on_calendar_clicked(a,NULL,NULL);shared_calendar=primary_app.calendar;CHECK(shared_calendar);
      CHECK(a==&primary_app || !a->calendar);
      on_compose_clicked(a,NULL,NULL);CHECK(a->compose && !strcmp(a->compose->draft_account,ids[0]));
      char *text=elm_entry_utf8_to_markup("Keep alpha identity while reading beta");elm_entry_entry_set(a->compose->body,text);free(text);
      select_view(1);phase=2;
   } else if (phase==2 && focused_app==b && b->content) {
      CHECK(strstr(b->content->text,"Private cached body 1"));
      CHECK(a->content && a->content->count==1 && b->content->count==1);
      /* EFL can realize a hidden list after focus changes. Its getters and
       * the buttons they create must still belong to that list's account. */
      char *label=attachment_row_text((void *)1,a->attachment_list,"elm.text");
      CHECK(label && strstr(label,"account-0.bin"));free(label);
      Evas_Object *actions=attachment_row_actions((void *)1,a->attachment_list,"elm.swallow.end");CHECK(actions);
      Eina_List *buttons=elm_box_children_get(actions);CHECK(buttons);
      evas_object_smart_callback_call(eina_list_data_get(buttons),"clicked",NULL);eina_list_free(buttons);
      CHECK(a->save_selector && !b->save_selector && current_app==b && focused_app==b);
      evas_object_smart_callback_call(a->save_selector,"delete,request",NULL);
      CHECK(!a->save_selector && !b->save_selector && current_app==b);evas_object_del(actions);
      on_calendar_clicked(b,NULL,NULL);CHECK(primary_app.calendar==shared_calendar);
      CHECK(b==&primary_app || !b->calendar);
      evas_object_del(shared_calendar->win);shared_calendar=NULL;CHECK(!primary_app.calendar);
      CHECK(a->compose && !b->compose && !strcmp(a->compose->account.username,"alpha@example.invalid"));
      CHECK(!strcmp(a->compose->draft_account,ids[0]) && !a->compose->send_allowed);
#ifdef EFLMAIL_HAVE_X11_EMBED
      unsigned socket=html_embed_begin();CHECK(socket);
      { UI_SCOPE(a);content_set(0,NULL); }
      CHECK(current_app==b && html_embed.socket==socket);html_embed_end();
#endif
      eflmail_compose_request_close(a->compose);phase=3;
   } else if (phase==3 && !a->compose && !eflmail_drafts_active()) {
      CHECK(current_app==b);select_view(2);phase=4;
   } else if (phase==4 && focused_app==generic && generic->content && !eflmail_accounts_busy(primary_app.registry)) {
      CHECK(strstr(generic->content->text,"Private cached body 2") && !generic->google_email);
      CHECK(!strcmp(generic->account.imap_host,"localhost") && generic->account.imap_tls && generic->account.smtp_tls);
      if (!strcmp(scenario,"first")) {
         on_compose_clicked(b,NULL,NULL);CHECK(b->compose && !strcmp(b->compose->draft_account,ids[1]));
         /* Close must honor a hidden account's editor save barrier. */
      }
      const Eina_List *children=elm_genlist_item_subitems_get(generic->account_node);
      Elm_Object_Item *unvisited=eina_list_nth(children,1);CHECK(unvisited);elm_genlist_item_selected_set(unvisited,EINA_TRUE);phase=5;
   } else if (phase==5 && !generic->history_navigation && strstr(elm_entry_entry_get(generic->reader),"not downloaded")) {
      CHECK(!generic->message_count && !generic->history_state.scope.generation);
      finished=1;main_close_requested(generic,NULL,NULL);return ECORE_CALLBACK_CANCEL;
   }
   return ECORE_CALLBACK_RENEW;
}
int main(int argc,char **argv)
{
   CHECK(argc==3 || argc==7);directory=argv[1];scenario=argv[2];
   char *calendar_path=g_build_filename(directory,"calendar.ics",NULL);
   setenv("EFLMAIL_CALENDAR_FILE",calendar_path,1);g_free(calendar_path);
   if (argc==7) { network_imap=atoi(argv[3]);network_smtp=atoi(argv[4]); }
   seed();
   setenv("EFLMAIL_RESTORE_ACCOUNTS","1",1);setenv("EFLMAIL_CONCURRENT_ACCOUNTS","1",1);
   app.history_directory=directory;
   if (!network_mode()) setenv("EFLMAIL_UI_PREFERENCES","1",1);
   if (argc==7) {
      eflmail_oauth_google_config(&app.google_options.oauth);app.google_options.directory=directory;app.google_options.oauth.token_url=argv[5];
      google_imap_host="localhost";google_imap_port=network_imap;google_imap_tls=1;multi_test_ca=argv[6];
      pthread_t thread;CHECK(!pthread_create(&thread,NULL,seed_secrets,NULL) && !pthread_join(thread,NULL));
   }
   elm_init(1,argv);ecore_timer_add(.01,network_mode() ? exercise_network : exercise,NULL);
   char *args[]={argv[0],NULL};int result=eflmail_ui_run(1,args);
   CHECK(finished && !eflmail_accounts_active() && !eflmail_sessions_pending() && !eflmail_ui_preferences_active());elm_shutdown();return result;
}
