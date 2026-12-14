/* Bounded binary-safe MIME parser. Included here to share strict transfer and
 * charset decoding with RFC2047; no widget or network APIs on the worker. */
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
Eflmail_Content *eflmail_content_ref(Eflmail_Content *c)
{ if (c) c->references++; return c; }
void eflmail_content_unref(Eflmail_Content *c)
{
   if (!c || --c->references) return;
   free(c->text); free(c->html);
   Eflmail_Message_Headers *h=&c->headers;
   free(h->from);free(h->to);free(h->cc);free(h->reply_to);free(h->subject);free(h->date);free(h->message_id);free(h->in_reply_to);free(h->references);
   for (size_t i=0;i<c->count;i++) {
      Eflmail_Attachment *a=&c->attachments[i];
      free(a->name); free(a->type); free(a->cid); free(a->data);
   }
   free(c->attachments); free(c);
}
typedef struct { Eflmail_Content *content; unsigned parts; size_t decoded; const char *error; } Mime;
static char *trim(char *s)
{
   while (*s==' ' || *s=='\t') s++;
   size_t n=strlen(s); while (n && isspace((unsigned char)s[n-1])) s[--n]=0;
   return s;
}
/* Parameters are bounded by the 64 KiB header block. Quoted escaping is
 * processed before RFC2231 percent decoding; duplicate parameters are rejected. */
