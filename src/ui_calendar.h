#ifndef EFLMAIL_UI_CALENDAR_H
#define EFLMAIL_UI_CALENDAR_H
#include <Elementary.h>
#include "calendar.h"
#include "feed.h"
typedef struct Eflmail_Calendar_Job Eflmail_Calendar_Job;
typedef struct {
   Evas_Object *win, *path, *list, *summary, *start, *end, *description;
   Evas_Object *status, *load, *save, *add, *remove, *url, *refresh;
   Eflmail_Feed *feed;
   int remote_view;
   Eflmail_Calendar model;
   Eflmail_Calendar_Job *job;
   char *loaded_path;
   size_t selected;
   int busy, load_failed;
   void (*closed)(void *);
   void *data;
} Eflmail_Calendar_Ui;
Eflmail_Calendar_Ui *eflmail_calendar_open(Evas_Object *parent, const char *path,
                                         void (*closed)(void *), void *data);
#endif
