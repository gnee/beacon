#include "../ui.c"
#include <stdio.h>
static int failures, phase, ticks, expect_ok;
#define CHECK(x) do { if (!(x)) { failures++; fprintf(stderr,"Feature check failed: %s\n", #x); } } while (0)
#include "ui_capture.h"
static void set_text(Evas_Object *entry, const char *text)
{ char *markup = elm_entry_utf8_to_markup(text); elm_entry_entry_set(entry, markup); free(markup); }
static Eina_Bool exercise_compose(void *data)
{
   (void)data;
   if (++ticks > 25) { CHECK(0 && "compose deadline"); evas_object_del(app.win); return ECORE_CALLBACK_CANCEL; }
   if (phase == 0) {
      on_compose_clicked(&app, NULL, NULL); CHECK(app.compose);
      set_text(app.compose->from, "from@example.invalid");
      set_text(app.compose->to, "bad"); set_text(app.compose->subject, "Fixture café");
      set_text(app.compose->body, "Line one\n.dot\nFin é");
      evas_object_smart_callback_call(app.compose->send, "clicked", NULL);
      CHECK(!app.compose->smtp);
      CHECK(strstr(elm_object_text_get(app.compose->status), "Invalid"));
      set_text(app.compose->to, "to@example.invalid");
      phase++;
   } else if (phase == 1) {
      snapshot_window(app.compose->win, "compose-ready");
      evas_object_smart_callback_call(app.compose->send, "clicked", NULL);
      CHECK(app.compose->result == 1); phase++;
   } else if (phase == 2 && app.compose->result != 1) {
      CHECK(app.compose->result == (expect_ok ? 2 : -1));
      CHECK(elm_object_disabled_get(app.compose->send) == !!expect_ok);
      char *body = elm_entry_markup_to_utf8(elm_entry_entry_get(app.compose->body));
      CHECK(body && strstr(body, "Fin é")); free(body);
      phase++;
   } else if (phase == 3) {
      snapshot_window(app.compose->win, expect_ok ? "compose-accepted" : "compose-rejected");
      evas_object_del(app.compose->win); CHECK(!app.compose);
      evas_object_del(app.win); phase++;
      return ECORE_CALLBACK_CANCEL;
   }
   return ECORE_CALLBACK_RENEW;
}
static Eina_Bool exercise_calendar(void *data)
{
   (void)data;
   if (++ticks > 30) { CHECK(0 && "calendar deadline"); evas_object_del(app.win); return ECORE_CALLBACK_CANCEL; }
   if (!phase) { on_calendar_clicked(&app,NULL,NULL); CHECK(app.calendar); phase++; return ECORE_CALLBACK_RENEW; }
   Eflmail_Calendar_Ui *c = app.calendar;
   if (c->busy) return ECORE_CALLBACK_RENEW;
   switch (phase) {
      case 1:
         CHECK(!c->model.count && !c->load_failed);
         evas_object_smart_callback_call(c->add,"clicked",NULL);
         set_text(c->summary,"Fixture meeting café"); set_text(c->description,"First line\nSecond line");
         set_text(c->start,"20261212T100000Z"); set_text(c->end,"20261212T090000Z");
         evas_object_smart_callback_call(c->save,"clicked",NULL);
         CHECK(!c->busy && !c->model.count);
         set_text(c->end,"20261212T110000Z");
         evas_object_smart_callback_call(c->save,"clicked",NULL); phase++; break;
      case 2:
         CHECK(c->model.count == 1 && strstr(elm_object_text_get(c->status),"saved"));
         snapshot_window(c->win,"calendar-created");
         set_text(c->summary,"Edited fixture"); evas_object_smart_callback_call(c->save,"clicked",NULL); phase++; break;
      case 3:
         evas_object_smart_callback_call(c->load,"clicked",NULL); phase++; break;
      case 4:
         CHECK(c->model.count == 1 && !strcmp(c->model.events[0].summary,"Edited fixture"));
         snapshot_window(c->win,"calendar-reloaded");
         evas_object_smart_callback_call(c->remove,"clicked",NULL); phase++; break;
      case 5:
         CHECK(c->model.count == 0);
         evas_object_del(c->win); CHECK(!app.calendar); evas_object_del(app.win); phase++;
         return ECORE_CALLBACK_CANCEL;
   }
   return ECORE_CALLBACK_RENEW;
}

