#include "draft.h"
#include "threading.h"
#include <glib.h>
#include <json-c/json.h>
#include <stdlib.h>
#include <string.h>

static const char *const names[]={"from","to","cc","bcc","subject","body","in_reply_to","references"};
static int valid_id(const char *id)
{ return id && strlen(id)==32 && strspn(id,"0123456789abcdef")==32; }
int eflmail_draft_id_new(char id[EFLMAIL_STORE_ID_SIZE])
{
   if (!id) return EFLMAIL_STORE_INVALID;
   char *uuid=g_uuid_string_random();
   if (!uuid) return EFLMAIL_STORE_ERROR;
   size_t n=0;
   for (const char *p=uuid;*p;p++) if (*p!='-') id[n++]=*p;
   id[n]=0; g_free(uuid); return EFLMAIL_STORE_OK;
}
void eflmail_draft_clear(Eflmail_Draft *d)
{
   if (!d) return;
   free(d->from); free(d->to); free(d->cc); free(d->bcc); free(d->subject); free(d->body);free(d->in_reply_to);free(d->references);
   memset(d,0,sizeof *d);
}
static int draft_write(Eflmail_Store *store,const char *account,const Eflmail_Draft *d,
   const char *attempt,Eflmail_Delivery *delivery,const atomic_bool *cancel)
{
   if (!valid_id(account) || !d || !valid_id(d->id)) return EFLMAIL_STORE_INVALID;
   const char *fields[]={d->from,d->to,d->cc,d->bcc,d->subject,d->body,d->in_reply_to,d->references};
   size_t total=0;
   for (unsigned i=0;i<G_N_ELEMENTS(fields);i++) {
      size_t n=fields[i] ? strnlen(fields[i],EFLMAIL_DRAFT_TEXT_MAX+1u) : 0;
      if (n>EFLMAIL_DRAFT_TEXT_MAX || n>EFLMAIL_DRAFT_TEXT_MAX-total || (fields[i] && !g_utf8_validate(fields[i],(gssize)n,NULL))) return EFLMAIL_STORE_INVALID;
      total+=n;
   }
   if (!eflmail_thread_ids_valid(d->in_reply_to,1) || !eflmail_thread_ids_valid(d->references,EFLMAIL_THREAD_IDS)) return EFLMAIL_STORE_INVALID;
   struct json_object *root=json_object_new_object();
   if (!root) return EFLMAIL_STORE_ERROR;
   json_object_object_add(root,"version",json_object_new_int(2));
   for (unsigned i=0;i<G_N_ELEMENTS(fields);i++) json_object_object_add(root,names[i],json_object_new_string(fields[i] ? fields[i] : ""));
   size_t n=0; const char *raw=json_object_to_json_string_length(root,JSON_C_TO_STRING_PLAIN,&n);
   int result=raw ? (attempt ? eflmail_store_submission_begin(store,account,d->id,attempt,raw,n,delivery,cancel) :
      eflmail_store_local_put(store,account,d->id,EFLMAIL_LOCAL_DRAFT,raw,n,cancel)) : EFLMAIL_STORE_ERROR;
   json_object_put(root); return result;
}
int eflmail_draft_save(Eflmail_Store *store,const char *account,const Eflmail_Draft *d,const atomic_bool *cancel)
{ return draft_write(store,account,d,NULL,NULL,cancel); }
int eflmail_draft_submission_begin(Eflmail_Store *store,const char *account,const Eflmail_Draft *d,
   const char *attempt,Eflmail_Delivery *out,const atomic_bool *cancel)
{
   if (!valid_id(attempt) || !out) return EFLMAIL_STORE_INVALID;
   return draft_write(store,account,d,attempt,out,cancel);
}
int eflmail_draft_load(Eflmail_Store *store,const char *account,const char *id,Eflmail_Draft *out)
{
   if (!valid_id(account) || !valid_id(id) || !out) return EFLMAIL_STORE_INVALID;
   void *raw=NULL; size_t length=0;
   int result=eflmail_store_local_get(store,account,id,EFLMAIL_LOCAL_DRAFT,&raw,&length);
   if (result) return result;
   struct json_tokener *tok=json_tokener_new();
   if (!tok) { free(raw); return EFLMAIL_STORE_ERROR; }
   json_tokener_set_flags(tok,JSON_TOKENER_STRICT|JSON_TOKENER_VALIDATE_UTF8);
   struct json_object *root=json_tokener_parse_ex(tok,raw,(int)length);
   int valid=json_tokener_get_error(tok)==json_tokener_success && json_tokener_get_parse_end(tok)==length && json_object_is_type(root,json_type_object);
   free(raw); json_tokener_free(tok);
   struct json_object *version=NULL;
   valid=valid && json_object_object_get_ex(root,"version",&version) && json_object_is_type(version,json_type_int);
   int64_t format=valid ? json_object_get_int64(version) : 0;
   valid=valid && (format==1 || format==2) && json_object_object_length(root)==(format==1 ? 7 : 9);
   Eflmail_Draft d={0}; char **fields[]={&d.from,&d.to,&d.cc,&d.bcc,&d.subject,&d.body,&d.in_reply_to,&d.references}; size_t total=0;
   for (unsigned i=0;valid && i<G_N_ELEMENTS(fields);i++) {
      if (format==1 && i>=6) { *fields[i]=strdup("");if (!*fields[i]) { result=EFLMAIL_STORE_ERROR;valid=0; }continue; }
      struct json_object *value=NULL;
      valid=json_object_object_get_ex(root,names[i],&value) && json_object_is_type(value,json_type_string);
      if (!valid) break;
      const char *text=json_object_get_string(value); size_t n=(size_t)json_object_get_string_len(value);
      valid=n<=EFLMAIL_DRAFT_TEXT_MAX-total && strlen(text)==n && g_utf8_validate(text,(gssize)n,NULL);
      if (!valid) break;
      total+=n; *fields[i]=strdup(text);
      if (!*fields[i]) { result=EFLMAIL_STORE_ERROR; valid=0; }
   }
   json_object_put(root);
   if (valid && (!eflmail_thread_ids_valid(d.in_reply_to,1) || !eflmail_thread_ids_valid(d.references,EFLMAIL_THREAD_IDS))) valid=0;
   if (!valid) { eflmail_draft_clear(&d); return result ? result : EFLMAIL_STORE_INVALID; }
   memcpy(d.id,id,sizeof d.id); *out=d; return EFLMAIL_STORE_OK;
}
int eflmail_draft_list(Eflmail_Store *store,const char *account,const char *after,Eflmail_Draft_Page *out)
{
   if (!out) return EFLMAIL_STORE_INVALID;
   Eflmail_Draft_Page page={0};
   int result=eflmail_store_local_drafts_page(store,account,after,page.ids,EFLMAIL_DRAFT_PAGE_SIZE,&page.count,&page.has_more);
   if (!result) *out=page;
   return result;
}
