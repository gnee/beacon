#define _GNU_SOURCE
#include "secrets.h"
#include <libsecret/secret.h>
#include <json-c/json.h>
#include <string.h>
static const SecretSchema schema={"org.eflmail.Google",SECRET_SCHEMA_NONE,
   {{"account",SECRET_SCHEMA_ATTRIBUTE_STRING},{"provider",SECRET_SCHEMA_ATTRIBUTE_STRING},{NULL,0}},0,NULL,NULL,NULL,NULL,NULL,NULL,NULL};
static int valid_id(const char *id)
{ if (!id || strlen(id)!=32) return 0; for (const char *p=id;*p;p++) if (!g_ascii_isdigit(*p) && (*p<'a' || *p>'f')) return 0; return 1; }
void eflmail_secret_clear(Eflmail_Secret *v)
{
   if (v->refresh_token) explicit_bzero(v->refresh_token,strlen(v->refresh_token));
   if (v->client_secret) explicit_bzero(v->client_secret,strlen(v->client_secret));
   g_free(v->client_id); g_free(v->client_secret); g_free(v->refresh_token); g_free(v->subject); g_free(v->email); memset(v,0,sizeof *v);
}
static int failure(GError *issue,char **error)
{
   *error=g_strdup(issue && g_error_matches(issue,G_IO_ERROR,G_IO_ERROR_CANCELLED) ? "Credential operation cancelled" :
      "Desktop secret service unavailable or locked; unlock your keyring and retry");
   g_clear_error(&issue); return -1;
}
static int text_valid(const char *s,size_t bound)
{ if (!s || !*s || strlen(s)>bound) return 0; for (;*s;s++) if ((unsigned char)*s<32 || *s==127) return 0; return 1; }
int eflmail_secret_put(const char *id,const Eflmail_Secret *v,GCancellable *cancel,char **error)
{
   *error=NULL;
   if (!valid_id(id) || !v || !text_valid(v->client_id,1024) || !text_valid(v->refresh_token,8192) ||
       !text_valid(v->subject,255) || !text_valid(v->email,254) || (v->client_secret && strlen(v->client_secret)>4096)) {
      *error=g_strdup("Invalid protected credential"); return -1;
   }
   json_object *obj=json_object_new_object();
#define ADD(field) json_object_object_add(obj,#field,json_object_new_string(v->field ? v->field : ""))
   ADD(client_id); ADD(client_secret); ADD(refresh_token); ADD(subject); ADD(email);
#undef ADD
   const char *json=json_object_to_json_string_ext(obj,JSON_C_TO_STRING_PLAIN);
   GError *issue=NULL;
   int ok=secret_password_store_sync(&schema,SECRET_COLLECTION_DEFAULT,"eflmail Google authorization",json,cancel,&issue,"account",id,"provider","google",NULL);
   /* json-c owns the serialization and member copies until put. */
   json_object_put(obj);
   if (!ok) return failure(issue,error);
   g_clear_error(&issue); return 0;
}
int eflmail_secret_get(const char *id,Eflmail_Secret *v,GCancellable *cancel,char **error)
{
   memset(v,0,sizeof *v); *error=NULL;
   if (!valid_id(id)) { *error=g_strdup("Invalid account identity"); return -1; }
   GError *issue=NULL; char *text=secret_password_lookup_sync(&schema,cancel,&issue,"account",id,"provider","google",NULL);
   if (issue) { secret_password_free(text); return failure(issue,error); }
   if (!text) { *error=g_strdup("No protected authorization for this account; sign in again"); return -1; }
   json_object *obj=strlen(text)<=24576 ? json_tokener_parse(text) : NULL;
   int ok=obj && json_object_is_type(obj,json_type_object);
#define GET(field,bound) do { json_object *member=NULL; const char *str=NULL; \
   if (!obj || !json_object_object_get_ex(obj,#field,&member) || !json_object_is_type(member,json_type_string) || \
       !(str=json_object_get_string(member)) || strlen(str)!=(size_t)json_object_get_string_len(member) || strlen(str)>bound) ok=0; \
   else v->field=g_strdup(str); } while (0)
   GET(client_id,1024); GET(client_secret,4096); GET(refresh_token,8192); GET(subject,255); GET(email,254);
#undef GET
   if (obj) json_object_put(obj);
   secret_password_free(text);
   if (!ok || !text_valid(v->client_id,1024) || !text_valid(v->refresh_token,8192) || !text_valid(v->subject,255) || !text_valid(v->email,254)) {
      eflmail_secret_clear(v); *error=g_strdup("Invalid protected authorization; sign in again"); return -1;
   }
   return 0;
}
int eflmail_secret_remove(const char *id,GCancellable *cancel,char **error)
{
   *error=NULL; if (!valid_id(id)) { *error=g_strdup("Invalid account identity"); return -1; }
   GError *issue=NULL;
   secret_password_clear_sync(&schema,cancel,&issue,"account",id,"provider","google",NULL);
   return issue ? failure(issue,error) : 0;
}
