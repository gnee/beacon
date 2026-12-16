#define _GNU_SOURCE
#include "tray.h"
#include <Ecore.h>
#include <Eldbus.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define TRAY_ICON_SIZE 22
#define TRAY_SELECTION_FORMAT "_NET_SYSTEM_TRAY_S%d"
#define XEMBED_MAPPED 1u
#define SNI_PATH "/StatusNotifierItem"
#define SNI_INTERFACE "org.kde.StatusNotifierItem"
#define SNI_NAME_FORMAT "org.kde.StatusNotifierItem.eflmail-%d"
#define SNI_WATCHER "org.kde.StatusNotifierWatcher"
#define SNI_WATCHER_PATH "/StatusNotifierWatcher"
#define SNI_MENU_PATH "/StatusNotifierItem/menu"

struct _Eflmail_Tray {
   int kind; /* 0 = XEmbed, 1 = StatusNotifierItem */
   Eflmail_Tray_Activate activate;
   Eflmail_Tray_Toggle toggle;
   Eflmail_Tray_Quit quit;
   Eflmail_Tray_Closed closed;
   void *data;
   int embedded, dead;
   /* XEmbed backend state. */
   Display *display;
   Window root, manager, icon;
   GC gc;
   unsigned long background, foreground;
   Ecore_Fd_Handler *handler;
   /* StatusNotifierItem backend state. */
   char sni_name[128];
   Eldbus_Connection *connection;
   Eldbus_Service_Interface *iface,*menu_iface;
   Eldbus_Object *watcher_object;
   Eldbus_Proxy *watcher_proxy;
   Eldbus_Pending *name_pending,*host_pending,*register_pending;
   int registered;
};

static int fail(char **error,const char *format,...)
{
   if (error && !*error) {
      va_list args;
      va_start(args,format);
      if (vasprintf(error,format,args)<0) *error=NULL;
      va_end(args);
   }
   return -1;
}

static void report_closed(Eflmail_Tray *tray)
{
   int was=tray->embedded;
   tray->embedded=0;
   tray->registered=0;
   if (was && tray->closed) tray->closed(tray->data);
}

/* ------------------------------------------------------------------ */
/* XEmbed backend (freedesktop.org system tray protocol)               */
/* ------------------------------------------------------------------ */

static void draw_icon(Eflmail_Tray *tray)
{
   XClearWindow(tray->display,tray->icon);
   XSetForeground(tray->display,tray->gc,tray->foreground);
   XDrawRectangle(tray->display,tray->icon,tray->gc,3,5,15,11);
   XDrawLine(tray->display,tray->icon,tray->gc,3,5,10,11);
   XDrawLine(tray->display,tray->icon,tray->gc,18,5,10,11);
   XFlush(tray->display);
}

static unsigned long color(Display *display,int screen,const char *name,
   unsigned long fallback)
{
   XColor parsed, exact;
   if (XAllocNamedColor(display,DefaultColormap(display,screen),name,&parsed,&exact))
      return parsed.pixel;
   return fallback;
}

static Eina_Bool tray_event(void *data,Ecore_Fd_Handler *handler)
{
   (void)handler;
   Eflmail_Tray *tray=data;
   while (XPending(tray->display)) {
      XEvent event;
      XNextEvent(tray->display,&event);
      if (event.type==Expose && event.xexpose.window==tray->icon) draw_icon(tray);
      else if (event.type==ButtonPress && event.xbutton.window==tray->icon) {
         if (event.xbutton.button==1 && tray->toggle) tray->toggle(tray->data);
         else if (tray->activate)
            tray->activate(tray->data,event.xbutton.x_root,event.xbutton.y_root);
      } else if (event.type==ReparentNotify && event.xreparent.window==tray->icon) {
         if (event.xreparent.parent==tray->root) tray->embedded=0;
         else if (!tray->embedded) { tray->embedded=1; draw_icon(tray); }
      } else if (event.type==DestroyNotify && event.xdestroywindow.window==tray->manager) {
         tray->manager=0;
         report_closed(tray);
      }
   }
   return ECORE_CALLBACK_RENEW;
}

