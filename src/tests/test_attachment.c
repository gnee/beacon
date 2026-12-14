#define _GNU_SOURCE
#include "../attachment.h"
#include "../encoding.h"
#include <assert.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void encode_case(const char *text, size_t length, const char *expected)
{
   char *encoded = eflmail_base64_encode((const unsigned char *)text, length);
   assert(encoded && !strcmp(encoded, expected));
   unsigned char *decoded = (unsigned char *)1;
   size_t decoded_length = 99;
   assert(!eflmail_base64_decode(encoded, strlen(encoded), &decoded, &decoded_length));
   assert(decoded_length == length);
   if (length) assert(decoded && !memcmp(decoded, text, length));
   else assert(!decoded);
   free(decoded);
   free(encoded);
}

static void rejected_base64(const char *text)
{
   unsigned char *decoded = (unsigned char *)1;
   size_t decoded_length = 99;
   assert(eflmail_base64_decode(text, strlen(text), &decoded, &decoded_length) < 0);
   assert(decoded == (unsigned char *)1 && decoded_length == 99);
}

static void write_file(const char *path, const void *data, size_t length)
{
   int fd = open(path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
   assert(fd >= 0);
   size_t used = 0;
   while (used < length) {
      ssize_t n = write(fd, (const unsigned char *)data + used, length - used);
      assert(n > 0);
      used += (size_t)n;
   }
   assert(!close(fd));
}

static void failed_file(const char *path, const char *fragment)
{
   Eflmail_Attachment a;
   memset(&a, 0x5a, sizeof a);
   char *error = (char *)1;
   assert(eflmail_attachment_file_read(path, &a, &error) < 0);
   assert(error && error != (char *)1 && strstr(error, fragment));
   assert(!a.name && !a.type && !a.data && !a.length && !a.cid && !a.inline_part);
   free(error);
}

int main(void)
{
   encode_case("", 0, "");
   encode_case("f", 1, "Zg==");
   encode_case("fo", 2, "Zm8=");
   encode_case("foo", 3, "Zm9v");
   encode_case("foobar", 6, "Zm9vYmFy");
   const unsigned char binary[] = {0x00, 0xff, 0x80, 0x7f};
   encode_case((const char *)binary, sizeof binary, "AP+Afw==");
   rejected_base64("Zg");
   rejected_base64("Zg===");
   rejected_base64("Z g==");
   rejected_base64("Zg== ");
   rejected_base64("Zg==\n");
   rejected_base64("Zh==");
   rejected_base64("Zm9=");
   rejected_base64("====");
   rejected_base64("Zm-v");
   assert(eflmail_base64_decode("Zg==", 4, NULL, NULL) < 0);

   assert(eflmail_attachment_name_valid("notes.txt"));
   assert(eflmail_attachment_name_valid("café notes.txt"));
   assert(eflmail_attachment_name_valid("100% & \"quoted\" ☕.bin"));
   char max_name[EFLMAIL_ATTACHMENT_NAME_MAX + 2];
   memset(max_name, 'a', sizeof max_name - 1); max_name[sizeof max_name - 1] = 0;
   assert(!eflmail_attachment_name_valid(max_name));
   max_name[EFLMAIL_ATTACHMENT_NAME_MAX] = 0;
   assert(eflmail_attachment_name_valid(max_name));
   assert(!eflmail_attachment_name_valid(NULL));
   assert(!eflmail_attachment_name_valid(""));
   assert(!eflmail_attachment_name_valid("."));
   assert(!eflmail_attachment_name_valid(".."));
   assert(!eflmail_attachment_name_valid("a/b"));
   assert(!eflmail_attachment_name_valid("a\\b"));
   assert(!eflmail_attachment_name_valid("line\nfeed"));
   assert(!eflmail_attachment_name_valid("tab\tname"));
   assert(!eflmail_attachment_name_valid("delete\x7f"));
   assert(!eflmail_attachment_name_valid("\xff"));
   assert(eflmail_attachment_type_valid("text/plain"));
   assert(eflmail_attachment_type_valid("application/vnd.openxmlformats-officedocument.wordprocessingml.document"));
   assert(!eflmail_attachment_type_valid(NULL));
   assert(!eflmail_attachment_type_valid(""));
   assert(!eflmail_attachment_type_valid("text"));
   assert(!eflmail_attachment_type_valid("text/"));
   assert(!eflmail_attachment_type_valid("/plain"));
   assert(!eflmail_attachment_type_valid("text/plain/x"));
   assert(!eflmail_attachment_type_valid("text/plain; charset=UTF-8"));
   assert(!eflmail_attachment_type_valid("text/plain "));
   assert(!eflmail_attachment_type_valid("text/pl ain"));
   char max_type[EFLMAIL_ATTACHMENT_TYPE_MAX + 2];
   memset(max_type, 'a', sizeof max_type - 1); max_type[1] = '/'; max_type[sizeof max_type - 1] = 0;
   assert(!eflmail_attachment_type_valid(max_type));
   max_type[EFLMAIL_ATTACHMENT_TYPE_MAX] = 0;
   assert(eflmail_attachment_type_valid(max_type));

   char *type = eflmail_attachment_type_for_name("REPORT.TXT");
   assert(type && !strcmp(type, "text/plain")); free(type);
   type = eflmail_attachment_type_for_name("photo.JPEG");
   assert(type && !strcmp(type, "image/jpeg")); free(type);
   type = eflmail_attachment_type_for_name("archive.tar");
   assert(type && !strcmp(type, "application/x-tar")); free(type);
   type = eflmail_attachment_type_for_name("unknown.extension");
   assert(type && !strcmp(type, "application/octet-stream")); free(type);
   type = eflmail_attachment_type_for_name("noextension");
   assert(type && !strcmp(type, "application/octet-stream")); free(type);
   char *parameter = eflmail_attachment_mime_parameter("café notes.txt");
   assert(parameter && !strcmp(parameter, "caf%C3%A9%20notes.txt")); free(parameter);
   parameter = eflmail_attachment_mime_parameter("a%'()+\"");
   assert(parameter && !strcmp(parameter, "a%25%27%28%29+%22")); free(parameter);

   unsigned char bytes[] = {0x00, 0x01, 0xff};
   Eflmail_Attachment good = {.name="café.bin", .type="application/octet-stream", .data=bytes, .length=sizeof bytes};
   assert(eflmail_attachment_valid(&good));
   Eflmail_Attachment empty = {.name="empty", .type="text/plain", .data=NULL, .length=0};
   assert(eflmail_attachment_valid(&empty));
   Eflmail_Attachment invalid = good;
   invalid.data = NULL;
   assert(!eflmail_attachment_valid(&invalid));
   invalid = good; invalid.name = "bad/name";
   assert(!eflmail_attachment_valid(&invalid));
   invalid = good; invalid.type = "invalid";
   assert(!eflmail_attachment_valid(&invalid));
   invalid = good; invalid.length = EFLMAIL_ATTACHMENT_FILE_MAX + 1;
   assert(!eflmail_attachment_valid(&invalid));
   assert(!eflmail_attachment_valid(NULL));

   assert(eflmail_attachment_list_valid(NULL, 0));
   assert(eflmail_attachment_list_valid(&good, 0));
   Eflmail_Attachment pair[] = { good, empty };
   assert(eflmail_attachment_list_valid(pair, 2));
   assert(eflmail_attachment_list_valid(pair, 1));
   assert(!eflmail_attachment_list_valid(pair, 11));
   Eflmail_Attachment total[3] = {
      {.name="a", .type="application/octet-stream", .data=bytes, .length=6u*1024u*1024u},
      {.name="b", .type="application/octet-stream", .data=bytes, .length=4u*1024u*1024u},
      {.name="c", .type="application/octet-stream", .data=bytes, .length=1u},
   };
   assert(eflmail_attachment_list_valid(total, 2));
   assert(!eflmail_attachment_list_valid(total, 3));
   Eflmail_Attachment too_large = {.name="large", .type="application/octet-stream", .data=bytes,
      .length=EFLMAIL_ATTACHMENT_FILE_MAX + 1};
   assert(!eflmail_attachment_list_valid(&too_large, 1));

   Eflmail_Attachment *copy = NULL;
   size_t copy_count = 99;
   assert(!eflmail_attachment_list_copy(&copy, &copy_count, pair, 2));
   assert(copy && copy_count == 2 && eflmail_attachment_list_equal(pair, 2, copy, 2));
   bytes[0] = 0xaa;
   assert(!eflmail_attachment_list_equal(pair, 2, copy, 2));
   bytes[0] = 0x00;
   assert(eflmail_attachment_list_equal(pair, 2, copy, 2));
   assert(!eflmail_attachment_list_equal(pair, 2, copy, 1));
   free(copy[0].name);
   copy[0].name = strdup("changed");
   assert(copy[0].name);
   assert(!eflmail_attachment_list_equal(pair, 2, copy, 2));
   eflmail_attachment_list_clear(copy, copy_count);
   copy = NULL;
   copy_count = 0;
   assert(eflmail_attachment_list_copy(&copy, &copy_count, &too_large, 1) < 0);
   assert(!copy && copy_count == 0);
   Eflmail_Attachment *none = (Eflmail_Attachment *)1;
   copy_count = 99;
   assert(!eflmail_attachment_list_copy(&none, &copy_count, NULL, 0));
   assert(!none && copy_count == 0);

   char directory[] = "/tmp/eflmail-attachment-XXXXXX";
   assert(mkdtemp(directory));
   char path[1024];
   const unsigned char payload[] = {0x00, 0x01, 0x02, 0xff, 0x7f, 'x', 'y'};
   snprintf(path, sizeof path, "%s/café notes.txt", directory);
   write_file(path, payload, sizeof payload);
   Eflmail_Attachment read;
   char *error = (char *)1;
   assert(!eflmail_attachment_file_read(path, &read, &error));
   assert(!error && read.name && !strcmp(read.name, "café notes.txt"));
   assert(read.type && !strcmp(read.type, "text/plain"));
   assert(read.length == sizeof payload && read.data && !memcmp(read.data, payload, sizeof payload));
   assert(!read.cid && !read.inline_part);
   eflmail_attachment_clear(&read);
   assert(!read.name && !read.type && !read.data && !read.length);
   assert(eflmail_attachment_file_read(path, &read, NULL) == 0);
   assert(read.data && !memcmp(read.data, payload, sizeof payload));
   eflmail_attachment_clear(&read);

   snprintf(path, sizeof path, "%s/empty.bin", directory);
   write_file(path, "", 0);
   assert(!eflmail_attachment_file_read(path, &read, &error));
   assert(!error && read.name && !strcmp(read.name, "empty.bin"));
   assert(read.type && !strcmp(read.type, "application/octet-stream"));
   assert(read.length == 0 && !read.data);
   eflmail_attachment_clear(&read);

   snprintf(path, sizeof path, "%s/source.bin", directory);
   write_file(path, payload, sizeof payload);
   char link[1024];
   snprintf(link, sizeof link, "%s/link.bin", directory);
   assert(!symlink(path, link));
   failed_file(link, "symbolic link");
   failed_file(directory, "regular file");
   snprintf(path, sizeof path, "%s/fifo.bin", directory);
   assert(!mkfifo(path, 0600));
   failed_file(path, "regular file");
   snprintf(path, sizeof path, "%s/too-large.bin", directory);
   int fd = open(path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
   assert(fd >= 0);
   assert(!ftruncate(fd, (off_t)EFLMAIL_ATTACHMENT_FILE_MAX + 1));
   assert(!close(fd));
   failed_file(path, "exceeds");
   char bad_utf8[1024];
   snprintf(bad_utf8, sizeof bad_utf8, "%s/bad\xff.txt", directory);
   write_file(bad_utf8, "x", 1);
   failed_file(bad_utf8, "filename");
   char long_path[1024];
   char long_name[220];
   memset(long_name, 'a', 200); long_name[200] = 0;
   snprintf(long_path, sizeof long_path, "%s/%s", directory, long_name);
   write_file(long_path, "long", 4);
   assert(!eflmail_attachment_file_read(long_path, &read, &error));
   assert(!error && read.name && strlen(read.name) == EFLMAIL_ATTACHMENT_NAME_MAX);
   assert(!strncmp(read.name, long_name, EFLMAIL_ATTACHMENT_NAME_MAX));
   assert(read.type && !strcmp(read.type, "application/octet-stream"));
   eflmail_attachment_clear(&read);

   unlink(long_path);
   unlink(bad_utf8);
   char clean[1024];
   snprintf(clean, sizeof clean, "%s/too-large.bin", directory); unlink(clean);
   snprintf(clean, sizeof clean, "%s/fifo.bin", directory); unlink(clean);
   snprintf(clean, sizeof clean, "%s/link.bin", directory); unlink(clean);
   snprintf(clean, sizeof clean, "%s/source.bin", directory); unlink(clean);
   snprintf(clean, sizeof clean, "%s/empty.bin", directory); unlink(clean);
   snprintf(clean, sizeof clean, "%s/café notes.txt", directory); unlink(clean);
   rmdir(directory);
   puts("base64 and outgoing attachment validation, file loading and encoding passed");
   return 0;
}
