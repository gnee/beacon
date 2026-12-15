#define _GNU_SOURCE
#include "notify.h"
#include <Eldbus.h>
#include <glib.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define NOTIFY_STATE_NAME "notifications.seen"
#define NOTIFY_STATE_HEADER "eflmail-notify 1\n"
#define NOTIFY_STATE_MAX (512u * 1024u)
#define NOTIFY_FIELD_MAX 4096u

typedef struct {
   Eflmail_Notify *notify;
   unsigned id;
   int claimed;
   Eldbus_Pending *sent;      /* live request; cancelled when freed */
   char *account_id, *mailbox, *uid;
} Pending;

struct _Eflmail_Notify {
   int dirfd;
   GHashTable *seen;          /* key -> key, owned by order */
   GQueue order;              /* char * keys, oldest first */
   Eflmail_Notify_Open open;
   void *open_data;
   Eflmail_Notify_Deliver deliver;
   void *deliver_data;
   Eldbus_Connection *connection;
   Eldbus_Object *object;
   Eldbus_Proxy *proxy;
   Eldbus_Signal_Handler *action_handler, *closed_handler;
   GHashTable *pending;       /* notification id -> Pending, owned by table */
   GList *inflight;           /* Pending waiting for a Notify reply */
   int dirty;                 /* recorded events not yet saved to disk */
};

static int fail(char **error,const char *message)
{
   if (error && !*error) *error=g_strdup(message);
   return -1;
}

static void pending_free(void *data)
{
   Pending *pending=data;
   if (!pending) return;
   g_free(pending->account_id);
   g_free(pending->mailbox);
   g_free(pending->uid);
   g_free(pending);
}

static int private_directory(const char *path)
{
   if (!path || *path!='/') return -1;
   int fd=open(path,O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW);
   struct stat st;
   if (fd>=0 && !fstat(fd,&st) && st.st_uid==getuid() && !(st.st_mode&0077)) return fd;
   if (fd>=0) close(fd);
   return -1;
}

static void remember(Eflmail_Notify *notify,char *key)
{
   while (g_queue_get_length(&notify->order)>=EFLMAIL_NOTIFY_SEEN_MAX) {
      char *old=g_queue_pop_head(&notify->order);
      g_hash_table_remove(notify->seen,old);
      g_free(old);
   }
   g_hash_table_add(notify->seen,key);
   g_queue_push_tail(&notify->order,key);
}

static int load_state(Eflmail_Notify *notify,char **error)
{
   int fd=openat(notify->dirfd,NOTIFY_STATE_NAME,O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);
   if (fd<0 && errno==ENOENT) return 0;
   if (fd<0) return fail(error,"Notification history is unavailable.");
   struct stat st;
   if (fstat(fd,&st) || !S_ISREG(st.st_mode) || st.st_uid!=getuid() ||
       (st.st_mode&0077) || st.st_nlink!=1 || st.st_size<1 ||
       (uint64_t)st.st_size>NOTIFY_STATE_MAX) {
      close(fd); return fail(error,"Notification history has unsafe permissions or size.");
   }
   size_t size=(size_t)st.st_size,have=0; char *text=g_malloc(size+1); int bad=!text;
   while (!bad && have<size) {
      ssize_t got=read(fd,text+have,size-have);
      if (got<=0) bad=1; else have+=(size_t)got;
   }
   char extra;
   if (!bad && read(fd,&extra,1)!=0) bad=1;
   close(fd);
   if (bad) { g_free(text); return fail(error,"Notification history could not be read."); }
   text[size]=0;
   if (memchr(text,0,size) || strncmp(text,NOTIFY_STATE_HEADER,strlen(NOTIFY_STATE_HEADER))) {
      g_free(text); return fail(error,"Notification history is invalid.");
   }
   char *line=text+strlen(NOTIFY_STATE_HEADER);
   while (*line) {
      char *end=strchr(line,'\n');
      size_t length=end ? (size_t)(end-line) : strlen(line);
      if (length!=64) { g_free(text); return fail(error,"Notification history is invalid."); }
      for (size_t i=0;i<length;i++)
         if (!g_ascii_isxdigit((unsigned char)line[i])) {
            g_free(text); return fail(error,"Notification history is invalid.");
         }
      char *key=g_strndup(line,length);
      if (!g_hash_table_contains(notify->seen,key)) {
         if (g_queue_get_length(&notify->order)>=EFLMAIL_NOTIFY_SEEN_MAX) {
            g_free(key); g_free(text); return fail(error,"Notification history exceeds its limit.");
         }
         g_hash_table_add(notify->seen,key);
         g_queue_push_tail(&notify->order,key);
      } else g_free(key);
      if (!end) break;
      line=end+1;
   }
   g_free(text);
   return 0;
}

