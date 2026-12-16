#define _GNU_SOURCE
#include "../ui_preferences.h"
#include <Ecore.h>
#include <assert.h>
#include <glib.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
static unsigned calls,errors,ticks;static int saving;static Eflmail_Layout result;static pthread_t main_thread;
static void done(void *data,Eflmail_Layout layout,int write,const char *error)
{ assert(data==&calls && pthread_equal(pthread_self(),main_thread));calls++;errors+=error!=NULL;result=layout;saving=write; }
static Eina_Bool tick(void *data)
{ (void)data;assert(++ticks<1000);if (!eflmail_ui_preferences_active()) { ecore_main_loop_quit();return ECORE_CALLBACK_CANCEL; }return ECORE_CALLBACK_RENEW; }
static void drain(void)
{ ticks=0;ecore_timer_add(.005,tick,NULL);ecore_main_loop_begin(); }
static Eflmail_Ui_Preferences *load(const char *dir)
{ calls=errors=0;Eflmail_Ui_Preferences *p=eflmail_ui_preferences_new(dir,done,&calls);assert(p);return p; }
static void expect_file(const char *path,const char *text)
{ char *got=NULL;gsize size=0;assert(g_file_get_contents(path,&got,&size,NULL));assert(size==strlen(text) && !strcmp(got,text));g_free(got); }
int main(void)
{
   assert(ecore_init());main_thread=pthread_self();char dir[]="/tmp/eflmail-view-settings-XXXXXX";assert(mkdtemp(dir));
   char *path=g_build_filename(dir,"ui.conf",NULL),*outside=g_build_filename(dir,"outside",NULL);
   Eflmail_Ui_Preferences *p=load(dir);drain();assert(calls==1 && !errors && !saving && result==EFLMAIL_LAYOUT_STACKED);
   assert(!eflmail_ui_preferences_save(p,EFLMAIL_LAYOUT_COLUMNS));drain();assert(calls==2 && !errors && saving && result==EFLMAIL_LAYOUT_COLUMNS);
   struct stat st;assert(!stat(path,&st) && (st.st_mode&0777)==0600);expect_file(path,"version=1\nlayout=columns\n");eflmail_ui_preferences_free(p);
   p=load(dir);drain();assert(calls==1 && !errors && !saving && result==EFLMAIL_LAYOUT_COLUMNS);eflmail_ui_preferences_free(p);
   p=load(dir);assert(!eflmail_ui_preferences_save(p,EFLMAIL_LAYOUT_STACKED));assert(!eflmail_ui_preferences_save(p,EFLMAIL_LAYOUT_COLUMNS));assert(!eflmail_ui_preferences_save(p,EFLMAIL_LAYOUT_STACKED));drain();
   assert(calls==1 && !errors && saving && result==EFLMAIL_LAYOUT_STACKED);expect_file(path,"version=1\nlayout=stacked\n");
   assert(eflmail_ui_preferences_save(p,(Eflmail_Layout)99)<0);eflmail_ui_preferences_free(p);
   assert(g_file_set_contents(path,"version=999\nlayout=columns\n",-1,NULL));p=load(dir);drain();assert(errors==1 && result==EFLMAIL_LAYOUT_STACKED);eflmail_ui_preferences_free(p);
   assert(!chmod(path,0644));p=load(dir);drain();assert(errors==1);assert(!eflmail_ui_preferences_save(p,EFLMAIL_LAYOUT_COLUMNS));drain();assert(errors==2);assert(!stat(path,&st) && (st.st_mode&0777)==0644);eflmail_ui_preferences_free(p);
   assert(!unlink(path));assert(g_file_set_contents(outside,"leave intact",-1,NULL));assert(!chmod(outside,0600) && !symlink(outside,path));
   p=load(dir);drain();assert(errors==1);assert(!eflmail_ui_preferences_save(p,EFLMAIL_LAYOUT_COLUMNS));drain();assert(errors==2);expect_file(outside,"leave intact");eflmail_ui_preferences_free(p);
   assert(!unlink(path) && !unlink(outside));assert(!chmod(dir,0755));p=load(dir);drain();assert(errors==1);eflmail_ui_preferences_free(p);assert(!chmod(dir,0700));
   p=load(dir);eflmail_ui_preferences_free(p);drain();assert(!calls && !eflmail_ui_preferences_active());
   assert(!rmdir(dir));g_free(path);g_free(outside);ecore_shutdown();puts("View settings persistence/coalescing: passed");return 0;
}