static void dock(Eflmail_Tray *tray)
{
   XEvent message;
   memset(&message,0,sizeof message);
   message.xclient.type=ClientMessage;
   message.xclient.window=tray->manager;
   message.xclient.message_type=XInternAtom(tray->display,"_NET_SYSTEM_TRAY_OPCODE",False);
   message.xclient.format=32;
   message.xclient.data.l[0]=CurrentTime;
   message.xclient.data.l[1]=0; /* SYSTEM_TRAY_REQUEST_DOCK */
   message.xclient.data.l[2]=(long)tray->icon;
   XSendEvent(tray->display,tray->manager,False,NoEventMask,&message);
   XFlush(tray->display);
}

/* Returns the tray on success, NULL when no XEmbed manager accepts the icon. */
static Eflmail_Tray *xembed_start(Eflmail_Tray *tray,char **error)
{
   tray->display=XOpenDisplay(NULL);
   if (!tray->display) {
      fail(error,"The tray icon needs an X11 display.");
      return NULL;
   }
   int screen=DefaultScreen(tray->display);
   tray->root=RootWindow(tray->display,screen);
   char selection_name[64];
   snprintf(selection_name,sizeof selection_name,TRAY_SELECTION_FORMAT,screen);
   Atom selection=XInternAtom(tray->display,selection_name,False);
   Window manager=selection ? XGetSelectionOwner(tray->display,selection) : None;
   if (!manager || manager==tray->root) {
      fail(error,"No system tray manager is available.");
      XCloseDisplay(tray->display);
      tray->display=NULL;
      return NULL;
   }
   tray->manager=manager;
   tray->background=color(tray->display,screen,"#1f4e79",BlackPixel(tray->display,screen));
   tray->foreground=color(tray->display,screen,"#ffffff",WhitePixel(tray->display,screen));
   XSetWindowAttributes attributes;
   memset(&attributes,0,sizeof attributes);
   attributes.background_pixel=tray->background;
   attributes.override_redirect=True;
   attributes.event_mask=ButtonPressMask|ExposureMask|StructureNotifyMask;
   tray->icon=XCreateWindow(tray->display,tray->root,0,0,TRAY_ICON_SIZE,TRAY_ICON_SIZE,0,
      CopyFromParent,InputOutput,CopyFromParent,
      CWBackPixel|CWOverrideRedirect|CWEventMask,&attributes);
   if (!tray->icon) {
      fail(error,"Could not create the tray icon window.");
      XCloseDisplay(tray->display); tray->display=NULL;
      return NULL;
   }
   tray->gc=XCreateGC(tray->display,tray->icon,0,NULL);
   if (!tray->gc) {
      fail(error,"Could not create the tray icon drawing context.");
      XDestroyWindow(tray->display,tray->icon); tray->icon=0;
      XCloseDisplay(tray->display); tray->display=NULL;
      return NULL;
   }
   Atom xembed_info=XInternAtom(tray->display,"_XEMBED_INFO",False);
   long xembed[2]={0,XEMBED_MAPPED};
   XChangeProperty(tray->display,tray->icon,xembed_info,xembed_info,32,PropModeReplace,
      (unsigned char *)xembed,2);
   XSelectInput(tray->display,manager,StructureNotifyMask);
   XMapWindow(tray->display,tray->icon);
   tray->handler=ecore_main_fd_handler_add(ConnectionNumber(tray->display),ECORE_FD_READ,
      tray_event,tray,NULL,NULL);
   if (!tray->handler) {
      fail(error,"Could not register the tray icon event handler.");
      XFreeGC(tray->display,tray->gc); tray->gc=0;
      XDestroyWindow(tray->display,tray->icon); tray->icon=0;
      XCloseDisplay(tray->display); tray->display=NULL;
      return NULL;
   }
   dock(tray);
   return tray;
}

static void xembed_stop(Eflmail_Tray *tray)
{
   if (tray->handler) { ecore_main_fd_handler_del(tray->handler); tray->handler=NULL; }
   /* Xlib keeps the GC record until XFreeGC; XCloseDisplay does not release
    * it. The icon window itself is a server resource and ends with the
    * connection. */
   if (tray->gc) XFreeGC(tray->display,tray->gc);
   XCloseDisplay(tray->display);
   tray->gc=0; tray->icon=0; tray->display=NULL; tray->manager=0;
   tray->embedded=0;
}

