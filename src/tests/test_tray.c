#include "../tray.h"
#include <Ecore.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"tray check failed: %s\n",#x); failures++; } } while (0)

static int failures;
static int activations, closed, toggles;
static int last_x, last_y;

static void activated(void *data,int x_root,int y_root)
{
   (void)data;
   activations++;
   last_x=x_root;
   last_y=y_root;
}

static void toggled(void *data)
{
   (void)data;
   toggles++;
}

static void quitted(void *data) { (void)data; }

static void manager_closed(void *data)
{
   (void)data;
   closed++;
}

static void pump(int attempts,Eflmail_Tray *tray,int want_embedded,int want_activations,
   int want_closed)
{
   for (int i=0;i<attempts;i++) {
      ecore_main_loop_iterate_may_block(EINA_FALSE);
      if ((!tray || eflmail_tray_embedded(tray)==want_embedded) &&
          activations>=want_activations && closed>=want_closed) return;
   }
}

static XEvent *next_message(Display *display,Window window,Atom opcode)
{
   static XEvent event;
   while (XPending(display)) {
      XNextEvent(display,&event);
      if (event.type==ClientMessage && event.xclient.window==window &&
          (Atom)event.xclient.message_type==opcode) return &event;
   }
   return NULL;
}

int main(void)
{
   assert(ecore_init());
   Display *display=XOpenDisplay(NULL);
   assert(display);
   int screen=DefaultScreen(display);
   Window root=RootWindow(display,screen);
   char name[64];
   snprintf(name,sizeof name,"_NET_SYSTEM_TRAY_S%d",screen);
   Atom selection=XInternAtom(display,name,False);
   Atom opcode=XInternAtom(display,"_NET_SYSTEM_TRAY_OPCODE",False);
   Atom xembed_info=XInternAtom(display,"_XEMBED_INFO",False);
   Window manager=XCreateSimpleWindow(display,root,0,0,200,24,0,0,0);
   XSetSelectionOwner(display,selection,manager,CurrentTime);
   XSync(display,False);
   CHECK(XGetSelectionOwner(display,selection)==manager);

   char *error=NULL;
   Eflmail_Tray *tray=eflmail_tray_new(activated,toggled,quitted,manager_closed,NULL,&error);
   CHECK(tray && !error);
   if (!tray) { if (error) fprintf(stderr,"tray_new: %s\n",error); free(error); return 1; }
   CHECK(!eflmail_tray_embedded(tray));
   XSync(display,False);
   XEvent *dock=next_message(display,manager,opcode);
   CHECK(dock);
   Window icon=0;
   if (dock) {
      CHECK(dock->xclient.format==32);
      CHECK(dock->xclient.data.l[1]==0);
      icon=(Window)dock->xclient.data.l[2];
      CHECK(icon);
   }
   CHECK(icon);
   Atom type=0;
   int format=0;
   unsigned long count=0,after=0;
   unsigned char *property=NULL;
   CHECK(XGetWindowProperty(display,icon,xembed_info,0,2,False,AnyPropertyType,&type,
      &format,&count,&after,&property)==Success);
   CHECK(type==xembed_info && format==32 && count==2 && property);
   if (property) {
      unsigned long *values=(unsigned long *)property;
      CHECK(values[0]==0 && values[1]==1);
      XFree(property);
   }

   XReparentWindow(display,icon,manager,0,0);
   XSync(display,False);
   pump(200,tray,1,0,0);
   CHECK(eflmail_tray_embedded(tray));
   CHECK(activations==0 && closed==0);

   XEvent click;
   memset(&click,0,sizeof click);
   click.xbutton.type=ButtonPress;
   click.xbutton.display=display;
   click.xbutton.window=icon;
   click.xbutton.root=root;
   click.xbutton.x=5;
   click.xbutton.y=5;
   click.xbutton.x_root=640;
   click.xbutton.y_root=401;
   click.xbutton.button=1;
   click.xbutton.same_screen=True;
   CHECK(XSendEvent(display,icon,False,ButtonPressMask,&click));
   XSync(display,False);
   pump(200,tray,1,0,0);
   CHECK(toggles==1 && activations==0);
   click.xbutton.button=3;
   CHECK(XSendEvent(display,icon,False,ButtonPressMask,&click));
   XSync(display,False);
   pump(200,tray,1,1,0);
   CHECK(activations==1);
   CHECK(last_x==640 && last_y==401);

   XDestroyWindow(display,manager);
   XSync(display,False);
   pump(200,tray,0,1,1);
   CHECK(closed==1);
   eflmail_tray_free(tray);
   free(error); error=NULL;

   tray=eflmail_tray_new(activated,toggled,quitted,manager_closed,NULL,&error);
   CHECK(!tray && error);
   free(error); error=NULL;
   XCloseDisplay(display);
   ecore_shutdown();
   return failures ? 1 : 0;
}
