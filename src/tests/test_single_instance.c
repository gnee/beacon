#include "../single_instance.h"
#include <Ecore.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int activations;

static void activated(void *data)
{
   (void)data;
   activations++;
}

static void pump(int attempts)
{
   for (int i=0;i<attempts;i++) ecore_main_loop_iterate_may_block(EINA_FALSE);
}

static Eflmail_Instance *start(const char *display,int expected)
{
   char *error=NULL;
   Eflmail_Instance *instance=NULL;
   int result=eflmail_instance_start("eflmail",display,activated,NULL,&instance,&error);
   if (result!=expected) fprintf(stderr,"start(%s): %d (%s)\n",display ? display : "(null)",
      result,error ? error : "no error");
   assert(result==expected);
   assert(!error);
   if (expected==1) assert(instance);
   else assert(!instance);
   return instance;
}

static void lifecycle(void)
{
   Eflmail_Instance *primary=start(":99",1);
   activations=0; pump(50); assert(activations==0);

   char *error=NULL;
   Eflmail_Instance *secondary=NULL;
   int result=eflmail_instance_start("eflmail",":99",NULL,NULL,&secondary,&error);
   assert(result==0 && !secondary && !error);
   pump(200);
   assert(activations==1);
   eflmail_instance_free(secondary);

   /* A second activation is a second explicit request. */
   assert(eflmail_instance_start("eflmail",":99",NULL,NULL,&secondary,&error)==0);
   pump(200);
   assert(activations==2);

   /* A different display is an independent session. */
   Eflmail_Instance *other=start(":100",1);
   activations=0;
   assert(eflmail_instance_start("eflmail",":100",NULL,NULL,&secondary,&error)==0);
   pump(200);
   assert(activations==1);
   eflmail_instance_free(other);

   /* Releasing the primary lets a later launch take ownership again. */
   eflmail_instance_free(primary);
   primary=start(":99",1);
   eflmail_instance_free(primary);
   activations=0;
   pump(50);
   assert(activations==0);
}

static void invalid(void)
{
   char *error=NULL;
   Eflmail_Instance *instance=NULL;
   assert(eflmail_instance_start(NULL,":0",NULL,NULL,&instance,&error)==-1 && error);
   free(error); error=NULL;
   assert(eflmail_instance_start(""," :0",NULL,NULL,&instance,&error)==-1 && error);
   free(error); error=NULL;
   assert(eflmail_instance_start("bad name",":0",NULL,NULL,&instance,&error)==-1 && error);
   free(error); error=NULL;
   char *long_name=malloc(80);
   assert(long_name);
   memset(long_name,'a',79); long_name[79]=0;
   assert(eflmail_instance_start(long_name,":0",NULL,NULL,&instance,&error)==-1 && error);
   free(error); error=NULL; free(long_name);
   assert(eflmail_instance_start("eflmail",":0",NULL,NULL,NULL,&error)==-1 && error);
   free(error); error=NULL;
   eflmail_instance_free(NULL);
}

static void long_display(void)
{
   char *display=malloc(2000);
   assert(display);
   memset(display,'x',1999); display[1999]=0;
   Eflmail_Instance *primary=start(display,1);
   eflmail_instance_free(primary);
   free(display);
}

int main(void)
{
   assert(ecore_init());
   lifecycle();
   invalid();
   long_display();
   ecore_shutdown();
   return 0;
}
