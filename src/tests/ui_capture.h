#include <X11/Xlib.h>
#include <X11/Xutil.h>
static void
snapshot_window(Evas_Object *win, const char *name)
{
   const char *dir = getenv("EFLMAIL_UI_SCREENSHOTS");
   if (!dir) return;
   Display *display = XOpenDisplay(NULL);
   CHECK(display);
   if (!display) return;
   Window window = elm_win_xwindow_get(win);
   XWindowAttributes attr;
   int valid=XGetWindowAttributes(display, window, &attr);
   if (getenv("EFLMAIL_CAPTURE_TRACE")) fprintf(stderr,"Capture %s: valid=%d mapped=%d size=%dx%d\n",name,valid,valid ? attr.map_state : -1,valid ? attr.width : 0,valid ? attr.height : 0);
   CHECK(valid); if (!valid) { XCloseDisplay(display); return; }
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
