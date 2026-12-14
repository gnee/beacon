#include "../feed.h"
#include <Ecore.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
static int calls, success;
static void done(void *data, Eflmail_Calendar *c, const char *error)
{
   (void)data; calls++; success = c != NULL;
   if (c) { if (c->count != 1 || !c->read_only || strcmp(c->events[0].summary,"Remote fixture")) success = 0;
      eflmail_calendar_clear(c); free(c); }
   if (error) printf("%s\n",error);
   ecore_main_loop_quit();
}
static Eina_Bool deadline(void *data)
{ (void)data; ecore_main_loop_quit(); return ECORE_CALLBACK_CANCEL; }
int main(int argc, char **argv)
{
   if (argc != 4) return 2;
   ecore_init(); char *error;
   Eflmail_Feed *bad = eflmail_feed_new("file:///tmp/fixture",1,NULL,done,NULL,&error);
   if (bad || !error) return 1;
   free(error);
   Eflmail_Feed *f = eflmail_feed_new(argv[1],0.3,strcmp(argv[2],"-") ? argv[2] : NULL,done,NULL,&error);
   if (!f) { free(error); return 1; }
   Ecore_Timer *timer = ecore_timer_add(3,deadline,NULL); ecore_main_loop_begin(); ecore_timer_del(timer);
   eflmail_feed_free(f); ecore_shutdown();
   return calls == 1 && success == atoi(argv[3]) ? 0 : 1;
}