/* ------------------------------------------------------------------ */
/* StatusNotifierItem backend (org.kde.StatusNotifierItem over D-Bus)  */
/* ------------------------------------------------------------------ */

/* 24x24 ARGB32 envelope drawn in place: no theme lookup and no icon file. */
#define SNI_ICON_W 24
#define SNI_ICON_H 24
static unsigned char sni_icon[SNI_ICON_W*SNI_ICON_H*4];
static int sni_icon_ready;

static void sni_icon_draw(void)
{
   if (sni_icon_ready) return;
   unsigned char *pixels=sni_icon;
   for (int y=0;y<SNI_ICON_H;y++) for (int x=0;x<SNI_ICON_W;x++) {
      unsigned char r=31,g=78,b=121; /* dark blue background */
      int edge=((x==3||x==21)&&(y>=6&&y<=18)) || ((y==6||y==18)&&(x>=3&&x<=21));
      int flap=0;
      if (y>6&&y<14) {
         int t=y-6;
         if ((x>=3+t&&x<=4+t)||(x>=19-t&&x<=20-t)) flap=1;
      }
      if (edge||flap) { r=255; g=255; b=255; } /* white envelope */
      *pixels++=255; *pixels++=r; *pixels++=g; *pixels++=b; /* ARGB32 */
   }
   sni_icon_ready=1;
}

static Eina_Bool sni_property_get(const Eldbus_Service_Interface *iface,
   const char *name,Eldbus_Message_Iter *iter,const Eldbus_Message *request,
   Eldbus_Message **error)
{
   (void)iface; (void)request; (void)error;
   if (!strcmp(name,"Id")) return eldbus_message_iter_basic_append(iter,'s',"eflmail");
   if (!strcmp(name,"Category")) return eldbus_message_iter_basic_append(iter,'s',"Communications");
   if (!strcmp(name,"Title")) return eldbus_message_iter_basic_append(iter,'s',"eflmail");
   if (!strcmp(name,"Status")) return eldbus_message_iter_basic_append(iter,'s',"Active");
   if (!strcmp(name,"WindowId")) return eldbus_message_iter_basic_append(iter,'i',0);
   if (!strcmp(name,"Menu")) return eldbus_message_iter_basic_append(iter,'o',SNI_MENU_PATH);
   if (!strcmp(name,"ItemIsMenu")) return eldbus_message_iter_basic_append(iter,'b',1);
   if (!strcmp(name,"IconName")) return eldbus_message_iter_basic_append(iter,'s',"mail-unread");
   if (!strcmp(name,"IconPixmap")) {
      Eldbus_Message_Iter *array=eldbus_message_iter_container_new(iter,'a',"(iiay)");
      if (!array) return EINA_FALSE;
      Eldbus_Message_Iter *entry=eldbus_message_iter_container_new(array,'r',NULL);
      if (!entry) { eldbus_message_iter_container_close(iter,array); return EINA_FALSE; }
      sni_icon_draw();
      int bad=eldbus_message_iter_arguments_append(entry,"ii",
         SNI_ICON_W,SNI_ICON_H)==EINA_FALSE;
      Eldbus_Message_Iter *bytes=NULL;
      if (!bad) {
         bytes=eldbus_message_iter_container_new(entry,'a',"y");
         bad=!bytes;
      }
      for (size_t i=0;!bad&&i<sizeof sni_icon;i++)
         bad=eldbus_message_iter_arguments_append(bytes,"y",sni_icon[i])==EINA_FALSE;
      if (bytes&&!eldbus_message_iter_container_close(entry,bytes)) bad=1;
      if (!bad&&!eldbus_message_iter_container_close(array,entry)) bad=1;
      if (!bad&&!eldbus_message_iter_container_close(iter,array)) bad=1;
      return !bad;
   }
   return EINA_FALSE;
}

static Eldbus_Message *sni_dispatch_menu(const Eldbus_Service_Interface *iface,
   const Eldbus_Message *message)
{
   Eflmail_Tray *tray=eldbus_service_object_data_get(iface,"tray");
   int x=0,y=0;
   if (!eldbus_message_arguments_get(message,"ii",&x,&y)) x=y=-1;
   fprintf(stderr,"tray: %s x=%d y=%d\n",
      eldbus_message_member_get(message) ? eldbus_message_member_get(message) : "menu",x,y);
   if (tray&&tray->activate) tray->activate(tray->data,x,y);
   return eldbus_message_method_return_new(message);
}

