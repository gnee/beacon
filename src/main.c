#include <Elementary.h>
#include <stdio.h>
#include <stdlib.h>

#include "single_instance.h"
#include "ui.h"

static void activate_existing(void *data)
{
   (void)data;
   eflmail_ui_activate();
}

EAPI_MAIN int
elm_main(int argc, char **argv)
{
   elm_app_info_set(elm_main, "eflmail", "data");

   const char *display=getenv("DISPLAY");
   if (!display || !*display) display=getenv("WAYLAND_DISPLAY");
   char *error=NULL;
   Eflmail_Instance *instance=NULL;
   int result=eflmail_instance_start("eflmail",display,activate_existing,NULL,&instance,&error);
   if (result<0) {
      fprintf(stderr,"eflmail: %s\n",error ? error : "could not start the application");
      free(error);
      return 1;
   }
   if (result==0) return 0; /* A running instance was activated. */

   int status=eflmail_ui_run(argc,argv);
   eflmail_instance_free(instance);
   return status;
}
ELM_MAIN()
