/* Independent WebProcess transport gate; CSP supplies resource-type limits. */
#include <webkit2/webkit-web-extension.h>
#include <libsoup/soup.h>
#include <string.h>
static gboolean initial_remote;
static gboolean request(WebKitWebPage *page,WebKitURIRequest *request,WebKitURIResponse *redirect,gpointer data)
{
   (void)redirect; (void)data;
   const char *uri=webkit_uri_request_get_uri(request);
   if (!strcmp(uri,"eflmail://message/") || g_str_has_prefix(uri,"cid:") || g_str_has_prefix(uri,"data:image/")) return FALSE;
   if (!g_object_get_data(G_OBJECT(page),"remote")) return TRUE;
   GUri *parsed=g_uri_parse(uri,G_URI_FLAGS_NONE,NULL);
   gboolean allowed=parsed && !g_uri_get_userinfo(parsed) && g_uri_get_host(parsed) &&
      (!g_strcmp0(g_uri_get_scheme(parsed),"https") || !g_strcmp0(g_uri_get_scheme(parsed),"http"));
   if (parsed) g_uri_unref(parsed);
   if (!allowed) return TRUE;
   SoupMessageHeaders *headers=webkit_uri_request_get_http_headers(request);
   if (headers) {
      soup_message_headers_remove(headers,"Cookie"); soup_message_headers_remove(headers,"Authorization");
      soup_message_headers_remove(headers,"Referer");
   }
   return FALSE;
}
static gboolean message(WebKitWebPage *page,WebKitUserMessage *message,gpointer data)
{
   (void)data;
   if (g_strcmp0(webkit_user_message_get_name(message),"remote-policy")) return FALSE;
   GVariant *v=webkit_user_message_get_parameters(message);
   if (!v || !g_variant_is_of_type(v,G_VARIANT_TYPE_BOOLEAN)) return FALSE;
   g_object_set_data(G_OBJECT(page),"remote",GINT_TO_POINTER(g_variant_get_boolean(v)));
   webkit_user_message_send_reply(message,webkit_user_message_new("policy-ready",NULL)); return TRUE;
}
static void page_created(WebKitWebExtension *extension,WebKitWebPage *page,gpointer data)
{
   (void)extension; (void)data;
   g_object_set_data(G_OBJECT(page),"remote",GINT_TO_POINTER(initial_remote));
   g_signal_connect(page,"send-request",G_CALLBACK(request),NULL);
   g_signal_connect(page,"user-message-received",G_CALLBACK(message),NULL);
}
G_MODULE_EXPORT void webkit_web_extension_initialize_with_user_data(WebKitWebExtension *extension,const GVariant *data)
{
   initial_remote=data && g_variant_is_of_type((GVariant *)data,G_VARIANT_TYPE_BOOLEAN) && g_variant_get_boolean((GVariant *)data);
   g_signal_connect(extension,"page-created",G_CALLBACK(page_created),NULL);
}
