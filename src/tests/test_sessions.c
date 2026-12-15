#define _GNU_SOURCE
#include "../sessions.h"
#include <Ecore.h>
#include <Ecore_Con.h>
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static const char *ids[]={"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa","bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb"};
static Eflmail_Sessions *pool;
static const char *mode,*cas[2];
static int ports[2],phase,done,freed,final_b_seen;
static unsigned ticks;
typedef struct { uint64_t generation,old_generation,first_ticket;int logins,failed,headers,bodies,requested,changes,stopped,tokens,flags,last_seen,transient_failures; } State;
static State states[2];
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"Sessions %s phase%d line%d: %s\n",mode,phase,__LINE__,#x);abort(); } } while (0)
static int oauth(void) { return !strcmp(mode,"oauth") || !strcmp(mode,"replace") || !strcmp(mode,"reconnect") || !strcmp(mode,"grant-failure"); }
static int failure_mode(void) { return !strcmp(mode,"failure") || !strcmp(mode,"tls-failure") || !strcmp(mode,"grant-failure"); }
static int replacement_mode(void) { return !strcmp(mode,"replace") || !strcmp(mode,"password-replace"); }
static int start(unsigned i,int replacement)
{
   Eflmail_Account account={.imap_host=strdup(!strncmp(mode,"tls",3) ? "localhost" : "127.0.0.1"),.imap_port=ports[i],.imap_tls=!strncmp(mode,"tls",3),.username=strdup(i ? "account-b" : "account-a"),.password=strdup(i ? "synthetic-b" : replacement ? "synthetic-a-rotated" : "synthetic-a")};
   Eflmail_Session_Options options={.timeout=2,.idle=.15,.poll=.1,.reconnect=.02,.oauth=oauth(),.ca_file=cas[i],.retry_initial=!strcmp(mode,"cold-retry")};
   int result=eflmail_sessions_start(pool,ids[i],&account,&options);
   /* The connection owns copies, including credentials, before asynchronous I/O. */
   memset(account.username,'x',strlen(account.username));memset(account.password,'x',strlen(account.password));eflmail_account_free(&account);
   if (!result) { Eflmail_Session_Info info;CHECK(!eflmail_sessions_get(pool,ids[i],&info));states[i].generation=info.generation; }
   return result;
}
static int event(void *data,const Eflmail_Session_Event *e)
{
   CHECK(data==states && !freed && e->account_id);
   int i=!strcmp(e->account_id,ids[0]) ? 0 : !strcmp(e->account_id,ids[1]) ? 1 : -1;CHECK(i>=0);
   State *s=&states[i];
   if (e->type==EFLMAIL_SESSION_FOCUSED) return 0;
   Eflmail_Session_Info info;CHECK(!eflmail_sessions_get(pool,e->account_id,&info) && e->generation==info.generation);
   if (e->generation!=s->generation) { CHECK(e->type==EFLMAIL_SESSION_STATUS);s->generation=e->generation; }
   Eflmail_Connection *connection=eflmail_sessions_connection(pool,e->account_id,e->generation);
   if (e->type==EFLMAIL_SESSION_TOKEN_NEEDED) {
      CHECK(connection && e->serial);s->tokens++;
      if (i==0 && !strcmp(mode,"grant-failure")) { CHECK(eflmail_sessions_oauth_token(pool,e->account_id,e->generation,e->serial,NULL)<0);return 0; }
      if (s->first_ticket) CHECK(eflmail_sessions_oauth_token(pool,e->account_id,e->generation,s->first_ticket,"obsolete")<0);
      else s->first_ticket=e->serial;
      if (s->old_generation) CHECK(eflmail_sessions_oauth_token(pool,e->account_id,s->old_generation,e->serial,"obsolete")<0);
      char token[64];snprintf(token,sizeof token,"token-%c-%d",i ? 'b' : 'a',s->tokens);
      CHECK(!eflmail_sessions_oauth_token(pool,e->account_id,e->generation,e->serial,token));
      CHECK(eflmail_sessions_oauth_token(pool,e->account_id,e->generation,e->serial,token)<0);
   } else if (e->type==EFLMAIL_SESSION_LOGIN) {
      if (e->ok) { s->logins++;s->requested=0; }
      else if (!strcmp(mode,"cold-retry")) { CHECK(i==0);s->transient_failures++; }
      else { CHECK(i==0 && failure_mode());s->failed++;CHECK(!eflmail_sessions_offline(pool,e->account_id)); }
   } else if (e->type==EFLMAIL_SESSION_FOLDERS) {
      CHECK(connection && e->count==1 && !strcmp(e->folders[0],"INBOX"));CHECK(!eflmail_connection_select(connection,"INBOX"));
   } else if (e->type==EFLMAIL_SESSION_SELECTED) {
      CHECK(!strcmp(e->mailbox,"INBOX") && e->validity==(uint32_t)(i ? 222 : 111));
   } else if (e->type==EFLMAIL_SESSION_MESSAGES) {
      CHECK(e->count>=1 && e->count<=3 && e->messages[0].uid==901);
      CHECK(strstr(e->messages[0].subject,i ? "Account B" : "Account A"));s->headers++;
   } else if (e->type==EFLMAIL_SESSION_FLAGS) {
      CHECK(i==0 && e->uid==901 && e->serial && e->seen==1);s->flags++;s->last_seen=e->seen;
   } else if (e->type==EFLMAIL_SESSION_BODY) {
      CHECK(e->uid==901 && !e->error && e->text && strstr(e->text,i ? "Body B" : "Body A"));s->bodies++;
   } else if (e->type==EFLMAIL_SESSION_MAILBOX_CHANGE) {
      if (e->total>=2) s->changes++;
      if (i==1 && e->total>=3) final_b_seen=1;
   } else if (e->type==EFLMAIL_SESSION_STOPPED) {
      CHECK(i==0 && !connection);s->stopped++;
      if (replacement_mode() && s->stopped==1) {
         Eflmail_Account wrong={.imap_host="127.0.0.1",.imap_port=ports[0],.username="wrong-principal",.password="synthetic"};
         Eflmail_Session_Options opts={.oauth=oauth()};CHECK(eflmail_sessions_start(pool,ids[0],&wrong,&opts)<0);
         s->old_generation=s->generation;CHECK(!start(0,1));CHECK(s->generation>s->old_generation);
         CHECK(!eflmail_sessions_connection(pool,ids[0],s->old_generation));
      }
   }
   /* Independent sockets may deliver their final notifications in either order. */
   if (final_b_seen && states[0].stopped && states[1].bodies) {
      CHECK(states[1].logins==1);freed=1;eflmail_sessions_free(pool);pool=NULL;
   }
   return 0;
}
static Eina_Bool step(void *data)
{
   (void)data;CHECK(++ticks<1000);
   if (!pool) { if (!eflmail_sessions_pending()) { done=1;ecore_main_loop_quit();return ECORE_CALLBACK_CANCEL; }return ECORE_CALLBACK_RENEW; }
   for (unsigned i=0;i<2;i++) if (states[i].headers && !states[i].requested && !states[i].failed) {
      Eflmail_Connection *connection=eflmail_sessions_connection(pool,ids[i],states[i].generation);
      if (connection && !eflmail_connection_fetch_body(connection,901)) states[i].requested=1;
   }
   if (!phase && states[1].bodies && (states[0].bodies || states[0].failed)) {
      Eflmail_Connection *a=eflmail_sessions_connection(pool,ids[0],states[0].generation),*b=eflmail_sessions_connection(pool,ids[1],states[1].generation);
      CHECK(b && !eflmail_sessions_focus(pool,ids[1]));CHECK(!strcmp(eflmail_sessions_focused(pool),ids[1]));
      CHECK(eflmail_sessions_connection(pool,ids[0],states[0].generation)==a && eflmail_sessions_connection(pool,ids[1],states[1].generation)==b);phase=1;
   }
   int ready=states[0].changes && states[1].changes;
   if (!strcmp(mode,"reconnect")) ready=ready && states[0].logins==2 && states[0].bodies>=2;
   if (phase==1 && ready && !states[0].failed) { CHECK(!eflmail_sessions_offline(pool,ids[0]));phase=2; }
   if (phase==2 && replacement_mode() && states[0].logins==2 && states[0].bodies>=2 && states[0].changes>=2) {
      CHECK(!eflmail_sessions_offline(pool,ids[0]));phase=3;
   }
   return ECORE_CALLBACK_RENEW;
}
static int destroy_event(void *data,const Eflmail_Session_Event *e)
{
   (void)data;CHECK(!freed);
   if (e->type==EFLMAIL_SESSION_FOCUSED) { freed=1;eflmail_sessions_free(pool);pool=NULL; }
   return 1;
}
static void unit(void)
{
   pool=eflmail_sessions_new(NULL,NULL);CHECK(pool && !eflmail_sessions_count(pool));Eflmail_Session_Info info={0};
   CHECK(eflmail_sessions_add(pool,"not-an-id","bad")<0);CHECK(!eflmail_sessions_add(pool,ids[0],"Personal ✓"));
   CHECK(eflmail_sessions_add(pool,ids[0],"duplicate")<0);CHECK(!eflmail_sessions_get(pool,ids[0],&info) && !strcmp(info.label,"Personal ✓") && !info.running);
   CHECK(!eflmail_sessions_focus(pool,ids[0]));CHECK(eflmail_sessions_focus(pool,ids[1])<0 && !strcmp(eflmail_sessions_focused(pool),ids[0]));
   for (unsigned i=1;i<EFLMAIL_SESSIONS_MAX;i++) { char id[33];snprintf(id,sizeof id,"%032x",i);CHECK(!eflmail_sessions_add(pool,id,"Offline")); }
   CHECK(eflmail_sessions_count(pool)==EFLMAIL_SESSIONS_MAX && eflmail_sessions_add(pool,ids[1],"Too many")<0);
   CHECK(!eflmail_sessions_remove(pool,ids[0]) && !eflmail_sessions_focused(pool));CHECK(eflmail_sessions_get(pool,ids[0],&info)<0);
   CHECK(eflmail_sessions_add(pool,ids[0],"Still retiring")<0);
   while (eflmail_sessions_pending()) ecore_main_loop_iterate_may_block(1);
   CHECK(!eflmail_sessions_add(pool,ids[0],"Re-added"));
   Eflmail_Account cfg={.imap_host="127.0.0.1",.imap_port=9,.username="synthetic",.password="synthetic"};
   Eflmail_Session_Options bad={.timeout=NAN};CHECK(eflmail_sessions_start(pool,ids[0],&cfg,&bad)<0);bad.timeout=-1;CHECK(eflmail_sessions_start(pool,ids[0],&cfg,&bad)<0);
   bad.timeout=0;bad.history=2;CHECK(eflmail_sessions_start(pool,ids[0],&cfg,&bad)<0);bad.history=0;bad.retry_initial=2;CHECK(eflmail_sessions_start(pool,ids[0],&cfg,&bad)<0);
   CHECK(!eflmail_sessions_connection(pool,ids[0],99) && eflmail_sessions_oauth_token(pool,ids[0],99,1,"stale")<0);
   eflmail_sessions_free(pool);pool=NULL;while (eflmail_sessions_pending()) ecore_main_loop_iterate_may_block(1);
   pool=eflmail_sessions_new(destroy_event,NULL);CHECK(!eflmail_sessions_add(pool,ids[0],"Free in callback"));CHECK(!eflmail_sessions_focus(pool,ids[0]) && !pool);
   while (eflmail_sessions_pending()) ecore_main_loop_iterate_may_block(1);
}
int main(int argc,char **argv)
{
   CHECK(argc==2 || argc==4 || argc==6);mode=argv[1];ecore_con_init();
   if (!strcmp(mode,"unit")) unit();
   else {
      CHECK(argc==4 || argc==6);if (argc==6) { cas[0]=argv[4];cas[1]=argv[5]; }ports[0]=atoi(argv[2]);ports[1]=atoi(argv[3]);pool=eflmail_sessions_new(event,states);CHECK(pool);
      CHECK(!eflmail_sessions_add(pool,ids[0],"Account A") && !eflmail_sessions_add(pool,ids[1],"Account B"));CHECK(!eflmail_sessions_focus(pool,ids[0]));
      CHECK(!start(0,0) && !start(1,0));CHECK(eflmail_sessions_start(pool,ids[1],NULL,NULL)<0);
      ecore_timer_add(.01,step,NULL);ecore_main_loop_begin();CHECK(done && freed);
      CHECK(states[1].logins==1 && states[1].bodies>=1 && states[0].stopped && !states[1].last_seen && !states[1].flags);
      if (!failure_mode()) CHECK(states[0].flags && states[0].last_seen);
      if (replacement_mode()) CHECK(states[0].logins==2 && states[0].bodies>=2 && states[0].stopped==2);
      if (!strcmp(mode,"reconnect")) CHECK(states[0].logins==2 && states[0].bodies>=2 && states[0].stopped==1);
      if (!strcmp(mode,"cold-retry")) CHECK(states[0].transient_failures && states[0].logins==1);
      if (oauth()) CHECK(states[1].tokens==1 && states[0].tokens==((!strcmp(mode,"oauth") || !strcmp(mode,"grant-failure")) ? 1 : 2));
   }
   ecore_con_shutdown();return 0;
}
