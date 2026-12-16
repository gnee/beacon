#define _GNU_SOURCE
#include "../tray.h"
#include <Ecore.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int menu_x=-1, menu_y=-1, toggles, closed, quits;
static Ecore_Timer *loop_timeout;
static const char *mode;

static int menu_events;
static void on_menu(void *data,int x_root,int y_root)
{
   (void)data;
   menu_x=x_root; menu_y=y_root;
   menu_events++;
   printf("EVENT=menu %d,%d\n",x_root,y_root);
   if (mode && !strcmp(mode,"fallback") && menu_events>=2) ecore_main_loop_quit();
}

static void on_toggle(void *data)
{
   (void)data;
   toggles++;
   printf("EVENT=toggle\n");
}

static void on_quit(void *data)
{
   (void)data;
   quits++;
   printf("EVENT=quit\n");
   if (mode && !strcmp(mode,"full")) ecore_main_loop_quit();
}

static void on_closed(void *data)
{
   (void)data;
   closed++;
   ecore_main_loop_quit();
}

static Eina_Bool timeout_cb(void *data)
{
   (void)data;
   loop_timeout=NULL;
   fprintf(stderr,"tray-sni: timed out in mode %s (menu=%d,%d toggles=%d closed=%d)\n",
      mode ? mode : "?",menu_x,menu_y,toggles,closed);
   ecore_main_loop_quit();
   return ECORE_CALLBACK_CANCEL;
}

static Eina_Bool late_free(void *data)
{
   Eflmail_Tray *tray=data;
   eflmail_tray_free(tray);
   return ECORE_CALLBACK_CANCEL;
}

int main(int argc,char **argv)
{
   mode=argc>1 ? argv[1] : getenv("MOCK_SNI_MODE");
   if (!mode) mode="full";
   if (!ecore_init()) { fprintf(stderr,"ecore_init failed\n"); return 2; }
   char *error=NULL;

   if (!strcmp(mode,"latefree")) {
      /* Free while the Register reply is still in flight: cancelling the
       * pendings must keep the shared connection from dispatching into freed
       * state. */
      Eflmail_Tray *tray=eflmail_tray_new(on_menu,on_toggle,on_quit,on_closed,NULL,&error);
      if (!tray) { fprintf(stderr,"latefree: no tray: %s\n",error?error:"(none)"); return 1; }
      Ecore_Timer *timer=ecore_timer_add(0.05,late_free,tray);
      (void)timer;
      Ecore_Timer *quit=ecore_timer_add(1.5,timeout_cb,NULL);
      ecore_main_loop_begin();
      if (quit) ecore_timer_del(quit);
      printf("LATEFREE=1\n");
      ecore_shutdown();
      return 0;
   }

   Eflmail_Tray *tray=eflmail_tray_new(on_menu,on_toggle,on_quit,on_closed,NULL,&error);
   if (!tray) {
      fprintf(stderr,"tray_new: %s\n",error ? error : "(none)");
      free(error); ecore_shutdown();
      return 1;
   }
   loop_timeout=ecore_timer_add(15.0,timeout_cb,NULL);
   ecore_main_loop_begin();
   if (loop_timeout) ecore_timer_del(loop_timeout);
   int embedded=eflmail_tray_embedded(tray);
   eflmail_tray_free(tray);
   ecore_shutdown();
   printf("EMBEDDED=%d MENU=%d,%d TOGGLE=%d CLOSED=%d\n",
      embedded,menu_x,menu_y,toggles,closed);
   if (!strcmp(mode,"fallback")) {
      /* Explicit ContextMenu(640,401) then Activate(0,0): both must open the
       * menu, neither may toggle or quit. */
      if (menu_events==2 && menu_x==0 && menu_y==0 && !toggles && !quits && !closed) return 0;
      return 1;
   }
   if (!strcmp(mode,"nohost")) {
      /* The watcher had no host and no X manager exists: the tray must report
       * closed instead of claiming an icon nobody can see. */
      if (closed<1 || menu_x!=-1 || toggles) return 1;
      return 0;
   }
   /* Only the explicit clicked events toggle/quit; hovered is ignored. */
   if (toggles==1 && quits==1 && closed==0) return 0;
   return 1;
}
