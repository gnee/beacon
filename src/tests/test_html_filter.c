#include "../html_request_filter.c"
#include <assert.h>
int main(void)
{
   GObject *page=g_object_new(G_TYPE_OBJECT,NULL);
   struct { const char *uri; int remote,denied; } cases[]={
      {"eflmail://message/",0,0},{"cid:picture",0,0},{"data:image/png;base64,AA==",0,0},
      {"file:///tmp/fixture.png",0,1},{"file:///tmp/fixture.png",1,1},
      {"http://127.0.0.1/image",0,1},{"http://127.0.0.1/image",1,0},
      {"https://example.invalid/image",1,0},{"https://user:secret@example.invalid/image",1,1},
      {"javascript:alert(1)",1,1},{"data:text/html,test",1,1},{"ftp://example.invalid/image",1,1}};
   for (size_t i=0;i<sizeof cases/sizeof *cases;i++) {
      g_object_set_data(page,"remote",GINT_TO_POINTER(cases[i].remote));
      WebKitURIRequest *r=webkit_uri_request_new(cases[i].uri);
      assert(request((WebKitWebPage *)page,r,NULL,NULL)==cases[i].denied); g_object_unref(r);
   }
   g_object_unref(page); return 0;
}
