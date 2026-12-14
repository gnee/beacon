#include "../smtp.h"
#include <Ecore.h>
#include <Ecore_Con.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static Eflmail_Smtp *smtp;
static int completed, accepted, detach;
static void done(void *data, int ok, const char *text)
{
   (void)data; completed++; accepted = ok; puts(text); ecore_main_loop_quit();
}
static Eina_Bool deadline(void *data)
{ (void)data; fputs("Fixture deadline\n", stderr); abort(); return ECORE_CALLBACK_CANCEL; }
static Eina_Bool control(void *data, Ecore_Fd_Handler *handler)
{
   (void)data;
   char byte;
   assert(read(ecore_main_fd_handler_fd_get(handler), &byte, 1) == 1 && byte == 'C');
   if (detach) { eflmail_smtp_free(smtp); smtp = NULL; ecore_main_loop_quit(); }
   else eflmail_smtp_cancel(smtp);
   return ECORE_CALLBACK_RENEW;
}
int main(int argc, char **argv)
{
   if (argc != 7) return 2;
   ecore_con_init();
   Eflmail_Account account = {.smtp_host=argv[1], .smtp_port=atoi(argv[2]), .smtp_tls=1,
      .username="sender@example.invalid", .password="must-never-use-this-password"};
   Eflmail_Submission message = {.from="Sender café <sender@example.invalid>",
      .to="To <to@example.invalid>, cc@example.invalid", .cc="cc@example.invalid",
      .bcc="hidden@example.invalid", .subject="OAuth café", .body="Synthetic only\n.dot",
      .in_reply_to="<parent@fixture.invalid>", .references="<root@fixture.invalid> <parent@fixture.invalid>"};
   Eflmail_Smtp_Cbs cb = {.done=done};
   char *error = NULL;
   const char *invalid[] = {NULL, "", "bad\001token", "bad\r\nAUTH PLAIN", "bad token", "bad\177token"};
   for (size_t i = 0; i < sizeof invalid / sizeof *invalid; i++) {
      assert(!eflmail_smtp_new_oauth_message(&account,invalid[i],&message,&cb,&error) && error);
      free(error); error=NULL;
   }
   char oversized[16386]; memset(oversized, 'x', sizeof oversized - 1); oversized[sizeof oversized - 1]=0;
   assert(!eflmail_smtp_new_oauth_message(&account,oversized,&message,&cb,&error) && error); free(error);error=NULL;
   account.smtp_tls=0;
   assert(!eflmail_smtp_new_oauth_message(&account,"synthetic-token",&message,&cb,&error) && error); free(error);error=NULL;
   account.smtp_tls=1;
   Eflmail_Submission wrong=message; wrong.from="other@example.invalid";
   assert(!eflmail_smtp_new_oauth_message(&account,"synthetic-token",&wrong,&cb,&error) && error); free(error);error=NULL;
   account.username="bad\001user";
   assert(!eflmail_smtp_new_oauth_message(&account,"synthetic-token",&message,&cb,&error) && error); free(error);error=NULL;
   account.username="sender@example.invalid";
   char token[]="synthetic-token";
   smtp=eflmail_smtp_new_oauth_message(&account,token,&message,&cb,&error); assert(smtp && !error);
   token[0]='X'; /* transport owns its snapshot */
   assert(eflmail_smtp_outcome(smtp)==EFLMAIL_SMTP_NOT_STARTED);
   if (!strcmp(argv[6],"before-start")) {
      eflmail_smtp_cancel(smtp);eflmail_smtp_cancel(smtp);
      assert(completed==1 && !accepted && eflmail_smtp_outcome(smtp)==EFLMAIL_SMTP_REJECTED);
      assert(eflmail_smtp_start(smtp,.3,argv[3])==-1);
   } else {
      detach=!strcmp(argv[6],"detach");
      Ecore_Fd_Handler *handler=ecore_main_fd_handler_add(atoi(argv[5]),ECORE_FD_READ,control,NULL,NULL,NULL);
      Ecore_Timer *timer=ecore_timer_add(5,deadline,NULL);
      assert(!eflmail_smtp_start(smtp,.7,strcmp(argv[3],"-") ? argv[3] : NULL));
      if (!completed) ecore_main_loop_begin();
      ecore_timer_del(timer);ecore_main_fd_handler_del(handler);
      if (detach) assert(!completed && !smtp);
      else {
         assert(completed==1 && eflmail_smtp_outcome(smtp)==(Eflmail_Smtp_Outcome)atoi(argv[4]));
         assert(accepted==(atoi(argv[4])==EFLMAIL_SMTP_ACCEPTED));
         eflmail_smtp_cancel(smtp);assert(completed==1);
         assert(eflmail_smtp_start(smtp,.3,argv[3])==-1); /* never replay */
      }
   }
   eflmail_smtp_free(smtp); ecore_con_shutdown(); return 0;
}