static const char *feed_url;
static void feed_path(Eflmail_Calendar_Ui *c, const char *path)
{
   char *url = NULL; asprintf(&url,"%s/%s",feed_url,path);
   set_text(c->url,url); free(url); evas_object_smart_callback_call(c->refresh,"clicked",NULL);
}
static Eina_Bool exercise_feed(void *data)
{
   (void)data;
   if (++ticks > 35) { CHECK(0 && "feed UI deadline"); evas_object_del(app.win); return ECORE_CALLBACK_CANCEL; }
   if (!phase) { on_calendar_clicked(&app,NULL,NULL); phase++; return ECORE_CALLBACK_RENEW; }
   Eflmail_Calendar_Ui *c = app.calendar;
   if (c->busy) return ECORE_CALLBACK_RENEW;
   switch (phase) {
      case 1: feed_path(c,"ok"); phase++; break;
      case 2:
         CHECK(c->remote_view && c->model.count == 1 && c->model.read_only);
         CHECK(elm_object_disabled_get(c->save) && elm_object_disabled_get(c->add));
         CHECK(!strcmp(c->model.events[0].summary,"Remote fixture"));
         snapshot_window(c->win,"feed-read-only"); feed_path(c,"invalid"); phase++; break;
      case 3:
         CHECK(c->model.count == 1 && strstr(elm_object_text_get(c->status),"keeping previous"));
         snapshot_window(c->win,"feed-invalid"); feed_path(c,"fail"); phase++; break;
      case 4:
         CHECK(c->model.count == 1 && strstr(elm_object_text_get(c->status),"rejected"));
         feed_path(c,"ok"); phase++; break;
      case 5:
         CHECK(c->remote_view && c->model.count == 1);
         evas_object_smart_callback_call(c->load,"clicked",NULL); phase++; break;
      case 6:
         CHECK(!c->remote_view && !c->model.read_only && !c->model.count);
         CHECK(!elm_object_disabled_get(c->save));
         feed_path(c,"slow"); /* Closing with a pending transfer must detach safely. */
         evas_object_del(c->win); CHECK(!app.calendar); evas_object_del(app.win); phase++;
         return ECORE_CALLBACK_CANCEL;
   }
   return ECORE_CALLBACK_RENEW;
}

static Eina_Bool exercise_integrated(void *data)
{
   if (phase == 0) {
      if (!app.message_count || app.busy || app.requested_uid) {
         if (++ticks > 25) { CHECK(0 && "integrated IMAP deadline"); evas_object_del(app.win); return ECORE_CALLBACK_CANCEL; }
         return ECORE_CALLBACK_RENEW;
      }
      CHECK(app.live && app.account_ready);
      CHECK(strstr(elm_entry_entry_get(app.reader),"Integrated body"));
      snapshot_window(app.win,"integrated-mail");
   }
   return exercise_compose(data);
}

EAPI_MAIN int elm_main(int argc, char **argv)
{
   char compose_directory[]="/tmp/eflmail-feature-compose-XXXXXX",compose_path[512]={0};
   int integrated = argc == 4 && !strcmp(argv[1],"integrated");
   int feed = argc == 4 && !strcmp(argv[1],"feed");
   int calendar = argc == 3 && !strcmp(argv[1],"calendar");
   if (integrated) {
      expect_ok = 1; ecore_timer_add(0.3,exercise_integrated,NULL);
   } else if (feed) {
      setenv("EFLMAIL_CALENDAR_FILE",argv[2],1); feed_url = argv[3];
      ecore_timer_add(0.3,exercise_feed,NULL);
   } else if (calendar) {
      setenv("EFLMAIL_CALENDAR_FILE",argv[2],1);
      ecore_timer_add(0.3,exercise_calendar,NULL);
   } else {
      if (argc != 4 || strcmp(argv[1], "compose")) return 2;
      char *error = NULL;
      if (eflmail_config_parse_file(argv[2], &app.account, &error)) { free(error); return 1; }
      /* Production submission requires durable drafts; isolate this fixture. */
      if (!mkdtemp(compose_directory)) return 1;
      snprintf(compose_path,sizeof compose_path,"%s/accounts.sqlite",compose_directory);
      Eflmail_Store *store=NULL;if (eflmail_store_open(compose_path,&store)) return 1;
      Eflmail_Stored_Account account={.label="Compose fixture",.provider=EFLMAIL_PROVIDER_IMAP,
         .username=app.account.username,.imap_host=app.account.imap_host,.imap_port=app.account.imap_port,.imap_tls=app.account.imap_tls,
         .smtp_host=app.account.smtp_host,.smtp_port=app.account.smtp_port,.smtp_tls=app.account.smtp_tls};
      if (eflmail_store_account_add(store,&account,app.storage_id) || eflmail_store_close(store)) return 1;
      app.history_directory=compose_directory;
      app.account_ready = 1; expect_ok = !strcmp(argv[3], "success");
      ecore_timer_add(0.3, exercise_compose, NULL);
   }
   char *run_args[] = {argv[0], argc > 2 ? argv[2] : NULL, NULL};
   eflmail_ui_run(integrated ? 2 : 1, integrated ? run_args : argv);
   CHECK(phase == (feed ? 7 : calendar ? 6 : 4));
   if (*compose_path) { unlink(compose_path);rmdir(compose_directory); }
   return failures ? 1 : 0;
}
ELM_MAIN()
