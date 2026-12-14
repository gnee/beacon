/* Minimal fixture-only X11 manager: map/configure windows and publish WM_STATE.
 * Xvfb provides an X server, not a WM. Unmanaged windows stay withdrawn in EFL.
 * No decorations, focus injection, user settings or real desktop integration. */
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <stdio.h>
#include <unistd.h>
static int startup_error;
static int startup_errors(Display *display,XErrorEvent *event)
{ (void)display; (void)event; startup_error=1; return 0; }
static int window_errors(Display *display,XErrorEvent *event)
{
   (void)display;
   /* A client may destroy its window before a queued configure is processed. */
   if (event->error_code!=BadWindow) fprintf(stderr,"Fixture WM X11 error %u\n",event->error_code);
   return 0;
}
int main(void)
{
   Display *display=XOpenDisplay(NULL); if (!display) return 2;
   Window root=DefaultRootWindow(display);
   Atom state=XInternAtom(display,"WM_STATE",False);
   XSetErrorHandler(startup_errors);
   XSelectInput(display,root,SubstructureRedirectMask|SubstructureNotifyMask);
   XSync(display,False);
   /* Refuse to replace an existing WM if this is accidentally run on a desktop. */
   if (startup_error) { XCloseDisplay(display); return 3; }
   XSetErrorHandler(window_errors);
   puts("READY"); fflush(stdout); alarm(40);
   for (;;) {
      XEvent event; XNextEvent(display,&event);
      if (event.type==MapRequest) {
         long value[2]={NormalState,None};
         XChangeProperty(display,event.xmaprequest.window,state,state,32,
                         PropModeReplace,(unsigned char *)value,2);
         XMapWindow(display,event.xmaprequest.window);
      } else if (event.type==ConfigureRequest) {
         XConfigureRequestEvent *request=&event.xconfigurerequest;
         XWindowChanges changes={.x=request->x,.y=request->y,.width=request->width,
            .height=request->height,.border_width=request->border_width,
            .sibling=request->above,.stack_mode=request->detail};
         XConfigureWindow(display,request->window,(unsigned)request->value_mask,&changes);
      }
      XFlush(display);
   }
}
