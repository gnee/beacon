#define _GNU_SOURCE
#include "../autoconfig.h"
#include <Ecore.h>
#include <glib.h>
#include <sys/stat.h>
#include <unistd.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static Eflmail_Autoconfig *job;static int calls,expect_error,expected_source;static char *saved;
static const char *password=" # literal = password é  ";
static void done(void *data,const Eflmail_Autoconfig_Result *result,const char *error)
{
   assert(data==&calls);calls++;
   if (expect_error) assert(error && !result);
   else {
      assert(!error && result && (int)result->source==expected_source);
      if (result->oauth) assert(!result->profile_path && !result->account.password);
      else {
         assert(!strcmp(result->account.password,password));saved=strdup(result->profile_path);
         struct stat st;assert(!lstat(saved,&st) && (st.st_mode&0777)==0600);
         Eflmail_Account account;char *failure=NULL;assert(!eflmail_config_parse_file(saved,&account,&failure));
         assert(!failure && !strcmp(account.password,password) && account.imap_tls && account.smtp_tls);
         eflmail_account_free(&account);
      }
   }
   eflmail_autoconfig_free(job);job=NULL;
}
static Eina_Bool cancel_job(void *data)
{ (void)data;eflmail_autoconfig_free(job);job=NULL;return ECORE_CALLBACK_CANCEL; }
static void drain(void) { unsigned i=0;while (eflmail_autoconfig_active()) { assert(++i<100000);ecore_main_loop_iterate_may_block(1); } }
static char *xml(const char *domain,const char *socket,const char *username)
{
   return g_strdup_printf("<clientConfig version='1.1'><emailProvider id='fixture'><domain>%s</domain>"
      "<incomingServer type='imap'><hostname>imap.example.invalid</hostname><port>993</port><socketType>%s</socketType><authentication>password-cleartext</authentication><username>%s</username></incomingServer>"
      "<outgoingServer type='smtp'><hostname>smtp.example.invalid</hostname><port>465</port><socketType>%s</socketType><authentication>password-cleartext</authentication><username>%s</username></outgoingServer>"
      "</emailProvider></clientConfig>",domain,socket,username,socket,username);
}
static void parser_tests(void)
{
   Eflmail_Account account;int oauth=0;
   char *text=xml("example.invalid","SSL","%EMAILADDRESS%");
   assert(!eflmail_autoconfig_xml(text,strlen(text),"user@example.invalid",&account,&oauth));
   assert(!oauth && !account.password && !strcmp(account.username,"user@example.invalid") && account.imap_tls && account.smtp_port==465);eflmail_account_free(&account);g_free(text);
   const char *sockets[]={"STARTTLS","plain"};
   for (size_t i=0;i<2;i++) { text=xml("example.invalid",sockets[i],"%EMAILADDRESS%");assert(eflmail_autoconfig_xml(text,strlen(text),"user@example.invalid",&account,&oauth));eflmail_account_free(&account);g_free(text); }
   text=xml("other.invalid","SSL","%EMAILADDRESS%");assert(eflmail_autoconfig_xml(text,strlen(text),"user@example.invalid",&account,&oauth));eflmail_account_free(&account);g_free(text);
   text=xml("example.invalid","SSL","%UNKNOWN%");assert(eflmail_autoconfig_xml(text,strlen(text),"user@example.invalid",&account,&oauth));eflmail_account_free(&account);g_free(text);
   const char *entity="<!DOCTYPE clientConfig [<!ENTITY x SYSTEM 'file:///does-not-exist'>]><clientConfig><emailProvider><domain>example.invalid</domain></emailProvider></clientConfig>";
   assert(eflmail_autoconfig_xml(entity,strlen(entity),"user@example.invalid",&account,&oauth));eflmail_account_free(&account);
   assert(!eflmail_autoconfig_email_valid("user@example.invalid/path"));assert(!eflmail_autoconfig_email_valid("u@localhost"));assert(!eflmail_autoconfig_email_valid("u\n@example.invalid"));
}
static void seed_tb(const char *root)
{
   char *profile=g_build_filename(root,"profile",NULL);assert(!g_mkdir_with_parents(profile,0700));
   char *path=g_build_filename(root,"profiles.ini",NULL);assert(g_file_set_contents(path,"[Profile0]\nIsRelative=1\nPath=profile\nDefault=1\n",-1,NULL));g_free(path);
   path=g_build_filename(profile,"prefs.js",NULL);
   const char *prefs="user_pref(\"mail.account.account4.server\", \"server6\");\n"
      "user_pref(\"mail.account.account4.identities\", \"id7\");\n"
      "user_pref(\"mail.identity.id7.useremail\", \"user@example.invalid\");\n"
      "user_pref(\"mail.identity.id7.smtpServer\", \"smtp2\");\n"
      "user_pref(\"mail.server.server6.type\", \"imap\");\n"
      "user_pref(\"mail.server.server6.hostname\", \"imap.example.invalid\");\n"
      "user_pref(\"mail.server.server6.userName\", \"user@example.invalid\");\n"
      "user_pref(\"mail.server.server6.port\", 993);\n"
      "user_pref(\"mail.server.server6.socketType\", 3);\n"
      "user_pref(\"mail.server.server6.password\", \"DO-NOT-IMPORT\");\n"
      "user_pref(\"mail.smtpserver.smtp2.hostname\", \"smtp.example.invalid\");\n"
      "user_pref(\"mail.smtpserver.smtp2.username\", \"user@example.invalid\");\n"
      "user_pref(\"mail.smtpserver.smtp2.port\", 465);\n"
      "user_pref(\"mail.smtpserver.smtp2.try_ssl\", 3);\n"
      "user_pref(\"mail.smtpserver.smtp2.authMethod\", 3);\n"
      "throw new Error('JavaScript must never be evaluated');\n";
   assert(g_file_set_contents(path,prefs,-1,NULL));g_free(path);g_free(profile);
}
int main(int argc,char **argv)
{
   ecore_init();
   if (argc==4 || argc==5) {
      int cancel=atoi(argv[3])==2;expect_error=atoi(argv[3])==1;expected_source=EFLMAIL_AUTOCONFIG_ISPDB;
      Eflmail_Autoconfig_Options options={.directory=argv[1],.thunderbird_root="/does-not-exist",.ispdb_base=argv[2],.allow_network=1,.ca_file=argc==5 ? argv[4] : NULL};
      job=eflmail_autoconfig_start(&options,"user@example.invalid",password,done,&calls);assert(job);if (cancel) ecore_timer_add(.05,cancel_job,NULL);drain();assert(calls==(cancel ? 0 : 1));
      if (saved) { assert(!unlink(saved));free(saved); }ecore_shutdown();return 0;
   }
   assert(argc==1);parser_tests();char directory[]="/tmp/eflmail-autoconfig-XXXXXX";assert(mkdtemp(directory));
   char *root=g_build_filename(directory,"tb",NULL);seed_tb(root);
   Eflmail_Account account;int oauth=0;assert(!eflmail_autoconfig_thunderbird(root,"user@example.invalid",&account,&oauth));
   assert(!account.password && !oauth && !strcmp(account.imap_host,"imap.example.invalid"));eflmail_account_free(&account);
   Eflmail_Autoconfig_Options options={.directory=directory,.thunderbird_root=root};expected_source=EFLMAIL_AUTOCONFIG_THUNDERBIRD;
   job=eflmail_autoconfig_start(&options,"user@example.invalid",password,done,&calls);assert(job);drain();assert(calls==1 && saved);
   char *original=g_strdup(saved);FILE *file=fopen(original,"a");assert(file);assert(fputs("# Preserve this comment\ncustom_option=unchanged\n",file)>=0);assert(!fclose(file));
   assert(!eflmail_config_parse_file(original,&account,NULL));options.manual=&account;options.profile_path=original;password=" replacement # exact = é ";expected_source=EFLMAIL_AUTOCONFIG_MANUAL;
   free(saved);saved=NULL;job=eflmail_autoconfig_start(&options,"user@example.invalid",password,done,&calls);assert(job);eflmail_account_free(&account);drain();assert(calls==2 && !strcmp(saved,original));
   char *contents=NULL;assert(g_file_get_contents(saved,&contents,NULL,NULL) && strstr(contents,"# Preserve this comment") && strstr(contents,"custom_option=unchanged"));free(contents);
   assert(!eflmail_config_parse_file(original,&account,NULL));options.manual=&account;
   job=eflmail_autoconfig_start(&options,"user@example.invalid",password,done,&calls);assert(job);eflmail_autoconfig_free(job);job=NULL;eflmail_account_free(&account);drain();assert(calls==2 && !access(original,F_OK));
   options.manual=NULL;options.profile_path=NULL;assert(!unlink(saved));free(saved);saved=NULL;g_free(original);
   job=eflmail_autoconfig_start(&options,"user@example.invalid",password,done,&calls);assert(job);eflmail_autoconfig_free(job);job=NULL;drain();assert(calls==2);
   char *profiles=g_build_filename(directory,"profiles",NULL);GDir *entries=g_dir_open(profiles,0,NULL);
   if (entries) { assert(!g_dir_read_name(entries));g_dir_close(entries);assert(!rmdir(profiles)); }g_free(profiles);
   char *path=g_build_filename(root,"profile","prefs.js",NULL);assert(!unlink(path));g_free(path);path=g_build_filename(root,"profile",NULL);assert(!rmdir(path));g_free(path);
   path=g_build_filename(root,"profiles.ini",NULL);assert(!unlink(path));g_free(path);assert(!rmdir(root));g_free(root);assert(!rmdir(directory));
   ecore_shutdown();return 0;
}
