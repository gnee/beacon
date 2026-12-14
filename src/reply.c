#include "reply.h"
#include "recipients.h"
#include "threading.h"
#include <glib.h>
#include <libxml/HTMLparser.h>
#include <libxml/tree.h>
#include <string.h>
#include <stdlib.h>
static int fail(char **error,const char *text)
{ if (error) *error=g_strdup(text);return -1; }
static int has(const Eflmail_Address_List *list,const char *address)
{ for (size_t i=0;i<list->count;i++) if (!strcmp(list->rows[i].address,address)) return 1;return 0; }
static int empty_group(const char *text)
{
   if (!text) return 0;
   char *copy=g_strdup(text),*s=g_strstrip(copy),*colon=strrchr(s,':');int yes=0;
   if (colon) { char *p=colon+1;while (*p==' ') p++;yes=*p==';' && !*g_strstrip(p+1); }
   g_free(copy);return yes;
}
static int addresses(const char *text,Eflmail_Address_List *out,char **error)
{
   if (empty_group(text)) return 0;
   if (eflmail_address_list_parse(text,out,error)) return -1;
   for (size_t i=0;i<out->count;i++) {
      char *decoded=eflmail_header_decode(out->rows[i].name),*name=g_utf8_make_valid(decoded ? decoded : "",-1);free(decoded);
      g_free(out->rows[i].name);out->rows[i].name=name;
   }
   return 0;
}
static int add_other(Eflmail_Address_List *list,const Eflmail_Address_List *incoming,const Eflmail_Address_List *own,const Eflmail_Address_List *primary,char **error)
{
   for (size_t i=0;i<incoming->count;i++) if (!has(own,incoming->rows[i].address) && (!primary || !has(primary,incoming->rows[i].address)))
      if (eflmail_address_list_add(list,&incoming->rows[i],error)) return -1;
   return 0;
}
static char *display(const char *raw)
{
   char *decoded=eflmail_header_decode(raw ? raw : ""),*s=g_utf8_make_valid(decoded ? decoded : "",-1);free(decoded);return s;
}
static int tag(xmlNode *node,const char *name)
{ return node->type==XML_ELEMENT_NODE && !xmlStrcasecmp(node->name,(const xmlChar *)name); }
static void newline(GString *s)
{ if (s->len && s->str[s->len-1]!='\n') g_string_append_c(s,'\n'); }
static void text_append(GString *s,const char *text,int pre)
{
   for (const unsigned char *p=(const unsigned char *)text;p && *p && s->len<=EFLMAIL_DRAFT_TEXT_MAX;p++) {
      if (*p=='\r') { if (p[1]=='\n') p++;g_string_append_c(s,pre ? '\n' : ' '); }
      else if (!pre && g_ascii_isspace(*p)) { if (s->len && !g_ascii_isspace(s->str[s->len-1])) g_string_append_c(s,' '); }
      else g_string_append_c(s,(char)*p);
   }
}
static void exit_tag(GString *text,xmlNode *node,int *pre)
{
   if (tag(node,"pre")) (*pre)--;
   if (tag(node,"p") || tag(node,"div") || tag(node,"tr") || tag(node,"li") || tag(node,"pre") || tag(node,"h1") || tag(node,"h2")) newline(text);
   if (tag(node,"a")) {
      xmlChar *href=xmlGetProp(node,(const xmlChar *)"href");
      if (href && (!g_ascii_strncasecmp((const char *)href,"https://",8) || !g_ascii_strncasecmp((const char *)href,"http://",7) || !g_ascii_strncasecmp((const char *)href,"mailto:",7))) {
         int safe=1;for (const unsigned char *p=href;*p;p++) if (*p<32 || *p==127) safe=0;
         if (safe) { g_string_append(text," (");text_append(text,(const char *)href,0);g_string_append_c(text,')'); }
      }
      xmlFree(href);
   }
}
static char *html_text(const char *html,char **error)
{
   size_t n=strnlen(html,EFLMAIL_BODY_LIMIT+1u);if (n>EFLMAIL_BODY_LIMIT) { fail(error,"HTML message is too large to quote");return NULL; }
   htmlDocPtr doc=htmlReadMemory(html,(int)n,NULL,"UTF-8",HTML_PARSE_NONET|HTML_PARSE_NOERROR|HTML_PARSE_NOWARNING|HTML_PARSE_RECOVER);
   if (!doc) { fail(error,"Could not extract HTML message text");return NULL; }
   GString *text=g_string_new(NULL);xmlNode *node=xmlDocGetRootElement(doc);size_t visited=0;int pre=0;
   while (node && ++visited<=100000 && text->len<=EFLMAIL_DRAFT_TEXT_MAX) {
      int skip=tag(node,"head") || tag(node,"script") || tag(node,"style") || tag(node,"template") || tag(node,"iframe") || tag(node,"object");
      if (node->type==XML_TEXT_NODE || node->type==XML_CDATA_SECTION_NODE) text_append(text,(const char *)node->content,pre);
      if (tag(node,"br")) newline(text);
      if (tag(node,"p") || tag(node,"div") || tag(node,"tr") || tag(node,"pre")) newline(text);
      if (tag(node,"pre")) pre++;
      if (tag(node,"li")) { newline(text);g_string_append(text,"- "); }
      if (tag(node,"img")) { xmlChar *alt=xmlGetProp(node,(const xmlChar *)"alt");if (alt) text_append(text,(const char *)alt,0);xmlFree(alt); }
      if (!skip && node->children) { node=node->children;continue; }
      while (node && !node->next) { exit_tag(text,node,&pre);node=node->parent;if (node && node->type==XML_DOCUMENT_NODE) node=NULL; }
      if (node) { exit_tag(text,node,&pre);node=node->next; }
   }
   xmlFreeDoc(doc);
   if (visited>100000 || text->len>EFLMAIL_DRAFT_TEXT_MAX) { g_string_free(text,TRUE);fail(error,"HTML quote exceeds safe limits");return NULL; }
   char *result=g_string_free(text,FALSE);g_strstrip(result);return result;
}
int eflmail_reply_prepare(const Eflmail_Content *content,const char *from,Eflmail_Reply_Mode mode,Eflmail_Draft *out,unsigned *warnings,char **error)
{
   if (error) *error=NULL;
   if (!content || !out || mode<EFLMAIL_REPLY || mode>EFLMAIL_FORWARD) return fail(error,"Invalid reply request");
   const Eflmail_Message_Headers *h=&content->headers;Eflmail_Draft d={0};unsigned note=0;
   Eflmail_Address_List own={0},base={0},original_to={0},original_cc={0},to={0},cc={0};
   char *subject=NULL,*sender=NULL,*date=NULL,*text=NULL;GString *body=NULL;
   if (eflmail_address_list_parse(from,&own,error)) goto failed;
   if (own.count!=1) { fail(error,"Choose exactly one sending identity before replying");goto failed; }
   d.from=eflmail_address_list_format(&own);
   if (mode!=EFLMAIL_FORWARD) {
      if (h->ambiguous) { fail(error,"Ambiguous message headers; choose recipients manually");goto failed; }
      if (addresses(h->reply_to ? h->reply_to : h->from,&base,error)) goto failed;
      if (!base.count) { fail(error,"No valid reply address in the message");goto failed; }
      int self=!h->reply_to;for (size_t i=0;i<base.count;i++) if (!has(&own,base.rows[i].address)) self=0;
      if (mode==EFLMAIL_REPLY_ALL || self) if (addresses(h->to,&original_to,error) || addresses(h->cc,&original_cc,error)) goto failed;
      if (add_other(&to,self ? &original_to : &base,&own,NULL,error)) goto failed;
      if (mode==EFLMAIL_REPLY_ALL && (add_other(&cc,&original_to,&own,&to,error) || add_other(&cc,&original_cc,&own,&to,error))) goto failed;
      if (!to.count && !cc.count) note|=EFLMAIL_REPLY_NO_TARGET;
      unsigned thread_note=0;
      if (eflmail_thread_reply(h->message_id,h->references,h->in_reply_to,&d.in_reply_to,&d.references,&thread_note)) goto failed;
      note|=thread_note;
   } else { d.in_reply_to=g_strdup("");d.references=g_strdup(""); }
   if (to.count+cc.count>EFLMAIL_RECIPIENT_MAX) { fail(error,"Too many automatic reply recipients; choose recipients manually");goto failed; }
   d.to=eflmail_address_list_format(&to);d.cc=eflmail_address_list_format(&cc);d.bcc=g_strdup("");
   subject=display(h->subject);g_strstrip(subject);sender=display(h->from);date=display(h->date);
   const char *prefix=mode==EFLMAIL_FORWARD ? "Fwd: " : "Re: ";
   int prefixed=mode==EFLMAIL_FORWARD ? (!g_ascii_strncasecmp(subject,"Fwd:",4) || !g_ascii_strncasecmp(subject,"Fw:",3)) : !g_ascii_strncasecmp(subject,"Re:",3);
   d.subject=g_strdup_printf("%s%s",prefixed ? "" : prefix,subject);
   if (content->text && *content->text) {
      if (strnlen(content->text,EFLMAIL_DRAFT_TEXT_MAX+1)>EFLMAIL_DRAFT_TEXT_MAX) { fail(error,"Message text is too large to quote");goto failed; }
      text=g_strdup(content->text);
   }
   else if (content->html && *content->html) text=html_text(content->html,error);
   else text=g_strdup("");
   if (!text) goto failed;
   if (strnlen(text,EFLMAIL_DRAFT_TEXT_MAX+1)>EFLMAIL_DRAFT_TEXT_MAX || !g_utf8_validate(text,-1,NULL)) { fail(error,"Message text is too large or invalid for quoting");goto failed; }
   body=g_string_new(NULL);
   if (mode==EFLMAIL_FORWARD) {
      char *dest=display(h->to),*carbon=display(h->cc);
      g_string_append_printf(body,"---------- Forwarded message ----------\nFrom: %s\nDate: %s\nSubject: %s\nTo: %s\nCc: %s\n\n",sender,date,subject,dest,carbon);g_free(dest);g_free(carbon);
      g_string_append(body,text);
      if (content->count) { g_string_append(body,"\n\n[Attachments are not included in this text forward.]\n");note|=EFLMAIL_REPLY_ATTACHMENTS; }
   } else {
      if (*date) g_string_append_printf(body,"On %s, %s wrote:\n",date,sender);
      else g_string_append_printf(body,"%s wrote:\n",sender);
      if (*text) g_string_append(body,"> ");
      for (const char *p=text;*p && body->len<=EFLMAIL_DRAFT_TEXT_MAX;p++) {
         if (*p=='\r' || *p=='\n') { if (*p=='\r' && p[1]=='\n') p++;g_string_append_c(body,'\n');if (p[1]) g_string_append(body,"> "); }
         else g_string_append_c(body,*p);
      }
   }
   if (body->len>EFLMAIL_DRAFT_TEXT_MAX) { fail(error,"Quoted draft exceeds the size limit");goto failed; }
   const char *fields[]={d.from,d.to,d.cc,d.bcc,d.subject,d.in_reply_to,d.references};size_t total=body->len;
   for (size_t i=0;i<G_N_ELEMENTS(fields);i++) {
      size_t n=strlen(fields[i]);if (n>EFLMAIL_DRAFT_TEXT_MAX-total) { fail(error,"Quoted draft exceeds the size limit");goto failed; }total+=n;
   }
   d.body=g_string_free(body,FALSE);body=NULL;*out=d;memset(&d,0,sizeof d);if (warnings) *warnings=note;
   eflmail_address_list_clear(&own);eflmail_address_list_clear(&base);eflmail_address_list_clear(&original_to);eflmail_address_list_clear(&original_cc);eflmail_address_list_clear(&to);eflmail_address_list_clear(&cc);
   g_free(subject);g_free(sender);g_free(date);g_free(text);return 0;
 failed:
   if (body) g_string_free(body,TRUE);
   eflmail_draft_clear(&d);
   eflmail_address_list_clear(&own);eflmail_address_list_clear(&base);eflmail_address_list_clear(&original_to);eflmail_address_list_clear(&original_cc);eflmail_address_list_clear(&to);eflmail_address_list_clear(&cc);
   g_free(subject);g_free(sender);g_free(date);g_free(text);return -1;
}
