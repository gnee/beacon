#define _GNU_SOURCE
#include "../ui_mail_table.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static Evas_Object *win,*list,*header,*root_box;
static unsigned renders,resize_render,scroll_render,creations;
static void rendered(void *data,Evas *canvas,void *event)
{ (void)data;(void)canvas;(void)event;renders++; }
static int phase,ticks,clicks,selected=-1,expected;static char long_subject[1600];
typedef struct { Eflmail_Mail_Row row;int id; } Test_Row;
static Test_Row rows[60];
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"Mail table phase%d line%d: %s\n",phase,__LINE__,#x);abort(); } } while (0)
#include "ui_capture.h"
static void fill(Evas_Object *o)
{ evas_object_size_hint_weight_set(o,EVAS_HINT_EXPAND,EVAS_HINT_EXPAND);evas_object_size_hint_align_set(o,EVAS_HINT_FILL,EVAS_HINT_FILL);evas_object_show(o); }
static Evas_Object *content(void *data,Evas_Object *obj,const char *part)
{ if (strcmp(part,"elm.swallow.content")) return NULL;creations++;return eflmail_mail_row_add(obj,&((Test_Row *)data)->row); }
static void select_row(void *data,Evas_Object *obj,void *event)
{ (void)obj;(void)event;selected=((Test_Row *)data)->id;clicks++; }
static void click_column(unsigned column)
{
   static const unsigned centers[]={15,230,450,620,890};
   Evas_Object *body=elm_object_item_part_content_get(elm_genlist_first_item_get(list),"elm.swallow.content");CHECK(body);
   int x,y,w,h;evas_object_geometry_get(body,&x,&y,&w,&h);CHECK(w>300 && h>10);
   Evas *canvas=evas_object_evas_get(win);unsigned stamp=(unsigned)(ecore_time_get()*1000);
   evas_event_feed_mouse_in(canvas,stamp,NULL);
   evas_event_feed_mouse_move(canvas,x+(int)(centers[column]*w/1000),y+h/2,stamp,NULL);
   evas_event_feed_mouse_down(canvas,1,EVAS_BUTTON_NONE,stamp,NULL);evas_event_feed_mouse_up(canvas,1,EVAS_BUTTON_NONE,stamp+1,NULL);
}
static void inspect(Evas_Object *body)
{
   Eina_List *children=elm_grid_children_get(body),*node;Evas_Object *child;
   CHECK(eina_list_count(children)==5);int rx,ry,rw,rh;evas_object_geometry_get(body,&rx,&ry,&rw,&rh);
   int text_found=0,icons=0;
   EINA_LIST_FOREACH(children,node,child) {
      int x,y,w,h;evas_object_geometry_get(child,&x,&y,&w,&h);CHECK(w>0 && h>0 && x>=rx && x+w<=rx+rw+1 && y>=ry && y+h<=ry+rh+1);
      const char *type=elm_object_widget_type_get(child);
      if (type && !strcmp(type,"Elm_Label")) {
         const char *text=elm_object_text_get(child);
         if (text && strstr(text,"Quarterly &lt;report&gt;")) text_found++;
         if (text && strstr(text,"Alice &lt;alice@example.invalid&gt;")) text_found++;
         if (text && strstr(text,"16/12/26 08:11")) text_found++;
      } else if (type && !strcmp(type,"Elm_Icon")) icons++;
   }
   CHECK(text_found==3 && icons==2);eina_list_free(children);
}
static Eina_Bool exercise(void *data)
{
   (void)data;CHECK(++ticks<1000);
   if (!phase && ticks>35) {
      Evas_Object *body=elm_object_item_part_content_get(elm_genlist_first_item_get(list),"elm.swallow.content");CHECK(body);inspect(body);CHECK(creations<30);
      Evas_Object *head=elm_object_part_content_get(header,"elm.swallow.content");CHECK(head);
      int w=0,h=0;evas_object_geometry_get(head,NULL,NULL,&w,&h);CHECK(w>300 && h>10);
      snapshot_window(win,"mail-table-wide");Display *display=XOpenDisplay(NULL);CHECK(display);XSetInputFocus(display,elm_win_xwindow_get(win),RevertToParent,CurrentTime);XSync(display,False);XCloseDisplay(display);elm_object_focus_set(list,EINA_TRUE);click_column(0);expected=1;phase=1;
   } else if (phase==1 && clicks>=expected) {
      CHECK(selected==0 && !rows[0].row.seen);
      if (expected<5) { click_column((unsigned)expected);expected++; }
      else {
         Evas *canvas=evas_object_evas_get(win);evas_focus_in(canvas);elm_object_focus_set(list,EINA_TRUE);evas_event_feed_key_down(canvas,"Down","Down",NULL,NULL,0,NULL);evas_event_feed_key_up(canvas,"Down","Down",NULL,NULL,0,NULL);phase=2;ticks=0;
      }
   } else if (phase==2 && ticks==10 && selected!=1) {
      Evas *canvas=evas_object_evas_get(win);evas_event_feed_key_down(canvas,"Return","Return","\r",NULL,0,NULL);evas_event_feed_key_up(canvas,"Return","Return","\r",NULL,0,NULL);
   } else if (phase==2 && selected==1) {
      CHECK(!rows[0].row.seen && rows[1].row.seen);
      resize_render=renders;evas_object_resize(win,520,360);evas_damage_rectangle_add(evas_object_evas_get(win),0,0,1,1);phase=3;ticks=0;
   } else if (phase==3 && renders>resize_render) {
      int width,height;evas_object_geometry_get(root_box,NULL,NULL,&width,&height);
      if (width!=520 || height!=360) return ECORE_CALLBACK_RENEW;
      elm_genlist_item_show(elm_genlist_last_item_get(list),ELM_GENLIST_ITEM_SCROLLTO_IN);
      scroll_render=renders;phase=4;
   } else if (phase==4 && renders>scroll_render) {
      Evas_Object *last=elm_object_item_part_content_get(elm_genlist_last_item_get(list),"elm.swallow.content");
      if (!last) return ECORE_CALLBACK_RENEW;
      Eina_List *realized=elm_genlist_realized_items_get(list);CHECK(eina_list_count(realized)>0 && eina_list_count(realized)<60);eina_list_free(realized);
      int width;evas_object_geometry_get(win,NULL,NULL,&width,NULL);CHECK(width==520);
      snapshot_window(win,"mail-table-narrow");evas_object_del(win);return ECORE_CALLBACK_CANCEL;
   }
   return ECORE_CALLBACK_RENEW;
}
int main(int argc,char **argv)
{
   (void)argc;setenv("TZ","UTC",1);tzset();
   char *date=eflmail_mail_date_label("Wed, 16 Dec 2026 10:11:12 +0200");CHECK(date && !strcmp(date,"16/12/26 08:11"));free(date);
   date=eflmail_mail_date_label("bad <date>");CHECK(date && !strcmp(date,"bad <date>"));free(date);
   date=eflmail_mail_date_label(NULL);CHECK(date && !strcmp(date,"—"));free(date);
   elm_init(1,argv);elm_policy_set(ELM_POLICY_QUIT,ELM_POLICY_QUIT_LAST_WINDOW_CLOSED);win=elm_win_util_standard_add("mail-table-fixture","Mail table fixture");elm_win_autodel_set(win,EINA_TRUE);
   Evas_Object *box=elm_box_add(win);root_box=box;evas_event_callback_add(evas_object_evas_get(win),EVAS_CALLBACK_RENDER_POST,rendered,NULL);fill(box);elm_win_resize_object_add(win,box);
   Evas_Object *button=elm_button_add(box);elm_object_text_set(button,"Compose");CHECK(eflmail_action_icon_set(button,"mail-message-new"));Evas_Object *icon=elm_object_part_content_get(button,"icon");CHECK(icon);
   CHECK(eflmail_action_icon_set(button,"mail-message-new") && elm_object_part_content_get(button,"icon")==icon);
   CHECK(!eflmail_action_icon_set(button,"eflmail-no-such-theme-icon") && elm_object_part_content_get(button,"icon")==icon && !strcmp(elm_object_text_get(button),"Compose"));elm_box_pack_end(box,button);evas_object_show(button);
   header=eflmail_mail_header_add(box);CHECK(header);elm_box_pack_end(box,header);
   list=elm_genlist_add(win);fill(list);elm_genlist_mode_set(list,ELM_LIST_COMPRESS);elm_genlist_homogeneous_set(list,EINA_TRUE);elm_genlist_select_mode_set(list,ELM_OBJECT_SELECT_MODE_ALWAYS);elm_box_pack_end(box,list);
   Elm_Genlist_Item_Class *klass=elm_genlist_item_class_new();klass->item_style="full";klass->func.content_get=content;
   memset(long_subject,'X',sizeof long_subject-1);long_subject[sizeof long_subject-1]=0;
   for (int i=0;i<60;i++) {
      rows[i]=(Test_Row){.row={.subject=i==59 ? long_subject : "Quarterly <report>",.correspondent="Alice <alice@example.invalid>",.date="Wed, 16 Dec 2026 10:11:12 +0200",.seen=i%2,.attachment_state=i%3==0 ? 1 : i%3==1 ? 0 : -1},.id=i};
      CHECK(elm_genlist_item_append(list,klass,&rows[i],NULL,ELM_GENLIST_ITEM_NONE,select_row,&rows[i]));
   }
   elm_genlist_item_class_free(klass);evas_object_resize(win,780,420);evas_object_show(win);elm_win_activate(win);
   ecore_timer_add(.01,exercise,NULL);elm_run();elm_shutdown();CHECK(phase==4);return 0;
}
