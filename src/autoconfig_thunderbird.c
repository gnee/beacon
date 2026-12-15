#define _GNU_SOURCE
#include "autoconfig.h"
#include <glib.h>
#include <json-c/json.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include <stdint.h>
static char *read_metadata(const char *path,size_t maximum)
{
   int fd=open(path,O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);if (fd<0) return NULL;
   struct stat st;if (fstat(fd,&st) || !S_ISREG(st.st_mode) || st.st_uid!=getuid() || st.st_size<0 || (uint64_t)st.st_size>maximum) { close(fd);return NULL; }
   GString *text=g_string_new(NULL);char data[4096];ssize_t n;
   while ((n=read(fd,data,sizeof data))) {
      if (n<0) { if (errno==EINTR) continue;goto bad; }
      if (text->len+(size_t)n>maximum || memchr(data,0,(size_t)n)) goto bad;
      g_string_append_len(text,data,n);
   }
   close(fd);return g_string_free(text,FALSE);
bad:
   close(fd);g_string_free(text,TRUE);return NULL;
}
static void value_free(void *value) { json_object_put(value); }
static const char *pref_string(GHashTable *prefs,const char *prefix,const char *field)
{
   char *key=g_strdup_printf("%s.%s",prefix,field);json_object *value=g_hash_table_lookup(prefs,key);g_free(key);
   return value && json_object_is_type(value,json_type_string) ? json_object_get_string(value) : NULL;
}
static int pref_integer(GHashTable *prefs,const char *prefix,const char *field,int fallback)
{
   char *key=g_strdup_printf("%s.%s",prefix,field);json_object *value=g_hash_table_lookup(prefs,key);g_free(key);
   return value && json_object_is_type(value,json_type_int) ? json_object_get_int(value) : fallback;
}
static GHashTable *read_preferences(const char *path)
{
   char *text=read_metadata(path,4*1024*1024);if (!text) return NULL;
   GHashTable *prefs=g_hash_table_new_full(g_str_hash,g_str_equal,g_free,value_free);
   GRegex *allowed=g_regex_new("^mail\\.(server\\.(server[0-9]+|default)\\.(hostname|type|port|socketType|authMethod|userName)|smtpserver\\.smtp[0-9]+\\.(hostname|port|try_ssl|authMethod|username)|account\\.account[0-9]+\\.(server|identities)|identity\\.id[0-9]+\\.(smtpServer|useremail)|smtp\\.defaultserver)$",0,0,NULL);
   char **lines=g_strsplit(text,"\n",-1);
   for (size_t i=0;lines[i] && g_hash_table_size(prefs)<2048;i++) {
      char *line=g_strstrip(lines[i]);if (!g_str_has_prefix(line,"user_pref(\"")) continue;
      char *end=strchr(line+11,'"');if (!end || end-line>220 || end[1]!=',') continue;
      char *key=g_strndup(line+11,(gsize)(end-line-11));
      if (!g_regex_match(allowed,key,0,NULL)) { g_free(key);continue; }
      json_tokener *tok=json_tokener_new();json_object *value=json_tokener_parse_ex(tok,end+2,(int)strlen(end+2));
      size_t used=json_tokener_get_parse_end(tok);char *rest=g_strdup(end+2+used);g_strstrip(rest);
      int valid=value && json_tokener_get_error(tok)==json_tokener_success && !strcmp(rest,");") &&
         (json_object_is_type(value,json_type_string) || json_object_is_type(value,json_type_int));
      if (valid) g_hash_table_replace(prefs,key,value);
      else { g_free(key);if (value) json_object_put(value); }
      g_free(rest);json_tokener_free(tok);
   }
   g_strfreev(lines);g_regex_unref(allowed);g_free(text);return prefs;
}
static int profile_settings(const char *path,const char *email,Eflmail_Account *out,int *oauth)
{
   GHashTable *prefs=read_preferences(path);if (!prefs) return -1;
   GHashTableIter iter;void *key,*value;int result=-1;
   g_hash_table_iter_init(&iter,prefs);
   while (g_hash_table_iter_next(&iter,&key,&value)) {
      const char *name=key;
      if (!g_str_has_prefix(name,"mail.account.account") || !g_str_has_suffix(name,".server") || !json_object_is_type(value,json_type_string)) continue;
      char *account=g_strndup(name,strlen(name)-7),*server=g_strdup_printf("mail.server.%s",json_object_get_string(value));
      const char *type=pref_string(prefs,server,"type"),*login=pref_string(prefs,server,"userName");
      const char *identities=pref_string(prefs,account,"identities");
      if (!type || strcmp(type,"imap") || !login || strcasecmp(login,email) || !identities) { g_free(account);g_free(server);continue; }
      char **ids=g_strsplit(identities,",",16);
      for (size_t i=0;ids[i];i++) {
         char *identity=g_strdup_printf("mail.identity.%s",g_strstrip(ids[i]));
         const char *address=pref_string(prefs,identity,"useremail"),*smtp=pref_string(prefs,identity,"smtpServer");
         if (!smtp || !*smtp) smtp=pref_string(prefs,"mail.smtp","defaultserver");
         if (!address || strcasecmp(address,email) || !smtp || !*smtp) { g_free(identity);continue; }
         char *outgoing=g_strdup_printf("mail.smtpserver.%s",smtp);
         Eflmail_Account candidate;eflmail_account_init(&candidate);
         candidate.name=g_strdup(email);candidate.username=g_strdup(login);
         candidate.imap_host=g_strdup(pref_string(prefs,server,"hostname"));candidate.smtp_host=g_strdup(pref_string(prefs,outgoing,"hostname"));
         candidate.imap_port=pref_integer(prefs,server,"port",993);candidate.smtp_port=pref_integer(prefs,outgoing,"port",465);
         const char *smtp_login=pref_string(prefs,outgoing,"username");
         int ia=pref_integer(prefs,server,"authMethod",3),sa=pref_integer(prefs,outgoing,"authMethod",3);
         int normal=ia==3 && sa==3;
         int gmail=candidate.imap_host && candidate.smtp_host && !strcasecmp(candidate.imap_host,"imap.gmail.com") && !strcasecmp(candidate.smtp_host,"smtp.gmail.com");
         int google=ia==10 && sa==10 && gmail;
         int valid=pref_integer(prefs,server,"socketType",0)==3 && pref_integer(prefs,outgoing,"try_ssl",0)==3 &&
            smtp_login && !strcmp(login,smtp_login) && ((normal && !gmail) || google) && eflmail_autoconfig_account_valid(&candidate,email);
         if (valid) {
            if (!result && (strcmp(out->imap_host,candidate.imap_host) || strcmp(out->smtp_host,candidate.smtp_host) || out->imap_port!=candidate.imap_port || out->smtp_port!=candidate.smtp_port || *oauth!=google)) result=-2;
            if (result==-1) { *out=candidate;memset(&candidate,0,sizeof candidate);*oauth=google;result=0; }
         }
         eflmail_account_free(&candidate);g_free(identity);g_free(outgoing);
      }
      g_strfreev(ids);g_free(account);g_free(server);
   }
   g_hash_table_unref(prefs);return result;
}
int eflmail_autoconfig_thunderbird(const char *root,const char *email,Eflmail_Account *out,int *oauth)
{
   if (!root || !out || !oauth || !eflmail_autoconfig_email_valid(email)) return -1;
   eflmail_account_init(out);*oauth=0;
   char *ini=g_build_filename(root,"profiles.ini",NULL),*text=read_metadata(ini,65536);g_free(ini);if (!text) return -1;
   GKeyFile *profiles=g_key_file_new();int parsed=g_key_file_load_from_data(profiles,text,strlen(text),G_KEY_FILE_NONE,NULL);g_free(text);
   if (!parsed) { g_key_file_unref(profiles);return -1; }
   gsize count=0;char **groups=g_key_file_get_groups(profiles,&count);int result=-1;
   for (int pass=0;pass<2 && result!=0;pass++) for (size_t i=0;i<count && i<32;i++) {
      if (!g_str_has_prefix(groups[i],"Profile")) continue;
      int isdefault=g_key_file_get_integer(profiles,groups[i],"Default",NULL)==1;
      if ((pass==0)!=isdefault) continue;
      char *part=g_key_file_get_string(profiles,groups[i],"Path",NULL);if (!part || strlen(part)>4096) { g_free(part);continue; }
      GError *error=NULL;int relative=g_key_file_get_integer(profiles,groups[i],"IsRelative",&error);if (error) { relative=1;g_clear_error(&error); }
      char *path=relative ? g_build_filename(root,part,"prefs.js",NULL) : g_build_filename(part,"prefs.js",NULL);g_free(part);
      Eflmail_Account candidate;eflmail_account_init(&candidate);int mode=0;int status=profile_settings(path,email,&candidate,&mode);g_free(path);
      if (!status) {
         if (!result && (strcmp(out->imap_host,candidate.imap_host) || strcmp(out->smtp_host,candidate.smtp_host) || out->imap_port!=candidate.imap_port || out->smtp_port!=candidate.smtp_port)) result=-2;
         else if (result==-1) { *out=candidate;memset(&candidate,0,sizeof candidate);*oauth=mode;result=0; }
      } else if (status==-2) result=-2;
      eflmail_account_free(&candidate);
      if (!result && isdefault) break;
   }
   g_strfreev(groups);g_key_file_unref(profiles);
   if (result) eflmail_account_free(out);
   return result;
}