static Eldbus_Message *sni_dispatch_ignore(const Eldbus_Service_Interface *iface,
   const Eldbus_Message *message)
{
   (void)iface;
   return eldbus_message_method_return_new(message);
}

static const Eldbus_Method sni_methods[]={
   /* Enlightenment triggers Activate on left click: open the menu there,
    * like the XEmbed icon did. The host forwards event coordinates. */
   {"Activate",ELDBUS_ARGS({"i","x"},{"i","y"}),NULL,sni_dispatch_menu,0},
   {"SecondaryActivate",ELDBUS_ARGS({"i","x"},{"i","y"}),NULL,sni_dispatch_menu,0},
   {"ContextMenu",ELDBUS_ARGS({"i","x"},{"i","y"}),NULL,sni_dispatch_menu,0},
   {"Scroll",ELDBUS_ARGS({"i","dx"},{"s","direction"}),NULL,sni_dispatch_ignore,0},
   {NULL,NULL,NULL,NULL,0}
};
static const Eldbus_Signal sni_signals[]={
   {"NewTitle",NULL,0},{"NewIcon",NULL,0},{"NewToolTip",NULL,0},
   {"NewStatus",ELDBUS_ARGS({"s","status"}),0},
   {NULL,NULL,0}
};
static const Eldbus_Property sni_properties[]={
   {"Id","s",sni_property_get,NULL,0},
   {"Category","s",sni_property_get,NULL,0},
   {"Title","s",sni_property_get,NULL,0},
   {"Status","s",sni_property_get,NULL,0},
   {"WindowId","i",sni_property_get,NULL,0},
   {"IconName","s",sni_property_get,NULL,0},
   {"IconPixmap","a(iiay)",sni_property_get,NULL,0},
   /* Standard dbusmenu object; explicit ContextMenu remains a fallback. */
   {"Menu","o",sni_property_get,NULL,0},
   {"ItemIsMenu","b",sni_property_get,NULL,0},
   {NULL,NULL,NULL,NULL,0}
};

/* ------------------------------------------------------------------ */
/* com.canonical.dbusmenu: the host renders the menu from this layout. */
/* Enlightenment routes tray clicks through it, like Zulip or Qt apps. */
/* ------------------------------------------------------------------ */

#define MENU_ROOT 0u
#define MENU_TOGGLE 1u
#define MENU_QUIT 2u
#define MENU_REVISION 1u

/* A fixed two-entry menu. Parse requests with bounded arrays, then emit the
 * standard recursive (ia{sv}av) shape expected by desktop hosts. */