static char *mime_parameter(const char *header,const char *key,int *bad)
{
   const char *p=strchr(header,';'); char *answer=NULL;
   while (p && *p) {
      p++; while (*p==' ' || *p=='\t') p++;
      if (!*p) break;
      const char *name=p; while (*p && *p!='=' && *p!=';' && !isspace((unsigned char)*p)) p++;
      size_t n=(size_t)(p-name); while (*p==' ' || *p=='\t') p++;
      if (*p!='=') { *bad=1; break; }
      p++; while (*p==' ' || *p=='\t') p++;
      char *value=malloc(strlen(p)+1); if (!value) { *bad=1; break; }
      size_t used=0;
      if (*p=='"') {
         p++;
         while (*p && *p!='"') { if (*p=='\\') { p++; if (!*p) break; } value[used++]=*p++; }
         if (*p!='"') { free(value); *bad=1; break; }
         p++; while (*p==' ' || *p=='\t') p++;
         if (*p && *p!=';') { free(value); *bad=1; break; }
      } else {
         while (*p && *p!=';') value[used++]=*p++;
         while (used && isspace((unsigned char)value[used-1])) used--;
      }
      value[used]=0;
      if (strlen(key)==n && !strncasecmp(name,key,n)) {
         if (answer) { free(value); *bad=1; break; }
         answer=value;
      } else free(value);
   }
   if (*bad) { free(answer); return NULL; }
   return answer;
}
static char *extended_name(const char *v)
{
   const char *quote=strchr(v,'\''); if (!quote || quote-v>63 || quote==v) return NULL;
   char charset[64]; memcpy(charset,v,quote-v); charset[quote-v]=0;
   const char *p=strchr(quote+1,'\''); if (!p) return NULL; p++;
   char *decoded=malloc(strlen(p)+1); if (!decoded) return NULL;
   size_t n=0;
   while (*p) {
      if (*p=='%') {
         if (!p[1] || !p[2] || hex(p[1])<0 || hex(p[2])<0) { free(decoded); return NULL; }
         decoded[n++]=(hex(p[1])<<4)|hex(p[2]); p+=3;
      } else decoded[n++]=*p++;
   }
   char *result=utf8(decoded,n,charset); free(decoded); return result;
}
static char *mime_name(const char *header,const char *key,int *bad)
{
   char name[64]; snprintf(name,sizeof name,"%s*",key);
   char *v=mime_parameter(header,name,bad);
   if (v) { char *r=extended_name(v); free(v); if (!r) *bad=1; return r; }
   char *joined=NULL; int encoded=-1;
   for (unsigned i=0;i<16 && !*bad;i++) {
      snprintf(name,sizeof name,"%s*%u*",key,i); v=mime_parameter(header,name,bad);
      int e=v!=NULL;
      if (!v) { snprintf(name,sizeof name,"%s*%u",key,i); v=mime_parameter(header,name,bad); }
      if (!v) break;
      if (encoded<0) encoded=e;
      if (encoded!=e) { free(v); *bad=1; break; }
      size_t n=joined ? strlen(joined) : 0, m=strlen(v);
      char *next=realloc(joined,n+m+1); if (!next) { free(v); *bad=1; break; }
      joined=next; memcpy(joined+n,v,m+1); free(v);
      if (i==15) *bad=1;
   }
   if (joined) {
      char *r=encoded ? extended_name(joined) : eflmail_header_decode(joined);
      free(joined); if (!r) *bad=1; return r;
   }
   v=mime_parameter(header,key,bad);
   if (!v) return NULL;
   char *r=eflmail_header_decode(v); free(v); return r;
}
static char *safe_name(const char *s)
{
   /* Never reuse a sender's path; shorten by bytes without splitting UTF-8. */
   char *validated=s ? utf8(s,strlen(s),"UTF-8") : NULL;
   const char *base=validated ? validated : "attachment.bin";
   for (const char *p=base;*p;p++) if (*p=='/' || *p=='\\') base=p+1;
   char *r=strdup(*base ? base : "attachment.bin"); free(validated); if (!r) return NULL;
   for (char *p=r;*p;p++) if ((unsigned char)*p<32 || *p==127 || *p==':') *p='_';
   if (*r=='.') *r='_';
   size_t n=strlen(r); if (n>180) { n=180; while (n && ((unsigned char)r[n]&0xc0)==0x80) n--; r[n]=0; }
   return r;
}
static int parse_part(Mime *m,const unsigned char *raw,size_t length,unsigned depth)
{
   if (depth>EFLMAIL_MIME_DEPTH || ++m->parts>EFLMAIL_MIME_PARTS) { m->error="MIME nesting or part limit exceeded"; return -1; }
   size_t h=0,sep=0;
   for (;h<length && h<=65536;h++) {
      if (h+3<length && !memcmp(raw+h,"\r\n\r\n",4)) { sep=4; break; }
      if (h+1<length && !memcmp(raw+h,"\n\n",2)) { sep=2; break; }
      /* MIME body parts may have no headers. */
      if (!h && raw[0]=='\n') { sep=1; break; }
      if (!h && length>1 && !memcmp(raw,"\r\n",2)) { sep=2; break; }
   }
   if (!sep || h>65536 || memchr(raw,0,h)) { m->error="Malformed or oversized MIME headers"; return -1; }
   char *headers=malloc(h+1); if (!headers) return -1;
   char *d=headers;
   for (size_t i=0;i<h;) {
      size_t nl=raw[i]=='\r' && i+1<h && raw[i+1]=='\n' ? 2 : raw[i]=='\n' ? 1 : 0;
      if (nl && i+nl<h && (raw[i+nl]==' ' || raw[i+nl]=='\t')) {
         *d++=' '; i+=nl; while (i<h && (raw[i]==' ' || raw[i]=='\t')) i++;
      } else *d++=raw[i++];
   }
   *d=0;
   char *type=NULL,*encoding=NULL,*disposition=NULL,*cid=NULL,*save;
   int bad=0;
   for (char *line=strtok_r(headers,"\n",&save);line;line=strtok_r(NULL,"\n",&save)) {
      char *colon=strchr(line,':'); if (!colon) { bad=1; break; }
      *colon++=0; char *v=trim(colon),**field=NULL;
      if (!depth) {
         Eflmail_Message_Headers *top=&m->content->headers;char **header=NULL;
         if (!strcasecmp(line,"From")) header=&top->from;
         else if (!strcasecmp(line,"To")) header=&top->to;
         else if (!strcasecmp(line,"Cc")) header=&top->cc;
         else if (!strcasecmp(line,"Reply-To")) header=&top->reply_to;
         else if (!strcasecmp(line,"Subject")) header=&top->subject;
         else if (!strcasecmp(line,"Date")) header=&top->date;
         else if (!strcasecmp(line,"Message-ID")) header=&top->message_id;
         else if (!strcasecmp(line,"In-Reply-To")) header=&top->in_reply_to;
         else if (!strcasecmp(line,"References")) header=&top->references;
         if (header) {
            if (*header) top->ambiguous=1;
            else { *header=strdup(v);if (!*header) { bad=1;break; }for (char *p=*header;*p;p++) if (*p=='\t') *p=' '; }
         }
      }
      if (!strcasecmp(line,"Content-Type")) field=&type;
      else if (!strcasecmp(line,"Content-Transfer-Encoding")) field=&encoding;
      else if (!strcasecmp(line,"Content-Disposition")) field=&disposition;
      else if (!strcasecmp(line,"Content-ID")) field=&cid;
      if (field) { if (*field) { bad=1; break; } *field=v; }
   }
   if (!type) type="text/plain";
   if (!encoding) encoding="7bit";
   if (!disposition) disposition="";
   char *boundary=mime_parameter(type,"boundary",&bad);
   char *charset=mime_parameter(type,"charset",&bad);
   char *filename=mime_name(disposition,"filename",&bad);
   if (!filename) filename=mime_name(type,"name",&bad);
   size_t tn=strcspn(type,"; \t"); char *media=strndup(type,tn);
   if (media) for (char *p=media;*p;p++) *p=(char)tolower((unsigned char)*p);
   const unsigned char *body=raw+h+sep; size_t n=length-h-sep;
   int result=-1;
   if (bad || !media || !*media) { m->error="Malformed or duplicate MIME parameters"; goto done; }
   if (!strncasecmp(media,"multipart/",10)) {
      if (!boundary || !*boundary || strlen(boundary)>200 || strpbrk(boundary,"\r\n") ||
          (strcasecmp(encoding,"7bit") && strcasecmp(encoding,"8bit") && strcasecmp(encoding,"binary"))) {
         m->error="Invalid multipart boundary or encoding"; goto done;
      }
      size_t b=strlen(boundary),start=0; int opened=0,closed=0;
      for (size_t i=0;i<n;) {
         size_t end=i; while (end<n && body[end]!='\n') end++;
         size_t lineend=end; if (lineend>i && body[lineend-1]=='\r') lineend--;
         if (lineend-i>=b+2 && !memcmp(body+i,"--",2) && !memcmp(body+i+2,boundary,b)) {
            size_t p=i+2+b; int closing=p+1<lineend && body[p]=='-' && body[p+1]=='-';
            if (closing) p+=2;
            while (p<lineend && (body[p]==' ' || body[p]=='\t')) p++;
            if (p==lineend) {
               if (opened) {
                  size_t finish=i;
                  if (finish>start && body[finish-1]=='\n') { finish--; if (finish>start && body[finish-1]=='\r') finish--; }
                  if (parse_part(m,body+start,finish-start,depth+1)) goto done;
               }
               if (closing) { closed=opened; break; }
               opened=1; start=end<n ? end+1 : end;
            }
         }
         i=end<n ? end+1 : end;
      }
      if (!closed) { m->error="Incomplete multipart message"; goto done; }
      result=0; goto done;
   }
   size_t decoded_n=0;
   char *decoded=transfer((const char *)body,n,encoding,0,&decoded_n);
   if (!decoded) { m->error="Invalid or unsupported transfer encoding"; goto done; }
   m->decoded+=decoded_n;
   if (m->decoded>EFLMAIL_BODY_MAX) { free(decoded); m->error="Decoded MIME data exceeds 64 MiB limit"; goto done; }
   int attachment=filename || !strncasecmp(disposition,"attachment",10);
   if (!attachment && (!strcasecmp(media,"text/plain") || !strcasecmp(media,"text/html"))) {
      if (decoded_n>8*1024*1024) { free(decoded); m->error="Text part exceeds 8 MiB rendering limit; save the original message"; goto done; }
      char *text=utf8(decoded,decoded_n,charset ? charset : "us-ascii"); free(decoded);
      if (!text) { m->error="Invalid text or unsupported charset"; goto done; }
      if (strlen(text)>8*1024*1024) { free(text); m->error="UTF-8 text exceeds 8 MiB rendering limit"; goto done; }
      char **target=!strcasecmp(media,"text/html") ? &m->content->html : &m->content->text;
      if (!*target) *target=text;
      else {
         size_t a=strlen(*target),b=strlen(text);
         if (a+b>8*1024*1024) { free(text); m->error="Combined text exceeds 8 MiB rendering limit"; goto done; }
         char *next=realloc(*target,a+b+2);
         if (!next) { free(text); goto done; }
         *target=next; next[a]='\n'; memcpy(next+a+1,text,b+1); free(text);
      }
      result=0; goto done;
   }
   Eflmail_Content *c=m->content;
   Eflmail_Attachment *next=realloc(c->attachments,(c->count+1)*sizeof *next);
   if (!next) { free(decoded); goto done; }
   c->attachments=next; Eflmail_Attachment *a=&next[c->count++]; memset(a,0,sizeof *a);
   a->name=safe_name(filename); a->type=strdup(media); a->data=(unsigned char *)decoded; a->length=decoded_n;
   a->inline_part=!strncasecmp(disposition,"inline",6) || cid!=NULL;
   if (cid) {
      size_t z=strlen(cid);
      if (z<3 || cid[0]!='<' || cid[z-1]!='>' || z>998) { m->error="Invalid Content-ID"; goto done; }
      a->cid=strndup(cid+1,z-2);
      for (size_t i=0;i+1<c->count;i++) if (c->attachments[i].cid && !strcmp(c->attachments[i].cid,a->cid)) {
         m->error="Duplicate Content-ID"; goto done;
      }
   }
   if (!a->name || !a->type) goto done;
   result=0;
done:
   free(headers); free(boundary); free(charset); free(filename); free(media); return result;
}
Eflmail_Content *eflmail_message_parse(const void *raw,size_t length,char **error)
{
   *error=NULL;
   if (!raw || length>EFLMAIL_BODY_MAX) { *error=strdup("Message exceeds 64 MiB hard limit"); return NULL; }
   Eflmail_Content *c=calloc(1,sizeof *c); if (!c) { *error=strdup("Out of memory"); return NULL; }
   c->references=1; Mime m={.content=c,.error="Out of memory"};
   if (parse_part(&m,raw,length,0)) { *error=strdup(m.error); eflmail_content_unref(c); return NULL; }
   return c;
}
int eflmail_attachment_save(const Eflmail_Attachment *a,const char *path,char **error)
{
   *error=NULL;
   if (!a || !path || !*path) { *error=strdup("Select an attachment and destination"); return -1; }
   int fd=open(path,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
   if (fd<0) { *error=strdup("Cannot create file; choose a new writable destination (existing files are preserved)"); return -1; }
   size_t n=0; int failed=0;
   while (n<a->length) {
      ssize_t wrote=write(fd,a->data+n,a->length-n);
      if (wrote<0 && errno==EINTR) continue;
      if (wrote<=0) { failed=1; break; } n+=(size_t)wrote;
   }
   if (fsync(fd)) failed=1;
   if (close(fd)) failed=1;
   if (failed) { unlink(path); *error=strdup("Attachment could not be saved completely; partial file removed"); return -1; }
   return 0;
}
