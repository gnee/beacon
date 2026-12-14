#define _GNU_SOURCE
#include "calendar.h"
#include <Eina.h>
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static int error_set(char **error, const char *text)
{ if (error) *error = strdup(text); return -1; }
static void event_clear(Eflmail_Event *e)
{
   free(e->uid); free(e->summary); free(e->start); free(e->end); free(e->description);
   memset(e, 0, sizeof *e);
}
void eflmail_calendar_clear(Eflmail_Calendar *cal)
{
   for (size_t i = 0; i < cal->count; i++) event_clear(&cal->events[i]);
   memset(cal, 0, sizeof *cal);
}
static int number(const char *s, int n)
{ int v = 0; while (n--) { if (!isdigit((unsigned char)*s)) return -1; v = v*10 + *s++-'0'; } return v; }
static int date_valid(const char *s)
{
   size_t n = strlen(s);
   if (n != 8 && n != 15 && n != 16) return 0;
   int y = number(s,4), m = number(s+4,2), d = number(s+6,2);
   int days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
   if (y < 1 || m < 1 || m > 12) return 0;
   if (y%4 == 0 && (y%100 || y%400 == 0)) days[1]++;
   if (d < 1 || d > days[m-1]) return 0;
   if (n == 8) return 1;
   return s[8] == 'T' && (n != 16 || s[15] == 'Z') &&
      number(s+9,2) >= 0 && number(s+9,2) < 24 &&
      number(s+11,2) >= 0 && number(s+11,2) < 60 &&
      number(s+13,2) >= 0 && number(s+13,2) < 60;
}
static int range_valid(const char *start, const char *end, int allow_equal)
{
   return start && end && date_valid(start) && date_valid(end) && strlen(start) == strlen(end) &&
      (strcmp(start,end) < 0 || (allow_equal && !strcmp(start,end)));
}
static char *unescape(const char *value)
{
   char *out = malloc(strlen(value)+1), *p = out;
   if (!out) return NULL;
   for (; *value; value++) {
      if (*value == '\\') {
         value++;
         if (!*value || !strchr("nN\\,;", *value)) { free(out); return NULL; }
         *p++ = *value == 'n' || *value == 'N' ? '\n' : *value;
      } else *p++ = *value;
   }
   *p = 0; return out;
}
static int property(char **field, const char *value)
{ if (*field) return -1; *field = unescape(value); return *field ? 0 : -1; }
int eflmail_calendar_parse(const char *text, size_t length, Eflmail_Calendar *cal, char **error)
{
   memset(cal, 0, sizeof *cal); *error = NULL;
   if (!text || length > EFLMAIL_CALENDAR_LIMIT || memchr(text, 0, length))
      return error_set(error, "Invalid or oversized calendar");
   Eina_Strbuf *unfolded = eina_strbuf_new();
   if (!unfolded) return error_set(error, "Out of memory");
   for (size_t i = 0; i < length; i++) {
      if (text[i] == '\r') {
         if (i+1 >= length || text[i+1] != '\n') { eina_strbuf_free(unfolded); return error_set(error, "Invalid calendar line ending"); }
         i++;
         if (i+1 < length && (text[i+1] == ' ' || text[i+1] == '\t')) { i++; continue; }
         eina_strbuf_append_char(unfolded, '\n');
      } else if (text[i] == '\n' && i+1 < length && (text[i+1] == ' ' || text[i+1] == '\t')) i++;
      else eina_strbuf_append_char(unfolded, text[i]);
   }
   char *copy = strdup(eina_strbuf_string_get(unfolded)), *save, *line;
   eina_strbuf_free(unfolded);
   if (!copy) return error_set(error, "Out of memory");
   int opened = 0, ended = 0, version = 0, skip = 0;
   Eflmail_Event *event = NULL;
   const char *failure = "Malformed calendar";
   for (line = strtok_r(copy, "\n", &save); line; line = strtok_r(NULL, "\n", &save)) {
      if (strlen(line) > 8192) { failure = "Calendar line exceeds limit"; goto bad; }
      if (ended) goto bad;
      if (!strcasecmp(line, "BEGIN:VCALENDAR")) { if (opened) goto bad; opened = 1; continue; }
      if (!opened) goto bad;
      if (skip) { if (!strncasecmp(line,"BEGIN:",6)) skip++; if (!strncasecmp(line,"END:",4)) skip--; continue; }
      if (!strcasecmp(line,"END:VCALENDAR")) { if (event || !version) goto bad; ended = 1; continue; }
      if (!strcasecmp(line,"BEGIN:VEVENT")) {
         if (event || cal->count >= EFLMAIL_EVENT_LIMIT) goto bad;
         event = &cal->events[cal->count++]; continue;
      }
      if (!strcasecmp(line,"END:VEVENT")) {
         if (!event || !event->uid || !*event->uid || !event->start) goto bad;
         if (!event->end) {
            event->end = strdup(event->start);
            if (event->end && strlen(event->start) == 8 && date_valid(event->start)) {
               struct tm tm = {.tm_year = number(event->start,4)-1900,
                  .tm_mon = number(event->start+4,2)-1, .tm_mday = number(event->start+6,2)+1};
               time_t next = timegm(&tm); gmtime_r(&next,&tm);
               char day[16]; strftime(day,sizeof day,"%Y%m%d",&tm);
               free(event->end); event->end = strdup(day);
            }
         }
         if (!event->summary) event->summary = strdup("(untitled)");
         if (!event->description) event->description = strdup("");
         if (!event->summary || !event->description || !range_valid(event->start, event->end, 1)) goto bad;
         for (size_t i = 0; i+1 < cal->count; i++) if (!strcmp(cal->events[i].uid, event->uid)) goto bad;
         event = NULL; continue;
      }
      if (!strncasecmp(line,"BEGIN:",6)) { cal->read_only = 1; if (event) event->unsupported = 1; skip = 1; continue; }
      if (!strncasecmp(line,"END:",4)) goto bad;
      char *colon = strchr(line, ':');
      if (!colon) goto bad;
      *colon++ = 0;
      char *params = strchr(line,';'); if (params) *params++ = 0;
      if (!event) {
         if (!strcasecmp(line,"VERSION")) { if (version || strcmp(colon,"2.0")) goto bad; version = 1; }
         else if (strcasecmp(line,"PRODID") && strcasecmp(line,"CALSCALE")) cal->read_only = 1;
         continue;
      }
      if (params && !((!strcasecmp(line,"DTSTART") || !strcasecmp(line,"DTEND")) && !strcasecmp(params,"VALUE=DATE"))) {
         cal->read_only = event->unsupported = 1;
      }
      int result = 0;
      if (!strcasecmp(line,"UID")) result = property(&event->uid, colon);
      else if (!strcasecmp(line,"SUMMARY")) result = property(&event->summary, colon);
      else if (!strcasecmp(line,"DESCRIPTION")) result = property(&event->description, colon);
      else if (!strcasecmp(line,"DTSTART")) result = property(&event->start, colon);
      else if (!strcasecmp(line,"DTEND")) result = property(&event->end, colon);
      else if (strcasecmp(line,"DTSTAMP") && strcasecmp(line,"CREATED") && strcasecmp(line,"LAST-MODIFIED"))
         cal->read_only = event->unsupported = 1;
      if (result) goto bad;
   }
   if (!ended || event || skip) goto bad;
   free(copy); return 0;
bad:
   free(copy); eflmail_calendar_clear(cal); return error_set(error, failure);
}
static void append_line(Eina_Strbuf *out, const char *key, const char *value)
{
   Eina_Strbuf *line = eina_strbuf_new();
   eina_strbuf_append(line,key); eina_strbuf_append_char(line,':');
   for (const char *p = value; *p; p++) {
      if (*p == '\r') continue;
      if (*p == '\n') eina_strbuf_append(line,"\\n");
      else { if (strchr("\\,;",*p)) eina_strbuf_append_char(line,'\\'); eina_strbuf_append_char(line,*p); }
   }
   const char *text = eina_strbuf_string_get(line); size_t length = strlen(text), offset = 0;
   while (offset < length) {
      size_t take = length-offset > 74 ? 74 : length-offset;
      while (take && ((unsigned char)text[offset+take] & 0xc0) == 0x80) take--;
      if (!take) take = length-offset > 74 ? 74 : length-offset;
      if (offset) eina_strbuf_append_char(out,' ');
      eina_strbuf_append_length(out,text+offset,take); eina_strbuf_append(out,"\r\n"); offset += take;
   }
   eina_strbuf_free(line);
}
char *eflmail_calendar_serialize(const Eflmail_Calendar *cal, char **error)
{
   *error = NULL;
   if (cal->read_only) { error_set(error,"Unsupported recurrence, timezone or properties: calendar is read-only"); return NULL; }
   Eina_Strbuf *out = eina_strbuf_new(); if (!out) return NULL;
   eina_strbuf_append(out,"BEGIN:VCALENDAR\r\nVERSION:2.0\r\nPRODID:-//eflmail//EN\r\n");
   for (size_t i = 0; i < cal->count; i++) {
      const Eflmail_Event *e = &cal->events[i];
      if (!e->uid || !e->summary || !e->description || !range_valid(e->start,e->end,1) || e->unsupported) {
         eina_strbuf_free(out); error_set(error,"Invalid calendar event"); return NULL;
      }
      eina_strbuf_append(out,"BEGIN:VEVENT\r\n"); append_line(out,"UID",e->uid);
      time_t now = time(NULL); struct tm tm; char stamp[32];
      gmtime_r(&now,&tm); strftime(stamp,sizeof stamp,"%Y%m%dT%H%M%SZ",&tm);
      append_line(out,"DTSTAMP",stamp);
      append_line(out,strlen(e->start)==8 ? "DTSTART;VALUE=DATE" : "DTSTART",e->start);
      if (strcmp(e->start,e->end)) append_line(out,strlen(e->end)==8 ? "DTEND;VALUE=DATE" : "DTEND",e->end);
      append_line(out,"SUMMARY",e->summary); append_line(out,"DESCRIPTION",e->description);
      eina_strbuf_append(out,"END:VEVENT\r\n");
   }
   eina_strbuf_append(out,"END:VCALENDAR\r\n");
   char *result = eina_strbuf_length_get(out) <= EFLMAIL_CALENDAR_LIMIT ? strdup(eina_strbuf_string_get(out)) : NULL;
   eina_strbuf_free(out); if (!result) error_set(error,"Calendar exceeds size limit"); return result;
}
int eflmail_calendar_edit(Eflmail_Calendar *cal, size_t index, const char *summary,
   const char *start, const char *end, const char *description, char **error)
{
   *error = NULL;
   if (cal->read_only) return error_set(error,"Unsupported calendar features: editing disabled");
   if (index > cal->count || index >= EFLMAIL_EVENT_LIMIT || !summary || !*summary ||
       !description || strlen(summary)>1024 || strlen(description)>4096 || !range_valid(start,end,0))
      return error_set(error,"Invalid event: use matching ICS dates/times and an end after the start");
   Eflmail_Event item = {.summary = strdup(summary), .start = strdup(start), .end = strdup(end), .description = strdup(description)};
   if (index == cal->count) {
      struct timespec ts; clock_gettime(CLOCK_REALTIME,&ts);
      asprintf(&item.uid,"%ld.%ld.%ld@eflmail.local",ts.tv_sec,ts.tv_nsec,(long)getpid());
   } else item.uid = strdup(cal->events[index].uid);
   if (!item.uid || !item.summary || !item.start || !item.end || !item.description) { event_clear(&item); return error_set(error,"Out of memory"); }
   if (index < cal->count) event_clear(&cal->events[index]); else cal->count++;
   cal->events[index] = item; return 0;
}
int eflmail_calendar_remove(Eflmail_Calendar *cal, size_t index, char **error)
{
   *error = NULL;
   if (cal->read_only || index >= cal->count) return error_set(error,"Event cannot be deleted");
   event_clear(&cal->events[index]);
   memmove(&cal->events[index],&cal->events[index+1],(cal->count-index-1)*sizeof cal->events[0]);
   memset(&cal->events[--cal->count],0,sizeof cal->events[0]); return 0;
}
int eflmail_calendar_load(const char *path, Eflmail_Calendar *cal, char **error)
{
   memset(cal,0,sizeof *cal); *error = NULL;
   FILE *file = fopen(path,"rb");
   if (!file) return errno == ENOENT ? 0 : error_set(error,"Could not open calendar file");
   char *data = malloc(EFLMAIL_CALENDAR_LIMIT+1);
   if (!data) { fclose(file); return error_set(error,"Out of memory"); }
   size_t n = fread(data,1,EFLMAIL_CALENDAR_LIMIT+1,file);
   int failed = ferror(file); fclose(file);
   int result = failed ? error_set(error,"Could not read calendar file") : eflmail_calendar_parse(data,n,cal,error);
   free(data); return result;
}
int eflmail_calendar_save(const char *path, const Eflmail_Calendar *cal, char **error)
{
   char *text = eflmail_calendar_serialize(cal,error), *tmp = NULL;
   if (!text) return -1;
   if (asprintf(&tmp,"%s.XXXXXX",path)<0) { free(text); return error_set(error,"Out of memory"); }
   int fd = mkstemp(tmp), ok = 0;
   if (fd >= 0) {
      FILE *file = fdopen(fd,"wb");
      if (file) {
         size_t n = strlen(text);
         ok = fwrite(text,1,n,file) == n && fflush(file) == 0 && fsync(fd) == 0;
         if (fclose(file)) ok = 0;
         if (ok && rename(tmp,path)) ok = 0;
      } else close(fd);
      if (!ok) unlink(tmp);
   }
   free(tmp); free(text);
   return ok ? 0 : error_set(error,"Could not atomically save calendar file");
}
