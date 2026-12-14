#include "../reply_work.h"
#include <Ecore.h>
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static pthread_t owner;static int calls;
static void done(void *data,const Eflmail_Draft *d,unsigned warnings,const char *error)
{
 (void)data;(void)warnings;assert(pthread_equal(owner,pthread_self()) && !error);assert(!strcmp(d->from,"me@example.invalid") && !strcmp(d->to,"sender@example.invalid"));calls++;
}
static void drain(void)
{
 double end=ecore_time_get()+5;while(eflmail_reply_work_active() && ecore_time_get()<end) ecore_main_loop_iterate_may_block(EINA_FALSE);assert(!eflmail_reply_work_active());
}
int main(void)
{
 ecore_init();owner=pthread_self();const char raw[]="From: sender@example.invalid\r\nMessage-ID: <source@host>\r\n\r\nReply worker snapshot";char *error=NULL;Eflmail_Content *c=eflmail_message_parse(raw,sizeof raw-1,&error);assert(c && !error);
 char from[]="me@example.invalid";assert(eflmail_reply_work_start(c,from,EFLMAIL_REPLY,done,NULL));from[0]='X';drain();assert(calls==1);
 Eflmail_Reply_Work *j=eflmail_reply_work_start(c,"me@example.invalid",EFLMAIL_REPLY,done,NULL);assert(j);eflmail_content_unref(c);eflmail_reply_work_cancel(j);drain();assert(calls==1);
 ecore_shutdown();puts("reply worker main-loop completion, snapshot, cancellation and content lifetime passed");return 0;
}
