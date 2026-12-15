/* Exercise the C4 lifecycle against the real ui.c callbacks: hide-on-close
 * with a tray manager, activation, tray menu, manager loss and explicit Quit.
 * The fake tray manager only owns the selection; no desktop session is used. */
#include "../ui.c"
#include <X11/Xlib.h>
#include <X11/Xatom.h>

static int failures, phase, fallback;
#define CHECK(x) do { if (!(x)) { failures++; fprintf(stderr,"lifecycle check failed: %s\n",#x); } } while (0)

static Display *fake_display;
static Window fake_manager;

static void fake_tray_start(void)
{
   fake_display=XOpenDisplay(NULL);
   CHECK(fake_display);
   if (!fake_display) return;
   int screen=DefaultScreen(fake_display);
   char name[64];
   snprintf(name,sizeof name,"_NET_SYSTEM_TRAY_S%d",screen);
   Atom selection=XInternAtom(fake_display,name,False);
   fake_manager=XCreateSimpleWindow(fake_display,RootWindow(fake_display,screen),
      0,0,120,24,0,0,0);
   XSetSelectionOwner(fake_display,selection,fake_manager,CurrentTime);
   XSync(fake_display,False);
   CHECK(XGetSelectionOwner(fake_display,selection)==fake_manager);
}

static void fake_tray_stop(void)
{
   if (fake_display) XCloseDisplay(fake_display);
   fake_display=NULL;
}

static Eina_Bool exercise(void *data)
{
   (void)data;
   switch (phase++) {
      case 0:
         if (fallback) {
            CHECK(!app.tray);
            main_close_requested(&app,NULL,NULL);
            return ECORE_CALLBACK_CANCEL;
         }
         CHECK(app.tray);
         CHECK(!app.tray_lost);
         main_close_requested(&app,NULL,NULL);
         CHECK(!evas_object_visible_get(app.win));
         CHECK(!app.quitting);
         break;
      case 1:
         CHECK(!evas_object_visible_get(app.win));
         eflmail_ui_activate();
         CHECK(evas_object_visible_get(app.win));
         CHECK(!app.quitting);
         break;
      case 2:
         tray_menu_show(640,401);
         CHECK(app.tray_menu);
         CHECK(evas_object_visible_get(app.tray_menu));
         break;
      case 3:
         CHECK(app.tray_menu);
         CHECK(evas_object_visible_get(app.tray_menu));
         tray_menu_close();
         CHECK(!app.tray_menu);
         break;
      case 4:
         /* A Quit aborted by a failed contact or draft save must not leave the
          * application quitting: closing hides again and activation still
          * raises the window. */
         evas_object_hide(app.win);
         app.quitting=1;app.close_after_contacts=1;
         contacts_save_failed(&app,NULL,NULL);
         CHECK(!app.quitting && !app.close_after_contacts);
         app.quitting=1;app.close_after_compose=1;
         compose_save_failed(&app,NULL,NULL);
         CHECK(!app.quitting && !app.close_after_compose);
         eflmail_ui_activate();
         CHECK(evas_object_visible_get(app.win));
         main_close_requested(&app,NULL,NULL);
         CHECK(!evas_object_visible_get(app.win));
         CHECK(!app.quitting);
         break;
      case 5:
         evas_object_hide(app.win);
         tray_lost(&app);
         CHECK(app.tray_lost);
         CHECK(evas_object_visible_get(app.win));
         break;
      case 6:
         tray_quit(&app,NULL,NULL);
         break;
      default:
         return ECORE_CALLBACK_CANCEL;
   }
   return ECORE_CALLBACK_RENEW;
}

EAPI_MAIN int
elm_main(int argc, char **argv)
{
   fallback=argc==2 && !strcmp(argv[1],"--fallback");
   if (!fallback) fake_tray_start();
   ecore_timer_add(0.15,exercise,NULL);
   char *args[]={argv[0],"--demo",NULL};
   int rc=eflmail_ui_run(2,args);
   if (!fallback) fake_tray_stop();
   CHECK(phase==(fallback ? 1 : 7));
   if (!fallback) CHECK(app.quitting);
   CHECK(!app.conn);
   CHECK(!html_workers);
   return (failures || rc) ? 1 : 0;
}
ELM_MAIN()
