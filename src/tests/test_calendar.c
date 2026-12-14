#include "../calendar.h"
#include <Eina.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static int failures;
#define CHECK(x) do { if (!(x)) { failures++; fprintf(stderr,"Calendar failure %d: %s\n",__LINE__,#x); } } while (0)
int main(void)
{
   eina_init(); Eflmail_Calendar c = {0}, d = {0}; char *error = NULL;
   CHECK(!eflmail_calendar_edit(&c,0,"Café, test; \\", "20280229T100000Z","20280229T110000Z","One\nTwo",&error));
   char *text = eflmail_calendar_serialize(&c,&error); CHECK(text && !error);
   CHECK(!eflmail_calendar_parse(text,strlen(text),&d,&error));
   CHECK(d.count == 1 && !strcmp(d.events[0].summary,c.events[0].summary) && !strcmp(d.events[0].description,"One\nTwo"));
   free(text); eflmail_calendar_clear(&d);
   CHECK(eflmail_calendar_edit(&c,0,"Invalid","20260229","20260301","",&error)<0); free(error);
   CHECK(!eflmail_calendar_edit(&c,1,"All day","20261212","20261213","",&error));
   char path[] = "/tmp/eflmail-ics-XXXXXX"; int fd = mkstemp(path); close(fd);
   CHECK(!eflmail_calendar_save(path,&c,&error)); CHECK(!eflmail_calendar_load(path,&d,&error)); CHECK(d.count == 2);
   unlink(path); eflmail_calendar_clear(&d);
   CHECK(!eflmail_calendar_remove(&c,0,&error) && c.count == 1);
   eflmail_calendar_clear(&c);
   const char *valid = "BEGIN:VCALENDAR\r\nVERSION:2.0\r\nBEGIN:VEVENT\r\nUID:fixture\r\nDTSTART:20261212T100000Z\r\nSUMMARY:Folded\r\n  text\r\nRRULE:FREQ=DAILY\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n";
   CHECK(!eflmail_calendar_parse(valid,strlen(valid),&c,&error));
   CHECK(c.read_only && c.events[0].unsupported && !strcmp(c.events[0].summary,"Folded text"));
   text = eflmail_calendar_serialize(&c,&error); CHECK(!text && error); free(error); eflmail_calendar_clear(&c);
   const char *bad[] = {"garbage", "BEGIN:VCALENDAR\nEND:VCALENDAR\n", "BEGIN:VCALENDAR\nVERSION:2.0\nBEGIN:VEVENT\nEND:VEVENT\nEND:VCALENDAR", "BEGIN:VCALENDAR\nVERSION:2.0\nBEGIN:VEVENT\nUID:a\nDTSTART:20261312\nEND:VEVENT\nEND:VCALENDAR"};
   for (size_t i=0;i<sizeof bad/sizeof bad[0];i++) { CHECK(eflmail_calendar_parse(bad[i],strlen(bad[i]),&c,&error)<0); free(error); eflmail_calendar_clear(&c); }
   eina_shutdown(); return failures ? 1 : 0;
}
