#include "threading.h"
#include <glib.h>
#include <string.h>
#include <stdlib.h>
typedef struct { char *ids[EFLMAIL_THREAD_IDS];size_t count,bytes; } Ids;
static void clear(Ids *s)
{ for (size_t i=0;i<s->count;i++) g_free(s->ids[i]);memset(s,0,sizeof *s); }
static int atom(const char *start,const char *end)
{
   if (start==end || *start=='.' || end[-1]=='.') return 0;
   for (const char *p=start;p<end;p++) if (!(g_ascii_isalnum(*p) || strchr(".!#$%&'*+-/=?^_`{|}~",*p)) || (*p=='.' && p+1<end && p[1]=='.')) return 0;
   return 1;
}
static int identifier(const char *s,size_t n)
{
   if (n<5 || n>512 || s[0]!='<' || s[n-1]!='>') return 0;
   const char *at=memchr(s+1,'@',n-2);if (!at || !atom(s+1,at)) return 0;
   if (at[1]=='[' && s[n-2]==']') {
      if (at+3>=s+n-1) return 0;
      for (const char *p=at+2;p<s+n-2;p++) if ((unsigned char)*p<33 || (unsigned char)*p>126 || *p=='[' || *p==']' || *p=='\\') return 0;
      return 1;
   }
   return atom(at+1,s+n-1);
}
static int parse(const char *text,size_t max,Ids *out)
{
   if (!text) text="";
   if (!max || max>EFLMAIL_THREAD_IDS || strnlen(text,EFLMAIL_THREAD_MAX+1)>EFLMAIL_THREAD_MAX) return -1;
   const char *p=text;
   while (*p) {
      while (*p==' ') p++;
      if (!*p) break;
      const char *start=p;while (*p && *p!=' ') p++;
      size_t n=(size_t)(p-start);if (out->count==max || !identifier(start,n)) { clear(out);return -1; }
      out->ids[out->count++]=g_strndup(start,n);out->bytes+=n;
   }
   return 0;
}
static char *join(const Ids *s)
{
   GString *text=g_string_new(NULL);
   for (size_t i=0;i<s->count;i++) { if (i) g_string_append_c(text,' ');g_string_append(text,s->ids[i]); }
   return g_string_free(text,FALSE);
}
char *eflmail_thread_ids_copy(const char *text,size_t max)
{
   Ids s={0};if (parse(text,max,&s)) return NULL;char *result=join(&s);clear(&s);return result;
}
int eflmail_thread_ids_valid(const char *text,size_t max)
{ char *copy=eflmail_thread_ids_copy(text,max);int valid=!!copy;g_free(copy);return valid; }
static void remove_id(Ids *s,size_t index)
{
   s->bytes-=strlen(s->ids[index]);g_free(s->ids[index]);
   memmove(s->ids+index,s->ids+index+1,(s->count-index-1)*sizeof *s->ids);s->count--;
}
int eflmail_thread_reply(const char *parent,const char *references,const char *prior,char **reply,char **chain,unsigned *warnings)
{
   if (!reply || !chain) return -1;
   Ids p={0},r={0};unsigned note=0;
   if (parse(parent,1,&p)) note|=1;
   if (references && *references) { if (parse(references,EFLMAIL_THREAD_IDS,&r)) note|=1; }
   else if (parse(prior,1,&r)) note|=1;
   /* Keep unique opaque ids. Do not equate local/domain spelling or case. */
   for (size_t i=0;i<r.count;i++) for (size_t j=i+1;j<r.count;) {
      if (!strcmp(r.ids[i],r.ids[j])) remove_id(&r,j);else j++;
   }
   if (p.count) {
      for (size_t i=0;i<r.count;) { if (!strcmp(r.ids[i],p.ids[0])) remove_id(&r,i);else i++; }
      size_t n=strlen(p.ids[0]);
      while (r.count && (r.count==EFLMAIL_THREAD_IDS || r.bytes+n+r.count>EFLMAIL_THREAD_MAX)) { remove_id(&r,r.count>1 ? 1 : 0);note|=2; }
      r.ids[r.count++]=g_strdup(p.ids[0]);r.bytes+=n;
   }
   *reply=join(&p);*chain=join(&r);if (warnings) *warnings=note;clear(&p);clear(&r);return 0;
}
