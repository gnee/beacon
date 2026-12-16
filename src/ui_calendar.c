#define _GNU_SOURCE
#include "ui_icons.h"
#include "ui_calendar.h"
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
struct Eflmail_Calendar_Job {
   Eflmail_Calendar_Ui *owner;
   Ecore_Thread *thread;
   Eflmail_Calendar model;
   char *path, *error;
   int save, result;
};
static void message(Eflmail_Calendar_Ui *c, const char *text)
{ char *markup = elm_entry_utf8_to_markup(text); elm_object_text_set(c->status,markup); free(markup); }
static void set_text(Evas_Object *o, const char *text)
{ char *markup = elm_entry_utf8_to_markup(text); elm_entry_entry_set(o,markup); free(markup); }
static char *get_text(Evas_Object *o)
{ return elm_entry_markup_to_utf8(elm_entry_entry_get(o)); }
static void controls(Eflmail_Calendar_Ui *c)
{
   elm_object_disabled_set(c->load,c->busy);
   elm_object_disabled_set(c->url,c->busy);
   elm_object_disabled_set(c->refresh,c->busy);
   elm_object_disabled_set(c->path,c->busy);
   elm_object_disabled_set(c->list,c->busy);
   int disabled = c->busy || c->model.read_only || c->load_failed;
   Evas_Object *objects[] = {c->summary,c->start,c->end,c->description,c->save,c->add,c->remove};
   for (int i=0;i<7;i++) elm_object_disabled_set(objects[i],disabled);
}
static void selected(void *data, Evas_Object *obj, void *event)
{
   Eflmail_Calendar_Ui *c = evas_object_data_get(obj,"calendar");
   (void)event;
   c->selected = (size_t)(uintptr_t)data;
   if (c->selected >= c->model.count) return;
   Eflmail_Event *e = &c->model.events[c->selected];
   set_text(c->summary,e->summary); set_text(c->start,e->start);
   set_text(c->end,e->end); set_text(c->description,e->description);
}
static void populate(Eflmail_Calendar_Ui *c)
{
   elm_list_clear(c->list);
   for (size_t i=0;i<c->model.count;i++) {
      Eflmail_Event *e = &c->model.events[i]; char *label = NULL;
      asprintf(&label,"%s — %s%s",e->start,e->summary,e->unsupported ? " [unsupported]" : "");
      char *escaped = elm_entry_utf8_to_markup(label ? label : "Event"); free(label);
      elm_list_item_append(c->list,escaped,NULL,NULL,selected,(void *)(uintptr_t)i); free(escaped);
   }
   elm_list_go(c->list);
   if (c->model.count) {
      if (c->selected >= c->model.count) c->selected = c->model.count-1;
      elm_list_item_selected_set(eina_list_nth(elm_list_items_get(c->list),c->selected),EINA_TRUE);
   } else {
      c->selected = 0;
      set_text(c->summary,""); set_text(c->description,""); set_text(c->start,""); set_text(c->end,"");
   }
}
static void job_work(void *data, Ecore_Thread *thread)
{
   Eflmail_Calendar_Job *j = data; (void)thread;
   j->result = j->save ? eflmail_calendar_save(j->path,&j->model,&j->error) :
                        eflmail_calendar_load(j->path,&j->model,&j->error);
}
static void job_done(void *data, Ecore_Thread *thread)
{
   Eflmail_Calendar_Job *j = data; (void)thread;
   if (j->owner) {
      Eflmail_Calendar_Ui *c = j->owner;
      c->job = NULL; c->busy = 0;
      if (j->result) {
         if (!j->save) c->load_failed = 1;
         message(c,j->error ? j->error : "Calendar operation failed");
      } else {
         if (!j->save) {
            eflmail_calendar_clear(&c->model); c->model = j->model; memset(&j->model,0,sizeof j->model);
            free(c->loaded_path); c->loaded_path = strdup(j->path); c->load_failed = 0; c->remote_view = 0;
         }
         populate(c);
         message(c,c->model.read_only ? "Read-only: unsupported recurrence, timezone or properties" :
                   j->save ? "Calendar saved" : c->model.count ? "Calendar loaded" : "No events — add one");
      }
      controls(c);
   }
   eflmail_calendar_clear(&j->model); free(j->path); free(j->error); free(j);
}
static void start_job(Eflmail_Calendar_Ui *c, int save)
{
   if (c->busy) return;
   Eflmail_Calendar_Job *j = calloc(1,sizeof *j);
   if (!j) { message(c,"Out of memory"); return; }
   j->owner = c; j->save = save;
   j->path = save ? strdup(c->loaded_path) : get_text(c->path);
   if (!j->path || !*j->path) { free(j->path); free(j); message(c,"Choose a calendar file"); return; }
   if (save) {
      j->model.read_only = c->model.read_only; j->model.count = c->model.count;
      for (size_t i=0;i<c->model.count;i++) {
         Eflmail_Event *out = &j->model.events[i], *in = &c->model.events[i];
         out->uid = strdup(in->uid); out->summary = strdup(in->summary); out->start = strdup(in->start);
         out->end = strdup(in->end); out->description = strdup(in->description); out->unsupported = in->unsupported;
         if (!out->uid || !out->summary || !out->start || !out->end || !out->description) {
            eflmail_calendar_clear(&j->model); free(j->path); free(j); message(c,"Out of memory"); return;
         }
      }
   }
   c->job = j; c->busy = 1; controls(c); message(c,save ? "Saving calendar…" : "Loading calendar…");
   j->thread = ecore_thread_run(job_work,job_done,job_done,j);
   if (!j->thread) { j->result = -1; j->error = strdup("Could not start calendar worker"); job_done(j,NULL); }
}
static void load_clicked(void *data, Evas_Object *obj, void *event)
{ (void)obj; (void)event; start_job(data,0); }
static void new_clicked(void *data, Evas_Object *obj, void *event)
{
   Eflmail_Calendar_Ui *c = data; (void)obj; (void)event;
   c->selected = c->model.count;
   set_text(c->summary,""); set_text(c->description,"");
   time_t now = time(NULL); struct tm tm; char stamp[32]; gmtime_r(&now,&tm);
   strftime(stamp,sizeof stamp,"%Y%m%dT090000Z",&tm); set_text(c->start,stamp);
   strftime(stamp,sizeof stamp,"%Y%m%dT100000Z",&tm); set_text(c->end,stamp);
   elm_object_focus_set(c->summary,EINA_TRUE);
}
static void save_clicked(void *data, Evas_Object *obj, void *event)
{
   Eflmail_Calendar_Ui *c = data; (void)obj; (void)event;
   if (c->busy || c->load_failed || !c->loaded_path) return;
   char *summary = get_text(c->summary), *start = get_text(c->start), *end = get_text(c->end), *description = get_text(c->description), *error = NULL;
   if (eflmail_calendar_edit(&c->model,c->selected,summary,start,end,description,&error)) message(c,error ? error : "Invalid event");
   else start_job(c,1);
   free(summary); free(start); free(end); free(description); free(error);
}
static void remove_clicked(void *data, Evas_Object *obj, void *event)
{
   Eflmail_Calendar_Ui *c = data; (void)obj; (void)event; char *error = NULL;
   if (!c->busy && c->loaded_path && !eflmail_calendar_remove(&c->model,c->selected,&error)) {
      set_text(c->summary,""); set_text(c->description,""); start_job(c,1);
   } else if (error) message(c,error);
   free(error);
}
static void feed_done(void *data, Eflmail_Calendar *model, const char *error)
{
   Eflmail_Calendar_Ui *c = data;
   c->busy = 0;
   if (model) {
      eflmail_calendar_clear(&c->model); c->model = *model; free(model);
      c->remote_view = 1; c->load_failed = 0; populate(c);
      message(c,"Read-only feed refreshed");
   } else {
      char *text = NULL;
      asprintf(&text,"%s — keeping previous calendar",error ? error : "Feed request failed");
      message(c,text ? text : "Feed request failed"); free(text);
   }
   controls(c);
}
static void refresh_clicked(void *data, Evas_Object *obj, void *event)
{
   Eflmail_Calendar_Ui *c = data; (void)obj; (void)event;
   if (c->busy) return;
   eflmail_feed_free(c->feed); c->feed = NULL;
   char *url = get_text(c->url), *error = NULL;
   c->busy = 1; controls(c); message(c,"Refreshing read-only feed…");
   c->feed = eflmail_feed_new(url,15,NULL,feed_done,c,&error); free(url);
   if (!c->feed) { c->busy = 0; controls(c); message(c,error ? error : "Could not start feed request"); free(error); }
}