static const char *menu_names[]={"label","enabled","visible","children-display"};
static const char *menu_labels[]={"","Show / Hide","Quit"};
static Eldbus_Message *menu_bad_request(const Eldbus_Message *message)
{ return eldbus_message_error_new(message,"org.freedesktop.DBus.Error.InvalidArgs","Invalid menu request"); }
static int menu_filter(Eldbus_Message_Iter *array,unsigned *mask)
{
   const char *name;unsigned count=0;*mask=0;
   while (eldbus_message_iter_get_and_next(array,'s',&name)) {
      if (++count>32) return 0;
      for (unsigned i=0;i<4;i++) if (!strcmp(name,menu_names[i])) *mask|=1u<<i;
   }
   if (!count) *mask=15;return 1;
}
static Eina_Bool menu_value(Eldbus_Message_Iter *parent,unsigned id,unsigned property)
{
   Eldbus_Message_Iter *value=eldbus_message_iter_container_new(parent,'v',property==1 || property==2 ? "b" : "s");
   if (!value) return EINA_FALSE;
   Eina_Bool ok=(property==1 || property==2) ? eldbus_message_iter_basic_append(value,'b',1) :
      eldbus_message_iter_basic_append(value,'s',property==0 ? menu_labels[id] : id==MENU_ROOT ? "submenu" : "");
   return ok && eldbus_message_iter_container_close(parent,value);
}
static Eina_Bool menu_item_props(Eldbus_Message_Iter *dict,unsigned id,unsigned mask)
{
   for (unsigned i=0;i<4;i++) if (mask&(1u<<i)) {
      Eldbus_Message_Iter *entry=eldbus_message_iter_container_new(dict,'e',NULL);
      if (!entry || !eldbus_message_iter_basic_append(entry,'s',menu_names[i]) ||
          !menu_value(entry,id,i) || !eldbus_message_iter_container_close(dict,entry)) return EINA_FALSE;
   }
   return EINA_TRUE;
}
static Eina_Bool menu_node(Eldbus_Message_Iter *parent,unsigned id,int depth,unsigned mask)
{
   Eldbus_Message_Iter *node=eldbus_message_iter_container_new(parent,'r',NULL);
   Eina_Bool ok=node && eldbus_message_iter_basic_append(node,'i',(int)id);
   Eldbus_Message_Iter *props=ok ? eldbus_message_iter_container_new(node,'a',"{sv}") : NULL;
   ok=ok && props && menu_item_props(props,id,mask) && eldbus_message_iter_container_close(node,props);
   Eldbus_Message_Iter *children=ok ? eldbus_message_iter_container_new(node,'a',"v") : NULL;
   ok=ok && children;
   if (ok && id==MENU_ROOT && depth) for (unsigned child=MENU_TOGGLE;ok && child<=MENU_QUIT;child++) {
      Eldbus_Message_Iter *variant=eldbus_message_iter_container_new(children,'v',"(ia{sv}av)");
      ok=variant && menu_node(variant,child,0,mask) && eldbus_message_iter_container_close(children,variant);
   }
   return ok && eldbus_message_iter_container_close(node,children) && eldbus_message_iter_container_close(parent,node);
}
static Eldbus_Message *menu_get_layout(const Eldbus_Service_Interface *iface,const Eldbus_Message *message)
{
   (void)iface;int id,depth;Eldbus_Message_Iter *names;unsigned mask;
   if (!eldbus_message_arguments_get(message,"iias",&id,&depth,&names) || id<0 || id>2 || depth< -1 || !menu_filter(names,&mask)) return menu_bad_request(message);
   Eldbus_Message *reply=eldbus_message_method_return_new(message);if (!reply) return NULL;
   Eldbus_Message_Iter *iter=eldbus_message_iter_get(reply);
   if (!iter || !eldbus_message_iter_basic_append(iter,'u',MENU_REVISION) || !menu_node(iter,(unsigned)id,depth,mask)) { eldbus_message_unref(reply);return NULL; }
   return reply;
}
static Eldbus_Message *menu_get_group_properties(const Eldbus_Service_Interface *iface,const Eldbus_Message *message)
{
   (void)iface;Eldbus_Message_Iter *ids,*names;unsigned mask,selected=0,count=0;int id;
   if (!eldbus_message_arguments_get(message,"aias",&ids,&names) || !menu_filter(names,&mask)) return menu_bad_request(message);
   while (eldbus_message_iter_get_and_next(ids,'i',&id)) {
      if (++count>32) return menu_bad_request(message);
      if (id>=0 && id<=2) selected|=1u<<id;
   }
   if (!count) selected=7;
   Eldbus_Message *reply=eldbus_message_method_return_new(message);if (!reply) return NULL;
   Eldbus_Message_Iter *iter=eldbus_message_iter_get(reply);
   Eldbus_Message_Iter *array=iter ? eldbus_message_iter_container_new(iter,'a',"(ia{sv})") : NULL;
   Eina_Bool ok=array!=NULL;
   for (unsigned item=0;ok && item<=MENU_QUIT;item++) if (selected&(1u<<item)) {
      Eldbus_Message_Iter *node=eldbus_message_iter_container_new(array,'r',NULL);
      ok=node && eldbus_message_iter_basic_append(node,'i',(int)item);
      Eldbus_Message_Iter *dict=ok ? eldbus_message_iter_container_new(node,'a',"{sv}") : NULL;
      ok=ok && dict && menu_item_props(dict,item,mask) && eldbus_message_iter_container_close(node,dict) && eldbus_message_iter_container_close(array,node);
   }
   if (!ok || !eldbus_message_iter_container_close(iter,array)) { eldbus_message_unref(reply);return NULL; }
   return reply;
}

