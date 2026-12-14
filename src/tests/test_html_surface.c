/* Protocol/policy boundary tests: no display, network or external application. */
#include <webkit2/webkit2.h>
#include <assert.h>
static unsigned launches;
static gboolean fake_launch(const char *uri,GAppLaunchContext *context,GError **error)
{ (void)context; (void)error; assert(!strcmp(uri,"https://example.invalid/selected")); launches++; return TRUE; }
#define g_app_info_launch_default_for_uri fake_launch
#define main unused_html_main
#include "../html_view.c"
#undef main
#undef g_app_info_launch_default_for_uri
static gboolean command(Reader *r,const char *text)
{ return surface_command(r,text,strlen(text)); }
int main(void)
{
   Reader r={.ready=TRUE,.offline=TRUE};
   assert(command(&r,"{\"op\":\"load-images\"}"));
   assert(!r.remote && !r.desired_remote && !r.handshake);
   assert(command(&r,"{\"op\":\"trust\",\"allow\":true}")); assert(!r.preference_busy);
   assert(!command(&r,"{\"op\":\"trust\",\"allow\":\"true\"}"));
   assert(!command(&r,"{\"op\":\"unknown\"}"));
   assert(!command(&r,"{\"op\":\"load-images\\u0000suffix\"}"));
   assert(!command(&r,"{\"op\":\"load-images\"}junk"));
   assert(!command(&r,"{\"op\":")); assert(!command(&r,"[]"));
   link_offer(&r,"file:///synthetic"); assert(!r.link);
   link_offer(&r,"https://user@example.invalid/"); assert(!r.link);
   link_offer(&r,"https://example.invalid/selected"); assert(r.link && !launches);
   assert(command(&r,"{\"op\":\"open-link\",\"uri\":\"https://example.invalid/stale\"}")); assert(!launches);
   assert(!command(&r,"{\"op\":\"open-link\",\"uri\":\"https://example.invalid/selected\\u0000suffix\"}"));
   assert(command(&r,"{\"op\":\"open-link\",\"uri\":\"https://example.invalid/selected\"}")); assert(launches==1);
   r.commands=g_string_new("{\"op\":\"load-"); assert(surface_lines(&r));
   g_string_append(r.commands,"images\"}\n{\"op\":\"trust\",\"allow\":false}\n");
   assert(surface_lines(&r) && !r.commands->len && !r.remote);
   g_string_set_size(r.commands,32769); memset(r.commands->str,'x',r.commands->len); assert(!surface_lines(&r));
   reader_clear(&r); memset(&r,0,sizeof r);
   int saved=dup(STDIN_FILENO),fds[2]; assert(saved>=0 && !pipe(fds));
   const char initial[]="{\"html\":\"<p>Synthetic</p>\",\"images\":[],\"offline\":true}\n{\"op\":\"load-images\"}\n";
   assert(write(fds[1],initial,sizeof initial-1)==sizeof initial-1); close(fds[1]);
   assert(dup2(fds[0],STDIN_FILENO)>=0); close(fds[0]);
   assert(surface_bundle(&r) && r.offline && !strcmp(r.html,"<p>Synthetic</p>"));
   r.ready=TRUE; assert(surface_lines(&r) && !r.remote && !r.commands->len);
   assert(dup2(saved,STDIN_FILENO)>=0); close(saved); reader_clear(&r); return 0;
}
