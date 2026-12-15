#define _GNU_SOURCE
#include "autoconfig.h"
#include <Ecore.h>
#include <glib.h>
#include <curl/curl.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdatomic.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
struct Eflmail_Autoconfig { struct Setup_Job *job;void (*done)(void *,const Eflmail_Autoconfig_Result *,const char *);void *data; };
typedef struct Setup_Job {
   Eflmail_Autoconfig *owner;Ecore_Thread *thread;atomic_bool cancelled;
   char *email,*password,*directory,*tb_root,*ispdb,*error,*path,*update_path,*ca_file;
   int explicit_directory,allow_network,profile_created;Eflmail_Account manual;
   Eflmail_Autoconfig_Result result;
} Setup_Job;
static int active;
static void wipe_free(char *value)
{ if (value) explicit_bzero(value,strlen(value));free(value); }
static int cancelled(Setup_Job *job) { return atomic_load(&job->cancelled); }
static int progress(void *data,curl_off_t a,curl_off_t b,curl_off_t c,curl_off_t d)
{ (void)a;(void)b;(void)c;(void)d;return cancelled(data); }
typedef struct { GString *text; } Download;
static size_t receive(void *data,size_t size,size_t count,void *opaque)
{
   Download *download=opaque;
   if (size && count>(1024*1024)/size) return 0;
   size_t n=size*count;if (download->text->len+n>1024*1024 || memchr(data,0,n)) return 0;
   g_string_append_len(download->text,data,n);return n;
}
static int fetch(Setup_Job *job,const char *url)
{
   if (!g_str_has_prefix(url,"https://") && !g_str_has_prefix(url,"http://127.0.0.1:")) return -1;
   CURL *curl=curl_easy_init();if (!curl) return -1;
   Download download={g_string_new(NULL)};
   curl_easy_setopt(curl,CURLOPT_URL,url);curl_easy_setopt(curl,CURLOPT_PROTOCOLS_STR,"https,http");
   curl_easy_setopt(curl,CURLOPT_FOLLOWLOCATION,0L);curl_easy_setopt(curl,CURLOPT_NOSIGNAL,1L);
   curl_easy_setopt(curl,CURLOPT_CONNECTTIMEOUT,3L);curl_easy_setopt(curl,CURLOPT_TIMEOUT,5L);
   curl_easy_setopt(curl,CURLOPT_SSL_VERIFYPEER,1L);curl_easy_setopt(curl,CURLOPT_SSL_VERIFYHOST,2L);
   if (job->ca_file) curl_easy_setopt(curl,CURLOPT_CAINFO,job->ca_file);
   curl_easy_setopt(curl,CURLOPT_WRITEFUNCTION,receive);curl_easy_setopt(curl,CURLOPT_WRITEDATA,&download);
   curl_easy_setopt(curl,CURLOPT_XFERINFOFUNCTION,progress);curl_easy_setopt(curl,CURLOPT_XFERINFODATA,job);curl_easy_setopt(curl,CURLOPT_NOPROGRESS,0L);
   curl_easy_setopt(curl,CURLOPT_USERAGENT,"eflmail-autoconfig/1");
   CURLcode status=curl_easy_perform(curl);long code=0;curl_easy_getinfo(curl,CURLINFO_RESPONSE_CODE,&code);curl_easy_cleanup(curl);
   int result=-1;
   if (status==CURLE_OK && code==200 && !cancelled(job)) result=eflmail_autoconfig_xml(download.text->str,download.text->len,job->email,&job->result.account,&job->result.oauth);
   g_string_free(download.text,TRUE);return result;
}
static void account_copy(Eflmail_Account *out,const Eflmail_Account *in)
{
   *out=*in;out->name=g_strdup(in->name);out->username=g_strdup(in->username);out->password=g_strdup(in->password);
   out->imap_host=g_strdup(in->imap_host);out->smtp_host=g_strdup(in->smtp_host);
}
static int profile_write(Setup_Job *job)
{
   struct stat st;
   if ((!job->explicit_directory && g_mkdir_with_parents(job->directory,0700)) || lstat(job->directory,&st) ||
       !S_ISDIR(st.st_mode) || st.st_uid!=getuid() || (st.st_mode&0077)) return -1;
   char *profiles=g_build_filename(job->directory,"profiles",NULL);
   if ((mkdir(profiles,0700) && errno!=EEXIST) || lstat(profiles,&st) || !S_ISDIR(st.st_mode) || st.st_uid!=getuid() || (st.st_mode&0077)) { g_free(profiles);return -1; }
   char *uuid=g_uuid_string_random(),*name=g_strconcat(uuid,".conf",NULL);g_free(uuid);
   job->path=g_build_filename(profiles,name,NULL);g_free(name);g_free(profiles);
   if (cancelled(job)) return -1;
   int fd=open(job->path,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);if (fd<0) return -1;
   job->profile_created=1;
   const Eflmail_Account *a=&job->result.account;
   char *encoded=g_base64_encode((const unsigned char *)job->password,strlen(job->password));
   char *text=g_strdup_printf("name=%s\nusername=%s\nimap_host=%s\nimap_port=%d\nimap_tls=true\nsmtp_host=%s\nsmtp_port=%d\nsmtp_tls=true\npassword_base64=%s\n",
      job->email,a->username,a->imap_host,a->imap_port,a->smtp_host,a->smtp_port,encoded);
   wipe_free(encoded);size_t length=strlen(text),offset=0;int result=0;
   while (offset<length && !cancelled(job)) {
      ssize_t n=write(fd,text+offset,length-offset);if (n<0 && errno==EINTR) continue;
      if (n<=0) { result=-1;break; }offset+=(size_t)n;
   }
   if (offset!=length || fsync(fd) || cancelled(job)) result=-1;
   if (close(fd)) result=-1;
   wipe_free(text);
   if (!result) {
      char *parent=g_path_get_dirname(job->path);int dir=open(parent,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);g_free(parent);
      if (dir<0) result=-1;else { if (fsync(dir)) result=-1;close(dir); }
   }
   if (result) { unlink(job->path);job->profile_created=0;return -1; }
   job->result.profile_path=job->path;wipe_free(job->result.account.password);job->result.account.password=g_strdup(job->password);return 0;
}
static int profile_update(Setup_Job *job)
{
   int fd=open(job->update_path,O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);if (fd<0) return -1;
   struct stat original;if (fstat(fd,&original) || !S_ISREG(original.st_mode) || original.st_uid!=getuid() || (original.st_mode&0077) || original.st_size<0 || original.st_size>1024*1024) { close(fd);return -1; }
   GString *text=g_string_new(NULL);char data[4096];ssize_t n;int result=0;
   while ((n=read(fd,data,sizeof data))) {
      if (n<0) { if (errno==EINTR) continue;result=-1;break; }
      if (text->len+(size_t)n>1024*1024 || memchr(data,0,(size_t)n)) { result=-1;break; }
      g_string_append_len(text,data,n);
   }
   close(fd);Eflmail_Account old;eflmail_account_init(&old);char *error=NULL;
   if (!result && eflmail_config_parse_text(text->str,&old,&error)) result=-1;
   g_free(error);const Eflmail_Account *a=&job->result.account;
   if (!result && (!old.username || strcmp(old.username,a->username) || !old.imap_host || strcmp(old.imap_host,a->imap_host) ||
       old.imap_port!=a->imap_port || old.imap_tls!=a->imap_tls || !old.smtp_host || strcmp(old.smtp_host,a->smtp_host) || old.smtp_port!=a->smtp_port || old.smtp_tls!=a->smtp_tls)) result=-1;
   eflmail_account_free(&old);
   GString *updated=g_string_new(NULL);char **lines=g_strsplit(text->str,"\n",-1);
   for (size_t i=0;!result && lines[i];i++) {
      char *copy=g_strdup(lines[i]),*line=g_strstrip(copy),*equal=strchr(line,'=');int secret=0;
      if (*line!='#' && equal) { *equal=0;g_strstrip(line);secret=!strcmp(line,"password") || !strcmp(line,"password_base64"); }
      if (!secret) { g_string_append(updated,lines[i]);g_string_append_c(updated,'\n'); }
      wipe_free(copy);
   }
   for (size_t i=0;lines[i];i++) explicit_bzero(lines[i],strlen(lines[i]));
   g_strfreev(lines);
   explicit_bzero(text->str,text->len);g_string_free(text,TRUE);
   char *encoded=g_base64_encode((const unsigned char *)job->password,strlen(job->password));g_string_append_printf(updated,"password_base64=%s\n",encoded);wipe_free(encoded);
   char *parent=g_path_get_dirname(job->update_path);struct stat st;
   if (lstat(parent,&st) || !S_ISDIR(st.st_mode) || st.st_uid!=getuid() || (st.st_mode&0022)) result=-1;
   char *uuid=g_uuid_string_random(),*tmp=g_build_filename(parent,uuid,NULL);g_free(uuid);
   fd=result || cancelled(job) ? -1 : open(tmp,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
   int created=fd>=0;if (fd<0) result=-1;
   size_t offset=0;
   while (!result && offset<updated->len && !cancelled(job)) {
      n=write(fd,updated->str+offset,updated->len-offset);
      if (n<0 && errno==EINTR) continue;
      if (n<=0) result=-1;else offset+=(size_t)n;
   }
   if (fd>=0) { if (offset!=updated->len || fsync(fd) || cancelled(job)) result=-1;if (close(fd)) result=-1; }
   if (!result && (lstat(job->update_path,&st) || st.st_dev!=original.st_dev || st.st_ino!=original.st_ino || cancelled(job))) result=-1;
   if (!result && rename(tmp,job->update_path)) result=-1;
   if (created) unlink(tmp);
   if (!result) { int dir=open(parent,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);if (dir<0) result=-1;else { if (fsync(dir)) result=-1;close(dir); } }
   explicit_bzero(updated->str,updated->len);g_string_free(updated,TRUE);g_free(tmp);g_free(parent);
   if (!result) { job->result.updated=1;job->path=g_strdup(job->update_path);job->result.profile_path=job->path;wipe_free(job->result.account.password);job->result.account.password=g_strdup(job->password); }
   return result;
}
static void work(void *data,Ecore_Thread *thread)
{
   (void)thread;Setup_Job *job=data;int found=-1;
   if (cancelled(job)) return;
   if (job->manual.imap_host) {
      if (eflmail_autoconfig_account_valid(&job->manual,job->email)) { account_copy(&job->result.account,&job->manual);job->result.source=EFLMAIL_AUTOCONFIG_MANUAL;found=0; }
   } else {
      if (job->tb_root) found=eflmail_autoconfig_thunderbird(job->tb_root,job->email,&job->result.account,&job->result.oauth);
      else {
         const char *names[]={".thunderbird",".config/thunderbird"};
         for (size_t i=0;i<2 && found==-1 && !cancelled(job);i++) {
            char *path=g_build_filename(g_get_home_dir(),names[i],NULL);found=eflmail_autoconfig_thunderbird(path,job->email,&job->result.account,&job->result.oauth);g_free(path);
         }
      }
      if (!found) job->result.source=EFLMAIL_AUTOCONFIG_THUNDERBIRD;
      if (found==-1 && job->allow_network && !cancelled(job)) {
         const char *domain=strchr(job->email,'@')+1;
         char *lower=g_ascii_strdown(domain,-1);
         char *urls[3]={g_strconcat(job->ispdb ? job->ispdb : "https://autoconfig.thunderbird.net/v1.1/",lower,NULL),
            g_strdup_printf("https://autoconfig.%s/mail/config-v1.1.xml",lower),g_strdup_printf("https://%s/.well-known/autoconfig/mail/config-v1.1.xml",lower)};
         for (size_t i=0;i<(job->ispdb ? 1u : 3u) && found==-1 && !cancelled(job);i++) if (!fetch(job,urls[i])) { found=0;job->result.source=i ? EFLMAIL_AUTOCONFIG_DOMAIN : EFLMAIL_AUTOCONFIG_ISPDB; }
         for (size_t i=0;i<3;i++) g_free(urls[i]);
         g_free(lower);
      }
   }
   if (cancelled(job)) return;
   if (found || !eflmail_autoconfig_account_valid(&job->result.account,job->email)) { job->error=g_strdup(found==-2 ? "Conflicting Thunderbird settings. Choose the servers in Advanced settings." : "Automatic settings unavailable. Open Advanced settings to choose verified TLS servers.");return; }
   if (!job->update_path) { g_free(job->result.account.name);job->result.account.name=g_strdup(job->email); }
   if (!strcasecmp(job->result.account.imap_host,"imap.gmail.com") && !strcasecmp(job->result.account.smtp_host,"smtp.gmail.com")) job->result.oauth=1;
   if (job->result.oauth) return;
   if (!job->password || !*job->password) { job->error=g_strdup("Enter the account password, or use Google sign-in.");return; }
   if (job->update_path ? profile_update(job) : profile_write(job)) job->error=g_strdup("Could not finish saving the private profile. Check the account and try again.");
}
static void complete(void *data,Ecore_Thread *thread)
{
   (void)thread;Setup_Job *job=data;Eflmail_Autoconfig *owner=job->owner;
   int delivered=owner && !cancelled(job);
   if (owner) owner->job=NULL;
   if (delivered && owner->done) owner->done(owner->data,job->error ? NULL : &job->result,job->error);
   if (!delivered && job->profile_created) unlink(job->path);
   eflmail_account_free(&job->manual);eflmail_account_free(&job->result.account);
   wipe_free(job->password);g_free(job->email);g_free(job->directory);g_free(job->tb_root);g_free(job->ispdb);g_free(job->ca_file);g_free(job->update_path);g_free(job->error);g_free(job->path);free(job);active--;
}
Eflmail_Autoconfig *eflmail_autoconfig_start(const Eflmail_Autoconfig_Options *options,const char *email,const char *password,
   void (*done)(void *,const Eflmail_Autoconfig_Result *,const char *),void *data)
{
   if (!done || !eflmail_autoconfig_email_valid(email) || (password && (strlen(password)>65536 || strpbrk(password,"\r\n")))) return NULL;
   Eflmail_Autoconfig *owner=calloc(1,sizeof *owner);Setup_Job *job=calloc(1,sizeof *job);
   if (!owner || !job) { free(owner);free(job);return NULL; }
   owner->done=done;owner->data=data;owner->job=job;job->owner=owner;atomic_init(&job->cancelled,0);
   job->email=g_strdup(email);job->password=g_strdup(password);
   job->directory=options && options->directory ? g_strdup(options->directory) : g_build_filename(g_get_user_data_dir(),"eflmail",NULL);job->explicit_directory=options && options->directory;
   if (options) { job->tb_root=g_strdup(options->thunderbird_root);job->ispdb=g_strdup(options->ispdb_base);job->ca_file=g_strdup(options->ca_file);job->update_path=options->profile_path ? g_canonicalize_filename(options->profile_path,NULL) : NULL;job->allow_network=options->allow_network;if (options->manual) account_copy(&job->manual,options->manual); }
   active++;job->thread=ecore_thread_run(work,complete,complete,job);
   if (!job->thread) { owner->job=NULL;job->owner=NULL;complete(job,NULL);free(owner);return NULL; }
   return owner;
}
void eflmail_autoconfig_free(Eflmail_Autoconfig *owner)
{
   if (!owner) return;
   if (owner->job) { owner->job->owner=NULL;atomic_store(&owner->job->cancelled,1);ecore_thread_cancel(owner->job->thread); }
   free(owner);
}
int eflmail_autoconfig_active(void) { return active; }
