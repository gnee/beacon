#define _GNU_SOURCE
#include "attachment.h"
#include <errno.h>
#include <fcntl.h>
#include <glib.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

static void set_error(char **error, const char *text)
{
   if (error && !*error) *error = strdup(text);
}

int eflmail_attachment_name_valid(const char *name)
{
   if (!name || !*name) return 0;
   size_t n = strlen(name);
   if (n > EFLMAIL_ATTACHMENT_NAME_MAX || !g_utf8_validate(name, (gssize)n, NULL)) return 0;
   if (!strcmp(name, ".") || !strcmp(name, "..")) return 0;
   for (const unsigned char *p = (const unsigned char *)name; *p; p++)
      if (*p < 32 || *p == 127 || *p == '/' || *p == '\\') return 0;
   return 1;
}

int eflmail_attachment_type_valid(const char *type)
{
   if (!type || !*type) return 0;
   if (strlen(type) > EFLMAIL_ATTACHMENT_TYPE_MAX) return 0;
   const char *slash = strchr(type, '/');
   if (!slash || slash == type || !slash[1] || strchr(slash + 1, '/')) return 0;
   for (const unsigned char *p = (const unsigned char *)type; *p; p++) {
      if (*p == '/') continue;
      if (!((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') ||
            (*p >= '0' && *p <= '9') || strchr("!#$&^_.+-", *p))) return 0;
   }
   return 1;
}

int eflmail_attachment_valid(const Eflmail_Attachment *a)
{
   if (!a || !eflmail_attachment_name_valid(a->name) || !eflmail_attachment_type_valid(a->type) ||
       a->length > EFLMAIL_ATTACHMENT_FILE_MAX || (a->length && !a->data)) return 0;
   return 1;
}

int eflmail_attachment_list_valid(const Eflmail_Attachment *list, size_t count)
{
   if (!count) return 1;
   if (!list || count > EFLMAIL_ATTACHMENT_MAX) return 0;
   size_t total = 0;
   for (size_t i = 0; i < count; i++) {
      if (!eflmail_attachment_valid(&list[i])) return 0;
      if (list[i].length > EFLMAIL_ATTACHMENT_TOTAL_MAX - total) return 0;
      total += list[i].length;
   }
   return 1;
}

void eflmail_attachment_clear(Eflmail_Attachment *a)
{
   if (!a) return;
   free(a->name); free(a->type); free(a->cid); free(a->data);
   memset(a, 0, sizeof *a);
}

void eflmail_attachment_list_clear(Eflmail_Attachment *list, size_t count)
{
   if (!list) return;
   for (size_t i = 0; i < count; i++) eflmail_attachment_clear(&list[i]);
   free(list);
}

static int copy_one(Eflmail_Attachment *dst, const Eflmail_Attachment *src)
{
   memset(dst, 0, sizeof *dst);
   dst->name = strdup(src->name);
   dst->type = strdup(src->type);
   if (src->length) {
      dst->data = malloc(src->length);
      if (dst->data) memcpy(dst->data, src->data, src->length);
   }
   dst->length = src->length;
   if (!dst->name || !dst->type || (src->length && !dst->data)) {
      eflmail_attachment_clear(dst);
      return -1;
   }
   return 0;
}

int eflmail_attachment_list_copy(Eflmail_Attachment **out, size_t *out_count,
   const Eflmail_Attachment *list, size_t count)
{
   if (!out || !out_count || !eflmail_attachment_list_valid(list, count)) return -1;
   *out = NULL; *out_count = 0;
   if (!count) return 0;
   Eflmail_Attachment *copy = calloc(count, sizeof *copy);
   if (!copy) return -1;
   for (size_t i = 0; i < count; i++)
      if (copy_one(&copy[i], &list[i])) {
         eflmail_attachment_list_clear(copy, count);
         return -1;
      }
   *out = copy; *out_count = count;
   return 0;
}

int eflmail_attachment_list_equal(const Eflmail_Attachment *a, size_t an,
   const Eflmail_Attachment *b, size_t bn)
{
   if (an != bn) return 0;
   if (!an) return 1;
   if (!a || !b) return 0;
   for (size_t i = 0; i < an; i++) {
      if (a[i].length != b[i].length || !a[i].name || !b[i].name || !a[i].type || !b[i].type) return 0;
      if (strcmp(a[i].name, b[i].name) || strcmp(a[i].type, b[i].type)) return 0;
      if (a[i].length && (!a[i].data || !b[i].data || memcmp(a[i].data, b[i].data, a[i].length))) return 0;
   }
   return 1;
}

char *eflmail_attachment_mime_parameter(const char *name)
{
   if (!name) return NULL;
   static const char hex[] = "0123456789ABCDEF";
   size_t n = strlen(name);
   if (n > (SIZE_MAX - 1) / 3) return NULL;
   char *out = malloc(n * 3 + 1);
   if (!out) return NULL;
   size_t used = 0;
   for (const unsigned char *p = (const unsigned char *)name; *p; p++) {
      if ((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') ||
          (*p >= '0' && *p <= '9') || strchr("!#$&+-.^_`|~", *p)) out[used++] = (char)*p;
      else {
         out[used++] = '%';
         out[used++] = hex[*p >> 4];
         out[used++] = hex[*p & 15];
      }
   }
   out[used] = 0;
   return out;
}

char *eflmail_attachment_type_for_name(const char *name)
{
   const char *dot = name ? strrchr(name, '.') : NULL;
   const char *type = "application/octet-stream";
   if (dot && dot[1]) {
      static const struct { const char *extension, *type; } types[] = {
         {"txt", "text/plain"}, {"text", "text/plain"}, {"csv", "text/csv"},
         {"html", "text/html"}, {"htm", "text/html"}, {"xml", "application/xml"},
         {"json", "application/json"}, {"pdf", "application/pdf"},
         {"png", "image/png"}, {"jpg", "image/jpeg"}, {"jpeg", "image/jpeg"},
         {"gif", "image/gif"}, {"webp", "image/webp"}, {"svg", "image/svg+xml"},
         {"zip", "application/zip"}, {"gz", "application/gzip"},
         {"tar", "application/x-tar"}, {"doc", "application/msword"},
         {"docx", "application/vnd.openxmlformats-officedocument.wordprocessingml.document"},
         {"xls", "application/vnd.ms-excel"},
         {"xlsx", "application/vnd.openxmlformats-officedocument.spreadsheetml.sheet"},
         {"ppt", "application/vnd.ms-powerpoint"},
         {"pptx", "application/vnd.openxmlformats-officedocument.presentationml.presentation"},
         {"odt", "application/vnd.oasis.opendocument.text"},
         {"ods", "application/vnd.oasis.opendocument.spreadsheet"},
         {"mp3", "audio/mpeg"}, {"ogg", "audio/ogg"}, {"opus", "audio/opus"},
         {"mp4", "video/mp4"}, {"webm", "video/webm"},
      };
      for (size_t i = 0; i < G_N_ELEMENTS(types); i++)
         if (!strcasecmp(dot + 1, types[i].extension)) { type = types[i].type; break; }
   }
   return strdup(type);
}

static char *display_name(const char *path)
{
   const char *base = path ? path : "";
   for (const char *p = base; *p; p++) if (*p == '/' || *p == '\\') base = p + 1;
   if (!*base || !strcmp(base, ".") || !strcmp(base, "..")) return NULL;
   if (!g_utf8_validate(base, -1, NULL)) return NULL;
   char *name = strdup(base);
   if (!name) return NULL;
   for (char *p = name; *p; p++) if ((unsigned char)*p < 32 || (unsigned char)*p == 127) *p = '_';
   size_t n = strlen(name);
   if (n > EFLMAIL_ATTACHMENT_NAME_MAX) {
      n = EFLMAIL_ATTACHMENT_NAME_MAX;
      while (n && ((unsigned char)name[n] & 0xc0) == 0x80) n--;
      name[n] = 0;
   }
   if (!*name || !eflmail_attachment_name_valid(name)) { free(name); return NULL; }
   return name;
}

int eflmail_attachment_file_read(const char *path, Eflmail_Attachment *out, char **error)
{
   if (error) *error = NULL;
   if (!path || !out) return -1;
   memset(out, 0, sizeof *out);
   int fd = open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
   if (fd < 0) {
      set_error(error, errno == ELOOP ? "Refusing an attachment that is a symbolic link" :
         "Could not open the attachment file");
      return -1;
   }
   struct stat st;
   if (fstat(fd, &st)) { set_error(error, "Could not inspect the attachment file"); close(fd); return -1; }
   if (!S_ISREG(st.st_mode)) { set_error(error, "Attachment must be a regular file"); close(fd); return -1; }
   if (st.st_size < 0 || (uintmax_t)st.st_size > EFLMAIL_ATTACHMENT_FILE_MAX) {
      char text[96];
      snprintf(text, sizeof text, "Attachment exceeds the %u MiB per-file limit",
         EFLMAIL_ATTACHMENT_FILE_MAX / (1024u * 1024u));
      set_error(error, text); close(fd); return -1;
   }
   size_t size = (size_t)st.st_size;
   unsigned char *data = size ? malloc(size) : NULL;
   if (size && !data) { set_error(error, "Out of memory reading the attachment"); close(fd); return -1; }
   size_t used = 0;
   while (used < size) {
      ssize_t n = read(fd, data + used, size - used);
      if (n < 0 && errno == EINTR) continue;
      if (n <= 0) break;
      used += (size_t)n;
   }
   unsigned char extra;
   ssize_t more;
   do more = read(fd, &extra, 1); while (more < 0 && errno == EINTR);
   close(fd);
   if (used != size || more != 0) {
      free(data);
      set_error(error, used != size ? "Could not read the whole attachment file" :
         "Attachment changed while it was being read");
      return -1;
   }
   char *name = display_name(path);
   char *type = name ? eflmail_attachment_type_for_name(name) : NULL;
   if (!name || !type) { free(name); free(type); free(data); set_error(error, "Invalid attachment filename"); return -1; }
   out->name = name; out->type = type; out->data = data; out->length = size;
   return 0;
}
