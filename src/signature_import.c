#define _GNU_SOURCE
#include "signature_internal.h"
#include "encoding.h"
#include <curl/curl.h>
#include <glib.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
typedef struct { Eflmail_Signature *signature;char *directory;int download;const atomic_bool *cancel;GHashTable *resolved; } Import;
static int stopped(const atomic_bool *cancel) { return cancel && atomic_load(cancel); }
static int fail(char **error,const char *message) { if (error && !*error) *error=g_strdup(message);return -1; }
typedef struct { GByteArray *data;const atomic_bool *cancel; } Download;
static size_t receive(char *bytes,size_t size,size_t count,void *data)
{
   Download *d=data;if (stopped(d->cancel) || (size && count>G_MAXSIZE/size)) return 0;
   size_t n=size*count;if (n>EFLMAIL_SIGNATURE_ASSET_MAX-d->data->len) return 0;
   g_byte_array_append(d->data,(const guint8 *)bytes,n);return n;
}
static int progress(void *data,curl_off_t a,curl_off_t b,curl_off_t c,curl_off_t d)
{ (void)a;(void)b;(void)c;(void)d;return stopped(data); }
static int fetch(const char *url,const atomic_bool *cancel,Eflmail_Attachment *file,char **error)
{
   static gsize initialized;
   if (g_once_init_enter(&initialized)) { int rc=curl_global_init(CURL_GLOBAL_DEFAULT);g_once_init_leave(&initialized,rc ? 2 : 1); }
   if (initialized!=1) return fail(error,"Could not initialize signature image download.");
   CURL *curl=curl_easy_init();if (!curl) return fail(error,"Could not start signature image download.");
   Download d={.data=g_byte_array_new(),.cancel=cancel};
   curl_easy_setopt(curl,CURLOPT_URL,url);curl_easy_setopt(curl,CURLOPT_PROTOCOLS_STR,"https");
   curl_easy_setopt(curl,CURLOPT_FOLLOWLOCATION,0L);curl_easy_setopt(curl,CURLOPT_SSL_VERIFYPEER,1L);curl_easy_setopt(curl,CURLOPT_SSL_VERIFYHOST,2L);
   curl_easy_setopt(curl,CURLOPT_NOPROXY,"*");curl_easy_setopt(curl,CURLOPT_NETRC,CURL_NETRC_IGNORED);curl_easy_setopt(curl,CURLOPT_NOSIGNAL,1L);
   curl_easy_setopt(curl,CURLOPT_CONNECTTIMEOUT,5L);curl_easy_setopt(curl,CURLOPT_TIMEOUT,20L);curl_easy_setopt(curl,CURLOPT_MAXFILESIZE_LARGE,(curl_off_t)EFLMAIL_SIGNATURE_ASSET_MAX);
   curl_easy_setopt(curl,CURLOPT_WRITEFUNCTION,receive);curl_easy_setopt(curl,CURLOPT_WRITEDATA,&d);
   curl_easy_setopt(curl,CURLOPT_NOPROGRESS,0L);curl_easy_setopt(curl,CURLOPT_XFERINFOFUNCTION,progress);curl_easy_setopt(curl,CURLOPT_XFERINFODATA,(void *)cancel);
   CURLcode rc=curl_easy_perform(curl);long status=0;curl_easy_getinfo(curl,CURLINFO_RESPONSE_CODE,&status);curl_easy_cleanup(curl);
   if (rc!=CURLE_OK || status!=200 || !d.data->len) { g_byte_array_unref(d.data);return fail(error,"Signature image download failed (verified HTTPS, no redirects). The previous signature is retained."); }
   file->length=d.data->len;file->data=g_byte_array_free(d.data,FALSE);return 0;
}
static int local_image(Import *in,const char *src,Eflmail_Attachment *file,char **error)
{
   char **parts=g_strsplit(src,"/",-1);int dir=open(in->directory,O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW),rc=-1;
   size_t n=g_strv_length(parts);
   for (size_t i=0;dir>=0 && i<n;i++) {
      if (!*parts[i] || !strcmp(parts[i],"..")) break;
      if (!strcmp(parts[i],".")) { if (i==n-1) break;continue; }
      if (i==n-1) {
         char *path=g_strdup_printf("/proc/self/fd/%d/%s",dir,parts[i]);
         rc=eflmail_attachment_file_read(path,file,error);free(path);break;
      }
      int next=openat(dir,parts[i],O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW);close(dir);dir=next;
   }
   if (dir>=0) close(dir);
   g_strfreev(parts);return rc ? fail(error,"Local signature images must be regular files inside the HTML directory, without parent traversal or symlinks.") : 0;
}
/* Professional templates embed their images as inline base64 data URIs; the
 * decoded bytes obey the same per-asset bound as every other source. */
