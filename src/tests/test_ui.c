/* Exercise the actual widget selection/close callbacks with offline fixtures.
 * Include the UI implementation to inspect state without a production test API. */
#include "../ui.c"
#include <X11/Xlib.h>
#include <X11/Xutil.h>

static int failures, phase;
#define CHECK(x) do { if (!(x)) { failures++; fprintf(stderr, "UI check failed: %s\n", #x); } } while (0)

static void
snapshot(const char *name)
{
   const char *dir = getenv("EFLMAIL_UI_SCREENSHOTS");
   if (!dir) return;
   Display *display = XOpenDisplay(NULL);
   CHECK(display);
   if (!display) return;
   Window window = elm_win_xwindow_get(app.win);
   XWindowAttributes attr;
   XGetWindowAttributes(display, window, &attr);
   XImage *img = XGetImage(display, window, 0, 0, attr.width, attr.height, AllPlanes, ZPixmap);
   CHECK(img);
   if (img)
   {
      char *path = NULL;
      asprintf(&path, "%s/%s.ppm", dir, name);
      FILE *file = fopen(path, "wb");
      CHECK(file);
      if (file)
      {
         fprintf(file, "P6\n%d %d\n255\n", attr.width, attr.height);
         for (int y = 0; y < attr.height; y++)
            for (int x = 0; x < attr.width; x++)
            {
               unsigned long pixel = XGetPixel(img, x, y);
               unsigned char rgb[] = {(pixel >> 16) & 255, (pixel >> 8) & 255, pixel & 255};
               fwrite(rgb, 1, 3, file);
            }
         fclose(file);
      }
      free(path);
      XDestroyImage(img);
   }
   XCloseDisplay(display);
}

static Eina_Bool
exercise(void *data)
{
   (void)data;
   switch (phase++)
   {
      case 0:
      {
         int w, h;
         evas_object_geometry_get(app.messages, NULL, NULL, &w, &h);
         if (getenv("EFLMAIL_UI_SCREENSHOTS")) CHECK(w > 200 && h > 300);
         fprintf(stderr, "Message area: %d x %d\n", w, h);
         CHECK(strstr(elm_entry_entry_get(app.reader), "Welcome to eflmail"));
         snapshot("offline-inbox");
         Elm_Object_Item *second = elm_genlist_item_next_get(elm_genlist_first_item_get(app.messages));
         CHECK(second);
         elm_genlist_item_selected_set(second, EINA_TRUE);
         break;
      }
      case 1:
         CHECK(strstr(elm_entry_entry_get(app.reader), "Weekly report"));
         char *plain = elm_entry_markup_to_utf8(elm_entry_entry_get(app.reader));
         CHECK(plain && strstr(plain, "- IMAP IDLE available"));
         free(plain);
         snapshot("offline-second-message");
         elm_list_item_selected_set(elm_list_item_next(elm_list_first_item_get(app.folder_list)), EINA_TRUE);
         break;
      case 2:
         CHECK(app.current_folder == 1);
         CHECK(strstr(elm_entry_entry_get(app.reader), "Unfinished draft body"));
         on_account_clicked(&app, NULL, NULL);
         break;
      case 3:
      {
         CHECK(app.account_popup);
         snapshot("offline-account");
         Evas_Object *close = elm_object_part_content_get(app.account_popup, "button1");
         CHECK(close);
         evas_object_smart_callback_call(close, "clicked", NULL);
         CHECK(!app.account_popup);
         break;
      }
      case 4:
         /* Send the actual WM protocol rather than synthesizing a smart signal. */
         Display *display = XOpenDisplay(NULL);
         CHECK(display);
         if (display)
         {
            XEvent event = {0};
            event.xclient.type = ClientMessage;
            event.xclient.window = elm_win_xwindow_get(app.win);
            event.xclient.message_type = XInternAtom(display, "WM_PROTOCOLS", False);
            event.xclient.format = 32;
            event.xclient.data.l[0] = XInternAtom(display, "WM_DELETE_WINDOW", False);
            event.xclient.data.l[1] = CurrentTime;
            XSendEvent(display, event.xclient.window, False, NoEventMask, &event);
            XFlush(display);
            XCloseDisplay(display);
         }
         return ECORE_CALLBACK_CANCEL;
   }
   return ECORE_CALLBACK_RENEW;
}

