#include "../threading.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(void)
{
 assert(eflmail_thread_ids_valid(NULL,1));assert(eflmail_thread_ids_valid("<abc+tag=xyz@mail.example.invalid>",1));
 assert(eflmail_thread_ids_valid("<id@[127.0.0.1]>",1));
 const char *bad[]={"id@example.invalid","<@host>","<x@>","<x@a@b>","<a..b@host>","<x@host>\r\nBcc: other@example.invalid","<x@host>\t<y@host>","<x@host> junk","<x@host> <y@host>","<é@host>","<x@[bad\\x]>"};
 for (size_t i=0;i<sizeof bad/sizeof bad[0];i++) assert(!eflmail_thread_ids_valid(bad[i],1));
 char *a=NULL,*b=NULL;unsigned flags=0;
 assert(!eflmail_thread_reply("<parent@host>","<root@host> <middle@host>",NULL,&a,&b,&flags));
 assert(!flags && !strcmp(a,"<parent@host>") && !strcmp(b,"<root@host> <middle@host> <parent@host>"));free(a);free(b);
 assert(!eflmail_thread_reply("<parent@host>",NULL,"<older@host>",&a,&b,&flags));assert(!strcmp(b,"<older@host> <parent@host>"));free(a);free(b);
 assert(!eflmail_thread_reply(NULL,NULL,NULL,&a,&b,&flags));assert(!*a && !*b && !flags);free(a);free(b);
 assert(!eflmail_thread_reply("<parent@host>","bad\r\nBcc: bad",NULL,&a,&b,&flags));assert((flags&1) && !strcmp(b,"<parent@host>"));free(a);free(b);
 assert(!eflmail_thread_reply("<id@host>","<root@host> <id@host> <root@host>",NULL,&a,&b,&flags));assert(!strcmp(b,"<root@host> <id@host>"));free(a);free(b);
 char many[EFLMAIL_THREAD_MAX+1]="";for(int i=0;i<100;i++){char one[128];snprintf(one,sizeof one,"%s<x%d@host>",i ? " " : "",i);strcat(many,one);}
 assert(!eflmail_thread_reply("<new@host>",many,NULL,&a,&b,&flags));assert(flags&2);assert(strstr(b,"<x0@host>")==b && strstr(b,"<new@host>"));assert(eflmail_thread_ids_valid(b,100));free(a);free(b);
 puts("thread parent/reference validation and bounds passed");return 0;
}
