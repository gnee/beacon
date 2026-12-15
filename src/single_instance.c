#define _GNU_SOURCE
#include "single_instance.h"
#include <Ecore.h>
#include <errno.h>
#include <fcntl.h>
#include <stddef.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#define INSTANCE_PREFIX "eflmail"
#define INSTANCE_APPLICATION_MAX 40u
#define INSTANCE_MESSAGE "activate\n"

struct _Eflmail_Instance {
   int fd;
   Ecore_Fd_Handler *handler;
   Eflmail_Instance_Activate activate;
   void *data;
};

static int fail(char **error,const char *format,...)
{
   if (error && !*error) {
      va_list args;
      va_start(args,format);
      if (vasprintf(error,format,args)<0) *error=NULL;
      va_end(args);
   }
   return -1;
}

static unsigned long display_hash(const char *display)
{
   unsigned long hash=2166136261u;
   for (const unsigned char *p=(const unsigned char *)(display ? display : "");*p;p++) {
      hash^=*p;
      hash=(hash*16777619u)&0xffffffffu;
   }
   return hash;
}

static int valid_application(const char *application)
{
   if (!application || !*application) return 0;
   size_t length=strlen(application);
   if (length>INSTANCE_APPLICATION_MAX) return 0;
   for (size_t i=0;i<length;i++) {
      unsigned char c=(unsigned char)application[i];
      if ((c>='a' && c<='z') || (c>='A' && c<='Z') || (c>='0' && c<='9') ||
          c=='.' || c=='_' || c=='-') continue;
      return 0;
   }
   return 1;
}

/* Build an abstract Unix address: sun_path starts with NUL and holds the name. */
static int address_build(const char *application,const char *display,
   struct sockaddr_un *address,socklen_t *length,char **error)
{
   if (!address || !length) return fail(error,"Invalid single-instance address.");
   if (!valid_application(application))
      return fail(error,"Single-instance application name is invalid.");
   char name[108];
   int written=snprintf(name,sizeof name,"%s.%s.%lu.%08lx",INSTANCE_PREFIX,
      application,(unsigned long)getuid(),display_hash(display));
   if (written<0 || (size_t)written>=sizeof name)
      return fail(error,"Single-instance name is too long.");
   memset(address,0,sizeof *address);
   address->sun_family=AF_UNIX;
   memcpy(address->sun_path+1,name,(size_t)written+1);
   *length=(socklen_t)(offsetof(struct sockaddr_un,sun_path)+1+(size_t)written+1);
   return 0;
}

static int connect_to(const struct sockaddr_un *address,socklen_t length)
{
   int fd=socket(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC|SOCK_NONBLOCK,0);
   if (fd<0) return -1;
   int rc=connect(fd,(const struct sockaddr *)address,length);
   if (rc<0) {
      int saved=errno;
      close(fd);
      errno=saved;
      return -1;
   }
   return fd;
}

/* Returns 1 when the request was written, 0 when no instance answered, and -1
 * on an unexpected socket error. */
static int send_activation(const struct sockaddr_un *address,socklen_t length,
   char **error)
{
   int fd=connect_to(address,length);
   if (fd<0) {
      if (errno==ECONNREFUSED || errno==ENOENT) return 0;
      return fail(error,"Could not contact the running instance: %s.",strerror(errno));
   }
   ssize_t written=write(fd,INSTANCE_MESSAGE,strlen(INSTANCE_MESSAGE));
   int saved=errno;
   close(fd);
   if (written==(ssize_t)strlen(INSTANCE_MESSAGE)) return 1;
   if (written<0 && (saved==EAGAIN || saved==EWOULDBLOCK)) return 1;
   return fail(error,"Could not send the activation request.");
}

static void delay_startup(void)
{
   struct timespec delay={0,5*1000*1000};
   nanosleep(&delay,NULL);
}

static Eina_Bool activation_received(void *data,Ecore_Fd_Handler *handler)
{
   (void)handler;
   Eflmail_Instance *instance=data;
   for (;;) {
      int client=accept4(instance->fd,NULL,NULL,SOCK_CLOEXEC);
      if (client<0) {
         if (errno==EINTR) continue;
         return ECORE_CALLBACK_RENEW;
      }
      struct timeval timeout={0,250*1000};
      setsockopt(client,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof timeout);
      char buffer[64];
      ssize_t got;
      do got=read(client,buffer,sizeof buffer);
      while (got<0 && errno==EINTR);
      close(client);
      if (got>0 && instance->activate) instance->activate(instance->data);
   }
}

int eflmail_instance_start(const char *application,const char *display,
   Eflmail_Instance_Activate activate,void *data,Eflmail_Instance **instance,
   char **error)
{
   if (error) *error=NULL;
   if (instance) *instance=NULL;
   if (!instance) return fail(error,"Single-instance output pointer is required.");
   struct sockaddr_un address;
   socklen_t length=0;
   if (address_build(application,display,&address,&length,error)) return -1;

   int sent=send_activation(&address,length,error);
   if (sent<0) return -1;
   if (sent>0) return 0;

   int fd=socket(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC|SOCK_NONBLOCK,0);
   if (fd<0) return fail(error,"Could not create the single-instance socket: %s.",strerror(errno));
   if (bind(fd,(const struct sockaddr *)&address,length)<0) {
      int saved=errno;
      close(fd);
      if (saved==EADDRINUSE) {
         /* The owner may still be between bind() and listen(). */
         for (int attempt=0;attempt<20;attempt++) {
            delay_startup();
            int sent=send_activation(&address,length,error);
            if (sent>0) return 0;
            if (sent<0) return -1;
         }
         return fail(error,"Another eflmail instance owns the session but did not accept activation.");
      }
      return fail(error,"Could not own the single-instance socket: %s.",strerror(saved));
   }
   if (listen(fd,4)<0) {
      int saved=errno;
      close(fd);
      return fail(error,"Could not listen on the single-instance socket: %s.",strerror(saved));
   }
   Eflmail_Instance *created=calloc(1,sizeof *created);
   if (!created) {
      close(fd);
      return fail(error,"Could not allocate the single-instance state.");
   }
   created->fd=fd;
   created->activate=activate;
   created->data=data;
   created->handler=ecore_main_fd_handler_add(fd,ECORE_FD_READ,activation_received,
      created,NULL,NULL);
   if (!created->handler) {
      close(fd);
      free(created);
      return fail(error,"Could not register the activation handler.");
   }
   *instance=created;
   return 1;
}

void eflmail_instance_free(Eflmail_Instance *instance)
{
   if (!instance) return;
   if (instance->handler) ecore_main_fd_handler_del(instance->handler);
   if (instance->fd>=0) close(instance->fd);
   free(instance);
}
