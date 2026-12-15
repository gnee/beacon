#include "sessions.h"
#include <Ecore.h>
#include <glib.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
typedef struct Link Link;
typedef struct {
   Eflmail_Session_Info info;
   Link *link;
   char principal[65];
   int removing;
} Slot;
struct Eflmail_Sessions {
   Slot slots[EFLMAIL_SESSIONS_MAX];
   char focus[33];uint64_t next_generation,next_token;
   int dead;
   Ecore_Job *cleanup;
   int (*event)(void *,const Eflmail_Session_Event *);void *data;
};
struct Link {
   Eflmail_Sessions *owner;
   Slot *slot;Eflmail_Connection *connection;
   uint64_t generation,token_request;int running,oauth,token_pending;
};
static int pending;
static int id_valid(const char *id)
{ return id && strnlen(id,33)==32 && strspn(id,"0123456789abcdef")==32; }
static Slot *find(const Eflmail_Sessions *p,const char *id)
{
   if (!p || p->dead || !id_valid(id)) return NULL;
   for (size_t i=0;i<EFLMAIL_SESSIONS_MAX;i++) if (!p->slots[i].removing && !strcmp(p->slots[i].info.id,id)) return (Slot *)&p->slots[i];
   return NULL;
}
static int emit(Eflmail_Sessions *p,Slot *slot,uint64_t generation,Eflmail_Session_Event *event)
{
   if (p->dead || slot->removing || !p->event) return 1;
   event->account_id=slot->info.id;event->generation=generation;return p->event(p->data,event);
}
static int dispatch(Link *link,Eflmail_Session_Event *event)
{
   if (!link->running || link->slot->link!=link) return 1;
   return emit(link->owner,link->slot,link->generation,event);
}
static void status(void *data,const char *text)
{ Eflmail_Session_Event e={.type=EFLMAIL_SESSION_STATUS,.text=text};dispatch(data,&e); }
static void login(void *data,int ok,const char *error)
{ Link *link=data;link->token_pending=0;Eflmail_Session_Event e={.type=EFLMAIL_SESSION_LOGIN,.ok=ok,.error=error};dispatch(link,&e); }
static void folders(void *data,const char **names,int count)
{ Eflmail_Session_Event e={.type=EFLMAIL_SESSION_FOLDERS,.folders=names,.count=count};dispatch(data,&e); }
static void messages(void *data,const Eflmail_Message *rows,int count)
{ Eflmail_Session_Event e={.type=EFLMAIL_SESSION_MESSAGES,.messages=rows,.count=count};dispatch(data,&e); }
static void content(void *data,unsigned long uid,Eflmail_Content *value)
{ Eflmail_Session_Event e={.type=EFLMAIL_SESSION_CONTENT,.uid=uid,.content=value};dispatch(data,&e); }
static void body(void *data,unsigned long uid,const char *value,const char *error)
{ Eflmail_Session_Event e={.type=EFLMAIL_SESSION_BODY,.uid=uid,.text=value,.error=error};dispatch(data,&e); }
static void raw(void *data,uint64_t serial,unsigned long uid,const void *value,size_t length,const char *error)
{ Eflmail_Session_Event e={.type=EFLMAIL_SESSION_RAW_BODY,.serial=serial,.uid=uid,.raw=value,.length=length,.error=error};dispatch(data,&e); }
static void change(void *data,unsigned long count)
{ Eflmail_Session_Event e={.type=EFLMAIL_SESSION_MAILBOX_CHANGE,.total=count};dispatch(data,&e); }
static void history(void *data,const Eflmail_History_Page *page)
{ Eflmail_Session_Event e={.type=EFLMAIL_SESSION_HISTORY,.serial=page->serial,.page=page,.mailbox=page->mailbox,.validity=page->uidvalidity};dispatch(data,&e); }
static void selected(void *data,const char *mailbox,uint32_t validity)
{ Eflmail_Session_Event e={.type=EFLMAIL_SESSION_SELECTED,.mailbox=mailbox,.validity=validity};dispatch(data,&e); }
static void seen(void *data,uint64_t serial,uint32_t uid,int value,Eflmail_Action_Result outcome)
{ Eflmail_Session_Event e={.type=EFLMAIL_SESSION_SEEN,.serial=serial,.uid=uid,.seen=value,.outcome=outcome};dispatch(data,&e); }
static void labels(void *data,const Eflmail_Label_Result *result)
{ Eflmail_Session_Event e={.type=EFLMAIL_SESSION_LABELS,.serial=result->serial,.labels=result,.uid=result->uid,.outcome=result->result};dispatch(data,&e); }
static int flags(void *data,uint64_t serial,uint32_t uid,int value)
{ Eflmail_Session_Event e={.type=EFLMAIL_SESSION_FLAGS,.serial=serial,.uid=uid,.seen=value};return dispatch(data,&e); }
static void token_needed(void *data)
{
   Link *link=data;
   if (!link->running || link->owner->dead || link->owner->next_token==UINT64_MAX) return;
   link->token_request=++link->owner->next_token;link->token_pending=1;
   Eflmail_Session_Event e={.type=EFLMAIL_SESSION_TOKEN_NEEDED,.serial=link->token_request};dispatch(link,&e);
}
static void cleanup(void *data)
{
   Eflmail_Sessions *p=data;p->cleanup=NULL;
   for (size_t i=0;i<EFLMAIL_SESSIONS_MAX;i++) {
      Slot *s=&p->slots[i];Link *link=s->link;
      if (link && !link->running) {
         uint64_t generation=link->generation;s->link=NULL;eflmail_connection_free(link->connection);free(link);
         if (!s->removing) { Eflmail_Session_Event e={.type=EFLMAIL_SESSION_STOPPED};emit(p,s,generation,&e); }
      }
      if (s->removing && !s->link) memset(s,0,sizeof *s);
   }
   if (p->dead && !p->cleanup) free(p);
   pending--;
}
static void schedule(Eflmail_Sessions *p)
{
   if (p->cleanup) return;
   p->cleanup=ecore_job_add(cleanup,p);if (p->cleanup) pending++;
}
Eflmail_Sessions *eflmail_sessions_new(int (*event)(void *,const Eflmail_Session_Event *),void *data)
{
   Eflmail_Sessions *p=calloc(1,sizeof *p);if (!p) return NULL;p->event=event;p->data=data;return p;
}
int eflmail_sessions_add(Eflmail_Sessions *p,const char *id,const char *label)
{
   if (!p || p->dead || !id_valid(id) || !label || strnlen(label,513)>512 || !g_utf8_validate(label,-1,NULL)) return -1;
   Slot *free_slot=NULL;
   for (size_t i=0;i<EFLMAIL_SESSIONS_MAX;i++) {
      if (!strcmp(p->slots[i].info.id,id)) return -1;
      if (!*p->slots[i].info.id && !free_slot) free_slot=&p->slots[i];
   }
   if (!free_slot) return -1;
   memcpy(free_slot->info.id,id,33);strcpy(free_slot->info.label,label);return 0;
}
size_t eflmail_sessions_count(const Eflmail_Sessions *p)
{
   size_t n=0;if (p && !p->dead) for (size_t i=0;i<EFLMAIL_SESSIONS_MAX;i++) if (*p->slots[i].info.id && !p->slots[i].removing) n++;
   return n;
}
int eflmail_sessions_get(const Eflmail_Sessions *p,const char *id,Eflmail_Session_Info *out)
{ Slot *s=find(p,id);if (!s || !out) return -1;*out=s->info;return 0; }
int eflmail_sessions_start(Eflmail_Sessions *p,const char *id,const Eflmail_Account *account,const Eflmail_Session_Options *options)
{
   Slot *s=find(p,id);
   if (!s || s->link || !account || !account->imap_host || !account->username || !*account->username || (account->imap_tls!=0 && account->imap_tls!=1) || p->next_generation==UINT64_MAX) return -1;
   double timeout=15,idle=1500,poll=30,reconnect=1;
   if (options) {
      double values[]={options->timeout,options->idle,options->poll,options->reconnect};
      for (size_t i=0;i<4;i++) if (!isfinite(values[i]) || values[i]<0) return -1;
      if ((options->oauth!=0 && options->oauth!=1) || (options->history!=0 && options->history!=1) || (options->retry_initial!=0 && options->retry_initial!=1)) return -1;
      if (options->timeout) timeout=options->timeout;
      if (options->idle) idle=options->idle;
      if (options->poll) poll=options->poll;
      if (options->reconnect) reconnect=options->reconnect;
   }
   char *key=g_strdup_printf("%zu:%s:%d:%d:%d:%zu:%s",strlen(account->imap_host),account->imap_host,account->imap_port,account->imap_tls,options ? options->oauth : 0,strlen(account->username),account->username);
   char *principal=g_compute_checksum_for_string(G_CHECKSUM_SHA256,key,-1);free(key);
   int mismatch=*s->principal && strcmp(s->principal,principal);
   char bound[65];memcpy(bound,principal,65);free(principal);if (mismatch) return -1;
   Link *link=calloc(1,sizeof *link);if (!link) return -1;
   link->owner=p;link->slot=s;link->oauth=options && options->oauth;
   Eflmail_Connection_Cbs callbacks={.user_data=link,.on_status=status,.on_login=login,.on_folders=folders,.on_messages=messages,
      .on_content=content,.on_body=body,.on_raw_body=raw,.on_mailbox_change=change,.on_history=history,.on_mailbox_selected=selected,
      .on_seen=seen,.on_labels=labels,.on_flags=flags};
   link->connection=eflmail_connection_new(account->imap_host,account->imap_port,account->imap_tls,account->username,account->password,&callbacks);
   if (!link->connection || eflmail_connection_options_set(link->connection,timeout,options ? options->ca_file : NULL) ||
       eflmail_connection_monitor_options_set(link->connection,idle,poll,reconnect) ||
       (link->oauth && eflmail_connection_oauth_set(link->connection,token_needed,link)) ||
       (options && options->history && eflmail_connection_history_set(link->connection,1)) ||
       (options && eflmail_connection_startup_retry_set(link->connection,options->retry_initial))) {
      eflmail_connection_free(link->connection);free(link);return -1;
   }
   memcpy(s->principal,bound,65);
   link->generation=++p->next_generation;link->running=1;s->link=link;s->info.running=1;s->info.oauth=link->oauth;s->info.generation=link->generation;
   int result=eflmail_connection_start(link->connection);
   if (result) { link->running=0;s->info.running=0;schedule(p); }
   return result;
}
int eflmail_sessions_offline(Eflmail_Sessions *p,const char *id)
{
   Slot *s=find(p,id);if (!s) return -1;
   if (s->link) { s->link->running=0;s->info.running=0;schedule(p); }return 0;
}
int eflmail_sessions_remove(Eflmail_Sessions *p,const char *id)
{
   Slot *s=find(p,id);if (!s) return -1;
   if (!strcmp(p->focus,id)) p->focus[0]=0;
   s->removing=1;s->info.running=0;if (s->link) s->link->running=0;schedule(p);return 0;
}
int eflmail_sessions_focus(Eflmail_Sessions *p,const char *id)
{
   Slot *s=find(p,id);if (!s) return -1;
   if (!strcmp(p->focus,id)) return 0;
   memcpy(p->focus,id,33);Eflmail_Session_Event e={.type=EFLMAIL_SESSION_FOCUSED};emit(p,s,s->info.generation,&e);return 0;
}
const char *eflmail_sessions_focused(const Eflmail_Sessions *p)
{ return p && !p->dead && *p->focus ? p->focus : NULL; }
Eflmail_Connection *eflmail_sessions_connection(Eflmail_Sessions *p,const char *id,uint64_t generation)
{
   Slot *s=find(p,id);return s && s->link && s->link->running && s->link->generation==generation ? s->link->connection : NULL;
}
int eflmail_sessions_oauth_token(Eflmail_Sessions *p,const char *id,uint64_t generation,uint64_t request,const char *token)
{
   Slot *s=find(p,id);if (!s || !s->link || !s->link->running || !s->link->oauth || s->link->generation!=generation || !s->link->token_pending || !request || s->link->token_request!=request) return -1;
   s->link->token_pending=0;return eflmail_connection_oauth_token(s->link->connection,token);
}
void eflmail_sessions_free(Eflmail_Sessions *p)
{
   if (!p || p->dead) return;
   p->dead=1;p->event=NULL;p->data=NULL;
   for (size_t i=0;i<EFLMAIL_SESSIONS_MAX;i++) if (p->slots[i].link) { p->slots[i].link->running=0;p->slots[i].info.running=0; }
   schedule(p);
}
int eflmail_sessions_pending(void) { return pending; }