static int data_uri_image(const char *src,Eflmail_Attachment *file,char **error)
{
   static const char header[]=";base64,";
   const char *comma=strchr(src,',');
   if (!comma || (size_t)(comma-src)<strlen("data:image/")+strlen(header)-1 ||
       memcmp(comma-(strlen(header)-1),header,strlen(header)))
      return fail(error,"Signature data URIs must be base64-encoded PNG, JPEG or GIF images.");
   size_t encoded_n=strlen(comma+1);
   if (encoded_n>4u*((EFLMAIL_SIGNATURE_ASSET_MAX+2u)/3u)+4u)
      return fail(error,"Signature images are limited to 2 MiB each.");
   unsigned char *bytes=NULL;size_t length=0;
   if (eflmail_base64_decode(comma+1,encoded_n,&bytes,&length))
      return fail(error,"Signature data URI is not valid base64.");
   file->data=bytes;file->length=length;return 0;
}
static int resolve(void *data,const char *src,const char *alt,char **error)
{
   (void)alt;Import *in=data;Eflmail_Signature *s=in->signature;
   if (stopped(in->cancel)) return fail(error,"Signature import cancelled.");
   gpointer found=g_hash_table_lookup(in->resolved,src);if (found) return GPOINTER_TO_INT(found)-1;
   if (s->count==EFLMAIL_SIGNATURE_ASSETS_MAX) return fail(error,"A signature can contain at most four images.");
   Eflmail_Attachment file={0};
   if (!g_ascii_strncasecmp(src,"data:image/",11)) {
      if (data_uri_image(src,&file,error)) return -1;
   } else if (strlen(src)>4096) {
      return fail(error,"Signature image reference is too long.");
   } else if (!g_ascii_strncasecmp(src,"https://",8)) {
      if (!in->download) return fail(error,"This signature uses HTTPS images. Enable the explicit download option to acquire them once during import.");
      /* Credentials in an imported URL must never become HTTP authentication. */
      const char *host=src+8,*end=strpbrk(host,"/?#");size_t n=end ? (size_t)(end-host) : strlen(host);
      if (!n || memchr(host,'@',n) || strpbrk(src,"\r\n\t")) return fail(error,"Invalid signature image URL.");
      if (fetch(src,in->cancel,&file,error)) return -1;
   } else {
      if (!*src || strstr(src,":") || src[0]=='/' || src[0]=='\\') return fail(error,"Use relative local image files or explicitly downloaded HTTPS images.");
      if (local_image(in,src,&file,error)) return -1;
   }
   const char *type=file.length<=EFLMAIL_SIGNATURE_ASSET_MAX ? eflmail_signature_image_type(file.data,file.length,NULL,NULL) : NULL;
   if (!type) { eflmail_attachment_clear(&file);return fail(error,"Signature images must be PNG, JPEG or GIF files of at most 2 MiB each."); }
   size_t total=file.length;for (size_t i=0;i<s->count;i++) total+=s->assets[i].file.length;
   if (total>EFLMAIL_SIGNATURE_TOTAL_MAX) { eflmail_attachment_clear(&file);return fail(error,"Signature images exceed the 4 MiB total limit."); }
   char *digest=g_compute_checksum_for_data(G_CHECKSUM_SHA256,file.data,file.length),*cid=g_strdup_printf("signature-%s@eflmail.invalid",digest);free(digest);
   for (size_t i=0;i<s->count;i++) if (!strcmp(cid,s->assets[i].cid)) { free(cid);eflmail_attachment_clear(&file);g_hash_table_insert(in->resolved,g_strdup(src),GINT_TO_POINTER((int)i+1));return (int)i; }
   free(file.name);free(file.type);file.type=g_strdup(type);
   file.name=g_strdup_printf("signature-%zu.%s",s->count,!strcmp(type,"image/png") ? "png" : !strcmp(type,"image/jpeg") ? "jpg" : "gif");
   size_t index=s->count++;s->assets[index].cid=cid;s->assets[index].file=file;g_hash_table_insert(in->resolved,g_strdup(src),GINT_TO_POINTER((int)index+1));return (int)index;
}
int eflmail_signature_import(const char *path,const char *identity,int download,const atomic_bool *cancel,Eflmail_Signature *out,char **error)
{
   if (error) *error=NULL;
   Eflmail_Signature s={0};s.identity=eflmail_signature_identity(identity);
   if (!path || !out || !s.identity) { eflmail_signature_clear(&s);return fail(error,"Choose one valid sender identity and an HTML signature file."); }
   int fd=open(path,O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);struct stat st;
   if (fd<0 || fstat(fd,&st) || !S_ISREG(st.st_mode) || st.st_size<0 || (uint64_t)st.st_size>EFLMAIL_SIGNATURE_HTML_MAX) {
      if (fd>=0) close(fd);
      eflmail_signature_clear(&s);return fail(error,"Signature HTML must be a regular file of at most 256 KiB.");
   }
   size_t n=(size_t)st.st_size,have=0;char *html=malloc(n+1);int bad=!html;
   while (!bad && have<n) { ssize_t got=read(fd,html+have,n-have);if (got<=0 || stopped(cancel)) bad=1;else have+=(size_t)got; }
   char extra;if (!bad && read(fd,&extra,1)!=0) bad=1;close(fd);
   if (bad) { free(html);eflmail_signature_clear(&s);return fail(error,"Signature HTML could not be read completely."); }
   html[n]=0;
   Import in={.signature=&s,.directory=g_path_get_dirname(path),.download=download,.cancel=cancel,.resolved=g_hash_table_new_full(g_str_hash,g_str_equal,g_free,NULL)};
   int rc=memchr(html,0,n) || stopped(cancel) ? -1 : eflmail_signature_normalize(html,&s,resolve,&in,error);
   free(html);free(in.directory);g_hash_table_unref(in.resolved);
   if (rc || !eflmail_signature_valid(&s) || stopped(cancel)) { eflmail_signature_clear(&s);return fail(error,"Signature import failed. The previous signature is retained."); }
   *out=s;return 0;
}
