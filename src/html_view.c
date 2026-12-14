/* Optional one-message GTK/WebKit helper. No IMAP, OAuth or SMTP code here. */
#define _GNU_SOURCE
#include <webkit2/webkit2.h>
#ifdef GDK_WINDOWING_X11
#include <gtk/gtkx.h>
#endif
#include <json-c/json.h>
#include <sys/stat.h>
#include <unistd.h>
#include <string.h>
#include <stdio.h>
#include <errno.h>
#include <fcntl.h>
#include <glib-unix.h>
#ifndef EFLMAIL_HTML_FILTER_DIR
#define EFLMAIL_HTML_FILTER_DIR "/usr/lib/eflmail"
#endif
typedef struct { char *cid,*type; guchar *data; gsize length; } Image;
typedef struct {
   GtkWidget *window,*box,*status,*remote_button,*trust_button,*link_button;
   WebKitWebView *view; WebKitWebContext *context;
   char *html,*sender,*account,*prefs,*trust_key,*link;
   GPtrArray *images;
   gboolean ready,remote,desired_remote,approved,offline,handshake,loaded,failed,navigating;
   unsigned cid_hits,automatic_navigations; guint32 socket_id;
   gboolean surface,preference_busy; char *status_text; GString *commands; guint command_watch;
} Reader;
static Reader reader;
static gboolean private_directory(const char *path)
{
   struct stat st; return path && !lstat(path,&st) && S_ISDIR(st.st_mode) && st.st_uid==getuid() && !(st.st_mode&0077);
}
static char *sender_address(const char *value)
{
   if (!value || strlen(value)>998 || strchr(value,',') || strchr(value,'\n') || strchr(value,'\r')) return NULL;
   const char *start=strrchr(value,'<'),*end=start ? strchr(start,'>') : value+strlen(value);
   if (start) { if (!end || end[1]) return NULL; start++; } else start=value;
   while (start<end && *start==' ') start++;
   while (end>start && end[-1]==' ') end--;
   if (end-start<3 || end-start>320) return NULL;
   char *s=g_ascii_strdown(start,end-start),*at=strchr(s,'@');
   if (!at || at==s || !at[1] || strchr(at+1,'@')) { g_free(s); return NULL; }
   for (char *p=s;*p;p++) if (!(g_ascii_isalnum(*p) || strchr(".!#$%&'*+-/=?^_`{|}~@",*p))) { g_free(s); return NULL; }
   return s;
}
static GKeyFile *preferences_read(const char *path)
{
   GKeyFile *file=g_key_file_new(); struct stat st;
   if (path && !lstat(path,&st) && S_ISREG(st.st_mode) && st.st_uid==getuid() && !(st.st_mode&0077) && st.st_size<65536)
      g_key_file_load_from_file(file,path,G_KEY_FILE_NONE,NULL);
   return file;
}
static void reader_preferences(Reader *r,const char *directory)
{
   if (!private_directory(directory) || !r->account || strlen(r->account)!=32 || strspn(r->account,"0123456789abcdef")!=32 || !r->sender) return;
   r->prefs=g_build_filename(directory,"html-senders.ini",NULL);
   char *binding=g_strconcat(r->account,"\n",r->sender,NULL);
   r->trust_key=g_compute_checksum_for_string(G_CHECKSUM_SHA256,binding,-1); g_free(binding);
   GKeyFile *file=preferences_read(r->prefs);
   r->approved=g_key_file_get_boolean(file,"Approved",r->trust_key,NULL); r->desired_remote=r->approved && !r->offline; g_key_file_unref(file);
}
static void surface_state(Reader *r)
{
   if (!r->surface) return;
   json_object *state=json_object_new_object();
   json_object_object_add(state,"type",json_object_new_string("state"));
   json_object_object_add(state,"status",json_object_new_string(r->status_text ? r->status_text : "Preparing request filter…"));
   json_object_object_add(state,"ready",json_object_new_boolean(r->ready && !r->failed && !r->handshake));
   json_object_object_add(state,"remote",json_object_new_boolean(r->remote));
   json_object_object_add(state,"offline",json_object_new_boolean(r->offline));
   json_object_object_add(state,"approved",json_object_new_boolean(r->approved));
   json_object_object_add(state,"trust_available",json_object_new_boolean(r->trust_key && !r->preference_busy));
   json_object_object_add(state,"link",json_object_new_string(r->link ? r->link : ""));
   puts(json_object_to_json_string_ext(state,JSON_C_TO_STRING_PLAIN)); fflush(stdout); json_object_put(state);
}
static void status(Reader *r,const char *text)
{
   g_free(r->status_text); r->status_text=g_strdup(text);
   if (r->status) gtk_label_set_text(GTK_LABEL(r->status),text);
   surface_state(r);
}
static gboolean permission(WebKitWebView *view,WebKitPermissionRequest *request,gpointer data)
{ (void)view; (void)data; webkit_permission_request_deny(request); return TRUE; }
static gboolean context_menu(WebKitWebView *view,WebKitContextMenu *menu,GdkEvent *event,WebKitHitTestResult *hit,gpointer data)
{ (void)view; (void)menu; (void)event; (void)hit; (void)data; return TRUE; }
static void download(WebKitWebContext *context,WebKitDownload *download,gpointer data)
{ (void)context; (void)data; webkit_download_cancel(download); }
static void link_offer(Reader *r,const char *uri)
{
   if (!uri || strlen(uri)>4096) return;
   GUri *parsed=g_uri_parse(uri,G_URI_FLAGS_NONE,NULL);
   if (parsed && !g_uri_get_userinfo(parsed) && g_uri_get_host(parsed) &&
       (!g_strcmp0(g_uri_get_scheme(parsed),"http") || !g_strcmp0(g_uri_get_scheme(parsed),"https"))) {
      g_free(r->link); r->link=g_strdup(uri); if (r->link_button) gtk_widget_set_sensitive(r->link_button,TRUE); status(r,r->surface ? "Link selected. Confirm to open in the external browser." : uri);
   }
   if (parsed) g_uri_unref(parsed);
}
static gboolean policy(WebKitWebView *view,WebKitPolicyDecision *decision,WebKitPolicyDecisionType type,gpointer data)
{
   (void)view; Reader *r=data;
   if (type==WEBKIT_POLICY_DECISION_TYPE_RESPONSE) return FALSE;
   WebKitNavigationPolicyDecision *nav=WEBKIT_NAVIGATION_POLICY_DECISION(decision);
   WebKitNavigationAction *action=webkit_navigation_policy_decision_get_navigation_action(nav);
   const char *uri=webkit_uri_request_get_uri(webkit_navigation_action_get_request(action));
   if (!strcmp(uri,"eflmail://message/") && r->navigating) { r->navigating=FALSE; return FALSE; }
   if (webkit_navigation_action_is_user_gesture(action) && (g_str_has_prefix(uri,"https://") || g_str_has_prefix(uri,"http://"))) {
      link_offer(r,uri);
   }
   if (!webkit_navigation_action_is_user_gesture(action)) r->automatic_navigations++;
   webkit_policy_decision_ignore(decision); return TRUE;
}
static void scheme(WebKitURISchemeRequest *request,gpointer data)
{
   Reader *r=data; const char *uri=webkit_uri_scheme_request_get_uri(request);
   const void *bytes=NULL; gsize length=0; const char *type=NULL; gboolean main=!strcmp(uri,"eflmail://message/");
   if (main) {
      bytes=r->ready ? r->html : "<!doctype html><title>Preparing protected HTML reader</title>";
      length=strlen(bytes); type="text/html; charset=utf-8";
   } else if (g_str_has_prefix(uri,"cid:")) {
      char *cid=g_uri_unescape_string(uri+4,NULL);
      for (guint i=0;cid && i<r->images->len;i++) {
         Image *image=g_ptr_array_index(r->images,i);
         if (!strcmp(cid,image->cid)) { bytes=image->data; length=image->length; type=image->type; r->cid_hits++; break; }
      }
      g_free(cid);
   }
   if (!bytes) {
      GError *error=g_error_new_literal(G_IO_ERROR,G_IO_ERROR_PERMISSION_DENIED,"Resource unavailable in this message");
      webkit_uri_scheme_request_finish_error(request,error); g_error_free(error); return;
   }
   GInputStream *stream=g_memory_input_stream_new_from_data(bytes,length,NULL);
   WebKitURISchemeResponse *response=webkit_uri_scheme_response_new(stream,length);
   webkit_uri_scheme_response_set_content_type(response,type);
   SoupMessageHeaders *headers=soup_message_headers_new(SOUP_MESSAGE_HEADERS_RESPONSE);
   char *csp=g_strdup_printf("sandbox allow-same-origin allow-top-navigation-by-user-activation; default-src 'none'; script-src 'none'; style-src 'unsafe-inline'; img-src cid: data:%s; font-src 'none'; connect-src 'none'; frame-src 'none'; child-src 'none'; object-src 'none'; media-src 'none'; base-uri 'none'; form-action 'none'; frame-ancestors 'none'",r->remote ? " http: https:" : "");
   soup_message_headers_append(headers,"Content-Security-Policy",csp); g_free(csp);
   soup_message_headers_append(headers,"Referrer-Policy","no-referrer");
   soup_message_headers_append(headers,"X-Content-Type-Options","nosniff");
   soup_message_headers_append(headers,"Cache-Control","no-store");
   webkit_uri_scheme_response_set_http_headers(response,headers); /* ownership transferred */
   webkit_uri_scheme_request_finish_with_response(request,response); g_object_unref(response); g_object_unref(stream);
}
static void policy_ready(GObject *source,GAsyncResult *result,gpointer data)
{
   Reader *r=data; GError *error=NULL;
   WebKitUserMessage *reply=webkit_web_view_send_message_to_page_finish(WEBKIT_WEB_VIEW(source),result,&error);
   r->handshake=FALSE;
   if (!reply || g_strcmp0(webkit_user_message_get_name(reply),"policy-ready")) {
      r->failed=TRUE; status(r,"HTML request filter unavailable; reading is blocked");
   } else {
      r->ready=TRUE; r->remote=r->desired_remote; r->loaded=FALSE;
      status(r,r->remote ? "Remote images allowed for this message; other remote content is blocked" : "Remote images blocked. Embedded message images remain available.");
      if (r->remote_button) gtk_widget_set_sensitive(r->remote_button,!r->offline);
      if (r->trust_button) gtk_widget_set_sensitive(r->trust_button,r->trust_key!=NULL);
      r->navigating=TRUE; webkit_web_view_reload(r->view);
   }
   if (reply) g_object_unref(reply);
   g_clear_error(&error);
}
static void set_policy(Reader *r)
{
   if (r->handshake) return;
   r->handshake=TRUE;
   if (r->remote_button) gtk_widget_set_sensitive(r->remote_button,FALSE);
   if (r->trust_button) gtk_widget_set_sensitive(r->trust_button,FALSE);
   surface_state(r);
   webkit_web_view_send_message_to_page(r->view,webkit_user_message_new("remote-policy",g_variant_new_boolean(r->desired_remote)),NULL,policy_ready,r);
}
static void load_changed(WebKitWebView *view,WebKitLoadEvent event,gpointer data)
{
   (void)view; Reader *r=data;
   if (event!=WEBKIT_LOAD_FINISHED) return;
   if (!r->ready && !r->failed) set_policy(r);
   else r->loaded=TRUE;
}
static void remote_clicked(GtkButton *button,gpointer data)
{
   (void)button; Reader *r=data; if (!r->ready || r->remote || r->offline || r->handshake || r->failed) return;
   r->desired_remote=TRUE; set_policy(r);
}
typedef struct { char *path,*key; gboolean allow; } Preference;
static void preference_work(GTask *task,gpointer source,gpointer data,GCancellable *cancel)
{
   (void)source; (void)cancel; Preference *p=data; GKeyFile *file=preferences_read(p->path);
   if (p->allow) g_key_file_set_boolean(file,"Approved",p->key,TRUE); else g_key_file_remove_key(file,"Approved",p->key,NULL);
   gsize n=0; char *text=g_key_file_to_data(file,&n,NULL); g_key_file_unref(file);
   GError *error=NULL;
   gboolean ok=n<65536 && g_file_set_contents_full(p->path,text,n,G_FILE_SET_CONTENTS_CONSISTENT|G_FILE_SET_CONTENTS_DURABLE,0600,&error);
   g_free(text); if (!ok) { if (!error) error=g_error_new_literal(G_IO_ERROR,G_IO_ERROR_NO_SPACE,"Sender preference limit reached"); g_task_return_error(task,error); }
   else g_task_return_boolean(task,TRUE);
}
static void preference_done(GObject *source,GAsyncResult *result,gpointer data)
{
   (void)source; Reader *r=data; GError *error=NULL; gboolean ok=g_task_propagate_boolean(G_TASK(result),&error);
   r->preference_busy=FALSE;
   if (ok) { Preference *p=g_task_get_task_data(G_TASK(result)); r->approved=p->allow; }
   if (!ok) status(r,"Sender preference could not be saved");
   else status(r,"Sender image preference saved for future messages in this account (From is not verified)");
   g_clear_error(&error); if (r->trust_button) gtk_widget_set_sensitive(r->trust_button,TRUE);
}
static void preference_free(gpointer data)
{ Preference *p=data; g_free(p->path); g_free(p->key); g_free(p); }
static void trust_set(Reader *r,gboolean allow)
{
   if (!r->trust_key || r->preference_busy || !r->ready || r->handshake || r->failed) return;
   Preference *p=g_new0(Preference,1); p->path=g_strdup(r->prefs); p->key=g_strdup(r->trust_key); p->allow=allow;
   r->preference_busy=TRUE;
   if (r->trust_button) gtk_widget_set_sensitive(r->trust_button,FALSE);
   surface_state(r); GTask *task=g_task_new(NULL,NULL,preference_done,r);
   g_task_set_task_data(task,p,preference_free); g_task_run_in_thread(task,preference_work); g_object_unref(task);
}
static void trust_clicked(GtkToggleButton *button,gpointer data)
{ trust_set(data,gtk_toggle_button_get_active(button)); }
static void link_clicked(GtkButton *button,gpointer data)
{
   (void)button; Reader *r=data; if (r->link) {
      GError *error=NULL; if (!g_app_info_launch_default_for_uri(r->link,NULL,&error)) status(r,"External browser could not be opened"); g_clear_error(&error);
   }
}
static void image_free(gpointer p)
{ Image *i=p; g_free(i->cid); g_free(i->type); g_free(i->data); g_free(i); }
static gboolean bundle_read(Reader *r,const char *json,size_t n)
{
   if (n>96*1024*1024 || n>G_MAXINT) return FALSE;
   struct json_tokener *tok=json_tokener_new(); struct json_object *root=json_tokener_parse_ex(tok,json,(int)n);
   gboolean ok=FALSE; struct json_object *html=NULL,*images=NULL,*sender=NULL,*account=NULL,*offline=NULL;
   if (!root || json_tokener_get_error(tok)!=json_tokener_success || json_tokener_get_parse_end(tok)!=n || !json_object_is_type(root,json_type_object) ||
       !json_object_object_get_ex(root,"html",&html) || !json_object_is_type(html,json_type_string) ||
       json_object_get_string_len(html)>8*1024*1024 || strlen(json_object_get_string(html))!=(size_t)json_object_get_string_len(html) ||
       !g_utf8_validate(json_object_get_string(html),-1,NULL) || !json_object_object_get_ex(root,"images",&images) || !json_object_is_type(images,json_type_array) || json_object_array_length(images)>128) goto done;
   r->html=g_strdup(json_object_get_string(html)); r->images=g_ptr_array_new_with_free_func(image_free); size_t total=0;
   for (size_t j=0;j<json_object_array_length(images);j++) {
      struct json_object *part=json_object_array_get_idx(images,j),*cid=NULL,*type=NULL,*data=NULL;
      if (!json_object_object_get_ex(part,"cid",&cid) || !json_object_is_type(cid,json_type_string) ||
          !json_object_object_get_ex(part,"type",&type) || !json_object_is_type(type,json_type_string) ||
          !json_object_object_get_ex(part,"data",&data) || !json_object_is_type(data,json_type_string)) goto done;
      const char *media=json_object_get_string(type);
      if (strcmp(media,"image/png") && strcmp(media,"image/jpeg") && strcmp(media,"image/gif") && strcmp(media,"image/webp") && strcmp(media,"image/avif")) continue;
      if (json_object_get_string_len(cid)>998 || !json_object_get_string_len(cid)) goto done;
      Image *i=g_new0(Image,1); i->cid=g_strdup(json_object_get_string(cid)); i->type=g_strdup(media);
      i->data=g_base64_decode(json_object_get_string(data),&i->length); total+=i->length;
      char *canonical=g_base64_encode(i->data,i->length); gboolean valid=!strcmp(canonical,json_object_get_string(data)); g_free(canonical);
      if (total>64*1024*1024 || !valid) { image_free(i); goto done; }
      g_ptr_array_add(r->images,i);
   }
   if (json_object_object_get_ex(root,"sender",&sender) && json_object_is_type(sender,json_type_string)) r->sender=sender_address(json_object_get_string(sender));
   if (json_object_object_get_ex(root,"account",&account) && json_object_is_type(account,json_type_string)) r->account=g_strdup(json_object_get_string(account));
   if (json_object_object_get_ex(root,"offline",&offline)) r->offline=json_object_get_boolean(offline);
   ok=TRUE;
done:
   if (root) json_object_put(root);
   json_tokener_free(tok); return ok;
}
static char *filter_directory(void)
{
   char *exe=g_file_read_link("/proc/self/exe",NULL),*dir=exe ? g_path_get_dirname(exe) : NULL; g_free(exe);
   char *path=dir ? g_build_filename(dir,"libeflmail-html-filter.so",NULL) : NULL;
   if (!path || !g_file_test(path,G_FILE_TEST_IS_REGULAR)) { g_free(dir); dir=g_strdup(EFLMAIL_HTML_FILTER_DIR); }
   g_free(path); return dir;
}
static void reader_start(Reader *r,const char *filter)
{
#ifdef GDK_WINDOWING_X11
   r->window=r->socket_id ? gtk_plug_new(r->socket_id) : gtk_window_new(GTK_WINDOW_TOPLEVEL);
#else
   r->window=gtk_window_new(GTK_WINDOW_TOPLEVEL);
#endif
   gtk_window_set_title(GTK_WINDOW(r->window),"Eflmail — protected HTML reader"); if (!r->socket_id) gtk_window_set_default_size(GTK_WINDOW(r->window),900,620);
   g_signal_connect(r->window,"destroy",G_CALLBACK(gtk_main_quit),NULL);
   r->box=gtk_box_new(GTK_ORIENTATION_VERTICAL,6); gtk_container_add(GTK_CONTAINER(r->window),r->box);
   if (!r->surface) {
   r->status=gtk_label_new("Preparing request filter…"); gtk_label_set_line_wrap(GTK_LABEL(r->status),TRUE); gtk_box_pack_start(GTK_BOX(r->box),r->status,FALSE,FALSE,0);
   GtkWidget *buttons=gtk_box_new(r->socket_id ? GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL,6); gtk_box_pack_start(GTK_BOX(r->box),buttons,FALSE,FALSE,0);
   r->remote_button=gtk_button_new_with_label("Load remote images for this message"); gtk_box_pack_start(GTK_BOX(buttons),r->remote_button,FALSE,FALSE,0);
   r->trust_button=gtk_check_button_new_with_label("Allow this sender in this account (From is not verified)"); gtk_box_pack_start(GTK_BOX(buttons),r->trust_button,FALSE,FALSE,0);
   gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(r->trust_button),r->approved);
   g_signal_connect(r->remote_button,"clicked",G_CALLBACK(remote_clicked),r); g_signal_connect(r->trust_button,"toggled",G_CALLBACK(trust_clicked),r);
   gtk_widget_set_sensitive(r->remote_button,FALSE); gtk_widget_set_sensitive(r->trust_button,FALSE);
   r->link_button=gtk_button_new_with_label("Open selected link in external browser"); gtk_widget_set_sensitive(r->link_button,FALSE); gtk_box_pack_start(GTK_BOX(r->box),r->link_button,FALSE,FALSE,0); g_signal_connect(r->link_button,"clicked",G_CALLBACK(link_clicked),r);
   if (r->socket_id) {
      GtkWidget *labels[]={gtk_bin_get_child(GTK_BIN(r->remote_button)),gtk_bin_get_child(GTK_BIN(r->trust_button)),gtk_bin_get_child(GTK_BIN(r->link_button)),r->status};
      for (size_t i=0;i<4;i++) if (GTK_IS_LABEL(labels[i])) {
         gtk_label_set_line_wrap(GTK_LABEL(labels[i]),TRUE);
         gtk_label_set_line_wrap_mode(GTK_LABEL(labels[i]),PANGO_WRAP_WORD_CHAR);
         gtk_label_set_max_width_chars(GTK_LABEL(labels[i]),32);
      }
   }
   }
   r->context=webkit_web_context_new_ephemeral(); webkit_web_context_set_sandbox_enabled(r->context,TRUE);
   webkit_web_context_set_web_extensions_directory(r->context,filter);
   webkit_web_context_set_web_extensions_initialization_user_data(r->context,g_variant_new_boolean(FALSE));
   webkit_web_context_register_uri_scheme(r->context,"eflmail",scheme,r,NULL); webkit_web_context_register_uri_scheme(r->context,"cid",scheme,r,NULL);
   webkit_cookie_manager_set_accept_policy(webkit_web_context_get_cookie_manager(r->context),WEBKIT_COOKIE_POLICY_ACCEPT_NEVER);
   g_signal_connect(r->context,"download-started",G_CALLBACK(download),r);
   r->view=WEBKIT_WEB_VIEW(webkit_web_view_new_with_context(r->context));
   WebKitSettings *settings=webkit_web_view_get_settings(r->view);
   /* The desktop compositor here cannot allocate WebKit GBM buffers. Software
    * painting also keeps a separate mail window from requiring a GPU context. */
   webkit_settings_set_hardware_acceleration_policy(settings,WEBKIT_HARDWARE_ACCELERATION_POLICY_NEVER);
   webkit_settings_set_enable_javascript(settings,FALSE); webkit_settings_set_enable_javascript_markup(settings,FALSE);
   webkit_settings_set_allow_file_access_from_file_urls(settings,FALSE); webkit_settings_set_allow_universal_access_from_file_urls(settings,FALSE);
   webkit_settings_set_enable_html5_local_storage(settings,FALSE); webkit_settings_set_enable_html5_database(settings,FALSE);
   webkit_settings_set_enable_webgl(settings,FALSE); webkit_settings_set_enable_webaudio(settings,FALSE); webkit_settings_set_enable_media(settings,FALSE); webkit_settings_set_enable_webrtc(settings,FALSE);
   g_signal_connect(r->view,"decide-policy",G_CALLBACK(policy),r); g_signal_connect(r->view,"permission-request",G_CALLBACK(permission),r);
   g_signal_connect(r->view,"context-menu",G_CALLBACK(context_menu),r); g_signal_connect(r->view,"load-changed",G_CALLBACK(load_changed),r);
   gtk_box_pack_start(GTK_BOX(r->box),GTK_WIDGET(r->view),TRUE,TRUE,0); gtk_widget_show_all(r->window);
   r->navigating=TRUE; webkit_web_view_load_uri(r->view,"eflmail://message/");
}
static void reader_clear(Reader *r)
{
   g_free(r->html); g_free(r->sender); g_free(r->account); g_free(r->prefs); g_free(r->trust_key); g_free(r->link); g_free(r->status_text);
   if (r->command_watch) g_source_remove(r->command_watch);
   if (r->commands) g_string_free(r->commands,TRUE);
   if (r->images) g_ptr_array_unref(r->images);
   if (r->context) g_object_unref(r->context);
}
#include "html_surface.inc"
int main(int argc,char **argv)
{
   if ((argc!=2 && !(argc==4 && (!strcmp(argv[2],"--embed") || !strcmp(argv[2],"--surface")))) || !private_directory(argv[1])) return 2;
   if (argc==4) {
      reader.surface=!strcmp(argv[2],"--surface");
      if (!*argv[3] || strspn(argv[3],"0123456789")!=strlen(argv[3])) return 2;
      guint64 socket_id=g_ascii_strtoull(argv[3],NULL,10);
      if (!socket_id || socket_id>G_MAXUINT32) return 2;
      reader.socket_id=(guint32)socket_id;
   }
   if (reader.surface) {
      if (!surface_bundle(&reader)) { reader_clear(&reader); return 2; }
   } else {
   GString *input=g_string_sized_new(4096); char buffer[8192]; size_t n;
   while ((n=fread(buffer,1,sizeof buffer,stdin))) { if (input->len+n>96*1024*1024) { g_string_free(input,TRUE); return 2; } g_string_append_len(input,buffer,n); }
   if (ferror(stdin) || !bundle_read(&reader,input->str,input->len)) { g_string_free(input,TRUE); reader_clear(&reader); return 2; }
   g_string_free(input,TRUE);
   }
   reader_preferences(&reader,argv[1]);
   argc=1; argv[1]=NULL; gtk_init(&argc,&argv);
#ifdef GDK_WINDOWING_X11
   if (reader.socket_id && !GDK_IS_X11_DISPLAY(gdk_display_get_default())) { reader_clear(&reader); return 3; }
#else
   if (reader.socket_id) { reader_clear(&reader); return 3; }
#endif
   char *filter=filter_directory(); reader_start(&reader,filter); g_free(filter);
   if (reader.surface && !surface_listen(&reader)) { reader_clear(&reader); return 2; }
   gtk_main(); reader_clear(&reader); return 0;
}
