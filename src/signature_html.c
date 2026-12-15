#include "signature_internal.h"
#include "rich_text.h"
#include <glib.h>
#include <libxml/HTMLparser.h>
#include <stdlib.h>
#include <string.h>
typedef struct {
   GString *html,*plain;Eflmail_Signature *signature;
   int (*resolve)(void *,const char *,const char *,char **);
   void *data;char **error;int failed;size_t nodes;
} Writer;
static int listed(const char *list,const char *name)
{ char *key=g_strdup_printf("|%s|",name);int yes=strstr(list,key)!=NULL;g_free(key);return yes; }
static void escaped(GString *out,const char *text)
{ char *safe=g_markup_escape_text(text,-1);g_string_append(out,safe);g_free(safe); }
static void attr(Writer *w,const char *key,const char *value)
{ g_string_append_printf(w->html," %s=\"",key);escaped(w->html,value);g_string_append_c(w->html,'"'); }
static int safe_value(const char *v)
{
   if (!v || strlen(v)>512) return 0;
   for (const unsigned char *p=(const unsigned char *)v;*p;p++)
      if (!(g_ascii_isalnum(*p) || *p>=128 || strchr(" #.,%+-/'\"",*p))) return 0;
   return 1;
}
static char *style(const char *input)
{
   const char *allowed="|color|background-color|font-family|font-size|font-weight|font-style|text-decoration|text-align|vertical-align|width|height|border|border-top|border-bottom|border-left|border-right|border-collapse|border-spacing|padding|padding-top|padding-bottom|padding-left|padding-right|margin|margin-top|margin-bottom|margin-left|margin-right|line-height|white-space|";
   char **parts=g_strsplit(input,";",-1);GString *out=g_string_new(NULL);
   for (size_t i=0;parts[i];i++) {
      char *colon=strchr(parts[i],':');if (!colon) continue;*colon++=0;
      char *key=g_ascii_strdown(g_strstrip(parts[i]),-1),*value=g_strstrip(colon);
      if (listed(allowed,key) && *value && safe_value(value)) g_string_append_printf(out,"%s:%s;",key,value);
      g_free(key);
   }
   g_strfreev(parts);return g_string_free(out,FALSE);
}
static void newline(GString *s)
{ if (s->len && s->str[s->len-1]!='\n') g_string_append_c(s,'\n'); }
static void walk(Writer *w,xmlNode *node,unsigned depth)
{
   if (depth>48) { w->failed=1;return; }
   for (;node && !w->failed;node=node->next) {
      if (++w->nodes>12000 || w->html->len>EFLMAIL_SIGNATURE_HTML_MAX || w->plain->len>EFLMAIL_SIGNATURE_HTML_MAX) { w->failed=1;break; }
      if (node->type==XML_TEXT_NODE || node->type==XML_CDATA_SECTION_NODE) {
         const char *value=(const char *)node->content;if (!value) continue;
         escaped(w->html,value);g_string_append(w->plain,value);continue;
      }
      if (node->type!=XML_ELEMENT_NODE) continue;
      const char *tag=(const char *)node->name;
      if (listed("|script|style|head|iframe|object|embed|svg|math|form|input|button|textarea|select|video|audio|source|link|meta|base|",tag)) continue;
      int allowed=listed("|table|tbody|thead|tfoot|tr|td|th|div|p|span|br|hr|strong|b|em|i|u|s|small|font|a|img|h1|h2|h3|ul|ol|li|",tag);
      if (!allowed) { walk(w,node->children,depth+1);continue; }
      int block=listed("|table|tr|div|p|br|hr|h1|h2|h3|li|",tag);
      if (block) newline(w->plain);
      g_string_append_printf(w->html,"<%s",tag);
      for (xmlAttr *a=node->properties;a;a=a->next) {
         const char *key=(const char *)a->name;xmlChar *raw=xmlNodeListGetString(node->doc,a->children,1);
         const char *value=raw ? (const char *)raw : "";
         if (!strcmp(key,"style")) { char *safe=style(value);if (*safe) attr(w,key,safe);g_free(safe); }
         else if (!strcmp(tag,"a") && !strcmp(key,"href") && eflmail_rich_url_valid(value)) attr(w,key,value);
         else if (listed("|title|alt|",key) && strlen(value)<=512) attr(w,key,value);
         else if (listed("|width|height|cellpadding|cellspacing|border|colspan|rowspan|",key) && *value && strlen(value)<8 && strspn(value,"0123456789%.")==strlen(value)) attr(w,key,value);
         else if (listed("|align|valign|bgcolor|color|face|size|",key) && safe_value(value)) attr(w,key,value);
         xmlFree(raw);
      }
      if (!strcmp(tag,"img")) {
         xmlChar *src=xmlGetProp(node,(const xmlChar *)"src"),*alt=xmlGetProp(node,(const xmlChar *)"alt");
         int index=src ? w->resolve(w->data,(const char *)src,alt ? (const char *)alt : "image",w->error) : -1;
         if (index<0 || index>=(int)EFLMAIL_SIGNATURE_ASSETS_MAX) w->failed=1;
         else { Eflmail_Signature *signature=w->signature;char *cid=g_strdup_printf("cid:%s",signature->assets[index].cid);attr(w,"src",cid);g_free(cid); }
         if (alt) g_string_append(w->plain,(const char *)alt);
         xmlFree(src);xmlFree(alt);
      }
      g_string_append_c(w->html,'>');
      if (strcmp(tag,"img") && strcmp(tag,"br") && strcmp(tag,"hr")) { walk(w,node->children,depth+1);g_string_append_printf(w->html,"</%s>",tag); }
      if (!strcmp(tag,"td") || !strcmp(tag,"th")) g_string_append_c(w->plain,'\t');
      if (block) newline(w->plain);
   }
}
int eflmail_signature_normalize(const char *html,Eflmail_Signature *out,
   int (*resolve)(void *,const char *,const char *,char **),void *data,char **error)
{
   if (!html || strlen(html)>EFLMAIL_SIGNATURE_HTML_MAX || !g_utf8_validate(html,-1,NULL) || !resolve || !out) return -1;
   /* NONET plus no entity substitution/DTD loading: parsing performs no I/O. */
   htmlDocPtr doc=htmlReadMemory(html,(int)strlen(html),NULL,"UTF-8",HTML_PARSE_NONET|HTML_PARSE_NOERROR|HTML_PARSE_NOWARNING|HTML_PARSE_COMPACT);
   if (!doc) return -1;
   Writer w={.html=g_string_new(NULL),.plain=g_string_new(NULL),.resolve=resolve,.data=data,.error=error,.signature=out};
   walk(&w,xmlDocGetRootElement(doc),0);xmlFreeDoc(doc);
   if (w.failed || w.html->len>EFLMAIL_SIGNATURE_HTML_MAX || w.plain->len>EFLMAIL_SIGNATURE_HTML_MAX) { g_string_free(w.html,TRUE);g_string_free(w.plain,TRUE);return -1; }
   out->html=g_string_free(w.html,FALSE);out->plain=g_strstrip(g_string_free(w.plain,FALSE));return 0;
}