static int save_state(Eflmail_Notify *notify,char **error)
{
   GString *out=g_string_new(NOTIFY_STATE_HEADER);
   for (GList *node=notify->order.head;node;node=node->next)
      g_string_append_printf(out,"%s\n",(const char *)node->data);
   char *uuid=g_uuid_string_random();
   char *temporary=uuid ? g_strdup_printf(".notifications-%s.tmp",uuid) : NULL;
   g_free(uuid);
   if (!temporary) { g_string_free(out,TRUE); return fail(error,"Notification history could not be saved."); }
   int fd=openat(notify->dirfd,temporary,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC|O_NOFOLLOW,0600);
   int bad=fd<0; size_t have=0;
   while (!bad && have<out->len) {
      ssize_t written=write(fd,out->str+have,out->len-have);
      if (written<=0) bad=1; else have+=(size_t)written;
   }
   if (!bad && fsync(fd)) bad=1;
   if (fd>=0 && close(fd)) bad=1;
   if (!bad && renameat(notify->dirfd,temporary,notify->dirfd,NOTIFY_STATE_NAME)) bad=1;
   if (bad) unlinkat(notify->dirfd,temporary,0);
   g_free(temporary); g_string_free(out,TRUE);
   if (bad) return fail(error,"Notification history could not be saved.");
   return 0;
}

static int field(const char *value,size_t maximum,int required)
{
   if (!value) return !required;
   if (required && !*value) return 0;
   return strlen(value)<=maximum;
}

static int validate(const Eflmail_Notify_Message *message)
{
   if (!message || !field(message->account_id,256,1) ||
       !field(message->mailbox,NOTIFY_FIELD_MAX,1) ||
       !field(message->account_label,16384,0) ||
       !field(message->sender,16384,0) ||
       !field(message->subject,16384,0) ||
       !field(message->message_id,2048,0)) return 0;
   if (message->uid && *message->uid) return strlen(message->uid)<=64;
   return field(message->message_id,2048,1);
}

static void append_field(GString *key,const char *value)
{
   g_string_append_printf(key,":%zu:",strlen(value));
   g_string_append(key,value);
}

static char *identity(const Eflmail_Notify_Message *message)
{
   GString *key=g_string_new("eflmail:notify:v1");
   append_field(key,message->account_id);
   append_field(key,message->mailbox);
   g_string_append_printf(key,":%u",message->uidvalidity);
   if (message->uid && *message->uid) {
      g_string_append(key,":uid"); append_field(key,message->uid);
   } else {
      g_string_append(key,":mid"); append_field(key,message->message_id);
   }
   char *hash=g_compute_checksum_for_string(G_CHECKSUM_SHA256,key->str,-1);
   g_string_free(key,TRUE);
   return hash;
}

static char *display_text(const char *text,const char *fallback,size_t maximum)
{
   char *value=(text && *text) ? g_utf8_make_valid(text,-1) : g_strdup(fallback);
   if (!value) value=g_strdup(fallback);
   if (!value) return NULL;
   for (char *p=value;*p;p++)
      if ((unsigned char)*p<32 || (unsigned char)*p==127) *p=' ';
   g_strstrip(value);
   if (!*value) { g_free(value); return g_strdup(fallback); }
   if (strlen(value)>maximum) {
      size_t n=maximum;
      while (n && ((unsigned char)value[n]&0xc0)==0x80) n--;
      value[n]=0;
   }
   return value;
}