static Eldbus_Message *menu_about_to_show(const Eldbus_Service_Interface *iface,
   const Eldbus_Message *message)
{
   (void)iface;(void)message;
   Eldbus_Message *reply=eldbus_message_method_return_new(message);
   if (reply) {
      Eldbus_Message_Iter *iter=eldbus_message_iter_get(reply);
      if (iter) eldbus_message_iter_basic_append(iter,'b',0);
   }
   return reply;
}

static Eldbus_Message *menu_get_property(const Eldbus_Service_Interface *iface,const Eldbus_Message *message)
{
   (void)iface;int id;const char *name;
   if (!eldbus_message_arguments_get(message,"is",&id,&name) || id<0 || id>2) return eldbus_message_error_new(message,"com.canonical.dbusmenu.Error.UnknownId","Unknown item");
   unsigned property=0;while (property<4 && strcmp(name,menu_names[property])) property++;
   if (property==4) return eldbus_message_error_new(message,"com.canonical.dbusmenu.Error.UnknownProperty","Unknown property");
   Eldbus_Message *reply=eldbus_message_method_return_new(message);if (!reply) return NULL;
   Eldbus_Message_Iter *iter=eldbus_message_iter_get(reply);
   if (!iter || !menu_value(iter,(unsigned)id,property)) { eldbus_message_unref(reply);return NULL; }
   return reply;
}

static Eldbus_Message *menu_event(const Eldbus_Service_Interface *iface,
   const Eldbus_Message *message)
{
   Eflmail_Tray *tray=eldbus_service_object_data_get(iface,"tray");
   unsigned id=0,stamp=0; const char *event=NULL;
   Eldbus_Message_Iter *data=NULL;
   if (!eldbus_message_arguments_get(message,"isvu",&id,&event,&data,&stamp)) id=0;
   (void)data; (void)stamp;
   if (tray&&!strcmp(event ? event : "","clicked")) {
      if (id==MENU_TOGGLE&&tray->toggle) tray->toggle(tray->data);
      else if (id==MENU_QUIT&&tray->quit) tray->quit(tray->data);
   }
   return eldbus_message_method_return_new(message);
}

static const Eldbus_Method menu_methods[]={
   {"GetLayout",ELDBUS_ARGS({"i","parentId"},{"i","depth"},{"as","names"}),
      ELDBUS_ARGS({"u","revision"},{"(ia{sv}av)","layout"}),menu_get_layout,0},
   {"GetGroupProperties",ELDBUS_ARGS({"ai","ids"},{"as","names"}),
      ELDBUS_ARGS({"a(ia{sv})","props"}),menu_get_group_properties,0},
   {"GetProperty",ELDBUS_ARGS({"i","id"},{"s","name"}),
      ELDBUS_ARGS({"v","value"}),menu_get_property,0},
   {"AboutToShow",ELDBUS_ARGS({"i","id"}),ELDBUS_ARGS({"b","needUpdate"}),menu_about_to_show,0},
   {"Event",ELDBUS_ARGS({"i","id"},{"s","eventId"},{"v","data"},{"u","timestamp"}),NULL,menu_event,0},
   {NULL,NULL,NULL,NULL,0}
};
static const Eldbus_Signal menu_signals[]={
   {"LayoutUpdated",ELDBUS_ARGS({"u","revision"},{"i","parent"}),0},
   {NULL,NULL,0}
};
static const Eldbus_Service_Interface_Desc menu_desc={
   "com.canonical.dbusmenu",menu_methods,menu_signals,NULL,NULL,NULL
};
static const Eldbus_Service_Interface_Desc sni_desc={
   SNI_INTERFACE,sni_methods,sni_signals,sni_properties,NULL,NULL
};

static void sni_watcher_changed(void *data,const char *bus,const char *old_id,
   const char *new_id);

