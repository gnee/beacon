#ifndef EFLMAIL_FEED_H
#define EFLMAIL_FEED_H
#include "calendar.h"
typedef struct Eflmail_Feed Eflmail_Feed;
/* Starts a cancellable worker; the UI loop never performs network or ICS parsing.
 * On success the callback owns calendar (clear it, then free it).
 * On failure calendar is NULL; error is borrowed for the callback duration.
 * HTTP/HTTPS only, verified TLS; redirects restricted to HTTPS, max three. */
Eflmail_Feed *eflmail_feed_new(const char *url, double timeout, const char *ca_file,
   void (*done)(void *data, Eflmail_Calendar *calendar, const char *error),
   void *data, char **error);
void eflmail_feed_free(Eflmail_Feed *feed);
#endif
