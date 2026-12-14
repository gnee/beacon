#include "../secrets.h"
#include <assert.h>
#include <string.h>
int main(int argc,char **argv)
{
   (void)argv; const char *id="0123456789abcdef0123456789abcdef",*other="fedcba9876543210fedcba9876543210";
   Eflmail_Secret fixture={"fixture-client","fixture-client-secret","fixture-refresh","fixture-subject","fixture@example.invalid"},out={0};
   char *error=NULL;
   if (argc>1) { assert(eflmail_secret_get(id,&out,NULL,&error)<0 && error && strstr(error,"unavailable")); g_free(error); return 0; }
   assert(eflmail_secret_put(id,&fixture,NULL,&error)==0 && !error);
   assert(eflmail_secret_get(id,&out,NULL,&error)==0 && !error);
   assert(!strcmp(out.refresh_token,fixture.refresh_token) && !strcmp(out.subject,fixture.subject)); eflmail_secret_clear(&out);
   assert(eflmail_secret_get(other,&out,NULL,&error)<0 && error); g_free(error);
   fixture.refresh_token="fixture-rotation";
   assert(eflmail_secret_put(id,&fixture,NULL,&error)==0);
   assert(eflmail_secret_get(id,&out,NULL,&error)==0 && !strcmp(out.refresh_token,"fixture-rotation")); eflmail_secret_clear(&out);
   GCancellable *cancel=g_cancellable_new(); g_cancellable_cancel(cancel);
   assert(eflmail_secret_put(id,&fixture,cancel,&error)<0 && error); g_free(error); g_object_unref(cancel);
   assert(eflmail_secret_remove(id,NULL,&error)==0);
   assert(eflmail_secret_get(id,&out,NULL,&error)<0 && error); g_free(error);
   return 0;
}