static void sni_teardown(Eflmail_Tray *tray)
{
   /* Cancel requests whose replies have not arrived: the shared session
    * connection can outlive the tray and would otherwise dispatch into freed
    * state. A pending being dispatched was already cleared by its callback. */
   if (tray->name_pending) { eldbus_pending_cancel(tray->name_pending); tray->name_pending=NULL; }
   if (tray->host_pending) { eldbus_pending_cancel(tray->host_pending); tray->host_pending=NULL; }
   if (tray->register_pending) { eldbus_pending_cancel(tray->register_pending); tray->register_pending=NULL; }
   tray->registered=0;
   if (tray->connection)
      eldbus_name_owner_changed_callback_del(tray->connection,SNI_WATCHER,
         sni_watcher_changed,tray);
   if (tray->watcher_proxy) { eldbus_proxy_unref(tray->watcher_proxy); tray->watcher_proxy=NULL; }
   if (tray->watcher_object) { eldbus_object_unref(tray->watcher_object); tray->watcher_object=NULL; }
   if (tray->menu_iface) { eldbus_service_interface_unregister(tray->menu_iface); tray->menu_iface=NULL; }
   if (tray->iface) { eldbus_service_interface_unregister(tray->iface); tray->iface=NULL; }
   if (tray->connection) { eldbus_connection_unref(tray->connection); tray->connection=NULL; }
}

/* The SNI host disappeared or refused the item: try the XEmbed protocol once,
 * otherwise report the loss so the application stays reachable. */
static void sni_fallback_or_fail(Eflmail_Tray *tray)
{
   sni_teardown(tray);
   if (xembed_start(tray,NULL)) { tray->kind=0; return; }
   /* No SNI host and no XEmbed manager: the icon can never appear, so the
    * application must know even if the icon was never shown. */
   tray->embedded=0; tray->registered=0;
   if (tray->closed) tray->closed(tray->data);
}

static void sni_watcher_changed(void *data,const char *bus,const char *old_id,
   const char *new_id)
{
   (void)bus;
   Eflmail_Tray *tray=data;
   if (tray->dead||!old_id||!*old_id||(new_id&&*new_id)) return;
   if (tray->registered) report_closed(tray);
   else sni_fallback_or_fail(tray);
}

static void sni_host_check_done(void *data,const Eldbus_Message *message,
   Eldbus_Pending *pending);

static void sni_register_done(void *data,const Eldbus_Message *message,
   Eldbus_Pending *pending)
{
   (void)pending;
   Eflmail_Tray *tray=data;
   if (!tray||tray->dead) return;
   tray->register_pending=NULL;
   const char *name=NULL,*text=NULL;
   if (eldbus_message_error_get(message,&name,&text)) { sni_fallback_or_fail(tray); return; }
   tray->registered=1;
   tray->embedded=1;
   fprintf(stderr,"tray: registered with menu at %s\n",SNI_MENU_PATH);
   /* Tell hosts the layout is ready; some clients wait for this before
    * wiring click events. */
   eldbus_service_signal_emit(tray->menu_iface,0,MENU_REVISION,(int)MENU_ROOT);
}

static void sni_name_done(void *data,const Eldbus_Message *message,
   Eldbus_Pending *pending)
{
   (void)pending;
   Eflmail_Tray *tray=data;
   if (!tray||tray->dead) return;
   tray->name_pending=NULL;
   unsigned result=0;
   if (eldbus_message_error_get(message,NULL,NULL) ||
       !eldbus_message_arguments_get(message,"u",&result) ||
       (result!=ELDBUS_NAME_REQUEST_REPLY_PRIMARY_OWNER &&
        result!=ELDBUS_NAME_REQUEST_REPLY_ALREADY_OWNER)) {
      sni_fallback_or_fail(tray);
      return;
   }
   tray->watcher_object=eldbus_object_get(tray->connection,SNI_WATCHER,SNI_WATCHER_PATH);
   if (tray->watcher_object)
      tray->watcher_proxy=eldbus_proxy_get(tray->watcher_object,SNI_WATCHER);
   if (!tray->watcher_proxy) { sni_fallback_or_fail(tray); return; }
   /* The watcher alone is not enough: only a registered host displays icons.
    * Ask before claiming the slot, so closing the window never hides a
    * process without a reachable icon. */
   tray->host_pending=eldbus_proxy_property_get(tray->watcher_proxy,
      "IsStatusNotifierHostRegistered",sni_host_check_done,tray);
   if (!tray->host_pending) sni_fallback_or_fail(tray);
}

