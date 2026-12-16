#define _GNU_SOURCE
#include "ui_preferences.h"
#include <Ecore.h>
#include <glib.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
typedef struct Job Job;
static unsigned active;
struct Eflmail_Ui_Preferences {
   char *directory;Job *job;int pending;Eflmail_Layout wanted;
   Eflmail_Ui_Preferences_Done done;void *data;
};
struct Job { Eflmail_Ui_Preferences *owner;char *directory;int saving;Eflmail_Layout layout;const char *error; };
static const char *content(Eflmail_Layout layout)
{ return layout==EFLMAIL_LAYOUT_COLUMNS ? "version=1\nlayout=columns\n" : "version=1\nlayout=stacked\n"; }
static int safe(const struct stat *st,int directory)
{ return (directory ? S_ISDIR(st->st_mode) : S_ISREG(st->st_mode)) && st->st_uid==getuid() && !(st->st_mode&0077); }
static void work(void *data,Ecore_Thread *thread)
{
   (void)thread;Job *j=data;struct stat st;
   if (j->saving && g_mkdir_with_parents(j->directory,0700)) { j->error="Could not create the view settings directory.";return; }
   int dir=open(j->directory,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
   if (dir<0) { if (errno!=ENOENT || j->saving) j->error="Could not open the view settings directory.";return; }
   if (fstat(dir,&st) || !safe(&st,1)) { j->error="View settings directory is not private or safe.";close(dir);return; }
   int exists=!fstatat(dir,"ui.conf",&st,AT_SYMLINK_NOFOLLOW);
   if ((!exists && errno!=ENOENT) || (exists && !safe(&st,0))) { j->error="View settings file is not private or safe.";close(dir);return; }
   if (!j->saving) {
      if (!exists) { close(dir);return; }
      int fd=openat(dir,"ui.conf",O_RDONLY|O_NOFOLLOW|O_CLOEXEC);char text[128];ssize_t n=-1;
      if (fd>=0 && !fstat(fd,&st) && safe(&st,0)) n=read(fd,text,sizeof text-1);
      if (fd>=0) close(fd);
      if (n<0) j->error="Could not read the view settings.";
      else {
         text[n]=0;
         if ((size_t)n==strlen(content(EFLMAIL_LAYOUT_COLUMNS)) && !memcmp(text,content(EFLMAIL_LAYOUT_COLUMNS),(size_t)n)) j->layout=EFLMAIL_LAYOUT_COLUMNS;
         else if ((size_t)n!=strlen(content(EFLMAIL_LAYOUT_STACKED)) || memcmp(text,content(EFLMAIL_LAYOUT_STACKED),(size_t)n)) j->error="View settings are invalid; using the default layout.";
      }
   } else {
      char *path=g_build_filename(j->directory,".ui.conf.XXXXXX",NULL);
      int fd=g_mkstemp_full(path,O_WRONLY|O_CLOEXEC,0600);const char *text=content(j->layout);size_t length=strlen(text),written=0;
      if (fd<0) j->error="Could not create temporary view settings.";
      while (fd>=0 && written<length) {
         ssize_t n=write(fd,text+written,length-written);
         if (n<0 && errno==EINTR) continue;
         if (n<=0) { j->error="Could not write view settings.";break; }written+=(size_t)n;
      }
      if (fd>=0) {
         if (fsync(fd)) j->error="Could not synchronize view settings.";
         if (close(fd)) j->error="Could not close view settings.";
      }
      const char *name=strrchr(path,'/');name=name ? name+1 : path;
      if (!j->error && (renameat(dir,name,dir,"ui.conf") || fsync(dir))) j->error="Could not save view settings.";
      unlinkat(dir,name,0);g_free(path);
   }
   close(dir);
}
static int launch(Eflmail_Ui_Preferences *,int,Eflmail_Layout);
static void complete(void *data,Ecore_Thread *thread)
{
   (void)thread;Job *j=data;Eflmail_Ui_Preferences *p=j->owner;
   if (p) {
      p->job=NULL;
      if (p->pending) {
         Eflmail_Layout wanted=p->wanted;p->pending=0;
         if (launch(p,1,wanted) && p->done) p->done(p->data,wanted,1,"Could not queue view settings.");
      } else if (p->done) p->done(p->data,j->layout,j->saving,j->error);
   }
   g_free(j->directory);free(j);active--;
}
static int launch(Eflmail_Ui_Preferences *p,int saving,Eflmail_Layout layout)
{
   Job *j=calloc(1,sizeof *j);if (!j) return -1;
   j->owner=p;j->directory=g_strdup(p->directory);j->saving=saving;j->layout=layout;p->job=j;
   if (!ecore_thread_run(work,complete,complete,j)) { p->job=NULL;g_free(j->directory);free(j);return -1; }
   active++;return 0;
}
Eflmail_Ui_Preferences *eflmail_ui_preferences_new(const char *directory,Eflmail_Ui_Preferences_Done done,void *data)
{
   Eflmail_Ui_Preferences *p=calloc(1,sizeof *p);if (!p) return NULL;
   p->directory=directory ? g_strdup(directory) : g_build_filename(g_get_user_data_dir(),"eflmail",NULL);p->done=done;p->data=data;
   if (launch(p,0,EFLMAIL_LAYOUT_STACKED)) { g_free(p->directory);free(p);return NULL; }return p;
}
int eflmail_ui_preferences_save(Eflmail_Ui_Preferences *p,Eflmail_Layout layout)
{
   if (!p || (layout!=EFLMAIL_LAYOUT_STACKED && layout!=EFLMAIL_LAYOUT_COLUMNS)) return -1;
   if (p->job) { p->pending=1;p->wanted=layout;return 0; }
   return launch(p,1,layout);
}
int eflmail_ui_preferences_busy(const Eflmail_Ui_Preferences *p) { return p && (p->job || p->pending); }
void eflmail_ui_preferences_free(Eflmail_Ui_Preferences *p)
{
   if (!p) return;
   if (p->job) p->job->owner=NULL;
   g_free(p->directory);free(p);
}

unsigned eflmail_ui_preferences_active(void) { return active; }
