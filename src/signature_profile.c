#define _GNU_SOURCE
#include "signature_internal.h"
#include <glib.h>
#include <errno.h>
#include <stdio.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
static int fail(char **error,const char *message) { if (error) *error=g_strdup(message);return -1; }
static int directory(const char *path)
{
   if (!path || *path!='/') return -1;
   int fd=open(path,O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW);struct stat st;
   if (fd>=0 && (!fstat(fd,&st) && st.st_uid==getuid() && !(st.st_mode&0077))) return fd;
   if (fd>=0) close(fd);
   return -1;
}
static char *filename(const char *account,const char *identity)
{
   if (!account || strlen(account)!=32 || strspn(account,"0123456789abcdef")!=32) return NULL;
   char *canonical=eflmail_signature_identity(identity);if (!canonical) return NULL;
   char *key=g_strdup_printf("eflmail:signature:v1:%s:%s",account,canonical),*hash=g_compute_checksum_for_string(G_CHECKSUM_SHA256,key,-1);
   char *name=g_strdup_printf("signature-%s.json",hash);free(canonical);free(key);free(hash);return name;
}
static int private_file(int fd)
{ struct stat st;return !fstat(fd,&st) && S_ISREG(st.st_mode) && st.st_uid==getuid() && !(st.st_mode&0077) && st.st_nlink==1; }
int eflmail_signature_profile_load(const char *dir,const char *account,const char *identity,Eflmail_Signature *out,char **error)
{
   if (error) *error=NULL;
   char *name=filename(account,identity);int parent=directory(dir);
   if (!name || parent<0 || !out) { free(name);if (parent>=0) close(parent);return fail(error,"Signature storage needs a saved account and a private directory."); }
   int fd=openat(parent,name,O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK),missing=fd<0 && errno==ENOENT;free(name);close(parent);
   if (missing) { Eflmail_Signature empty={.identity=eflmail_signature_identity(identity),.html=g_strdup(""),.plain=g_strdup("")};*out=empty;return 0; }
   struct stat st;
   if (fd<0 || !private_file(fd) || fstat(fd,&st) || st.st_size<1 || (uint64_t)st.st_size>EFLMAIL_SIGNATURE_PAYLOAD_MAX) { if (fd>=0) close(fd);return fail(error,"Signature storage is unavailable or has unsafe permissions."); }
   size_t n=(size_t)st.st_size,have=0;char *text=malloc(n+1);int bad=!text;
   while (!bad && have<n) { ssize_t got=read(fd,text+have,n-have);if (got<=0) bad=1;else have+=(size_t)got; }
   char extra;if (!bad && read(fd,&extra,1)!=0) bad=1;close(fd);Eflmail_Signature signature={0};
   if (!bad) { text[n]=0;bad=memchr(text,0,n)!=NULL || eflmail_signature_decode(text,&signature); }
   free(text);char *canonical=eflmail_signature_identity(identity);
   if (bad || g_strcmp0(canonical,signature.identity)) { free(canonical);eflmail_signature_clear(&signature);return fail(error,"Signature profile is invalid or unsupported. It was not changed."); }
   free(canonical);*out=signature;return 0;
}
int eflmail_signature_profile_save(const char *dir,const char *account,const Eflmail_Signature *s,const atomic_bool *cancel,char **error)
{
   if (error) *error=NULL;
   char *text=eflmail_signature_encode(s),*name=s ? filename(account,s->identity) : NULL;int parent=directory(dir);
   if (!text || !name || parent<0) { free(text);free(name);if (parent>=0) close(parent);return fail(error,"Invalid signature or unavailable private storage."); }
   /* Validate an existing profile rather than overwriting unknown formats. */
   Eflmail_Signature old={0};char *load_error=NULL;
   if (eflmail_signature_profile_load(dir,account,s->identity,&old,&load_error)) { free(text);free(name);close(parent);if (error) *error=load_error;else free(load_error);return -1; }
   eflmail_signature_clear(&old);
   char *uuid=g_uuid_string_random(),*tmp=g_strdup_printf(".signature-%s.tmp",uuid);free(uuid);
   int fd=openat(parent,tmp,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC|O_NOFOLLOW,0600),bad=fd<0;size_t n=strlen(text),have=0;
   while (!bad && have<n) { ssize_t written=write(fd,text+have,n-have);if (written<=0 || (cancel && atomic_load(cancel))) bad=1;else have+=(size_t)written; }
   if (!bad && fsync(fd)) bad=1;
   if (fd>=0 && close(fd)) bad=1;
   if (cancel && atomic_load(cancel)) bad=1;
   if (!bad && renameat(parent,tmp,parent,name)) bad=1;
   if (!bad && fsync(parent)) bad=1;
   if (bad) unlinkat(parent,tmp,0);
   close(parent);free(tmp);free(name);free(text);
   return bad ? fail(error,"Signature could not be committed. Check storage before retrying.") : 0;
}