static void destroyed(void *data, Evas *evas, Evas_Object *obj, void *event)
{
   Eflmail_Calendar_Ui *c = data; (void)evas; (void)obj; (void)event;
   eflmail_feed_free(c->feed);
   if (c->job) { c->job->owner = NULL; ecore_thread_cancel(c->job->thread); }
   eflmail_calendar_clear(&c->model); free(c->loaded_path);
   if (c->closed) c->closed(c->data);
   free(c);
}
static Evas_Object *add_entry(Evas_Object *box, const char *label, int single)
{
   Evas_Object *l = elm_label_add(box); elm_object_text_set(l,label); evas_object_show(l); elm_box_pack_end(box,l);
   Evas_Object *e = elm_entry_add(box); elm_entry_single_line_set(e,single); elm_entry_scrollable_set(e,EINA_TRUE);
   evas_object_size_hint_weight_set(e,EVAS_HINT_EXPAND,single ? 0 : EVAS_HINT_EXPAND);
   evas_object_size_hint_align_set(e,EVAS_HINT_FILL,EVAS_HINT_FILL); evas_object_show(e); elm_box_pack_end(box,e); return e;
}
static Evas_Object *button(Evas_Object *box, const char *label, Evas_Smart_Cb cb, void *data)
{
   Evas_Object *b = elm_button_add(box); elm_object_text_set(b,label);
   evas_object_smart_callback_add(b,"clicked",cb,data); evas_object_show(b); elm_box_pack_end(box,b); return b;
}
Eflmail_Calendar_Ui *eflmail_calendar_open(Evas_Object *parent, const char *path,
                                         void (*closed)(void *), void *data)
{
   Eflmail_Calendar_Ui *c = calloc(1,sizeof *c); if (!c) return NULL;
   c->closed = closed; c->data = data;
   c->win = elm_win_add(parent,"calendar",ELM_WIN_BASIC); elm_win_title_set(c->win,"Calendar — Eflmail");
   elm_win_autodel_set(c->win,EINA_TRUE); evas_object_event_callback_add(c->win,EVAS_CALLBACK_DEL,destroyed,c);
   Evas_Object *box = elm_box_add(c->win); evas_object_size_hint_weight_set(box,EVAS_HINT_EXPAND,EVAS_HINT_EXPAND);
   elm_win_resize_object_add(c->win,box); evas_object_show(box);
   c->path = add_entry(box,"Local ICS file",1); set_text(c->path,path);
   c->load = button(box,"Load local calendar",load_clicked,c);
   c->url = add_entry(box,"HTTP(S) ICS feed URL (read-only)",1);
   c->refresh = button(box,"Refresh feed",refresh_clicked,c);
   c->list = elm_list_add(box); evas_object_data_set(c->list,"calendar",c);
   evas_object_size_hint_weight_set(c->list,EVAS_HINT_EXPAND,0.5); evas_object_size_hint_align_set(c->list,EVAS_HINT_FILL,EVAS_HINT_FILL);
   evas_object_show(c->list); elm_box_pack_end(box,c->list);
   c->summary = add_entry(box,"Event title",1);
   c->start = add_entry(box,"Start: YYYYMMDD or YYYYMMDDTHHMMSS[Z]",1);
   c->end = add_entry(box,"End (exclusive, same format)",1);
   c->description = add_entry(box,"Description",0);
   Evas_Object *buttons = elm_box_add(box); elm_box_horizontal_set(buttons,EINA_TRUE); evas_object_show(buttons); elm_box_pack_end(box,buttons);
   c->add = button(buttons,"New event",new_clicked,c); c->save = button(buttons,"Save event",save_clicked,c);
   c->remove = button(buttons,"Delete event",remove_clicked,c);
   eflmail_action_icon_set(c->load,"document-open");eflmail_action_icon_set(c->refresh,"view-refresh");
   eflmail_action_icon_set(c->add,"appointment-new");eflmail_action_icon_set(c->save,"document-save");
   eflmail_action_icon_set(c->remove,"edit-delete");
   c->status = elm_label_add(box); elm_label_line_wrap_set(c->status,ELM_WRAP_WORD);
   evas_object_size_hint_align_set(c->status,EVAS_HINT_FILL,EVAS_HINT_FILL); evas_object_show(c->status); elm_box_pack_end(box,c->status);
   evas_object_resize(c->win,850,800); evas_object_show(c->win); start_job(c,0); return c;
}
