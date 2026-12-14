#include "../oauth.h"
#include <Ecore.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static Eflmail_OAuth *flow;
static int calls, success, ticks;
static const char *scenario;
static Eina_Bool tick(void *unused) { (void)unused; ticks++; return ECORE_CALLBACK_RENEW; }
static Eina_Bool deadline(void *unused) { (void)unused; ecore_main_loop_quit(); return ECORE_CALLBACK_CANCEL; }
static Eina_Bool cancel(void *unused)
{ (void)unused; if (!strcmp(scenario,"detach")) { eflmail_oauth_free(flow); flow=NULL; } else eflmail_oauth_cancel(flow); return ECORE_CALLBACK_CANCEL; }
static void done(void *data,const Eflmail_OAuth_Result *r,const char *error)
{
   (void)data; calls++; success=r!=NULL;
   if (r && strcmp(scenario,"revoke")) {
      if (!r->access_token || strcmp(r->access_token,"fixture-access") || !r->refresh_token ||
          strcmp(r->refresh_token,!strcmp(scenario,"rotate") ? "fixture-rotated" : "fixture-refresh") || r->expires_at<=time(NULL)) success=0;
      if (!strncmp(scenario,"auth",4) && (!r->email || strcmp(r->email,"fixture@example.invalid") || !r->subject || strcmp(r->subject,"fixture-subject"))) success=0;
   }
   if (error) printf("ERROR %s\n",error);
   ecore_main_loop_quit();
}
int main(int argc,char **argv)
{
   if (argc!=4) return 2;
   scenario=argv[2]; ecore_init();
   Eflmail_OAuth_Config c; eflmail_oauth_google_config(&c);
   char token[512], user[512], revoke[512];
   snprintf(token,sizeof token,"%s/token/%s",argv[1],scenario);
   snprintf(user,sizeof user,"%s/user/%s",argv[1],scenario);
   snprintf(revoke,sizeof revoke,"%s/revoke",argv[1]);
   c.authorize_url=argv[1]; c.token_url=token; c.userinfo_url=user; c.revoke_url=revoke;
   c.client_id="fixture-desktop"; c.login_hint="fixture@example.invalid"; c.request_timeout=.3; c.authorization_timeout=.6;
   c.ca_file=strcmp(argv[3],"-") ? argv[3] : NULL;
   char *error=NULL;
   Eflmail_OAuth_Config invalid=c; invalid.token_url="http://outside.example.invalid/token";
   Eflmail_OAuth *bad=eflmail_oauth_refresh(&invalid,"fixture-refresh",done,NULL,&error);
   if (bad || !error) return 1;
   free(error); error=NULL;
   int auth=!strncmp(scenario,"auth",4) || !strcmp(scenario,"deny") || !strcmp(scenario,"state") || !strcmp(scenario,"duplicate") || !strcmp(scenario,"cancel") || !strcmp(scenario,"detach") || !strcmp(scenario,"wait");
   flow=auth ? eflmail_oauth_authorize(&c,0,done,NULL,&error) :
      !strcmp(scenario,"revoke") ? eflmail_oauth_revoke(&c,"fixture-refresh",done,NULL,&error) :
      eflmail_oauth_refresh(&c,"fixture-refresh",done,NULL,&error);
   if (!flow) { fprintf(stderr,"START %s\n",error ? error : "failure"); free(error); return 1; }
   if (auth) { printf("URL %s\n",eflmail_oauth_authorization_url(flow)); fflush(stdout); }
   Ecore_Timer *pulse=ecore_timer_add(.01,tick,NULL), *limit=ecore_timer_add(1.2,deadline,NULL);
   if (!strcmp(scenario,"cancel") || !strcmp(scenario,"detach")) ecore_timer_add(.06,cancel,NULL);
   ecore_main_loop_begin();
   ecore_timer_del(pulse); /* deadline self-deletes for detach */
   if (strcmp(scenario,"detach")) ecore_timer_del(limit);
   eflmail_oauth_free(flow); ecore_shutdown();
   int expected=!strcmp(scenario,"auth-ok") || !strcmp(scenario,"refresh") || !strcmp(scenario,"rotate") || !strcmp(scenario,"revoke") || !strcmp(scenario,"tls-ok");
   return !strcmp(scenario,"detach") ? calls!=0 : calls!=1 || success!=expected || ((!strcmp(scenario,"wait") || !strcmp(scenario,"cancel") || !strcmp(scenario,"slow")) && ticks<2);
}
