#define _GNU_SOURCE
#include "../signature.h"
#include "../encoding.h"
#include <glib.h>
#include <assert.h>
#include <sys/stat.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
static void write_file(const char *path,const void *data,size_t n)
{ assert(g_file_set_contents(path,data,n,NULL));assert(!chmod(path,0600)); }
static int import(const char *path,const char *html,Eflmail_Signature *out)
{ write_file(path,html,strlen(html));char *error=NULL;int rc=eflmail_signature_import(path,"\"Work\" <me@EXAMPLE.invalid>",0,NULL,out,&error);if (rc) fprintf(stderr,"IMPORT-ERR: %s\n",error?error:"(none)");free(error);return rc; }
int main(void)
{
   char *dir=g_dir_make_tmp("eflmail-signature-XXXXXX",NULL);assert(dir);char *path=g_build_filename(dir,"input.html",NULL),*image=g_build_filename(dir,"logo.png",NULL);
   unsigned char *png=NULL;size_t png_n=0;
   assert(!eflmail_base64_decode("iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mP8/x8AAwMCAO+jRZkAAAAASUVORK5CYII=",92,&png,&png_n));
   write_file(image,png,png_n);char *png_b64=g_base64_encode(png,png_n);free(png);
   Eflmail_Signature s={0};
   assert(!import(path,"<html><head><style>body{background:url(https://bad.invalid)}</style></head><body><table cellpadding='0' style='border-collapse:collapse;font-family:Arial'><tr><td><img width='174' height='65' src='logo.png' alt='Logo'></td><td><b>Alice</b><br><a href='https://example.invalid'>Company</a></td></tr></table><script>alert(1)</script></body></html>",&s));
   assert(eflmail_signature_valid(&s) && s.count==1 && !strcmp(s.identity,"me@example.invalid"));
   assert(strstr(s.html,"<table") && strstr(s.html,"width=\"174\"") && strstr(s.html,"height=\"65\"") && strstr(s.html,"cid:signature-"));
   assert(!strstr(s.html,"logo.png") && !strstr(s.html,"script") && !strstr(s.html,"style>"));
   assert(strstr(s.plain,"Alice") && strstr(s.plain,"Company"));
   char *raw=eflmail_signature_encode(&s);assert(raw && !strstr(raw,dir));Eflmail_Signature copy={0};assert(!eflmail_signature_decode(raw,&copy));assert(eflmail_signature_equal(&s,&copy));free(raw);eflmail_signature_clear(&copy);
   char *error=NULL;const char *a="aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",*b="bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb";
   assert(!eflmail_signature_profile_save(dir,a,&s,NULL,&error) && !error);
   assert(!eflmail_signature_profile_load(dir,a,"me@example.invalid",&copy,&error));assert(eflmail_signature_equal(&s,&copy));eflmail_signature_clear(&copy);
   assert(!eflmail_signature_profile_load(dir,b,"me@example.invalid",&copy,&error));assert(!*copy.html && !copy.count);eflmail_signature_clear(&copy);
   assert(!eflmail_signature_profile_load(dir,a,"other@example.invalid",&copy,&error));assert(!*copy.html);eflmail_signature_clear(&copy);
   assert(import(path,"<img src='https://example.invalid/logo.png'>",&copy)<0 && !copy.html);
   assert(import(path,"<img src='../logo.png'>",&copy)<0 && !copy.html);
   assert(import(path,"<img src='file:///tmp/logo.png'>",&copy)<0);
   assert(import(path,"<img src='data:image/png;base64,abc'>",&copy)<0);
   /* Professional templates embed bounded base64 data URIs; identical sources
    * deduplicate into one asset and the URI text never survives filtering. */
   char *data_html=g_strdup_printf("<img src='data:image/png;base64,%s'>",png_b64);
   assert(!import(path,data_html,&copy) && copy.count==1 && eflmail_signature_valid(&copy));
   assert(strstr(copy.html,"cid:signature-") && !strstr(copy.html,"base64"));
   eflmail_signature_clear(&copy);
   char *twice=g_strdup_printf("<img src='data:image/png;base64,%s'><img src='data:image/png;base64,%s'>",png_b64,png_b64);
   assert(!import(path,twice,&copy) && copy.count==1);free(twice);
   eflmail_signature_clear(&copy);
   char *long_name=g_strnfill(5000,'a');
   char *long_src=g_strconcat("<img src='",long_name,".png'>",NULL);
   assert(import(path,long_src,&copy)<0 && !copy.html);free(long_src);free(long_name);
   free(data_html);free(png_b64);eflmail_signature_clear(&copy);
   char *symlink_path=g_build_filename(dir,"linked.png",NULL);assert(!symlink(image,symlink_path));assert(import(path,"<img src='linked.png'>",&copy)<0);unlink(symlink_path);free(symlink_path);
   assert(!import(path,"<div onclick='bad()' style='background-image:url(https://bad.invalid);color:red'>Safe<a href='javascript:bad()'> text</a></div>",&copy));
   assert(!strstr(copy.html,"onclick") && !strstr(copy.html,"url(") && !strstr(copy.html,"javascript") && strstr(copy.html,"color:red"));eflmail_signature_clear(&copy);
   assert(eflmail_signature_decode("{\"version\":2}",&copy)<0);
   /* Unknown profile formats are refused without replacement, including an
    * explicit import/save attempt. The original bytes remain recoverable. */
   GDir *profile_dir=g_dir_open(dir,0,NULL);const char *entry_name;char *profile_path=NULL;
   while ((entry_name=g_dir_read_name(profile_dir))) if (g_str_has_prefix(entry_name,"signature-")) { profile_path=g_build_filename(dir,entry_name,NULL);break; }
   g_dir_close(profile_dir);assert(profile_path);char *previous=NULL;gsize previous_n=0;assert(g_file_get_contents(profile_path,&previous,&previous_n,NULL));
   const char *unsupported="{\"version\":99}";write_file(profile_path,unsupported,strlen(unsupported));
   assert(eflmail_signature_profile_load(dir,a,"me@example.invalid",&copy,&error)<0 && !copy.html);free(error);error=NULL;
   assert(eflmail_signature_profile_save(dir,a,&s,NULL,&error)<0);free(error);error=NULL;
   char *unchanged=NULL;gsize unchanged_n=0;assert(g_file_get_contents(profile_path,&unchanged,&unchanged_n,NULL) && !strcmp(unchanged,unsupported));free(unchanged);
   write_file(profile_path,previous,previous_n);free(previous);free(profile_path);
   atomic_bool cancelled=ATOMIC_VAR_INIT(1);assert(eflmail_signature_profile_save(dir,a,&s,&cancelled,&error)<0);free(error);error=NULL;
   assert(!eflmail_signature_profile_load(dir,a,"me@example.invalid",&copy,&error) && eflmail_signature_equal(&s,&copy));eflmail_signature_clear(&copy);
   assert(!chmod(dir,0755));assert(eflmail_signature_profile_load(dir,a,"me@example.invalid",&copy,&error)<0);free(error);assert(!chmod(dir,0700));
   char *plain=eflmail_signature_plain(&s,"Hello"),*html=eflmail_signature_html(&s,NULL,"Hello");assert(strstr(plain,"Hello\n\n-- \n") && strstr(html,s.html) && strstr(html,"</body>"));free(plain);free(html);
   eflmail_signature_clear(&s);GDir *entries=g_dir_open(dir,0,NULL);const char *name;while ((name=g_dir_read_name(entries))) { char *file=g_build_filename(dir,name,NULL);unlink(file);free(file); }g_dir_close(entries);rmdir(dir);free(dir);free(image);free(path);return 0;
}
