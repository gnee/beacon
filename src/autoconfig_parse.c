#define _GNU_SOURCE
#include "autoconfig.h"
#include <glib.h>
#include <libxml/parser.h>
#include <string.h>
#include <stdlib.h>
static int host_valid(const char *host)
{
   if (!host || !*host || strlen(host)>253 || host[0]=='.' || host[strlen(host)-1]=='.') return 0;
   size_t label=0;
   for (const unsigned char *p=(const unsigned char *)host;*p;p++) {
      if (*p=='.') { if (!label || p[-1]=='-') return 0;label=0;continue; }
      if (!(g_ascii_isalnum(*p) || *p=='-') || (!label && *p=='-') || ++label>63) return 0;
   }
   return label && host[strlen(host)-1]!='-';
}
int eflmail_autoconfig_email_valid(const char *email)
{
   if (!email || strlen(email)>254) return 0;
   const char *at=strchr(email,'@');if (!at || at==email || at-email>64 || strchr(at+1,'@') || !strchr(at+1,'.') || !host_valid(at+1)) return 0;
   if (*email=='.' || at[-1]=='.') return 0;
   for (const unsigned char *p=(const unsigned char *)email;p<(const unsigned char *)at;p++) {
      if (!(g_ascii_isalnum(*p) || strchr(".!$%&'*+-/=?^_`{|}~",*p))) return 0;
      if (*p=='.' && p[1]=='.') return 0;
   }
   return 1;
}
int eflmail_autoconfig_account_valid(const Eflmail_Account *a,const char *email)
{
   return a && eflmail_autoconfig_email_valid(email) && a->username && !strcasecmp(a->username,email) &&
      host_valid(a->imap_host) && host_valid(a->smtp_host) && a->imap_tls==1 && a->smtp_tls==1 &&
      a->imap_port>0 && a->imap_port<=65535 && a->smtp_port>0 && a->smtp_port<=65535;
}
static char *child(xmlNode *node,const char *name)
{
   for (xmlNode *p=node->children;p;p=p->next) if (p->type==XML_ELEMENT_NODE && !xmlStrcmp(p->name,(const xmlChar *)name)) {
      xmlChar *text=xmlNodeGetContent(p);char *copy=text ? g_strdup((const char *)text) : NULL;xmlFree(text);
      if (copy) g_strstrip(copy);
      return copy;
   }
   return NULL;
}
static char *expand(const char *text,const char *email)
{
   if (!text || strlen(text)>4096) return NULL;
   const char *at=strchr(email,'@');char *local=g_strndup(email,(gsize)(at-email));
   GString *value=g_string_new(NULL);
   for (const char *p=text;*p;) {
      if (g_str_has_prefix(p,"%EMAILADDRESS%")) { g_string_append(value,email);p+=14; }
      else if (g_str_has_prefix(p,"%EMAILLOCALPART%")) { g_string_append(value,local);p+=16; }
      else if (g_str_has_prefix(p,"%EMAILDOMAIN%")) { g_string_append(value,at+1);p+=13; }
      else if (*p=='%') { g_free(local);g_string_free(value,TRUE);return NULL; }
      else g_string_append_c(value,*p++);
      if (value->len>4096) { g_free(local);g_string_free(value,TRUE);return NULL; }
   }
   g_free(local);return g_string_free(value,FALSE);
}
static int server(xmlNode *provider,const char *tag,const char *type,const char *email,char **host,int *port,char **user,int *oauth)
{
   for (xmlNode *node=provider->children;node;node=node->next) {
      if (node->type!=XML_ELEMENT_NODE || xmlStrcmp(node->name,(const xmlChar *)tag)) continue;
      xmlChar *kind=xmlGetProp(node,(const xmlChar *)"type");int match=kind && !xmlStrcmp(kind,(const xmlChar *)type);xmlFree(kind);if (!match) continue;
      char *socket=child(node,"socketType"),*rawhost=child(node,"hostname"),*rawuser=child(node,"username"),*number=child(node,"port");
      char *hostname=expand(rawhost,email),*username=expand(rawuser,email);char *end=NULL;
      long value=number ? strtol(number,&end,10) : 0;int password=0,token=0;
      for (xmlNode *p=node->children;p;p=p->next) if (p->type==XML_ELEMENT_NODE && !xmlStrcmp(p->name,(const xmlChar *)"authentication")) {
         xmlChar *auth=xmlNodeGetContent(p);
         if (auth && (!xmlStrcasecmp(auth,(const xmlChar *)"password-cleartext") || !xmlStrcasecmp(auth,(const xmlChar *)"plain"))) password=1;
         if (auth && !xmlStrcasecmp(auth,(const xmlChar *)"OAuth2")) token=1;
         xmlFree(auth);
      }
      int gmail=hostname && (!strcasecmp(hostname,"imap.gmail.com") || !strcasecmp(hostname,"smtp.gmail.com"));
      int ok=socket && !strcasecmp(socket,"SSL") && host_valid(hostname) && username && !strcasecmp(username,email) &&
         number && end && !*end && value>0 && value<=65535 && (gmail ? token : password);
      g_free(socket);g_free(rawhost);g_free(rawuser);g_free(number);
      if (ok) { *host=hostname;*user=username;*port=(int)value;*oauth=token && gmail;return 0; }
      g_free(hostname);g_free(username);
   }
   return -1;
}
int eflmail_autoconfig_xml(const void *raw,size_t length,const char *email,Eflmail_Account *out,int *oauth)
{
   if (!raw || !length || length>1024*1024 || memchr(raw,0,length) || !out || !oauth || !eflmail_autoconfig_email_valid(email)) return -1;
   eflmail_account_init(out);*oauth=0;
   xmlDoc *doc=xmlReadMemory(raw,(int)length,"autoconfig.xml",NULL,XML_PARSE_NONET|XML_PARSE_NOERROR|XML_PARSE_NOWARNING);
   if (!doc) return -1;
   int result=-1;xmlNode *root=xmlDocGetRootElement(doc);const char *domain=strchr(email,'@')+1;
   if (!root || doc->intSubset || doc->extSubset || xmlStrcmp(root->name,(const xmlChar *)"clientConfig")) goto done;
   for (xmlNode *provider=root->children;provider;provider=provider->next) {
      if (provider->type!=XML_ELEMENT_NODE || xmlStrcmp(provider->name,(const xmlChar *)"emailProvider")) continue;
      int matches=0;
      for (xmlNode *node=provider->children;node;node=node->next) if (node->type==XML_ELEMENT_NODE && !xmlStrcmp(node->name,(const xmlChar *)"domain")) {
         xmlChar *text=xmlNodeGetContent(node);if (text && !xmlStrcasecmp(text,(const xmlChar *)domain)) matches=1;xmlFree(text);
      }
      if (!matches) continue;
      char *incoming_user=NULL,*outgoing_user=NULL;int in_oauth=0,out_oauth=0;
      int ok=!server(provider,"incomingServer","imap",email,&out->imap_host,&out->imap_port,&incoming_user,&in_oauth) &&
         !server(provider,"outgoingServer","smtp",email,&out->smtp_host,&out->smtp_port,&outgoing_user,&out_oauth) && !strcmp(incoming_user,outgoing_user) && in_oauth==out_oauth;
      g_free(outgoing_user);
      if (ok) { out->name=g_strdup(email);out->username=incoming_user;*oauth=in_oauth;result=0;break; }
      g_free(incoming_user);eflmail_account_free(out);eflmail_account_init(out);
   }
done:
   xmlFreeDoc(doc);return result;
}
