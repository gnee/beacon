#include <Elementary.h>

EAPI_MAIN int
elm_main(int argc, char **argv)
{
   Evas_Object *win;

   elm_app_info_set(elm_main, "eflmail", "data");

   win = elm_win_util_standard_add("eflmail", "Eflmail");
   elm_win_autodel_set(win, EINA_TRUE);

   evas_object_show(win);
   elm_run();
   return 0;
}
ELM_MAIN()