static void action_signal(void *data,const Eldbus_Message *message)
{
   Eflmail_Notify *notify=data;
   unsigned id=0; const char *action=NULL;
   if (!eldbus_message_arguments_get(message,"us",&id,&action) || !action) return;
   Pending *pending=g_hash_table_lookup(notify->pending,GUINT_TO_POINTER(id));
   if (!pending || strcmp(action,"default")) return;
   /* Steal and free the entry before the external callback: open() may
    * destroy the whole notifier, so nothing owned by it may be touched
    * afterwards. */
   char *account_id=pending->account_id,*mailbox=pending->mailbox,*uid=pending->uid;
   pending->account_id=pending->mailbox=pending->uid=NULL;
   g_hash_table_steal(notify->pending,GUINT_TO_POINTER(id));
   pending_free(pending);
   if (notify->open) notify->open(notify->open_data,account_id,mailbox,uid);
   g_free(account_id); g_free(mailbox); g_free(uid);
}

static void closed_signal(void *data,const Eldbus_Message *message)
{
   Eflmail_Notify *notify=data;
   unsigned id=0,reason=0;
   if (!eldbus_message_arguments_get(message,"uu",&id,&reason)) return;
   (void)reason;
   g_hash_table_remove(notify->pending,GUINT_TO_POINTER(id));
}

static void reply_callback(void *data,const Eldbus_Message *message,Eldbus_Pending *pending)
{
   Pending *entry=data;
   (void)pending;
   if (!entry) return;
   entry->notify->inflight=g_list_remove(entry->notify->inflight,entry);
   entry->claimed=1;
   entry->sent=NULL; /* the reply was dispatched; the handle must not be cancelled */
   const char *name=NULL,*text=NULL;
   unsigned id=0;
   if (eldbus_message_error_get(message,&name,&text) ||
       !eldbus_message_arguments_get(message,"u",&id) || !id) {
      pending_free(entry); return;
   }
   entry->id=id;
   g_hash_table_replace(entry->notify->pending,GUINT_TO_POINTER(id),entry);
}

static int transport(Eflmail_Notify *notify)
{
   if (notify->proxy) return 0;
   if (!g_getenv("DBUS_SESSION_BUS_ADDRESS")) return -1;
   notify->connection=eldbus_connection_get(ELDBUS_CONNECTION_TYPE_SESSION);
   if (!notify->connection) return -1;
   notify->object=eldbus_object_get(notify->connection,"org.freedesktop.Notifications",
      "/org/freedesktop/Notifications");
   if (notify->object) notify->proxy=eldbus_proxy_get(notify->object,
      "org.freedesktop.Notifications");
   if (notify->proxy) {
      notify->action_handler=eldbus_proxy_signal_handler_add(notify->proxy,
         "ActionInvoked",action_signal,notify);
      notify->closed_handler=eldbus_proxy_signal_handler_add(notify->proxy,
         "NotificationClosed",closed_signal,notify);
   }
   if (!notify->proxy || !notify->action_handler || !notify->closed_handler) {
      if (notify->action_handler) eldbus_signal_handler_unref(notify->action_handler);
      if (notify->closed_handler) eldbus_signal_handler_unref(notify->closed_handler);
      if (notify->proxy) eldbus_proxy_unref(notify->proxy);
      if (notify->object) eldbus_object_unref(notify->object);
      if (notify->connection) eldbus_connection_unref(notify->connection);
      notify->action_handler=notify->closed_handler=NULL;
      notify->proxy=NULL; notify->object=NULL; notify->connection=NULL;
      return -1;
   }
   return 0;
}

