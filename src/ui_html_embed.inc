/* Native XEmbed slot: trusted helper in another process, owned by this reader.
 * Content/request policy stays entirely in the existing protected WebKit helper. */
#ifdef EFLMAIL_HAVE_X11_EMBED
#include <Ecore_X.h>
static struct {
   Ecore_X_Window socket,plug;
   Ecore_X_Atom protocol;
   Ecore_Event_Handler *events[7];
   int visible;
} html_embed;
static void html_embed_message(int operation,long first,long second)
{
   if (html_embed.plug) ecore_x_client_message32_send(html_embed.plug,html_embed.protocol,
      ECORE_X_EVENT_MASK_NONE,ecore_x_current_time_get(),operation,0,first,second);
}
static void html_embed_geometry(void *data,Evas *evas,Evas_Object *obj,void *event)
{
   (void)data; (void)evas; (void)obj; (void)event;
   if (!html_embed.socket || !app.html_area) return;
   Evas_Coord x,y,w,h; evas_object_geometry_get(app.html_area,&x,&y,&w,&h);
   html_embed.visible=evas_object_visible_get(app.html_area) && w>1 && h>1;
   if (!html_embed.visible) { ecore_x_window_hide(html_embed.socket); return; }
   ecore_x_window_move_resize(html_embed.socket,x,y,w,h);
   if (html_embed.plug) ecore_x_window_move_resize(html_embed.plug,0,0,w,h);
   ecore_x_window_show(html_embed.socket);
}
static void html_embed_parent_click(void *data,Evas *evas,void *event)
{
   (void)data; (void)evas; (void)event;
   if (!html_embed.socket) return;
   html_embed_message(5,0,0); /* FOCUS_OUT: return keyboard to EFL controls. */
   ecore_x_window_focus_at_time(elm_win_xwindow_get(app.win),ecore_x_current_time_get());
}
static Eina_Bool html_embed_event(void *data,int type,void *event)
{
   (void)data;
   if (!html_embed.socket) return ECORE_CALLBACK_RENEW;
   if (type==ECORE_X_EVENT_WINDOW_CREATE) {
      Ecore_X_Event_Window_Create *e=event;
      if (e->parent==html_embed.socket && !html_embed.plug) {
         html_embed.plug=e->win; html_embed_geometry(NULL,NULL,NULL,NULL);
         html_embed_message(0,html_embed.socket,0); /* EMBEDDED_NOTIFY, version 0 */
         html_embed_message(1,0,0); /* WINDOW_ACTIVATE */
         ecore_x_window_show(html_embed.plug);
      }
   } else if (type==ECORE_X_EVENT_WINDOW_DESTROY) {
      Ecore_X_Event_Window_Destroy *e=event;
      if (e->win==html_embed.plug) html_embed.plug=0;
   } else if (type==ECORE_X_EVENT_WINDOW_SHOW_REQUEST) {
      Ecore_X_Event_Window_Show_Request *e=event;
      if (e->win==html_embed.plug) ecore_x_window_show(e->win);
   } else if (type==ECORE_X_EVENT_WINDOW_CONFIGURE_REQUEST) {
      Ecore_X_Event_Window_Configure_Request *e=event;
      if (e->win==html_embed.plug) {
         int w,h; ecore_x_window_size_get(html_embed.socket,&w,&h);
         ecore_x_window_move_resize(e->win,0,0,w,h);
         ecore_x_icccm_move_resize_send(e->win,0,0,w,h);
      }
   } else if (type==ECORE_X_EVENT_CLIENT_MESSAGE) {
      Ecore_X_Event_Client_Message *e=event;
      if (e->win==html_embed.socket && e->message_type==html_embed.protocol && e->format==32 && html_embed.visible) {
         if (e->data.l[1]==3) { /* REQUEST_FOCUS */
            ecore_x_window_focus_at_time(html_embed.plug,ecore_x_current_time_get());
            html_embed_message(1,0,0); html_embed_message(4,0,0);
         } else if (e->data.l[1]==6 || e->data.l[1]==7) { /* keyboard traversal out */
            html_embed_parent_click(NULL,NULL,NULL);
            if (app.html_button) elm_object_focus_set(app.html_button,EINA_TRUE);
         }
      }
   } else if (type==ECORE_X_EVENT_WINDOW_FOCUS_IN) {
      Ecore_X_Event_Window_Focus_In *e=event;
      if (e->win==elm_win_xwindow_get(app.win)) html_embed_message(1,0,0);
   } else if (type==ECORE_X_EVENT_WINDOW_FOCUS_OUT) {
      Ecore_X_Event_Window_Focus_Out *e=event;
      if (e->win==elm_win_xwindow_get(app.win) && e->detail!=ECORE_X_EVENT_DETAIL_INFERIOR)
         html_embed_message(2,0,0);
   }
   return ECORE_CALLBACK_RENEW;
}
static void html_embed_end(void)
{
   if (!html_embed.socket) return;
   Ecore_X_Window socket=html_embed.socket; html_embed.socket=html_embed.plug=0; html_embed.visible=0;
   for (size_t i=0;i<7;i++) { if (html_embed.events[i]) ecore_event_handler_del(html_embed.events[i]); html_embed.events[i]=NULL; }
   evas_event_callback_del_full(evas_object_evas_get(app.win),EVAS_CALLBACK_MOUSE_DOWN,html_embed_parent_click,NULL);
   ecore_x_window_free(socket);
   if (app.reader_panes && app.reader && app.html_area) {
      if (elm_object_part_content_get(app.reader_panes,"left")==app.html_area)
         elm_object_part_content_unset(app.reader_panes,"left");
      evas_object_hide(app.html_area);
      elm_object_part_content_set(app.reader_panes,"left",app.reader); evas_object_show(app.reader);
   }
   if (app.html_button) elm_object_text_set(app.html_button,"View HTML");
}
static unsigned html_embed_begin(void)
{
   if (!app.win || !app.reader_panes || !elm_win_xwindow_get(app.win)) return 0;
   if (!app.html_area) {
      app.html_area=evas_object_rectangle_add(evas_object_evas_get(app.win));
      evas_object_color_set(app.html_area,255,255,255,255);
      evas_object_size_hint_weight_set(app.html_area,EVAS_HINT_EXPAND,EVAS_HINT_EXPAND);
      evas_object_size_hint_align_set(app.html_area,EVAS_HINT_FILL,EVAS_HINT_FILL);
      evas_object_size_hint_min_set(app.html_area,1,1);
      const Evas_Callback_Type types[]={EVAS_CALLBACK_MOVE,EVAS_CALLBACK_RESIZE,EVAS_CALLBACK_SHOW,EVAS_CALLBACK_HIDE};
      for (size_t i=0;i<4;i++) evas_object_event_callback_add(app.html_area,types[i],html_embed_geometry,NULL);
   }
   html_embed.socket=ecore_x_window_new(elm_win_xwindow_get(app.win),0,0,1,1);
   if (!html_embed.socket) return 0;
   html_embed.protocol=ecore_x_atom_get("_XEMBED");
   ecore_x_event_mask_set(html_embed.socket,ECORE_X_EVENT_MASK_WINDOW_MANAGE|ECORE_X_EVENT_MASK_WINDOW_CHILD_CONFIGURE);
   const int types[]={ECORE_X_EVENT_WINDOW_CREATE,ECORE_X_EVENT_WINDOW_SHOW_REQUEST,
      ECORE_X_EVENT_WINDOW_CONFIGURE_REQUEST,ECORE_X_EVENT_CLIENT_MESSAGE,
      ECORE_X_EVENT_WINDOW_FOCUS_IN,ECORE_X_EVENT_WINDOW_FOCUS_OUT,ECORE_X_EVENT_WINDOW_DESTROY};
   for (size_t i=0;i<7;i++) {
      html_embed.events[i]=ecore_event_handler_add(types[i],html_embed_event,NULL);
      if (!html_embed.events[i]) { html_embed_end(); return 0; }
   }
   elm_object_part_content_unset(app.reader_panes,"left"); evas_object_hide(app.reader);
   elm_object_part_content_set(app.reader_panes,"left",app.html_area); evas_object_show(app.html_area);
   evas_event_callback_add(evas_object_evas_get(app.win),EVAS_CALLBACK_MOUSE_DOWN,html_embed_parent_click,NULL);
   html_embed_geometry(NULL,NULL,NULL,NULL);
   if (app.html_button) elm_object_text_set(app.html_button,"Plain text");
   return html_embed.socket;
}
#else
static void html_embed_end(void) {}
static unsigned html_embed_begin(void) { return 0; }
#endif
