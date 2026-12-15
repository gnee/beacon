#include "draft.h"
#include "signature_internal.h"
#include "attachment.h"
#include "encoding.h"
#include "rich_text.h"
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
   free(d->from); free(d->to); free(d->cc); free(d->bcc); free(d->subject); free(d->body);free(d->body_markup);free(d->in_reply_to);free(d->references);
   eflmail_attachment_list_clear(d->attachments,d->attachment_count);
   eflmail_signature_clear(&d->signature);
   memset(d,0,sizeof *d);
}
/* The plain body and its canonical markup form describe the same text; both
 * are compared with CRLF and lone CR normalized to LF, matching how
 * eflmail_rich_from_plain maps every line ending to <br>. */
static int plain_matches(const char *body,const char *plain)
{
   if (!body) body="";
   if (!plain) plain="";
   for (;;) {
      char b=*body,t=*plain;
      body++;plain++;
      if (b=='\r') { b='\n'; if (*body=='\n') body++; }
      if (t=='\r') { t='\n'; if (*plain=='\n') plain++; }
      if (b!=t) return 0;
      if (!b) return 1;
   }
}
static int draft_write(Eflmail_Store *store,const char *account,const Eflmail_Draft *d,
   const char *attempt,Eflmail_Delivery *delivery,const atomic_bool *cancel)
{
   if (!valid_id(account) || !d || !valid_id(d->id) ||
       !eflmail_attachment_list_valid(d->attachments,d->attachment_count) || !eflmail_signature_valid(&d->signature)) return EFLMAIL_STORE_INVALID;
   if (d->signature.identity) {
      char *identity=eflmail_signature_identity(d->from);int same=identity && !strcmp(identity,d->signature.identity);free(identity);
      if (!same) return EFLMAIL_STORE_INVALID;
   }
   char *markup = d->body_markup ? eflmail_rich_normalize(d->body_markup) :
      eflmail_rich_from_plain(d->body ? d->body : "");
   char *derived = markup ? eflmail_rich_to_plain(markup) : NULL;
   if (!markup || !derived || (d->body && !plain_matches(d->body,derived))) {
      free(markup);free(derived);return EFLMAIL_STORE_INVALID;
   }
   /* The plain body is stored exactly as provided; a markup-only caller gets
    * the text derived from its canonical markup. Plain fields keep the legacy
    * v1-v3 budget; the derived markup is bounded on its own so resaving a
    * legacy draft never fails on expansion. */
   const char *plain = d->body ? d->body : derived;
   const char *fields[]={d->from,d->to,d->cc,d->bcc,d->subject,plain,d->in_reply_to,d->references};
   if (strlen(markup) > EFLMAIL_RICH_TEXT_MAX) { free(markup);free(derived);return EFLMAIL_STORE_INVALID; }
   size_t total=0;
   for (unsigned i=0;i<G_N_ELEMENTS(fields);i++) {
      size_t n=fields[i] ? strnlen(fields[i],EFLMAIL_DRAFT_TEXT_MAX+1u) : 0;
      if (n>EFLMAIL_DRAFT_TEXT_MAX || n>EFLMAIL_DRAFT_TEXT_MAX-total || (fields[i] && !g_utf8_validate(fields[i],(gssize)n,NULL))) {
         free(markup);free(derived);return EFLMAIL_STORE_INVALID;
      }
      total+=n;
   }
   if (!eflmail_thread_ids_valid(d->in_reply_to,1) || !eflmail_thread_ids_valid(d->references,EFLMAIL_THREAD_IDS)) {
      free(markup);free(derived);return EFLMAIL_STORE_INVALID;
   }
   struct json_object *root=json_object_new_object();
   if (!root) { free(markup);free(derived);return EFLMAIL_STORE_ERROR; }
   json_object_object_add(root,"version",json_object_new_int(d->signature.identity ? 5 : 4));
   for (unsigned i=0;i<G_N_ELEMENTS(fields);i++) json_object_object_add(root,names[i],json_object_new_string(fields[i] ? fields[i] : ""));
   json_object_object_add(root,"body_markup",json_object_new_string(markup));
   struct json_object *attachments=json_object_new_array();
   if (!attachments) { json_object_put(root);free(markup);free(derived);return EFLMAIL_STORE_ERROR; }
   for (size_t i=0;i<d->attachment_count;i++) {
      const Eflmail_Attachment *a=&d->attachments[i];
      char *encoded=eflmail_base64_encode(a->data,a->length);
      struct json_object *entry=encoded ? json_object_new_object() : NULL;
      if (!entry) { free(encoded); json_object_put(attachments); json_object_put(root); free(markup);free(derived);return EFLMAIL_STORE_ERROR; }
      json_object_object_add(entry,"name",json_object_new_string(a->name));
      json_object_object_add(entry,"type",json_object_new_string(a->type));
      json_object_object_add(entry,"size",json_object_new_int64((int64_t)a->length));
      json_object_object_add(entry,"data",json_object_new_string(encoded));
      free(encoded);
      if (json_object_array_add(attachments,entry)) { json_object_put(entry); json_object_put(attachments); json_object_put(root); free(markup);free(derived);return EFLMAIL_STORE_ERROR; }
   }
   json_object_object_add(root,"attachments",attachments);
   if (d->signature.identity) {
      char *signature=eflmail_signature_encode(&d->signature);
      if (!signature) { json_object_put(root);free(markup);free(derived);return EFLMAIL_STORE_INVALID; }
      json_object_object_add(root,"signature",json_object_new_string(signature));free(signature);
   }
   size_t n=0; const char *raw=json_object_to_json_string_length(root,JSON_C_TO_STRING_PLAIN,&n);
   int result=raw && n<=EFLMAIL_LOCAL_PAYLOAD_MAX ? (attempt ? eflmail_store_submission_begin(store,account,d->id,attempt,raw,n,delivery,cancel) :
      eflmail_store_local_put(store,account,d->id,EFLMAIL_LOCAL_DRAFT,raw,n,cancel)) : EFLMAIL_STORE_ERROR;
   json_object_put(root); free(markup);free(derived);return result;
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
   valid=valid && (format==1 || format==2 || format==3 || format==4 || format==5) &&
      json_object_object_length(root)==(format==1 ? 7 : format==2 ? 9 : format==3 ? 10 : format==4 ? 11 : 12);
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
   if (valid) {
      if (format>=4) {
         struct json_object *value=NULL;
         valid=json_object_object_get_ex(root,"body_markup",&value) && json_object_is_type(value,json_type_string);
         const char *text=valid ? json_object_get_string(value) : NULL;
         size_t n=valid ? (size_t)json_object_get_string_len(value) : 0;
         valid=valid && n<=EFLMAIL_RICH_TEXT_MAX && strlen(text)==n;
         if (valid) {
            /* Drafts written before the <em>/<link> canonical renames carry the
             * older <i>/<u> tags; any markup that derives back to the plain body
             * is accepted as stored and canonicalized on the next save. */
            char *normal=eflmail_rich_normalize(text),*plain=normal ? eflmail_rich_to_plain(normal) : NULL;
            valid=normal && plain && plain_matches(d.body,plain);
            free(plain);free(normal);
            if (valid && !(d.body_markup=strdup(text))) { result=EFLMAIL_STORE_ERROR;valid=0; }
         }
      } else {
         d.body_markup=eflmail_rich_from_plain(d.body);
         if (!d.body_markup) { result=EFLMAIL_STORE_ERROR; valid=0; }
      }
   }
   if (valid && format>=3) {
      struct json_object *attachments=NULL;
      valid=json_object_object_get_ex(root,"attachments",&attachments) &&
         json_object_is_type(attachments,json_type_array);
      size_t count=valid ? json_object_array_length(attachments) : 0;
      valid=valid && count<=EFLMAIL_ATTACHMENT_MAX;
      if (valid && count) {
         d.attachments=calloc(count,sizeof *d.attachments);
         if (!d.attachments) { result=EFLMAIL_STORE_ERROR; valid=0; }
      }
      for (size_t i=0;valid && i<count;i++) {
         struct json_object *entry=json_object_array_get_idx(attachments,i),*name=NULL,*type=NULL,*size=NULL,*data=NULL;
         valid=json_object_is_type(entry,json_type_object) && json_object_object_length(entry)==4 &&
            json_object_object_get_ex(entry,"name",&name) && json_object_is_type(name,json_type_string) &&
            json_object_object_get_ex(entry,"type",&type) && json_object_is_type(type,json_type_string) &&
            json_object_object_get_ex(entry,"size",&size) && json_object_is_type(size,json_type_int) &&
            json_object_object_get_ex(entry,"data",&data) && json_object_is_type(data,json_type_string);
         if (!valid) break;
         const char *name_text=json_object_get_string(name),*type_text=json_object_get_string(type),*encoded=json_object_get_string(data);
         size_t name_n=(size_t)json_object_get_string_len(name),type_n=(size_t)json_object_get_string_len(type),encoded_n=(size_t)json_object_get_string_len(data);
         int64_t length=json_object_get_int64(size);
         valid=length>=0 && (uint64_t)length<=EFLMAIL_ATTACHMENT_FILE_MAX &&
            name_n<=EFLMAIL_ATTACHMENT_NAME_MAX && strlen(name_text)==name_n &&
            type_n<=EFLMAIL_ATTACHMENT_TYPE_MAX && strlen(type_text)==type_n &&
            encoded_n<=4u*((EFLMAIL_ATTACHMENT_FILE_MAX+2u)/3u)+4u && strlen(encoded)==encoded_n &&
            eflmail_attachment_name_valid(name_text) && eflmail_attachment_type_valid(type_text);
         if (!valid) break;
         unsigned char *decoded=NULL; size_t decoded_n=0;
         if (eflmail_base64_decode(encoded,encoded_n,&decoded,&decoded_n) || decoded_n!=(size_t)length) {
            free(decoded); valid=0; break;
         }
         Eflmail_Attachment *a=&d.attachments[i];
         a->name=strdup(name_text); a->type=strdup(type_text); a->data=decoded; a->length=decoded_n;
         d.attachment_count=i+1;
         if (!a->name || !a->type) { result=EFLMAIL_STORE_ERROR; valid=0; break; }
      }
      if (valid && !eflmail_attachment_list_valid(d.attachments,d.attachment_count)) valid=0;
   }
   if (valid && format==5) {
      struct json_object *value=NULL;
      valid=json_object_object_get_ex(root,"signature",&value) && json_object_is_type(value,json_type_string);
      const char *text=valid ? json_object_get_string(value) : NULL;
      valid=valid && strlen(text)==(size_t)json_object_get_string_len(value) && !eflmail_signature_decode(text,&d.signature);
   }
   if (valid && d.signature.identity) {
      char *identity=eflmail_signature_identity(d.from);valid=identity && !strcmp(identity,d.signature.identity);free(identity);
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
