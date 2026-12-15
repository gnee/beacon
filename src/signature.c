#include "signature_internal.h"
#include "encoding.h"
#include "recipients.h"
#include "rich_text.h"
#include <glib.h>
#include <json-c/json.h>
#include <stdlib.h>
#include <string.h>
const char *eflmail_signature_image_type(const unsigned char *p,size_t n,unsigned *width,unsigned *height)
{
   unsigned w=0,h=0;const char *type=NULL;
   if (n>=24 && !memcmp(p,"\x89PNG\r\n\x1a\n",8) && !memcmp(p+12,"IHDR",4)) {
      w=((unsigned)p[16]<<24)|((unsigned)p[17]<<16)|((unsigned)p[18]<<8)|p[19];
      h=((unsigned)p[20]<<24)|((unsigned)p[21]<<16)|((unsigned)p[22]<<8)|p[23];type="image/png";
   } else if (n>=10 && (!memcmp(p,"GIF87a",6) || !memcmp(p,"GIF89a",6))) {
      w=p[6]|((unsigned)p[7]<<8);h=p[8]|((unsigned)p[9]<<8);type="image/gif";
   } else if (n>=4 && p[0]==255 && p[1]==216) {
      size_t i=2;
      while (i+3<n) {
         if (p[i++]!=255) break;
         while (i<n && p[i]==255) i++;
         if (i>=n) break;
         unsigned marker=p[i++];if (marker==217 || marker==218) break;
         if (marker==1 || (marker>=208 && marker<=216)) continue;
         if (i+1>=n) break;
         size_t length=((size_t)p[i]<<8)|p[i+1];if (length<2 || length>n-i) break;
         if (length>=8 && ((marker>=192 && marker<=195) || (marker>=197 && marker<=199) || (marker>=201 && marker<=203) || (marker>=205 && marker<=207))) {
            h=((unsigned)p[i+3]<<8)|p[i+4];w=((unsigned)p[i+5]<<8)|p[i+6];type="image/jpeg";break;
         }
         i+=length;
      }
   }
   if (!type || !w || !h || w>4096 || h>4096 || (uint64_t)w*h>4u*1024u*1024u) return NULL;
   if (width) *width=w;
   if (height) *height=h;
   return type;
}
char *eflmail_signature_identity(const char *text)
{
   Eflmail_Address_List list={0};char *error=NULL,*address=NULL;
   if (!eflmail_address_list_parse(text ? text : "",&list,&error) && list.count==1) address=g_strdup(list.rows[0].address);
   eflmail_address_list_clear(&list);free(error);return address;
}
void eflmail_signature_clear(Eflmail_Signature *s)
{
   if (!s) return;
   free(s->identity);free(s->html);free(s->plain);
   for (size_t i=0;i<EFLMAIL_SIGNATURE_ASSETS_MAX;i++) { free(s->assets[i].cid);eflmail_attachment_clear(&s->assets[i].file); }
   memset(s,0,sizeof *s);
}
static int resolve_cid(void *data,const char *src,const char *alt,char **error)
{
   (void)alt;(void)error;const Eflmail_Signature *s=data;
   if (strncmp(src,"cid:",4)) return -1;
   for (size_t i=0;i<s->count;i++) if (!strcmp(src+4,s->assets[i].cid)) return (int)i;
   return -1;
}
int eflmail_signature_valid(const Eflmail_Signature *s)
{
   if (!s) return 1;
   if (!s->identity && !s->html && !s->plain && !s->count) return 1;
   if (!s->identity || !s->html || !s->plain || s->count>EFLMAIL_SIGNATURE_ASSETS_MAX) return 0;
   char *identity=eflmail_signature_identity(s->identity);int valid=identity && !strcmp(identity,s->identity);free(identity);
   if (!valid || strlen(s->html)>EFLMAIL_SIGNATURE_HTML_MAX || strlen(s->plain)>EFLMAIL_SIGNATURE_HTML_MAX) return 0;
   if (!*s->html) return !*s->plain && !s->count;
   size_t total=0;
   for (size_t i=0;i<s->count;i++) {
      const Eflmail_Signature_Asset *a=&s->assets[i];
      if (!a->cid || !eflmail_attachment_valid(&a->file) || !a->file.length || a->file.length>EFLMAIL_SIGNATURE_ASSET_MAX ||
          (strcmp(a->file.type,"image/png") && strcmp(a->file.type,"image/jpeg") && strcmp(a->file.type,"image/gif"))) return 0;
      const char *detected=eflmail_signature_image_type(a->file.data,a->file.length,NULL,NULL);if (!detected || strcmp(detected,a->file.type)) return 0;
      total+=a->file.length;if (total>EFLMAIL_SIGNATURE_TOTAL_MAX) return 0;
      char *digest=g_compute_checksum_for_data(G_CHECKSUM_SHA256,a->file.data,a->file.length),*cid=g_strdup_printf("signature-%s@eflmail.invalid",digest);free(digest);
      int same=!strcmp(a->cid,cid);free(cid);if (!same) return 0;
      for (size_t j=0;j<i;j++) if (!strcmp(s->assets[j].cid,a->cid)) return 0;
      char *ref=g_strdup_printf("src=\"cid:%s\"",a->cid);int used=strstr(s->html,ref)!=NULL;free(ref);if (!used) return 0;
   }
   Eflmail_Signature normalized={0};
   /* The resolver indexes the original assets; provide those ids to the writer
    * without taking ownership. The normalized temporary only owns its strings. */
   for (size_t i=0;i<s->count;i++) normalized.assets[i].cid=s->assets[i].cid;
   valid=!eflmail_signature_normalize(s->html,&normalized,resolve_cid,(void *)s,NULL) &&
      !strcmp(normalized.html,s->html) && !strcmp(normalized.plain,s->plain);
   free(normalized.html);free(normalized.plain);return valid;
}
int eflmail_signature_copy(Eflmail_Signature *out,const Eflmail_Signature *s)
{
   if (!out || (s && s->count>EFLMAIL_SIGNATURE_ASSETS_MAX)) return -1;
   if (s && ((s->identity && strnlen(s->identity,513)>512) || (s->html && strnlen(s->html,EFLMAIL_SIGNATURE_HTML_MAX+1)>EFLMAIL_SIGNATURE_HTML_MAX) || (s->plain && strnlen(s->plain,EFLMAIL_SIGNATURE_HTML_MAX+1)>EFLMAIL_SIGNATURE_HTML_MAX))) return -1;
   size_t total=0;
   if (s) for (size_t i=0;i<s->count;i++) {
      if (!eflmail_attachment_valid(&s->assets[i].file) || !s->assets[i].cid || strnlen(s->assets[i].cid,101)>100 || s->assets[i].file.length>EFLMAIL_SIGNATURE_ASSET_MAX) return -1;
      total+=s->assets[i].file.length;if (total>EFLMAIL_SIGNATURE_TOTAL_MAX) return -1;
   }
   Eflmail_Signature copy={0};
   if (s) {
      copy.identity=g_strdup(s->identity);copy.html=g_strdup(s->html);copy.plain=g_strdup(s->plain);copy.count=s->count;
      for (size_t i=0;i<s->count;i++) {
         copy.assets[i].cid=g_strdup(s->assets[i].cid);copy.assets[i].file=s->assets[i].file;
         copy.assets[i].file.name=g_strdup(s->assets[i].file.name);copy.assets[i].file.type=g_strdup(s->assets[i].file.type);
         copy.assets[i].file.data=g_memdup2(s->assets[i].file.data,s->assets[i].file.length);
      }
   }
   *out=copy;return 0;
}
int eflmail_signature_equal(const Eflmail_Signature *a,const Eflmail_Signature *b)
{
   if (!a || !b || a->count>EFLMAIL_SIGNATURE_ASSETS_MAX || b->count>EFLMAIL_SIGNATURE_ASSETS_MAX || a->count!=b->count) return a==b;
   if (g_strcmp0(a->identity,b->identity) || g_strcmp0(a->html,b->html) || g_strcmp0(a->plain,b->plain)) return 0;
   for (size_t i=0;i<a->count;i++) if (g_strcmp0(a->assets[i].cid,b->assets[i].cid) ||
       !eflmail_attachment_list_equal(&a->assets[i].file,1,&b->assets[i].file,1)) return 0;
   return 1;
}
char *eflmail_signature_encode(const Eflmail_Signature *s)
{
   if (!s || !s->identity || !eflmail_signature_valid(s)) return NULL;
   struct json_object *root=json_object_new_object(),*array=json_object_new_array();
   json_object_object_add(root,"version",json_object_new_int(1));
   json_object_object_add(root,"identity",json_object_new_string(s->identity));
   json_object_object_add(root,"html",json_object_new_string(s->html));json_object_object_add(root,"plain",json_object_new_string(s->plain));
   for (size_t i=0;i<s->count;i++) {
      const Eflmail_Signature_Asset *a=&s->assets[i];struct json_object *entry=json_object_new_object();
      char *encoded=eflmail_base64_encode(a->file.data,a->file.length);
      if (!encoded) { json_object_put(root);json_object_put(array);return NULL; }
      json_object_object_add(entry,"cid",json_object_new_string(a->cid));json_object_object_add(entry,"type",json_object_new_string(a->file.type));
      json_object_object_add(entry,"size",json_object_new_int64(a->file.length));json_object_object_add(entry,"data",json_object_new_string(encoded));free(encoded);json_object_array_add(array,entry);
   }
   json_object_object_add(root,"assets",array);char *text=g_strdup(json_object_to_json_string_ext(root,JSON_C_TO_STRING_PLAIN));json_object_put(root);return text;
}
static const char *string(struct json_object *root,const char *key,size_t max)
{
   struct json_object *value=NULL;if (!json_object_object_get_ex(root,key,&value) || !json_object_is_type(value,json_type_string)) return NULL;
   const char *text=json_object_get_string(value);size_t n=json_object_get_string_len(value);
   return n<=max && strlen(text)==n && g_utf8_validate(text,n,NULL) ? text : NULL;
}
int eflmail_signature_decode(const char *text,Eflmail_Signature *out)
{
   if (!text || !out || strnlen(text,EFLMAIL_SIGNATURE_PAYLOAD_MAX+1)>EFLMAIL_SIGNATURE_PAYLOAD_MAX) return -1;
   struct json_tokener *tok=json_tokener_new();json_tokener_set_flags(tok,JSON_TOKENER_STRICT|JSON_TOKENER_VALIDATE_UTF8);
   struct json_object *root=json_tokener_parse_ex(tok,text,(int)strlen(text)),*version=NULL,*assets=NULL;
   int valid=json_tokener_get_error(tok)==json_tokener_success && json_tokener_get_parse_end(tok)==strlen(text) &&
      json_object_is_type(root,json_type_object) && json_object_object_length(root)==5 &&
      json_object_object_get_ex(root,"version",&version) && json_object_is_type(version,json_type_int) && json_object_get_int(version)==1 &&
      json_object_object_get_ex(root,"assets",&assets) && json_object_is_type(assets,json_type_array) && json_object_array_length(assets)<=EFLMAIL_SIGNATURE_ASSETS_MAX;
   json_tokener_free(tok);Eflmail_Signature s={0};
   if (valid) { s.identity=g_strdup(string(root,"identity",512));s.html=g_strdup(string(root,"html",EFLMAIL_SIGNATURE_HTML_MAX));s.plain=g_strdup(string(root,"plain",EFLMAIL_SIGNATURE_HTML_MAX));valid=s.identity && s.html && s.plain; }
   for (size_t i=0;valid && i<json_object_array_length(assets);i++) {
      struct json_object *entry=json_object_array_get_idx(assets,i),*size=NULL;
      if (!json_object_is_type(entry,json_type_object)) { valid=0;break; }
      const char *cid=string(entry,"cid",100),*type=string(entry,"type",64),*encoded=string(entry,"data",4u*((EFLMAIL_SIGNATURE_ASSET_MAX+2)/3));
      valid=json_object_is_type(entry,json_type_object) && json_object_object_length(entry)==4 && cid && type && encoded &&
         json_object_object_get_ex(entry,"size",&size) && json_object_is_type(size,json_type_int) && json_object_get_int64(size)>0 && json_object_get_int64(size)<=EFLMAIL_SIGNATURE_ASSET_MAX;
      if (!valid) break;
      Eflmail_Signature_Asset *a=&s.assets[i];s.count=i+1;a->cid=g_strdup(cid);a->file.type=g_strdup(type);
      a->file.name=g_strdup_printf("signature-%zu.%s",i,!strcmp(type,"image/png") ? "png" : !strcmp(type,"image/jpeg") ? "jpg" : "gif");
      valid=!eflmail_base64_decode(encoded,strlen(encoded),&a->file.data,&a->file.length) && a->file.length==(size_t)json_object_get_int64(size);
   }
   json_object_put(root);if (valid) valid=eflmail_signature_valid(&s);
   if (!valid) { eflmail_signature_clear(&s);return -1; }*out=s;return 0;
}
char *eflmail_signature_plain(const Eflmail_Signature *s,const char *body)
{ return s && s->html && *s->html ? g_strdup_printf("%s\n\n-- \n%s",body ? body : "",s->plain) : g_strdup(body ? body : ""); }
char *eflmail_signature_html(const Eflmail_Signature *s,const char *body_html,const char *body_markup)
{
   if (!s || !s->html || !*s->html) return g_strdup(body_html);
   char *generated=body_html ? NULL : eflmail_rich_to_html(body_markup ? body_markup : ""),*html=body_html ? g_strdup(body_html) : generated;
   if (!html) return NULL;
   char *end=strstr(html,"</body>");if (!end) { free(html);return NULL; }
   char *result=g_strdup_printf("%.*s<div><br>-- <br>%s</div>%s",(int)(end-html),html,s->html,end);free(html);return result;
}
