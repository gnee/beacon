#include "../smtp.h"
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
static const char *const html =
   "<!DOCTYPE html>\n<html><head><meta charset=\"UTF-8\"></head><body>\n"
   "<p><strong>Bold</strong> <em>it</em> <a href=\"https://example.invalid/\">link</a></p>\n"
   "</body></html>\n";

static void send_one(Eflmail_Account *account, const Eflmail_Smtp_Cbs *cbs,
                     const Eflmail_Submission *message)
{
   char *error = NULL;
   Eflmail_Smtp *smtp = eflmail_smtp_new_message(account, message, cbs, &error);
   assert(smtp && !error);
   completed = accepted = 0;
   Ecore_Timer *timer = ecore_timer_add(4, deadline, NULL);
   assert(!eflmail_smtp_start(smtp, .4, NULL));
   if (!completed) ecore_main_loop_begin();
   ecore_timer_del(timer);
   assert(completed == 1 && accepted);
   eflmail_smtp_free(smtp);
}

int main(int argc, char **argv)
{
   if (argc != 3) return 2;
   ecore_con_init();
   Eflmail_Account account = {.smtp_host = argv[1], .smtp_port = atoi(argv[2]),
      .username = "test", .password = "synthetic"};
   Eflmail_Smtp_Cbs cbs = {.done = done};
   static unsigned char notes[] = {'r','i','c','h'};
   Eflmail_Attachment attachments[] = {
      {.name = "notes.txt", .type = "text/plain", .data = notes, .length = sizeof notes},
   };
   Eflmail_Submission message = {
      .from = "Sender <from@example.invalid>", .to = "to@example.invalid",
      .subject = "Rich alternative", .body = "Bold it link\nSecond line", .html_body = html,
   };
   /* Invalid HTML is rejected before any connection is attempted. */
   char *error = NULL;
   Eflmail_Submission bad = message;
   bad.html_body = "bad\x01 control";
   assert(!eflmail_smtp_new_message(&account, &bad, &cbs, &error) && error && strstr(error, "control"));
   free(error); error = NULL;
   bad.html_body = "\xff";
   assert(!eflmail_smtp_new_message(&account, &bad, &cbs, &error) && error && strstr(error, "UTF-8"));
   free(error); error = NULL;
   send_one(&account, &cbs, &message);
   Eflmail_Submission attached = message;
   attached.attachments = attachments;
   attached.attachment_count = 1;
   send_one(&account, &cbs, &attached);
   /* Without HTML the legacy single-part text/plain format is preserved. */
   Eflmail_Submission legacy = message;
   legacy.html_body = NULL;
   send_one(&account, &cbs, &legacy);
   ecore_con_shutdown();
   return 0;
}