static void sni_host_check_done(void *data,const Eldbus_Message *message,
   Eldbus_Pending *pending)
{
   (void)pending;
   Eflmail_Tray *tray=data;
   if (!tray||tray->dead) return;
   tray->host_pending=NULL;
   Eldbus_Message_Iter *root=eldbus_message_iter_get(message);
   char *signature=root ? eldbus_message_iter_signature_get(root) : NULL;
   int registered=0, ok=0;
   if (signature && !strcmp(signature,"v")) {
      Eldbus_Message_Iter *variant=NULL;
      ok=eldbus_message_arguments_get(message,"v",&variant) &&
         eldbus_message_iter_arguments_get(variant,"b",&registered);
   } else if (signature && !strcmp(signature,"b")) {
      /* eldbus_proxy_property_get already unwraps the variant. */
      ok=eldbus_message_iter_arguments_get(root,"b",&registered);
   }
   free(signature);
   if (eldbus_message_error_get(message,NULL,NULL) || !ok || !registered) {
      sni_fallback_or_fail(tray);
      return;
   }
   tray->register_pending=eldbus_proxy_call(tray->watcher_proxy,
      "RegisterStatusNotifierItem",sni_register_done,tray,-1,"s",tray->sni_name);
   if (!tray->register_pending) sni_fallback_or_fail(tray);
}

/* Returns the tray when the registration is under way, NULL when there is no
 * session bus to use. embedded stays 0 until the watcher confirms. */
static Eflmail_Tray *sni_start(Eflmail_Tray *tray)
{
   if (!getenv("DBUS_SESSION_BUS_ADDRESS")) return NULL;
   tray->connection=eldbus_connection_get(ELDBUS_CONNECTION_TYPE_SESSION);
   if (!tray->connection) return NULL;
   snprintf(tray->sni_name,sizeof tray->sni_name,SNI_NAME_FORMAT,(int)getpid());
   tray->iface=eldbus_service_interface_register(tray->connection,SNI_PATH,&sni_desc);
   if (!tray->iface) { sni_teardown(tray); return NULL; }
   eldbus_service_object_data_set(tray->iface,"tray",tray);
   tray->menu_iface=eldbus_service_interface_register(tray->connection,SNI_MENU_PATH,&menu_desc);
   if (!tray->menu_iface) { sni_teardown(tray); return NULL; }
   eldbus_service_object_data_set(tray->menu_iface,"tray",tray);
   eldbus_name_owner_changed_callback_add(tray->connection,
      SNI_WATCHER,sni_watcher_changed,tray,EINA_FALSE);
   tray->name_pending=eldbus_name_request(tray->connection,tray->sni_name,
      ELDBUS_NAME_REQUEST_FLAG_DO_NOT_QUEUE,sni_name_done,tray);
   if (tray->name_pending) return tray;
   sni_teardown(tray);
   return NULL;
}

static void sni_stop(Eflmail_Tray *tray)
{
   if (tray->connection&&tray->sni_name[0])
      eldbus_name_release(tray->connection,tray->sni_name,NULL,NULL);
   sni_teardown(tray);
}

/* ------------------------------------------------------------------ */
/* Public API                                                          */
/* ------------------------------------------------------------------ */

Eflmail_Tray *eflmail_tray_new(Eflmail_Tray_Activate activate,
   Eflmail_Tray_Toggle toggle,Eflmail_Tray_Quit quit,Eflmail_Tray_Closed closed,
   void *data,char **error)
{
   if (error) *error=NULL;
   Eflmail_Tray *tray=calloc(1,sizeof *tray);
   if (!tray) { fail(error,"Could not allocate the tray icon."); return NULL; }
   tray->activate=activate;
   tray->toggle=toggle;
   tray->quit=quit;
   tray->closed=closed;
   tray->data=data;
   if (!getenv("EFLMAIL_TRAY_XEMBED") && sni_start(tray)) {
      tray->kind=1; /* embedded flips to 1 when the watcher confirms */
      return tray;
   }
   tray->kind=0;
   if (!xembed_start(tray,error)) { free(tray); return NULL; }
   return tray;
}

int eflmail_tray_embedded(const Eflmail_Tray *tray)
{
   return tray ? tray->embedded : 0;
}

void eflmail_tray_free(Eflmail_Tray *tray)
{
   if (!tray) return;
   tray->dead=1;
   if (tray->kind==1) sni_stop(tray);
   else xembed_stop(tray);
   free(tray);
}
