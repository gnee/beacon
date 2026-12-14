#include "feed.h"
#include <Ecore.h>
#include <Eina.h>
#include <curl/curl.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>

typedef struct {
   struct Eflmail_Feed *owner; /* accessed only by the main loop */
   Ecore_Thread *thread;
   atomic_bool cancelled;
   char *url, *ca, *error;
   long timeout;
   Eina_Strbuf *bytes;
   Eflmail_Calendar *model;
   int oversized;
} Feed_Job;
struct Eflmail_Feed {
   Feed_Job *job;
   void (*done)(void *, Eflmail_Calendar *, const char *);
   void *data;
};
static size_t receive(char *ptr, size_t size, size_t count, void *data)
{
   Feed_Job *j = data;
   if (atomic_load(&j->cancelled) || (count && size > SIZE_MAX/count)) return 0;
   size_t n = size*count;
   if (n > EFLMAIL_CALENDAR_LIMIT-eina_strbuf_length_get(j->bytes)) { j->oversized = 1; return 0; }
   return eina_strbuf_append_length(j->bytes,ptr,n) ? n : 0;
}
static int progress(void *data, curl_off_t total, curl_off_t now, curl_off_t up_total, curl_off_t up_now)
{
   (void)total; (void)now; (void)up_total; (void)up_now;
   return atomic_load(&((Feed_Job *)data)->cancelled);
}
static void work(void *data, Ecore_Thread *thread)
{
   Feed_Job *j = data; (void)thread;
   CURL *curl = curl_easy_init();
   if (!curl) { j->error = strdup("Could not initialize feed transfer"); return; }
   curl_easy_setopt(curl,CURLOPT_URL,j->url);
   curl_easy_setopt(curl,CURLOPT_PROTOCOLS_STR,"http,https");
   curl_easy_setopt(curl,CURLOPT_REDIR_PROTOCOLS_STR,"https");
   curl_easy_setopt(curl,CURLOPT_FOLLOWLOCATION,1L); curl_easy_setopt(curl,CURLOPT_MAXREDIRS,3L);
   curl_easy_setopt(curl,CURLOPT_TIMEOUT_MS,j->timeout); curl_easy_setopt(curl,CURLOPT_CONNECTTIMEOUT_MS,j->timeout);
   curl_easy_setopt(curl,CURLOPT_NOSIGNAL,1L);
   curl_easy_setopt(curl,CURLOPT_SSL_VERIFYPEER,1L); curl_easy_setopt(curl,CURLOPT_SSL_VERIFYHOST,2L);
   if (j->ca) curl_easy_setopt(curl,CURLOPT_CAINFO,j->ca);
   curl_easy_setopt(curl,CURLOPT_WRITEFUNCTION,receive); curl_easy_setopt(curl,CURLOPT_WRITEDATA,j);
   curl_easy_setopt(curl,CURLOPT_NOPROGRESS,0L); curl_easy_setopt(curl,CURLOPT_XFERINFOFUNCTION,progress);
   curl_easy_setopt(curl,CURLOPT_XFERINFODATA,j); curl_easy_setopt(curl,CURLOPT_USERAGENT,"eflmail/0.1");
   CURLcode result = curl_easy_perform(curl); long status = 0;
   curl_easy_getinfo(curl,CURLINFO_RESPONSE_CODE,&status); curl_easy_cleanup(curl);
   if (result != CURLE_OK || status != 200) {
      j->error = strdup(j->oversized ? "Feed exceeds 1 MiB limit" :
                        result == CURLE_OPERATION_TIMEDOUT ? "Feed request timed out" :
                        result == CURLE_PEER_FAILED_VERIFICATION ? "Feed TLS verification failed" :
                        result != CURLE_OK ? "Feed retrieval failed" : "Feed HTTP request rejected");
      return;
   }
   j->model = calloc(1,sizeof *j->model);
   if (!j->model) { j->error = strdup("Out of memory"); return; }
   if (eflmail_calendar_parse(eina_strbuf_string_get(j->bytes),eina_strbuf_length_get(j->bytes),j->model,&j->error)) {
      free(j->model); j->model = NULL;
   } else j->model->read_only = 1; /* Remote resources are never written. */
}
static void complete(void *data, Ecore_Thread *thread)
{
   Feed_Job *j = data; (void)thread;
   if (j->owner) {
      Eflmail_Feed *f = j->owner; f->job = NULL;
      if (f->done) {
         f->done(f->data,j->model,j->error); j->model = NULL;
      }
   }
   if (j->model) { eflmail_calendar_clear(j->model); free(j->model); }
   eina_strbuf_free(j->bytes); free(j->url); free(j->ca); free(j->error); free(j);
   curl_global_cleanup();
}
Eflmail_Feed *eflmail_feed_new(const char *url, double timeout, const char *ca,
   void (*done)(void *, Eflmail_Calendar *, const char *), void *data, char **error)
{
   *error = NULL;
   const char *host = url && !strncmp(url,"https://",8) ? url+8 : url && !strncmp(url,"http://",7) ? url+7 : NULL;
   if (!host || !*host || strlen(url)>4096 || timeout <= 0 || !isfinite(timeout) || timeout>120 ||
       strcspn(host,"@\r\n\t ") < strcspn(host,"/?#")) {
      *error = strdup("Use an HTTP(S) feed URL without embedded credentials"); return NULL;
   }
   if (curl_global_init(CURL_GLOBAL_DEFAULT)) { *error = strdup("Could not initialize HTTP client"); return NULL; }
   Eflmail_Feed *f = calloc(1,sizeof *f); Feed_Job *j = calloc(1,sizeof *j);
   if (!f || !j) { free(f); free(j); curl_global_cleanup(); return NULL; }
   j->url = strdup(url); j->ca = ca ? strdup(ca) : NULL; j->bytes = eina_strbuf_new(); j->owner = f;
   j->timeout = (long)(timeout*1000); if (!j->timeout) j->timeout = 1;
   atomic_init(&j->cancelled,0); f->done = done; f->data = data; f->job = j;
   if (!j->url || (ca && !j->ca) || !j->bytes) {
      j->owner = NULL; complete(j,NULL); free(f); return NULL;
   }
   j->thread = ecore_thread_run(work,complete,complete,j);
   if (!j->thread) { j->owner = NULL; complete(j,NULL); free(f); return NULL; }
   return f;
}
void eflmail_feed_free(Eflmail_Feed *f)
{
   if (!f) return;
   if (f->job) {
      f->job->owner = NULL; atomic_store(&f->job->cancelled,1); ecore_thread_cancel(f->job->thread);
   }
   free(f);
}
