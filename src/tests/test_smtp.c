#include "../smtp.h"
#include <Ecore.h>
#include <Ecore_Con.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int outcome = -1, calls;
static void done(void *data, int accepted, const char *text)
{ (void)data; outcome = accepted; calls++; printf("%s\n", text); ecore_main_loop_quit(); }
static Eina_Bool deadline(void *data)
{ (void)data; ecore_main_loop_quit(); return ECORE_CALLBACK_CANCEL; }
int main(int argc, char **argv)
{
   if (argc != 5) return 2;
   ecore_con_init();
   Eflmail_Account a = {.smtp_host = argv[1], .smtp_port = atoi(argv[2]),
      .smtp_tls = strcmp(argv[3], "plain") != 0, .username = "test", .password = "synthetic"};
   Eflmail_Smtp_Cbs cbs = {.done = done};
   char *error;
   Eflmail_Smtp *bad = eflmail_smtp_new(&a, "x\r\n@example.invalid", "to@example.invalid", "test", "x", &cbs, &error);
   if (bad || !error) return 1;
   free(error);
   bad = eflmail_smtp_new(&a, "from@example.invalid", "to@example.invalid", "Injected\r\nBcc: other@example.invalid", "x", &cbs, &error);
   if (bad || !error) return 1;
   free(error);
   bad = eflmail_smtp_new(&a, "from@example.invalid", "to@example.invalid", "Test", "\xff", &cbs, &error);
   if (bad || !error) return 1;
   free(error);
   Eflmail_Smtp *s = eflmail_smtp_new(&a, "from@example.invalid", "to@example.invalid",
      "Fixture café", "Line one\n.dot\nFin é", &cbs, &error);
   if (!s) { free(error); return 1; }
   Ecore_Timer *timer = ecore_timer_add(3, deadline, NULL);
   eflmail_smtp_start(s, 0.3, a.smtp_tls && strcmp(argv[3],"-") ? argv[3] : NULL);
   if (!calls) ecore_main_loop_begin();
   ecore_timer_del(timer);
   int valid = calls == 1 && outcome == atoi(argv[4]);
   eflmail_smtp_free(s); ecore_con_shutdown();
   return valid ? 0 : 1;
}