static int default_deliver(void *data,const Eflmail_Notify_Message *message,unsigned *id)
{
   Eflmail_Notify *notify=data;
   if (id) *id=0;
   if (transport(notify)) return -1;
   char *summary=display_text(message->sender,"New message",512);
   char *subject=display_text(message->subject,"(no subject)",1024);
   char *account=display_text(message->account_label ? message->account_label :
      message->account_id,message->account_id,256);
   /* Notification daemons commonly render pango/HTML markup: escape every
    * untrusted fragment so a subject cannot inject formatting or links. */
   char *summary_markup=g_markup_escape_text(summary ? summary : "",-1);
   char *subject_markup=g_markup_escape_text(subject ? subject : "",-1);
   char *account_markup=g_markup_escape_text(account ? account : "",-1);
   g_free(summary); g_free(subject); g_free(account);
   char *body=g_strdup_printf("%s\n%s",subject_markup ? subject_markup : "",
      account_markup ? account_markup : "");
   summary=summary_markup; subject=subject_markup; account=account_markup;
   Eldbus_Message *msg=eldbus_message_method_call_new("org.freedesktop.Notifications",
      "/org/freedesktop/Notifications","org.freedesktop.Notifications","Notify");
   if (!msg) { g_free(summary); g_free(subject); g_free(account); g_free(body); return -1; }
   Eldbus_Message_Iter *iter=eldbus_message_iter_get(msg);
   int bad=!iter ||
      !eldbus_message_iter_basic_append(iter,'s',"eflmail") ||
      !eldbus_message_iter_basic_append(iter,'u',0u) ||
      !eldbus_message_iter_basic_append(iter,'s',"mail-unread") ||
      !eldbus_message_iter_basic_append(iter,'s',summary ? summary : "New message") ||
      !eldbus_message_iter_basic_append(iter,'s',body ? body : "");
   g_free(summary); g_free(subject); g_free(account); g_free(body);
   if (!bad) {
      Eldbus_Message_Iter *actions=eldbus_message_iter_container_new(iter,'a',"s");
      bad=!actions ||
         !eldbus_message_iter_basic_append(actions,'s',"default") ||
         !eldbus_message_iter_basic_append(actions,'s',"Open") ||
         !eldbus_message_iter_container_close(iter,actions);
   }
   if (!bad) {
      Eldbus_Message_Iter *hints=eldbus_message_iter_container_new(iter,'a',"{sv}");
      bad=!hints;
      if (!bad) {
         Eldbus_Message_Iter *entry=eldbus_message_iter_container_new(hints,'e',NULL);
         bad=!entry || !eldbus_message_iter_basic_append(entry,'s',"suppress-sound");
         if (!bad) {
            Eldbus_Message_Iter *variant=eldbus_message_iter_container_new(entry,'v',"b");
            bad=!variant || !eldbus_message_iter_basic_append(variant,'b',(int)1) ||
               !eldbus_message_iter_container_close(entry,variant);
         }
         if (!bad) bad=!eldbus_message_iter_container_close(hints,entry);
      }
      if (!bad) {
         Eldbus_Message_Iter *entry=eldbus_message_iter_container_new(hints,'e',NULL);
         bad=!entry || !eldbus_message_iter_basic_append(entry,'s',"desktop-entry");
         if (!bad) {
            Eldbus_Message_Iter *variant=eldbus_message_iter_container_new(entry,'v',"s");
            bad=!variant || !eldbus_message_iter_basic_append(variant,'s',"eflmail") ||
               !eldbus_message_iter_container_close(entry,variant);
         }
         if (!bad) bad=!eldbus_message_iter_container_close(hints,entry);
      }
      if (!bad) bad=!eldbus_message_iter_container_close(iter,hints);
   }
   if (!bad) bad=!eldbus_message_iter_basic_append(iter,'i',(int32_t)-1);
   if (bad) { eldbus_message_unref(msg); return -1; }
   Pending *entry=g_new0(Pending,1);
   entry->notify=notify;
   entry->account_id=g_strdup(message->account_id);
   entry->mailbox=g_strdup(message->mailbox);
   entry->uid=g_strdup(message->uid && *message->uid ? message->uid : message->message_id);
   if (!entry->account_id || !entry->mailbox || !entry->uid) {
      pending_free(entry); eldbus_message_unref(msg); return -1;
   }
   eldbus_message_ref(msg);
   Eldbus_Pending *sent=eldbus_connection_send(notify->connection,msg,reply_callback,entry,-1);
   eldbus_message_unref(msg);
   if (!sent) { pending_free(entry); return -1; }
   if (!entry->claimed) {
      /* Keep the handle: eflmail_notify_free() must cancel a request whose
       * reply has not arrived, because the shared session connection can
       * outlive this object. */
      entry->sent=sent;
      notify->inflight=g_list_prepend(notify->inflight,entry);
   }
   return 0;
}