static Eina_Bool
exercise_live(void *data)
{
   (void)data;
   static int ticks;
   if (++ticks > 20)
   {
      CHECK(0 && "live UI deadline");
      evas_object_del(app.win);
      return ECORE_CALLBACK_CANCEL;
   }
   if (app.busy || !app.live_count) return ECORE_CALLBACK_RENEW;
   switch (phase)
   {
      case 0:
         if (app.message_count != 2) return ECORE_CALLBACK_RENEW;
         CHECK(strstr(elm_entry_entry_get(app.reader), "Fixture &lt;subject&gt;"));
         CHECK(strstr(elm_entry_entry_get(app.reader), "Body 1: café"));
         snapshot("live-inbox");
         elm_genlist_item_selected_set(elm_genlist_item_next_get(
            elm_genlist_first_item_get(app.messages)), EINA_TRUE);
         phase++;
         break;
      case 1:
         CHECK(strstr(elm_entry_entry_get(app.reader), "Second fixture"));
         CHECK(strstr(elm_entry_entry_get(app.reader), "Body 2: café"));
         snapshot("live-second-message");
         /* Re-select the first message; the mock asserts no third body fetch. */
         elm_genlist_item_selected_set(elm_genlist_first_item_get(app.messages), EINA_TRUE);
         CHECK(strstr(elm_entry_entry_get(app.reader), "Body 1: café"));
         elm_list_item_selected_set(elm_list_item_next(elm_list_first_item_get(app.folder_list)), EINA_TRUE);
         phase++;
         break;
      case 2:
         if (app.message_count != 0) return ECORE_CALLBACK_RENEW;
         CHECK(strstr(elm_entry_entry_get(app.reader), "no messages"));
         on_account_clicked(&app, NULL, NULL);
         phase++;
         break;
      case 3:
         CHECK(app.account_popup);
         CHECK(app.account_summary && strstr(app.account_summary, "127.0.0.1"));
         snapshot("live-account");
         evas_object_smart_callback_call(elm_object_part_content_get(app.account_popup, "button1"), "clicked", NULL);
         CHECK(!app.account_popup);
         phase++;
         break;
      case 4:
         /* Reuse the WM_DELETE_WINDOW check from the offline scenario. */
         return exercise(NULL);
   }
   return ECORE_CALLBACK_RENEW;
}

static Eina_Bool
exercise_live_monitor(void *data)
{
   (void)data;
   static int ticks;
   if (++ticks > 20)
   {
      CHECK(0 && "unsolicited UI update deadline");
      evas_object_del(app.win);
      return ECORE_CALLBACK_CANCEL;
   }
   if (app.busy || app.message_count != 3 || app.requested_uid) return ECORE_CALLBACK_RENEW;
   if (phase == 0)
   {
      CHECK(app.selected_uid == 1);
      CHECK(!strcmp(app.live_messages[2].subject, "New fixture"));
      elm_genlist_item_selected_set(elm_genlist_last_item_get(app.messages), EINA_TRUE);
      phase = 1;
   }
   else if (phase == 1)
   {
      CHECK(app.selected_uid == 99);
      CHECK(strstr(elm_entry_entry_get(app.reader), "Body 99: café"));
      snapshot("live-unsolicited-message");
      phase = 4;
      return exercise(NULL);
   }
   return ECORE_CALLBACK_RENEW;
}

EAPI_MAIN int
elm_main(int argc, char **argv)
{
   int demo = argc == 2 && !strcmp(argv[1],"--demo");
   ecore_timer_add(0.35,demo ? exercise : argc > 2 ? exercise_live_monitor : exercise_live,NULL);
   eflmail_ui_run(argc > 2 ? 2 : argc,argv);
   CHECK(phase == 5);
   return failures ? 1 : 0;
}
ELM_MAIN()
