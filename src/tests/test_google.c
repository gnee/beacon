#include "../google.h"
#include <Ecore.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static Eflmail_Google *active;
static Eflmail_Google_Options options;
static int phase, failed, ticks;
static char token_url[512], user_url[512], revoke_url[512], account[33];
static Eina_Bool pulse(void *data) { (void)data; ticks++; return ECORE_CALLBACK_RENEW; }
static Eina_Bool deadline(void *data) { (void)data; failed=1; ecore_main_loop_quit(); return ECORE_CALLBACK_CANCEL; }
static void next(void *data);
static void done(void *data,const Eflmail_Google_Result *r,const char *error)
{
   (void)data;
   if (phase==3) {
      if (r || !error || !strstr(error,"sign in again")) failed=1;
   } else if (error || !r || !r->email || strcmp(r->email,"fixture@example.invalid")) failed=1;
   else {
      if (phase==0) memcpy(account,r->account_id,33);
      if (strcmp(account,r->account_id)) failed=1;
      if (phase<2 && (!r->access_token || strcmp(r->access_token,"fixture-access"))) failed=1;
      if (phase==2 && !r->revoked) failed=1;
   }
   if (error && phase!=3) fprintf(stderr,"%s\n",error);
   phase++;
   if (failed || phase==4) ecore_main_loop_quit(); else ecore_job_add(next,NULL);
}
static void next(void *data)
{
   (void)data; eflmail_google_free(active); active=NULL;
   char *error=NULL;
   if (phase==1) options.oauth.token_url=token_url;
   active=eflmail_google_start(&options,phase==0 ? EFLMAIL_GOOGLE_AUTHORIZE : phase==2 ? EFLMAIL_GOOGLE_REVOKE : EFLMAIL_GOOGLE_CONNECT,done,NULL,&error);
   if (!active) { fprintf(stderr,"%s\n",error); free(error); failed=1; ecore_main_loop_quit(); }
   else {
      Eflmail_Google *overlap=eflmail_google_start(&options,EFLMAIL_GOOGLE_CONNECT,done,NULL,&error);
      if (overlap || !error || !strstr(error,"Another operation")) failed=1;
      eflmail_google_free(overlap);free(error);
   }
}
int main(int argc,char **argv)
{
   if (argc!=3) return 2;
   ecore_init(); eflmail_oauth_google_config(&options.oauth);
   char authorize_token[512]; snprintf(authorize_token,sizeof authorize_token,"%s/token/auth-ok",argv[1]);
   snprintf(token_url,sizeof token_url,"%s/token/rotate",argv[1]);
   snprintf(user_url,sizeof user_url,"%s/user/auth-ok",argv[1]); snprintf(revoke_url,sizeof revoke_url,"%s/revoke",argv[1]);
   options.oauth.authorize_url=argv[1]; options.oauth.token_url=authorize_token; options.oauth.userinfo_url=user_url; options.oauth.revoke_url=revoke_url;
   options.oauth.client_id="fixture-desktop"; options.oauth.login_hint="fixture@example.invalid";
   options.oauth.request_timeout=1; options.oauth.authorization_timeout=4; options.directory=argv[2];
   next(NULL); if (!active) return 1;
   printf("URL %s\n",eflmail_google_authorization_url(active)); fflush(stdout);
   Ecore_Timer *timer=ecore_timer_add(8,deadline,NULL), *tick=ecore_timer_add(.01,pulse,NULL);
   ecore_main_loop_begin(); ecore_timer_del(timer); ecore_timer_del(tick);
   eflmail_google_free(active); ecore_shutdown(); return failed || phase!=4 || ticks<1;
}
