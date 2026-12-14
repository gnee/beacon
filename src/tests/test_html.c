#define main html_helper_main
#include "../html_view.c"
#undef main
/* Keep the surface stdout protocol free of fixture diagnostics. */
#define printf(...) fprintf(stderr,__VA_ARGS__)
#include <jsc/jsc.h>
#include <gdk/gdkx.h>
#include <X11/extensions/XTest.h>
#include <X11/keysym.h>
static int failures,phase,ticks,probe_pending,probes,snapshot_done;
static const char *scenario,*capture;
static double css_scale=1;
static int scroll_done,scroll_expect_green,cid_left=-1,cid_right=-1;
#define CHECK(x) do { if (!(x)) { failures++; fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); } } while (0)
static void snap_done(GObject *source,GAsyncResult *result,gpointer data)
{
   (void)data; GError *error=NULL; cairo_surface_t *surface=webkit_web_view_get_snapshot_finish(WEBKIT_WEB_VIEW(source),result,&error);
   CHECK(surface && !error);
   if (surface) {
      CHECK(cairo_surface_get_type(surface)==CAIRO_SURFACE_TYPE_IMAGE);
      cairo_surface_flush(surface);
      int width=cairo_image_surface_get_width(surface),height=cairo_image_surface_get_height(surface),stride=cairo_image_surface_get_stride(surface);
      unsigned char *pixels=cairo_image_surface_get_data(surface); int left=width,right=-1;
      for (int y=0;y<height;y++) for (int x=0;x<width;x++) {
         guint32 pixel=0; memcpy(&pixel,pixels+y*stride+x*4,4);
         if ((pixel&0xffffff)==0x42a072) { if (x<left) left=x; if (x>right) right=x; }
      }
      CHECK(right>=left && width>0);
      cid_left=left; cid_right=right;
      if (right>=left && width>0) css_scale=(right-left+1)/64.0*gtk_widget_get_allocated_width(GTK_WIDGET(reader.view))/width;
      printf("CSS_TO_WIDGET_SCALE %.4f\n",css_scale); fflush(stdout);
      if (capture) CHECK(cairo_surface_write_to_png(surface,capture)==CAIRO_STATUS_SUCCESS);
      cairo_surface_destroy(surface);
   }
   g_clear_error(&error); snapshot_done=1;
}
static void scroll_done_cb(GObject *source,GAsyncResult *result,gpointer data)
{
   (void)data; GError *error=NULL; unsigned green=0;
   cairo_surface_t *surface=webkit_web_view_get_snapshot_finish(WEBKIT_WEB_VIEW(source),result,&error);
   CHECK(surface && !error);
   if (surface && cairo_surface_get_type(surface)==CAIRO_SURFACE_TYPE_IMAGE) {
      cairo_surface_flush(surface); unsigned char *pixels=cairo_image_surface_get_data(surface);
      int w=cairo_image_surface_get_width(surface),h=cairo_image_surface_get_height(surface),stride=cairo_image_surface_get_stride(surface);
      CHECK(cid_left>=0 && cid_right>=cid_left && cid_right<w);
      /* Remote fixture images/background share the green raster. Only the
       * original CID columns prove that this particular image scrolled away. */
      for (int y=0;y<h;y++) for (int x=cid_left;x>=0 && x<=cid_right && x<w;x++) {
         guint32 pixel=0; memcpy(&pixel,pixels+y*stride+x*4,4); if ((pixel&0xffffff)==0x42a072) green++;
      }
   }
   fprintf(stderr,"SCROLL_PIXELS expected_green=%d actual_green=%u view_focus=%d top_focus=%d\n",scroll_expect_green,green,gtk_widget_has_focus(GTK_WIDGET(reader.view)),gtk_window_has_toplevel_focus(GTK_WINDOW(reader.window)));
   CHECK(scroll_expect_green ? green>400 : !green);
   if (surface) cairo_surface_destroy(surface);
   g_clear_error(&error); scroll_done=1;
}
static void native_page_key(Reader *r,KeySym key)
{
   GdkWindow *window=gtk_widget_get_window(r->window);
   Display *display=GDK_DISPLAY_XDISPLAY(gdk_window_get_display(window));
   Window focused=0; int revert=0; XGetInputFocus(display,&focused,&revert);
   fprintf(stderr,"SCROLL_KEY native_focus=%lu plug=%lu view_focus=%d top_focus=%d\n",focused,GDK_WINDOW_XID(window),gtk_widget_has_focus(GTK_WIDGET(r->view)),gtk_window_has_toplevel_focus(GTK_WINDOW(r->window)));
   KeyCode code=XKeysymToKeycode(display,key); CHECK(code);
   CHECK(XTestFakeKeyEvent(display,code,True,CurrentTime)); CHECK(XTestFakeKeyEvent(display,code,False,CurrentTime)); XSync(display,False);
}
static void probe_done(GObject *source,GAsyncResult *result,gpointer data)
{
   (void)data; GError *error=NULL; JSCValue *v=webkit_web_view_evaluate_javascript_finish(WEBKIT_WEB_VIEW(source),result,&error);
   /* The production JS-off setting also rejects trusted API evaluation. Do
    * not weaken it just to inspect the test document. Layout is captured. */
   CHECK(!v && error && strstr(error->message,"Cannot execute JavaScript"));
   if (v) g_object_unref(v);
   g_clear_error(&error); probe_pending=0; probes++;
}
static void test_action(Reader *r,const char *action)
{
   if (r->surface) {
      json_object *event=json_object_new_object();
      json_object_object_add(event,"type",json_object_new_string("test-action"));
      json_object_object_add(event,"action",json_object_new_string(action));
      puts(json_object_to_json_string_ext(event,JSON_C_TO_STRING_PLAIN)); fflush(stdout); json_object_put(event);
   } else if (!strcmp(action,"load-images")) gtk_button_clicked(GTK_BUTTON(r->remote_button));
   else if (!strcmp(action,"open-link")) gtk_button_clicked(GTK_BUTTON(r->link_button));
   else gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(r->trust_button),!strcmp(action,"trust"));
}
static gboolean exercise(gpointer data)
{
   Reader *r=data; ticks++;
   if (!strcmp(scenario,"missing-filter") && r->failed) { CHECK(!r->ready && !r->cid_hits && !r->remote); phase=2; gtk_widget_destroy(r->window); return G_SOURCE_REMOVE; }
   if (failures || r->failed || ticks>400) { CHECK(!r->failed && ticks<=400); gtk_widget_destroy(r->window); return G_SOURCE_REMOVE; }
   if (!r->loaded || r->handshake || probe_pending) return G_SOURCE_CONTINUE;
   if (!phase) {
      CHECK(r->ready && webkit_web_context_get_sandbox_enabled(r->context));
      CHECK(!webkit_settings_get_enable_javascript(webkit_web_view_get_settings(r->view)));
      CHECK(r->remote==(!strcmp(scenario,"trusted") || !strcmp(scenario,"revoke")));
      printf("HTML_READY\n"); fflush(stdout);
      probe_pending=1;
      const char *js="JSON.stringify({table:document.querySelector('table').getBoundingClientRect().width>400,cid:document.getElementById('cid').naturalWidth==16,script:!!window.scriptRan,file:document.getElementById('local').naturalWidth>0})";
      webkit_web_view_evaluate_javascript(r->view,js,-1,NULL,NULL,NULL,probe_done,NULL); phase=1; ticks=0;
   } else if (phase==1 && probes && ticks>((!strcmp(scenario,"once") || !strcmp(scenario,"capture")) ? 160 : 20)) {
      CHECK(!r->link && !r->automatic_navigations);
      if (capture) {
         GdkWindow *w=gtk_widget_get_window(r->window); GdkPixbuf *pix=gdk_pixbuf_get_from_window(w,0,0,gtk_widget_get_allocated_width(r->window),gtk_widget_get_allocated_height(r->window));
         CHECK(pix);
         if (pix) {
            /* Encode raw desktop pixels without consulting the test's deliberately
             * isolated image-plugin/application registry. */
            char *path=g_strconcat(capture,".window.ppm",NULL); FILE *file=fopen(path,"wb"); CHECK(file);
            int width=gdk_pixbuf_get_width(pix),height=gdk_pixbuf_get_height(pix),channels=gdk_pixbuf_get_n_channels(pix),stride=gdk_pixbuf_get_rowstride(pix);
            const guchar *pixels=gdk_pixbuf_read_pixels(pix);
            if (file) {
               fprintf(file,"P6\n%d %d\n255\n",width,height);
               for (int y=0;y<height;y++) for (int x=0;x<width;x++) CHECK(fwrite(pixels+y*stride+x*channels,1,3,file)==3);
               CHECK(!fclose(file));
            }
            g_free(path); g_object_unref(pix);
         }
      }
      if (!snapshot_done) { snapshot_done=-1; webkit_web_view_get_snapshot(r->view,WEBKIT_SNAPSHOT_REGION_VISIBLE,WEBKIT_SNAPSHOT_OPTIONS_NONE,NULL,snap_done,NULL); phase=2; }
      else phase=2;
   } else if (phase==2 && snapshot_done>=0) {
      CHECK(r->cid_hits>0);

      if (!strcmp(scenario,"optin") || !strcmp(scenario,"once")) {
         gtk_window_present(GTK_WINDOW(r->window)); gdk_window_raise(gtk_widget_get_window(r->window));
         gdk_window_focus(gtk_widget_get_window(r->window),GDK_CURRENT_TIME); phase=9; ticks=0;

      }
      else if (!strcmp(scenario,"revoke")) { test_action(r,"revoke"); phase=8; ticks=0; }
      else if (!strcmp(scenario,"trusted")) { CHECK(r->remote && r->approved); gtk_widget_destroy(r->window); return G_SOURCE_REMOVE; }
      else { CHECK(!r->remote); if (r->offline) { test_action(r,"load-images"); CHECK(!r->remote && !r->handshake); } gtk_widget_destroy(r->window); return G_SOURCE_REMOVE; }
   } else if (phase==9 && ticks>10) {
         gint x=0,y=0; CHECK(gtk_widget_translate_coordinates(GTK_WIDGET(r->view),r->window,(gint)(100*css_scale),(gint)(250*css_scale),&x,&y));
         printf("NATIVE_WINDOW_POINT %d %d; VIEW_OWNS_WINDOW %d; ACTIVE %d; TOP_FOCUS %d; VIEW_FOCUS %d\n",x,y,gtk_widget_get_has_window(GTK_WIDGET(r->view)),gtk_window_is_active(GTK_WINDOW(r->window)),gtk_window_has_toplevel_focus(GTK_WINDOW(r->window)),gtk_widget_has_focus(GTK_WIDGET(r->view))); fflush(stdout);
         GdkWindow *window=gtk_widget_get_window(r->window); gint ox=0,oy=0; gdk_window_get_origin(window,&ox,&oy);
         Display *display=GDK_DISPLAY_XDISPLAY(gdk_window_get_display(window));
         CHECK(XTestFakeMotionEvent(display,-1,ox+x,oy+y,CurrentTime));
         CHECK(XTestFakeButtonEvent(display,1,True,CurrentTime)); CHECK(XTestFakeButtonEvent(display,1,False,CurrentTime)); XSync(display,False);
         phase=7; ticks=0;
   } else if (phase==7 && ticks>10) {
      if (!r->link) fprintf(stderr,"After click ACTIVE=%d TOP_FOCUS=%d VIEW_FOCUS=%d\n",gtk_window_is_active(GTK_WINDOW(r->window)),gtk_window_has_toplevel_focus(GTK_WINDOW(r->window)),gtk_widget_has_focus(GTK_WIDGET(r->view)));
      CHECK(r->link && strstr(r->link,"/external") && (r->surface || gtk_widget_get_sensitive(r->link_button)));
      const char *record=getenv("EFLMAIL_HANDLER_RECORD");
      if (record) { CHECK(!g_file_test(record,G_FILE_TEST_EXISTS)); test_action(r,"open-link"); phase=10; ticks=0; }
      else { test_action(r,"load-images"); phase=3; ticks=0; }
   } else if (phase==10) {
      char *uri=NULL;
      if (g_file_get_contents(getenv("EFLMAIL_HANDLER_RECORD"),&uri,NULL,NULL)) {
         char *wanted=g_strconcat(r->link,"\n",NULL); CHECK(!strcmp(uri,wanted)); g_free(wanted); g_free(uri);
         test_action(r,"load-images"); phase=3; ticks=0;
      }
   } else if (phase==8 && ticks>10 && (!r->preference_busy)) {
      GKeyFile *file=preferences_read(r->prefs); CHECK(!g_key_file_get_boolean(file,"Approved",r->trust_key,NULL)); g_key_file_unref(file);
      gtk_widget_destroy(r->window); return G_SOURCE_REMOVE;
   } else if (phase==3 && r->remote && ticks>20) {
      if (!strcmp(scenario,"once")) {
         if (r->socket_id) { gtk_widget_grab_focus(GTK_WIDGET(r->view)); phase=11; ticks=0; }
         else { gtk_widget_destroy(r->window); return G_SOURCE_REMOVE; }
      } else {
         CHECK(r->loaded); test_action(r,"trust"); phase=4; ticks=0;
      }
   } else if (phase==11 && ticks>10) {
      native_page_key(r,XK_Next); phase=12; ticks=0;
   } else if (phase==12 && ticks>10) {
      scroll_expect_green=0; scroll_done=0;
      webkit_web_view_get_snapshot(r->view,WEBKIT_SNAPSHOT_REGION_VISIBLE,WEBKIT_SNAPSHOT_OPTIONS_NONE,NULL,scroll_done_cb,NULL); phase=13;
   } else if (phase==13 && scroll_done) {
      native_page_key(r,XK_Prior); phase=14; ticks=0;
   } else if (phase==14 && ticks>10) {
      scroll_expect_green=1; scroll_done=0;
      webkit_web_view_get_snapshot(r->view,WEBKIT_SNAPSHOT_REGION_VISIBLE,WEBKIT_SNAPSHOT_OPTIONS_NONE,NULL,scroll_done_cb,NULL); phase=15;
   } else if (phase==15 && scroll_done) {
      gtk_widget_destroy(r->window); return G_SOURCE_REMOVE;
   } else if (phase==4 && ticks>10 && (!r->preference_busy)) {
      GKeyFile *file=preferences_read(r->prefs); CHECK(g_key_file_get_boolean(file,"Approved",r->trust_key,NULL)); g_key_file_unref(file);
      struct stat st; CHECK(!lstat(r->prefs,&st) && (st.st_mode&0777)==0600); gtk_widget_destroy(r->window); return G_SOURCE_REMOVE;
   }
   return G_SOURCE_CONTINUE;
}
static void resource_failed(WebKitWebResource *resource,GError *error,gpointer data)
{ (void)data; fprintf(stderr,"Resource failed: %s (%s)\n",webkit_web_resource_get_uri(resource),error->message); }
static void resource_started(WebKitWebView *view,WebKitWebResource *resource,WebKitURIRequest *request,gpointer data)
{ (void)view; (void)request; (void)data; g_signal_connect(resource,"failed",G_CALLBACK(resource_failed),NULL); }
int main(int argc,char **argv)
{
   gboolean embedded=argc==4 && (!strcmp(argv[2],"--embed") || !strcmp(argv[2],"--surface"));
   reader.surface=embedded && !strcmp(argv[2],"--surface");
   if (!embedded && argc!=5) return 2;
   char *directory=g_strdup(embedded ? argv[1] : argv[2]);
   if (embedded) {
      reader.socket_id=(guint32)g_ascii_strtoull(argv[3],NULL,10); CHECK(reader.socket_id);
      if (reader.surface) CHECK(surface_bundle(&reader));
      else {
      GString *input=g_string_new(NULL); char buffer[8192]; size_t n;
      while ((n=fread(buffer,1,sizeof buffer,stdin))) { CHECK(input->len+n<=96*1024*1024); if (failures) break; g_string_append_len(input,buffer,n); }
      CHECK(!ferror(stdin) && bundle_read(&reader,input->str,input->len)); g_string_free(input,TRUE);
      }
      const char *cases[]={"once","blocked-again","optin","trusted","other-sender","other-account","offline","revoke","revoked","missing-filter"};
      scenario=NULL;
      for (size_t i=0;i<sizeof cases/sizeof cases[0];i++) {
         char *marker=g_strdup_printf("<!-- embedded-test-case:%s -->",cases[i]);
         if (reader.html && strstr(reader.html,marker)) scenario=cases[i];
         g_free(marker);
      }
      CHECK(scenario);
      /* Production worker strips EFLMAIL_ variables. Recover only this test's
       * synthetic recorder path from its mandatory private handler registry. */
      char *name=g_path_get_basename(g_get_user_config_dir()); CHECK(!strcmp(name,"handler-config")); g_free(name);
      char *record=g_build_filename(g_get_user_config_dir(),"..","handler-record.txt",NULL);
      if (!failures) g_setenv("EFLMAIL_HANDLER_RECORD",record,TRUE);
      g_free(record);
      argc=1; argv[1]=NULL;
   } else {
      scenario=argv[3]; capture=strcmp(argv[4],"-") ? argv[4] : NULL;
      char *json=NULL; gsize n=0; CHECK(g_file_get_contents(argv[1],&json,&n,NULL)); CHECK(bundle_read(&reader,json,n)); g_free(json);
   }
   if (failures) { g_free(directory); reader_clear(&reader); return 1; }
   reader_preferences(&reader,directory); gtk_init(&argc,&argv); char *filter=filter_directory();
   reader_start(&reader,!strcmp(scenario,"missing-filter") ? directory : filter);
   if (reader.surface) {
      CHECK(!reader.status && !reader.remote_button && !reader.trust_button && !reader.link_button);
      CHECK(surface_listen(&reader));
   }
   gtk_window_present(GTK_WINDOW(reader.window)); gdk_window_raise(gtk_widget_get_window(reader.window));
   g_signal_connect(reader.view,"resource-load-started",G_CALLBACK(resource_started),NULL); g_free(filter); g_free(directory);
   g_timeout_add(50,exercise,&reader); gtk_main(); CHECK(phase>=2); reader_clear(&reader); return failures ? 1 : 0;
}
