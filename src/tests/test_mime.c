#define _GNU_SOURCE
#include "../message.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
static int failures;
#define CHECK(x) do { if (!(x)) { failures++; fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); } } while (0)
static Eflmail_Content *parse(const char *s,int valid)
{
   char *error=NULL; Eflmail_Content *c=eflmail_message_parse(s,strlen(s),&error);
   CHECK(valid ? c && !error : !c && error); free(error); return c;
}
int main(void)
{
   const char *raw="Content-Type: multipart/mixed; boundary=outer\r\n\r\npreamble\r\n"
      "--outer\r\nContent-Type: multipart/alternative; boundary=alt\r\n\r\n"
      "--alt\r\nContent-Type: text/plain; charset=windows-1252\r\nContent-Transfer-Encoding: quoted-printable\r\n\r\ncaf=E9\r\n"
      "--alt\r\nContent-Type: multipart/related; boundary=rel\r\n\r\n"
      "--rel\r\nContent-Type: text/html; charset=utf-8\r\n\r\n<table><tr><td>Café</td><td><img src=\"cid:picture\"></td></tr></table>\r\n"
      "--rel\r\nContent-Type: image/png\r\nContent-ID: <picture>\r\nContent-Transfer-Encoding: base64\r\n\r\nAAEC/w==\r\n--rel--\r\n--alt--\r\n"
      "--outer\r\nContent-Type: application/octet-stream\r\nContent-Disposition: attachment; filename*0*=UTF-8''..%2F; filename*1*=caf%C3%A9.bin\r\n"
      "Content-Transfer-Encoding: base64\r\n\r\nAAEC/w==\r\n--outer--\r\nepilogue";
   Eflmail_Content *c=parse(raw,1);
   if (c) {
      CHECK(c->text && !strcmp(c->text,"café")); CHECK(c->html && strstr(c->html,"<table>")); CHECK(c->count==2);
      CHECK(c->count && c->attachments[0].cid && !strcmp(c->attachments[0].cid,"picture"));
      if (c->count==2) {
         Eflmail_Attachment *a=&c->attachments[1]; CHECK(!strcmp(a->name,"café.bin")); CHECK(a->length==4 && !memcmp(a->data,"\x00\x01\x02\xff",4));
         char dir[]="/tmp/eflmail-mime-XXXXXX"; CHECK(mkdtemp(dir)); char path[256],link[256]; snprintf(path,sizeof path,"%s/saved.bin",dir); snprintf(link,sizeof link,"%s/link",dir);
         char *error=NULL; CHECK(!eflmail_attachment_save(a,path,&error)); CHECK(!error); struct stat st; CHECK(!stat(path,&st) && (st.st_mode&0777)==0600 && st.st_size==4);
         CHECK(eflmail_attachment_save(a,path,&error)<0 && error); free(error);
         CHECK(!symlink(path,link)); CHECK(eflmail_attachment_save(a,link,&error)<0 && error); free(error);
         unlink(link); unlink(path); rmdir(dir);
      }
      eflmail_content_unref(c);
   }
   c=parse("Content-Type: application/octet-stream\nContent-Disposition: attachment; filename=\"../../evil.bin\"\nContent-Transfer-Encoding: binary\n\nXYZ",1);
   CHECK(c && c->count==1 && !strcmp(c->attachments[0].name,"evil.bin")); eflmail_content_unref(c);
   const char *bad[]={
      "Content-Type: multipart/mixed; boundary=x\n\n--x\n\nunterminated",
      "Content-Type: multipart/mixed; boundary=\"unterminated\n\nx",
      "Content-Type: text/plain; charset=utf-8; charset=ascii\n\nx",
      "Content-Type: text/plain\nContent-Type: text/html\n\nx",
      "Content-Type: multipart/mixed; boundary=x\nContent-Transfer-Encoding: base64\n\n--x--",
      "Content-Type: application/pdf\nContent-Disposition: attachment; filename*=UTF-8''bad%QQ\n\nx",
      "Content-Type: image/png\nContent-ID: invalid\n\nx",
      "Content-Transfer-Encoding: base64\n\nAB=="};
   for (size_t i=0;i<sizeof bad/sizeof *bad;i++) eflmail_content_unref(parse(bad[i],0));
   size_t n=300000; char *big=malloc(n+128); strcpy(big,"Content-Type: text/plain; charset=utf-8\r\n\r\n"); size_t h=strlen(big); memset(big+h,'A',n); big[h+n]=0;
   c=parse(big,1); CHECK(c && c->text && strlen(c->text)==n); eflmail_content_unref(c); free(big);
   char *nested=strdup("Content-Type: text/plain\n\nleaf");
   for (unsigned i=0;i<EFLMAIL_MIME_DEPTH+2;i++) { char *next; CHECK(asprintf(&next,"Content-Type: multipart/mixed; boundary=b%u\n\n--b%u\n%s\n--b%u--",i,i,nested,i)>0); free(nested); nested=next; }
   eflmail_content_unref(parse(nested,0)); free(nested);
   char *many=strdup("Content-Type: multipart/mixed; boundary=p\n\n");
   for (unsigned i=0;i<EFLMAIL_MIME_PARTS;i++) {
      char *next; CHECK(asprintf(&next,"%s--p\nContent-Type: text/plain\n\nx\n",many)>0); free(many); many=next;
   }
   char *many_end; CHECK(asprintf(&many_end,"%s--p--",many)>0); free(many); eflmail_content_unref(parse(many_end,0)); free(many_end);
   const char binary[]="Content-Type: application/octet-stream\r\nContent-Transfer-Encoding: binary\r\n\r\n\x00\x01\xff";
   char *binary_error=NULL; c=eflmail_message_parse(binary,sizeof binary-1,&binary_error);
   CHECK(c && !binary_error && c->count==1 && c->attachments[0].length==3 && !memcmp(c->attachments[0].data,"\x00\x01\xff",3)); eflmail_content_unref(c); free(binary_error);
   /* Deterministic malformed binary corpus, bounded and side-effect free. */
   unsigned x=42; unsigned char bytes[512];
   for (unsigned k=0;k<2000;k++) {
      for (size_t i=0;i<sizeof bytes;i++) { x=x*1664525u+1013904223u; bytes[i]=(unsigned char)(x>>24); }
      char *error=NULL; c=eflmail_message_parse(bytes,k%sizeof bytes,&error); eflmail_content_unref(c); free(error);
   }
   return failures ? 1 : 0;
}
