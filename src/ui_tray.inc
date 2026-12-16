/* Tray menu, hide-on-close lifecycle and explicit quit. This file is included
 * by ui.c after the application state and main_close_requested() exist.
 * Tray, menu and quitting belong to the primary context: these callbacks run
 * from raw Ecore fd handlers, so they never follow current_app. */

static void tray_menu_close(void)
{
   if (primary_app.tray_menu) {
      evas_object_del(primary_app.tray_menu);
      primary_app.tray_menu=NULL;
   }
}

static void tray_menu_hidden(void *data, Evas_Object *obj, void *event)
{
   (void)data; (void)obj; (void)event;
   tray_menu_close();
}

static void tray_show_hide(void *data, Evas_Object *obj, void *event)
{
   (void)data; (void)obj; (void)event;
   tray_menu_close();
   if (evas_object_visible_get(primary_app.win)) evas_object_hide(primary_app.win);
   else eflmail_ui_activate();
}

/* XEmbed left-click or the native SNI Show / Hide menu entry. */
static void tray_toggle(void *data)
{
   (void)data;
   tray_menu_close();
   if (evas_object_visible_get(primary_app.win)) evas_object_hide(primary_app.win);
   else eflmail_ui_activate();
}

static void tray_quit(void *data, Evas_Object *obj, void *event)
{
   (void)data; (void)obj; (void)event;
   tray_menu_close();
   primary_app.quitting=1;
   main_close_requested(&primary_app,NULL,NULL);
}

static Evas_Object *tray_menu_button(Evas_Object *box, const char *label,
   void (*clicked)(void *, Evas_Object *, void *))
{
   Evas_Object *button = elm_button_add(box);
   elm_object_text_set(button, label);
   evas_object_size_hint_weight_set(button, EVAS_HINT_EXPAND, 0.0);
   evas_object_size_hint_align_set(button, EVAS_HINT_FILL, EVAS_HINT_FILL);
   evas_object_smart_callback_add(button, "clicked", clicked, NULL);
   evas_object_show(button);
   elm_box_pack_end(box, button);
   return button;
}

static void tray_menu_show(int x_root, int y_root)
{
   tray_menu_close();
   Evas_Object *win = elm_win_add(NULL, "Eflmail", ELM_WIN_UTILITY);
   if (!win) return;
   elm_win_title_set(win,"Beacon");
   elm_win_override_set(win, EINA_TRUE);
   elm_win_borderless_set(win, EINA_TRUE);
   elm_win_autodel_set(win, EINA_FALSE);
   evas_object_smart_callback_add(win, "unfocused", tray_menu_hidden, NULL);

   Evas_Object *box = elm_box_add(win);
   elm_box_padding_set(box, 6, 6);
   tray_menu_button(box, evas_object_visible_get(primary_app.win) ? "Hide" : "Show", tray_show_hide);
   tray_menu_button(box, "Quit", tray_quit);
   evas_object_show(box);
   elm_win_resize_object_add(win, box);

   int width = 150, height = 88;
   evas_object_resize(win, width, height);
   int screen_x = 0, screen_y = 0, screen_w = 0, screen_h = 0;
   elm_win_screen_size_get(win, &screen_x, &screen_y, &screen_w, &screen_h);
   (void)screen_x; (void)screen_y;
   if (screen_w > 0 && x_root > screen_w - width) x_root = screen_w - width;
   if (screen_h > 0 && y_root > screen_h - height) y_root = screen_h - height;
   if (x_root < 0) x_root = 0;
   if (y_root < 0) y_root = 0;
   evas_object_move(win, x_root, y_root);
   evas_object_show(win);
   elm_win_activate(win);
   fprintf(stderr,"tray: menu window shown at %d,%d\n",x_root,y_root);
   primary_app.tray_menu = win;
}

static void tray_activated(void *data, int x_root, int y_root)
{
   (void)data;
   tray_menu_show(x_root, y_root);
}

/* dbusmenu "Quit" entry: same barriers as the Elementary menu item. */
static void tray_quit_cb(void *data)
{
   (void)data;
   tray_quit(NULL, NULL, NULL);
}

static void tray_lost(void *data)
{
   (void)data;
   /* The manager is gone: never strand a hidden application without its
    * tray icon, whatever account context was current when this fired. */
   primary_app.tray_lost = 1;
   tray_menu_close();
   if (!evas_object_visible_get(primary_app.win)) eflmail_ui_activate();
}
