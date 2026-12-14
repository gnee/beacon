#include <Elementary.h>

#include "ui.h"

EAPI_MAIN int
elm_main(int argc, char **argv)
{
   elm_app_info_set(elm_main, "eflmail", "data");
   return eflmail_ui_run(argc, argv);
}
ELM_MAIN()