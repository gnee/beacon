/* Exercise production startup and account transition callbacks, never real mail. */
#include "../ui.c"
static int failures, phase, ticks, completed;
static const char *scenario, *configuration;
#define CHECK(x) do { if (!(x)) { failures++; fprintf(stderr,"Onboarding failure: %s\n",#x); } } while (0)
#include "ui_capture.h"

static void no_demo_rows(void)
{
   CHECK(app.mode == UI_ACCOUNT);
   CHECK(!strstr(elm_entry_entry_get(app.reader),"Welcome to eflmail"));
   CHECK(!strstr(elm_entry_entry_get(app.reader),"Unfinished draft body"));
   CHECK(!strstr(elm_object_text_get(app.status_label),"DEMO"));
}
static Eina_Bool finish(void)
{
   completed = 1;
   evas_object_del(app.win);
   return ECORE_CALLBACK_CANCEL;
}
static Eina_Bool exercise(void *data)
{
   (void)data;
   if (++ticks > 35) { CHECK(0 && "onboarding deadline"); return finish(); }
   if (!strcmp(scenario,"welcome")) {
      if (!phase++) {
         CHECK(app.mode == UI_WELCOME && !app.live && !app.conn);
         CHECK(!app.account_ready && !elm_list_items_get(app.folder_list));
         CHECK(!elm_genlist_first_item_get(app.messages));
         CHECK(evas_object_visible_get(app.welcome) && !evas_object_visible_get(app.mail_layout));
         CHECK(!strcmp(elm_object_text_get(app.add_account),"Ajouter un compte"));
         snapshot_window(app.win,"welcome");
         evas_object_smart_callback_call(app.add_account,"clicked",NULL);
      } else {
         CHECK(app.account_popup && app.setup_path && app.setup_connect);
         CHECK(!*elm_entry_entry_get(app.setup_path));
         snapshot_window(app.win,"add-account");
         evas_object_smart_callback_call(app.setup_connect,"clicked",NULL);
         CHECK(strstr(elm_object_text_get(app.setup_error),"Choose"));
         CHECK(app.mode == UI_WELCOME && !app.conn);
         Evas_Object *close = elm_object_part_content_get(app.account_popup,"button1");
         evas_object_smart_callback_call(close,"clicked",NULL);
         CHECK(!app.account_popup);
         return finish();
      }
      return ECORE_CALLBACK_RENEW;
   }
   if (!strcmp(scenario,"demo")) {
      CHECK(app.mode == UI_DEMO && !app.live && !app.account_ready && !app.conn);
      CHECK(eina_list_count(elm_list_items_get(app.folder_list)) == 4);
      CHECK(strstr(elm_object_text_get(app.status_label),"DEMO"));
      CHECK(strstr(elm_entry_entry_get(app.reader),"Welcome to eflmail"));
      if (getenv("EFLMAIL_UI_SCREENSHOTS")) {
         int h; evas_object_geometry_get(app.messages,NULL,NULL,NULL,&h); CHECK(h > 500);
      }
      snapshot_window(app.win,"explicit-demo");
      return finish();
   }
   if (!strncmp(scenario,"transition-",11) && !phase) {
      CHECK(app.mode == UI_DEMO && elm_genlist_first_item_get(app.messages));
      evas_object_smart_callback_call(app.account_button,"clicked",NULL);
      CHECK(app.setup_path && app.setup_connect);
      char *path = elm_entry_utf8_to_markup(configuration);
      elm_entry_entry_set(app.setup_path,path); free(path);
      evas_object_smart_callback_call(app.setup_connect,"clicked",NULL);
      no_demo_rows();
      CHECK(!elm_list_items_get(app.folder_list));
      CHECK(!elm_genlist_first_item_get(app.messages));
      phase++;
      return ECORE_CALLBACK_RENEW;
   }
   if (strstr(scenario,"invalid")) {
      no_demo_rows();
      CHECK(!app.account_ready && !app.conn);
      CHECK(!elm_list_items_get(app.folder_list));
      CHECK(!elm_genlist_first_item_get(app.messages));
      CHECK(evas_object_visible_get(app.welcome));
      CHECK(strstr(elm_object_text_get(app.status_label),"cannot open"));
      snapshot_window(app.win,"configuration-error");
      return finish();
   }
   if (strstr(scenario,"reject")) {
      if (!strstr(elm_object_text_get(app.status_label),"Onboarding rejected")) return ECORE_CALLBACK_RENEW;
      no_demo_rows();
      CHECK(app.account_ready && !app.message_count && !app.live_count);
      CHECK(!elm_list_items_get(app.folder_list));
      CHECK(!elm_genlist_first_item_get(app.messages));
      CHECK(strstr(elm_entry_entry_get(app.reader),"Onboarding rejected"));
      snapshot_window(app.win,"authentication-error");
      return finish();
   }
   if (strstr(scenario,"empty")) {
      if (!strstr(elm_entry_entry_get(app.reader),"No folders returned")) return ECORE_CALLBACK_RENEW;
      no_demo_rows();
      CHECK(app.account_ready && !app.message_count && !app.live_count);
      CHECK(!elm_genlist_first_item_get(app.messages));
      snapshot_window(app.win,"empty-account");
      return finish();
   }
   if (app.busy || app.requested_uid || app.message_count != 1) return ECORE_CALLBACK_RENEW;
   no_demo_rows();
   CHECK(app.account_ready && app.live && app.live_count == 1);
   CHECK(eina_list_count(elm_list_items_get(app.folder_list)) == 1);
   CHECK(!strcmp(app.live_folders[0],"OnlyServerFolder"));
   CHECK(!strcmp(app.live_messages[0].subject,"Server account message"));
   CHECK(app.live_messages[0].uid == 71);
   CHECK(strstr(elm_entry_entry_get(app.reader),"Server body"));
   snapshot_window(app.win,"configured-account");
   return finish();
}
EAPI_MAIN int elm_main(int argc, char **argv)
{
   if (argc < 2 || argc > 3) return 2;
   scenario = argv[1]; configuration = argc == 3 ? argv[2] : NULL;
   int demo = !strcmp(scenario,"demo") || !strncmp(scenario,"transition-",11);
   char *args[] = {argv[0], demo ? "--demo" : (char *)configuration, NULL};
   ecore_timer_add(0.35,exercise,NULL);
   int result = eflmail_ui_run(args[1] ? 2 : 1,args);
   CHECK(completed);
   return failures || result ? 1 : 0;
}
ELM_MAIN()
