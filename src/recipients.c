#include "recipients.h"
#include <glib.h>
#include <string.h>
#include <stdlib.h>
static int fail(char **error,const char *text)
{ if (error) *error=g_strdup(text);return -1; }
static int safe(const char *s,size_t limit)
{
   if (!s || strnlen(s,limit+1)>limit || !g_utf8_validate(s,-1,NULL)) return 0;
   for (const unsigned char *p=(const unsigned char *)s;*p;p++) if (*p<32 || *p==127) return 0;
   return 1;
}
static void mailbox_clear(Eflmail_Mailbox *m)
{ g_free(m->name);g_free(m->address);memset(m,0,sizeof *m); }
void eflmail_address_list_clear(Eflmail_Address_List *list)
{
   if (!list) return;
   for (size_t i=0;i<list->count;i++) mailbox_clear(&list->rows[i]);
   memset(list,0,sizeof *list);
}
static char *address_normalize(const char *s)
{
   const char *at=strchr(s,'@');if (!at || at==s || !at[1] || strchr(at+1,'@') || (size_t)(at-s)>64) return NULL;
   if (*s=='.' || at[-1]=='.') return NULL;
   for (const unsigned char *p=(const unsigned char *)s;p<(const unsigned char *)at;p++)
      if (*p>=128 || !(g_ascii_isalnum(*p) || strchr(".!#$%&'*+-/=?^_`{|}~",*p)) || (*p=='.' && p[1]=='.')) return NULL;
   char *ascii=g_hostname_to_ascii(at+1);if (!ascii) return NULL;
   char *domain=g_ascii_strdown(ascii,-1);g_free(ascii);size_t n=strlen(domain),label=0;int valid=n && n<=253;
   for (size_t i=0;valid && i<=n;i++) {
      unsigned char c=(unsigned char)domain[i];
      if (!c || c=='.') { if (!label || label>63 || domain[i-label]=='-' || domain[i-1]=='-') valid=0;label=0; }
      else if (!(g_ascii_isalnum(c) || c=='-')) valid=0;
      else label++;
   }
   char *result=NULL;
   if (valid && (size_t)(at-s)+1+n<=254) result=g_strdup_printf("%.*s@%s",(int)(at-s),s,domain);
   g_free(domain);return result;
}
static int mailbox_parse(const char *text,Eflmail_Mailbox *out)
{
   GString *clean=g_string_new(NULL);int quote=0,comment=0;
   for (const char *p=text;*p;p++) {
      if (*p=='\\' && (quote || comment)) { if (!p[1]) goto bad;if (!comment) { g_string_append_c(clean,*p);g_string_append_c(clean,p[1]); }p++;continue; }
      if (!quote && *p=='(') { if (++comment>8) goto bad;if (comment==1) g_string_append_c(clean,' ');continue; }
      if (comment) { if (*p==')') comment--;continue; }
      if (*p=='"') quote=!quote;
      if (*p==')') goto bad;
      g_string_append_c(clean,*p);
   }
   if (quote || comment) goto bad;
   char *s=g_strstrip(clean->str),*left=NULL,*right=NULL;quote=0;
   for (char *p=s;*p;p++) {
      if (quote && *p=='\\' && p[1]) { p++;continue; }
      if (*p=='"') quote=!quote;
      if (!quote && *p=='<') { if (left) goto bad;left=p; }
      if (!quote && *p=='>') { if (!left || right) goto bad;right=p; }
   }
   GString *name=g_string_new(NULL);char *address=s;
   if (left) {
      if (!right || *g_strstrip(right+1)) { g_string_free(name,TRUE);goto bad; }
      *left=0;*right=0;address=g_strstrip(left+1);char *label=g_strstrip(s);quote=0;
      for (const char *p=label;*p;p++) {
         if (*p=='"') { quote=!quote;continue; }
         if (quote && *p=='\\' && p[1]) p++;
         g_string_append_c(name,*p);
      }
   } else if (right || strchr(s,'"')) { g_string_free(name,TRUE);goto bad; }
   char *normalized=address_normalize(address);
   if (!normalized || !safe(name->str,512)) { g_free(normalized);g_string_free(name,TRUE);goto bad; }
   out->address=normalized;out->name=g_utf8_normalize(name->str,-1,G_NORMALIZE_DEFAULT_COMPOSE);
   g_string_free(name,TRUE);g_string_free(clean,TRUE);return 0;
 bad:
   g_string_free(clean,TRUE);return -1;
}
int eflmail_address_list_add(Eflmail_Address_List *list,const Eflmail_Mailbox *m,char **error)
{
   if (!list || !m || !safe(m->address,254) || !safe(m->name ? m->name : "",512)) return fail(error,"Invalid mailbox");
   char *address=address_normalize(m->address);if (!address) return fail(error,"Invalid mailbox");
   for (size_t i=0;i<list->count;i++) if (!strcmp(list->rows[i].address,address)) { g_free(address);return 0; }
   if (list->count>=EFLMAIL_RECIPIENT_MAX) { g_free(address);return fail(error,"Too many recipients (maximum 100)"); }
   list->rows[list->count++]=(Eflmail_Mailbox){g_strdup(m->name ? m->name : ""),address};return 0;
}
int eflmail_address_list_parse(const char *text,Eflmail_Address_List *out,char **error)
{
   if (error) *error=NULL;
   if (!text) text="";
   if (!out || !safe(text,EFLMAIL_ADDRESS_FIELD_MAX)) return fail(error,"Invalid recipient text or control character");
   Eflmail_Address_List list={0};char *copy=g_strdup(text),*start=copy;int quote=0,angle=0,comment=0,delimited=0;
   for (char *p=copy;;p++) {
      char c=*p;
      if (!c || (!quote && !comment && !angle && (c==',' || c==';'))) {
         if (quote || angle || comment) goto invalid;
         *p=0;char *part=g_strstrip(start);
         if (!*part) { if (!c && !delimited && !list.count) break;goto invalid; }
         Eflmail_Mailbox m={0};if (mailbox_parse(part,&m)) goto invalid;
         int rc=eflmail_address_list_add(&list,&m,error);mailbox_clear(&m);if (rc) goto failed;
         if (!c) break;
         start=p+1;delimited=1;continue;
      }
      if (c=='\\' && (quote || comment)) { if (!p[1]) goto invalid;p++;continue; }
      if (!quote && c=='(') { if (++comment>8) goto invalid;continue; }
      if (comment) { if (c==')') comment--;continue; }
      if (c=='"') { quote=!quote;continue; }
      if (!quote && c=='<') { if (angle++) goto invalid; }
      if (!quote && c=='>') { if (--angle!=0) goto invalid; }
      if (!quote && !angle && (c==':' || c==')')) goto invalid;
   }
   g_free(copy);*out=list;return 0;
 invalid:
   fail(error,"Invalid or unsupported recipient syntax");
 failed:
   g_free(copy);eflmail_address_list_clear(&list);return -1;
}
void eflmail_recipients_clear(Eflmail_Recipients *r)
{
   if (!r) return;
   mailbox_clear(&r->from);eflmail_address_list_clear(&r->to);eflmail_address_list_clear(&r->cc);eflmail_address_list_clear(&r->bcc);
   for (size_t i=0;i<r->count;i++) g_free(r->envelope[i]);
   memset(r,0,sizeof *r);
}
int eflmail_recipients_parse(const char *from,const char *to,const char *cc,const char *bcc,Eflmail_Recipients *out,char **error)
{
   if (error) *error=NULL;
   if (!out) return fail(error,"Invalid recipient output");
   Eflmail_Recipients r={0};Eflmail_Address_List sender={0};
   if (eflmail_address_list_parse(from,&sender,error)) return -1;
   if (sender.count!=1) { eflmail_address_list_clear(&sender);return fail(error,"Exactly one sender is required"); }
   r.from=sender.rows[0];sender.count=0;
   const char *fields[]={to,cc,bcc};Eflmail_Address_List *lists[]={&r.to,&r.cc,&r.bcc};
   for (unsigned f=0;f<3;f++) {
      Eflmail_Address_List parsed={0};if (eflmail_address_list_parse(fields[f],&parsed,error)) goto failed;
      for (size_t i=0;i<parsed.count;i++) {
         int found=0;for (size_t j=0;j<r.count;j++) if (!strcmp(r.envelope[j],parsed.rows[i].address)) found=1;
         if (found) continue;
         if (r.count==EFLMAIL_RECIPIENT_MAX) { fail(error,"Too many recipients (maximum 100)");eflmail_address_list_clear(&parsed);goto failed; }
         if (eflmail_address_list_add(lists[f],&parsed.rows[i],error)) { eflmail_address_list_clear(&parsed);goto failed; }
         r.envelope[r.count++]=g_strdup(parsed.rows[i].address);
      }
      eflmail_address_list_clear(&parsed);
   }
   if (!r.count) { fail(error,"At least one recipient is required");goto failed; }
   *out=r;return 0;
 failed:
   eflmail_recipients_clear(&r);return -1;
}
char *eflmail_address_list_format(const Eflmail_Address_List *list)
{
   if (!list) return NULL;
   GString *s=g_string_new(NULL);
   for (size_t i=0;i<list->count;i++) {
      const Eflmail_Mailbox *m=&list->rows[i];if (i) g_string_append(s,", ");
      if (m->name && *m->name) {
         g_string_append_c(s,'"');for (const char *p=m->name;*p;p++) { if (*p=='"' || *p=='\\') g_string_append_c(s,'\\');g_string_append_c(s,*p); }
         g_string_append_printf(s,"\" <%s>",m->address);
      } else g_string_append(s,m->address);
   }
   return g_string_free(s,FALSE);
}
char *eflmail_address_list_header(const Eflmail_Address_List *list)
{
   if (!list) return NULL;
   GString *s=g_string_new(NULL);
   for (size_t i=0;i<list->count;i++) {
      const Eflmail_Mailbox *m=&list->rows[i];if (!safe(m->name ? m->name : "",512)) goto bad;
      char *address=m->address ? address_normalize(m->address) : NULL;
      if (!address || strcmp(address,m->address)) { g_free(address);goto bad; }g_free(address);
      if (i) g_string_append(s,",\r\n ");
      const char *p=m->name ? m->name : "";int named=!!*p;
      while (*p) {
         size_t n=strlen(p);if (n>42) n=42;while (n && (((unsigned char)p[n]&0xc0)==0x80)) n--;
         char *b64=g_base64_encode((const guchar *)p,n);g_string_append_printf(s,"=?UTF-8?B?%s?=",b64);g_free(b64);p+=n;
         if (*p) g_string_append(s,"\r\n ");
      }
      if (named) g_string_append(s,"\r\n ");
      g_string_append_printf(s,"<%s>",m->address);
   }
   return g_string_free(s,FALSE);
 bad:
   g_string_free(s,TRUE);return NULL;
}
