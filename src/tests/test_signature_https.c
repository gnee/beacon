#define _GNU_SOURCE
#include "../signature.h"
#include <curl/curl.h>
#include <assert.h>
#include <glib.h>
#include <stdlib.h>
#include <string.h>
CURLcode __real_curl_easy_perform(CURL *);
CURLcode __wrap_curl_easy_perform(CURL *handle)
{
   /* Test-local trust only, never a production environment override. */
   const char *ca=getenv("EFLMAIL_FIXTURE_CA");assert(ca);
   assert(curl_easy_setopt(handle,CURLOPT_CAINFO,ca)==CURLE_OK);
   return __real_curl_easy_perform(handle);
}
int main(int argc,char **argv)
{
   assert(argc==3);Eflmail_Signature signature={0};char *error=NULL;
   if (!strcmp(argv[2],"ok")) {
      assert(eflmail_signature_import(argv[1],"me@example.invalid",0,NULL,&signature,&error)<0 && error);free(error);error=NULL;
      assert(!eflmail_signature_import(argv[1],"me@example.invalid",1,NULL,&signature,&error) && !error);
      assert(signature.count==1 && strstr(signature.html,"cid:signature-") && !strstr(signature.html,"https://127.0.0.1"));
   } else assert(eflmail_signature_import(argv[1],"me@example.invalid",1,NULL,&signature,&error)<0 && !signature.html && error);
   eflmail_signature_clear(&signature);free(error);return 0;
}
