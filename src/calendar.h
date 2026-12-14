#ifndef EFLMAIL_CALENDAR_H
#define EFLMAIL_CALENDAR_H
#include <stddef.h>
#define EFLMAIL_CALENDAR_LIMIT (1024 * 1024)
#define EFLMAIL_EVENT_LIMIT 512
typedef struct {
   char *uid, *summary, *start, *end, *description;
   int unsupported;
} Eflmail_Event;
typedef struct {
   Eflmail_Event events[EFLMAIL_EVENT_LIMIT];
   size_t count;
   int read_only;
} Eflmail_Calendar;
/* Outputs start empty; on failure remain safely freeable. Errors caller-owned.
 * UTC, floating time and all-day dates supported. Recurrence, named timezones,
 * unknown properties/components remain visible but make the model read-only. */
int eflmail_calendar_parse(const char *text, size_t length, Eflmail_Calendar *cal, char **error);
void eflmail_calendar_clear(Eflmail_Calendar *cal);
char *eflmail_calendar_serialize(const Eflmail_Calendar *cal, char **error);
int eflmail_calendar_edit(Eflmail_Calendar *cal, size_t index, const char *summary,
   const char *start, const char *end, const char *description, char **error);
int eflmail_calendar_remove(Eflmail_Calendar *cal, size_t index, char **error);
int eflmail_calendar_load(const char *path, Eflmail_Calendar *cal, char **error);
int eflmail_calendar_save(const char *path, const Eflmail_Calendar *cal, char **error);
#endif
