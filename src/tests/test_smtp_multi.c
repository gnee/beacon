#include "../smtp.h"
#include <Ecore.h>
#include <Ecore_Con.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int completed,accepted;
static void done(void *data,int ok,const char *text)
{ (void)data;completed++;accepted=ok;puts(text);ecore_main_loop_quit(); }
static Eina_Bool deadline(void *d) { (void)d;ecore_main_loop_quit();return 0; }
int main(int argc,char **argv)
{
 if (argc!=3) return 2;
 ecore_con_init();Eflmail_Account a={.smtp_host="127.0.0.1",.smtp_port=atoi(argv[1]),.username="test",.password="synthetic"};
 Eflmail_Smtp_Cbs cb={.done=done};char *error=NULL;const char *mode=argv[2];
 char to[]="\"Doe, Jane\" <to@EXAMPLE.invalid>, second@example.invalid";
 char bcc[]="cc@example.invalid, secret@example.invalid";char body[]="Synthetic only\n.dot";
 Eflmail_Submission m={.from="Sender café <from@example.invalid>",.to=!strcmp(mode,"bcc-only") ? "" : to,
  .cc=!strcmp(mode,"bcc-only") ? "" : "second@example.invalid, cc@example.invalid",
  .bcc=!strcmp(mode,"bcc-only") ? "secret@example.invalid, secret@EXAMPLE.invalid" : bcc,.subject="Multi café",.body=body,.in_reply_to="<parent@fixture.invalid>",.references="<root@fixture.invalid> <parent@fixture.invalid>"};
 Eflmail_Submission bad=m;bad.bcc="secret@example.invalid\r\nBcc: injected@example.invalid";
 assert(!eflmail_smtp_new_message(&a,&bad,&cb,&error) && error);free(error);error=NULL;
 Eflmail_Smtp *s=eflmail_smtp_new_message(&a,&m,&cb,&error);assert(s && !error);
 to[0]='X';bcc[0]='X';body[0]='X'; /* constructor snapshots every input */
 Ecore_Timer *timer=ecore_timer_add(4,deadline,NULL);assert(!eflmail_smtp_start(s,.4,NULL));if (!completed) ecore_main_loop_begin();
 ecore_timer_del(timer);assert(completed==1 && accepted==(!strcmp(mode,"success") || !strcmp(mode,"bcc-only")));
 eflmail_smtp_free(s);ecore_con_shutdown();return 0;
}