static int deliver(Eflmail_Notify *notify,const Eflmail_Notify_Message *message)
{
   unsigned id=0;
   if (notify->deliver) return notify->deliver(notify->deliver_data,message,&id);
   return default_deliver(notify,message,&id);
}

Eflmail_Notify *eflmail_notify_new(const char *state_directory,
   Eflmail_Notify_Open open,void *open_data,char **error)
{
   if (error) *error=NULL;
   int dirfd=private_directory(state_directory);
   if (dirfd<0) {
      fail(error,"Notification state needs a private absolute directory.");
      return NULL;
   }
   Eflmail_Notify *notify=g_new0(Eflmail_Notify,1);
   notify->dirfd=dirfd;
   notify->open=open;
   notify->open_data=open_data;
   notify->seen=g_hash_table_new(g_str_hash,g_str_equal);
   notify->pending=g_hash_table_new_full(g_direct_hash,g_direct_equal,NULL,pending_free);
   g_queue_init(&notify->order);
   if (load_state(notify,error)) { eflmail_notify_free(notify); return NULL; }
   return notify;
}

int eflmail_notify_arrival(Eflmail_Notify *notify,
   const Eflmail_Notify_Message *message,int initial_sync,char **error)
{
   if (error) *error=NULL;
   if (!notify || !validate(message)) {
      return fail(error,"Notification needs an account, mailbox and message identity.");
   }
   char *key=identity(message);
   if (!key) return fail(error,"Notification identity could not be prepared.");
   if (g_hash_table_contains(notify->seen,key)) { g_free(key); return 0; }
   remember(notify,key);
   if (initial_sync) {
      /* A header backfill arrives in bulk on the main loop: record the batch
       * in memory and let eflmail_notify_settle() persist it once, instead of
       * rewriting and fsyncing the state file for every message. */
      notify->dirty=1;
      return 0;
   }
   if (save_state(notify,error)) return -1;
   notify->dirty=0;
   if (deliver(notify,message)) {
      return fail(error,"Notification delivery failed. The message stays recorded.");
   }
   return 1;
}

void eflmail_notify_set_deliver(Eflmail_Notify *notify,
   Eflmail_Notify_Deliver deliver,void *data)
{
   if (!notify) return;
   notify->deliver=deliver;
   notify->deliver_data=deliver ? data : NULL;
}

/* Persist the history recorded during an initial-sync backfill. Call once
 * when the backfill ends: one atomic write and one fsync instead of one per
 * message. Returns 0 when nothing was pending or the save succeeded. */
int eflmail_notify_settle(Eflmail_Notify *notify,char **error)
{
   if (error) *error=NULL;
   if (!notify) return fail(error,"No notification state to persist.");
   if (!notify->dirty) return 0;
   if (save_state(notify,error)) return -1;
   notify->dirty=0;
   return 0;
}

void eflmail_notify_free(Eflmail_Notify *notify)
{
   if (!notify) return;
   if (notify->action_handler) eldbus_signal_handler_unref(notify->action_handler);
   if (notify->closed_handler) eldbus_signal_handler_unref(notify->closed_handler);
   if (notify->proxy) eldbus_proxy_unref(notify->proxy);
   if (notify->object) eldbus_object_unref(notify->object);
   if (notify->connection) eldbus_connection_unref(notify->connection);
   /* The shared session connection can outlive this object: cancel requests
    * whose replies have not arrived so reply_callback never runs on freed
    * data. Claimed entries were dispatched and hold no live handle. */
   for (GList *node=notify->inflight;node;node=node->next) {
      Pending *entry=node->data;
      if (entry->sent) eldbus_pending_cancel(entry->sent);
   }
   if (notify->dirty) { /* best effort: keep the dedupe history across restarts */
      char *ignored=NULL;
      save_state(notify,&ignored);
      g_free(ignored);
   }
   if (notify->pending) g_hash_table_destroy(notify->pending);
   for (GList *node=notify->inflight;node;node=node->next) pending_free(node->data);
   g_list_free(notify->inflight);
   if (notify->seen) g_hash_table_destroy(notify->seen);
   g_queue_clear_full(&notify->order,g_free);
   if (notify->dirfd>=0) close(notify->dirfd);
   g_free(notify);
}
