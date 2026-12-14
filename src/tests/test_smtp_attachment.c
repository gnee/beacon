#include "../smtp.h"
#include "../attachment.h"
#include <Ecore.h>
#include <Ecore_Con.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int completed, accepted;
static void done(void *data, int ok, const char *text)
{
   (void)data;
   completed++;
   accepted = ok;
   puts(text);
   ecore_main_loop_quit();
}
static Eina_Bool deadline(void *data)
{
   (void)data;
   ecore_main_loop_quit();
   return ECORE_CALLBACK_CANCEL;
}

int main(int argc, char **argv)
{
   if (argc != 3) return 2;
   ecore_con_init();
   Eflmail_Account account = {.smtp_host = argv[1], .smtp_port = atoi(argv[2]),
      .username = "test", .password = "synthetic"};
   Eflmail_Smtp_Cbs cbs = {.done = done};
   static unsigned char first[] = {'a','t','t','a','c','h','m','e','n','t',' ',
      'c','a','f',0xc3,0xa9,'\n','.','d','o','t',0x00,0xff};
   static unsigned char third[256];
   for (unsigned i = 0; i < sizeof third; i++) third[i] = (unsigned char)i;
   Eflmail_Attachment attachments[] = {
      {.name = "café notes.txt", .type = "text/plain", .data = first, .length = sizeof first},
      {.name = "empty.bin", .type = "application/octet-stream", .data = NULL, .length = 0},
      {.name = "100% & \"quoted\" ☕.bin", .type = "application/octet-stream",
         .data = third, .length = sizeof third},
   };
   Eflmail_Submission message = {
      .from = "Sender café <from@example.invalid>",
      .to = "To <to@example.invalid>", .cc = "cc@example.invalid", .bcc = "secret@example.invalid",
      .subject = "Attachment café", .body = "Line one\n.dot\nFin é",
      .in_reply_to = "<parent@fixture.invalid>", .references = "<parent@fixture.invalid>",
      .attachments = attachments, .attachment_count = 3,
   };
   char *error = NULL;
   Eflmail_Attachment invalid = {.name = "../evil.txt", .type = "text/plain", .data = first, .length = 1};
   Eflmail_Submission bad = message;
   bad.attachments = &invalid;
   bad.attachment_count = 1;
   assert(!eflmail_smtp_new_message(&account, &bad, &cbs, &error) && error);
   free(error); error = NULL;
   Eflmail_Attachment many[11];
   memset(many, 0, sizeof many);
   for (unsigned i = 0; i < 11; i++) { many[i].name = "same.txt"; many[i].type = "text/plain"; }
   bad = message;
   bad.attachments = many;
   bad.attachment_count = 11;
   assert(!eflmail_smtp_new_message(&account, &bad, &cbs, &error) && error);
   free(error); error = NULL;
   Eflmail_Smtp *smtp = eflmail_smtp_new_message(&account, &message, &cbs, &error);
   assert(smtp && !error);
   first[0] = 'X';
   third[0] = 0xff;
   Ecore_Timer *timer = ecore_timer_add(4, deadline, NULL);
   assert(!eflmail_smtp_start(smtp, .4, NULL));
   if (!completed) ecore_main_loop_begin();
   ecore_timer_del(timer);
   assert(completed == 1 && accepted);
   eflmail_smtp_free(smtp);
   ecore_con_shutdown();
   return 0;
}
