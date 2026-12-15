#define _GNU_SOURCE
#include "tray.h"
#include <Ecore.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TRAY_ICON_SIZE 22
#define TRAY_SELECTION_FORMAT "_NET_SYSTEM_TRAY_S%d"
#define XEMBED_MAPPED 1u

struct _Eflmail_Tray {
   Display *display;
   int screen;
   Window root;
   Window manager;
   Window icon;
   GC gc;
   unsigned long background, foreground;
   Ecore_Fd_Handler *handler;
   Eflmail_Tray_Activate activate;
   Eflmail_Tray_Closed closed;
   void *data;
   int embedded;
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
         if (tray->activate) tray->activate(tray->data,event.xbutton.x_root,event.xbutton.y_root);
      } else if (event.type==ReparentNotify && event.xreparent.window==tray->icon) {
         if (event.xreparent.parent==tray->root) tray->embedded=0;
         else if (!tray->embedded) {
            tray->embedded=1;
            draw_icon(tray);
         }
      } else if (event.type==DestroyNotify && event.xdestroywindow.window==tray->manager) {
         int was_embedded=tray->embedded;
         tray->embedded=0;
         tray->manager=0;
         if (was_embedded && tray->closed) tray->closed(tray->data);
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

Eflmail_Tray *eflmail_tray_new(Eflmail_Tray_Activate activate,
   Eflmail_Tray_Closed closed,void *data,char **error)
{
   if (error) *error=NULL;
   Display *display=XOpenDisplay(NULL);
   if (!display) {
      fail(error,"The tray icon needs an X11 display.");
      return NULL;
   }
   int screen=DefaultScreen(display);
   Window root=RootWindow(display,screen);
   char selection_name[64];
   snprintf(selection_name,sizeof selection_name,TRAY_SELECTION_FORMAT,screen);
   Atom selection=XInternAtom(display,selection_name,False);
   Window manager=selection ? XGetSelectionOwner(display,selection) : None;
   if (!manager || manager==root) {
      fail(error,"No system tray manager is available.");
      XCloseDisplay(display);
      return NULL;
   }
   Eflmail_Tray *tray=calloc(1,sizeof *tray);
   if (!tray) {
      fail(error,"Could not allocate the tray icon.");
      XCloseDisplay(display);
      return NULL;
   }
   tray->display=display;
   tray->screen=screen;
   tray->root=root;
   tray->manager=manager;
   tray->activate=activate;
   tray->closed=closed;
   tray->data=data;
   tray->background=color(display,screen,"#1f4e79",BlackPixel(display,screen));
   tray->foreground=color(display,screen,"#ffffff",WhitePixel(display,screen));
   XSetWindowAttributes attributes;
   memset(&attributes,0,sizeof attributes);
   attributes.background_pixel=tray->background;
   attributes.override_redirect=True;
   attributes.event_mask=ButtonPressMask|ExposureMask|StructureNotifyMask;
   tray->icon=XCreateWindow(display,root,0,0,TRAY_ICON_SIZE,TRAY_ICON_SIZE,0,
      CopyFromParent,InputOutput,CopyFromParent,
      CWBackPixel|CWOverrideRedirect|CWEventMask,&attributes);
   if (!tray->icon) {
      fail(error,"Could not create the tray icon window.");
      XCloseDisplay(display); free(tray); return NULL;
   }
   tray->gc=XCreateGC(display,tray->icon,0,NULL);
   if (!tray->gc) {
      fail(error,"Could not create the tray icon drawing context.");
      XDestroyWindow(display,tray->icon);
      XCloseDisplay(display); free(tray); return NULL;
   }
   Atom xembed_info=XInternAtom(display,"_XEMBED_INFO",False);
   long xembed[2]={0,XEMBED_MAPPED};
   XChangeProperty(display,tray->icon,xembed_info,xembed_info,32,PropModeReplace,
      (unsigned char *)xembed,2);
   XSelectInput(display,manager,StructureNotifyMask);
   XMapWindow(display,tray->icon);
   tray->handler=ecore_main_fd_handler_add(ConnectionNumber(display),ECORE_FD_READ,
      tray_event,tray,NULL,NULL);
   if (!tray->handler) {
      fail(error,"Could not register the tray icon event handler.");
      XDestroyWindow(display,tray->icon);
      XFreeGC(display,tray->gc);
      XCloseDisplay(display); free(tray); return NULL;
   }
   dock(tray);
   return tray;
}

int eflmail_tray_embedded(const Eflmail_Tray *tray)
{
   return tray ? tray->embedded : 0;
}

void eflmail_tray_free(Eflmail_Tray *tray)
{
   if (!tray) return;
   if (tray->handler) ecore_main_fd_handler_del(tray->handler);
   /* Xlib keeps the GC record until XFreeGC; XCloseDisplay does not release it.
    * The icon window itself is a server resource and ends with the connection. */
   if (tray->gc) XFreeGC(tray->display,tray->gc);
   XCloseDisplay(tray->display);
   free(tray);
}
