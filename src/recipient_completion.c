#include "recipient_completion.h"
#include <glib.h>
#include <stdlib.h>
#include <string.h>
static int fail(char **error,const char *message)
{ if (error) *error=g_strdup(message);return -1; }
static int scan(const char *text,size_t cursor,size_t *start,size_t *end,size_t *parts)
{
   if (!text) return -1;
   size_t n=strnlen(text,EFLMAIL_ADDRESS_FIELD_MAX+1);
   if (n>EFLMAIL_ADDRESS_FIELD_MAX || cursor>n || !g_utf8_validate(text,(gssize)n,NULL) ||
       (cursor<n && ((unsigned char)text[cursor]&0xc0)==0x80)) return -1;
   int quote=0,comment=0,angle=0;size_t left=0,right=n,count=1;
   for (size_t i=0;i<n;i++) {
      unsigned char c=(unsigned char)text[i];if (c<32 || c==127) return -1;
      if (c=='\\' && (quote || comment)) { if (i+1<n) i++;continue; }
      if (!quote && c=='(') { if (++comment>8) return -1;continue; }
      if (comment) { if (c==')') comment--;continue; }
      if (c=='"') { quote=!quote;continue; }
      if (quote) continue;
      if (c=='<') { if (angle++) return -1;continue; }
      if (c=='>') { if (!angle) return -1;angle=0;continue; }
      if (!angle && (c==',' || c==';')) {
         count++;
         if (i<cursor) left=i+1;
         else if (right==n) right=i;
      }
   }
   while (left<right && text[left]==' ') left++;
   while (right>left && text[right-1]==' ') right--;
   if (cursor<left) cursor=left;
   *start=left;*end=right;if (parts) *parts=count;return 0;
}
int eflmail_completion_context(const char *text,size_t cursor,Eflmail_Completion_Context *out)
{
   if (!out) return -1;
   Eflmail_Completion_Context context={0};
   if (scan(text,cursor,&context.start,&context.end,NULL)) return -1;
   size_t finish=cursor<context.start ? context.start : cursor;
   if (finish>context.end) finish=context.end;
   char *raw=g_strndup(text+context.start,finish-context.start),*address=NULL;
   int quote=0,comment=0;
   for (char *p=raw;*p;p++) {
      if (*p=='\\' && (quote || comment) && p[1]) { p++;continue; }
      if (*p=='"' && !comment) quote=!quote;
      else if (!quote && *p=='(') comment++;
      else if (!quote && comment && *p==')') comment--;
      else if (!quote && !comment && *p=='<') address=p;
   }
   const char *query=address ? address+1 : raw;
   GString *clean=g_string_new(NULL);
   for (const char *p=query;*p;p++) {
      if (*p=='\\' && p[1]) { g_string_append_c(clean,*++p);continue; }
      if (*p!='"' && (!address || *p!='>')) g_string_append_c(clean,*p);
   }
   context.query=g_strstrip(g_string_free(clean,FALSE));g_free(raw);
   if (strlen(context.query)>4096) { g_free(context.query);return -1; }
   *out=context;return 0;
}
void eflmail_completion_context_clear(Eflmail_Completion_Context *context)
{ if (context) { g_free(context->query);memset(context,0,sizeof *context); } }
void eflmail_contact_mailbox_clear(Eflmail_Mailbox *m)
{ if (m) { g_free(m->name);g_free(m->address);memset(m,0,sizeof *m); } }
int eflmail_contact_mailbox(const char *name,const char *email,Eflmail_Mailbox *out,char **error)
{
   if (error) *error=NULL;
   if (!email || !out) return fail(error,"Enter one email address.");
   size_t start,end,parts;
   if (scan(email,strlen(email),&start,&end,&parts) || parts!=1)
      return fail(error,"Enter one bare email address, without a list.");
   Eflmail_Address_List parsed={0},single={0};
   if (eflmail_address_list_parse(email,&parsed,error)) return -1;
   if (parsed.count!=1 || *parsed.rows[0].name) {
      eflmail_address_list_clear(&parsed);return fail(error,"Enter one bare email address, without a display name.");
   }
   Eflmail_Mailbox mailbox={.name=(char *)(name ? name : ""),.address=parsed.rows[0].address};
   int rc=eflmail_address_list_add(&single,&mailbox,error);eflmail_address_list_clear(&parsed);
   if (rc) return -1;
   *out=single.rows[0];memset(&single.rows[0],0,sizeof single.rows[0]);single.count=0;return 0;
}
int eflmail_completion_apply(const char *text,size_t position,const char *name,const char *email,
   char **out,size_t *cursor,char **error)
{
   if (error) *error=NULL;
   if (!out || !cursor) return fail(error,"Invalid completion output.");
   Eflmail_Completion_Context context={0};Eflmail_Mailbox mailbox={0};
   if (eflmail_completion_context(text,position,&context)) return fail(error,"Finish or correct the recipient fragment first.");
   if (eflmail_contact_mailbox(name,email,&mailbox,error)) { eflmail_completion_context_clear(&context);return -1; }
   Eflmail_Address_List single={0};single.rows[0]=mailbox;single.count=1;
   char *replacement=eflmail_address_list_format(&single);
   char *candidate=g_strdup_printf("%.*s%s%s",(int)context.start,text,replacement,text+context.end);
   size_t next=context.start+strlen(replacement);Eflmail_Address_List checked={0};
   int rc=eflmail_address_list_parse(candidate,&checked,error);
   if (!rc) {
      size_t start,end,parts;
      if (!scan(candidate,next,&start,&end,&parts) && checked.count<parts) {
         g_free(candidate);candidate=eflmail_address_list_format(&checked);next=strlen(candidate);
      }
      *out=candidate;*cursor=next;
   } else g_free(candidate);
   eflmail_address_list_clear(&checked);g_free(replacement);eflmail_address_list_clear(&single);
   eflmail_completion_context_clear(&context);return rc;
}
int eflmail_contact_book_id(const char *account,int shared,char out[33])
{
   if (!out || (!shared && (!account || strnlen(account,33)!=32 || strspn(account,"0123456789abcdef")!=32))) return -1;
   char *key=g_strdup_printf("eflmail:contacts:v1:%s:%s",shared ? "shared" : "account",shared ? "" : account);
   char *digest=g_compute_checksum_for_string(G_CHECKSUM_SHA256,key,-1);
   memcpy(out,digest,32);out[32]=0;g_free(digest);g_free(key);return 0;
}
