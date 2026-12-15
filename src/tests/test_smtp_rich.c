#include "../smtp.h"
#include "../signature_internal.h"
#include "../encoding.h"
#include <glib.h>
#include <Ecore.h>
#include <Ecore_Con.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int completed, accepted;
static void done(void *data, int ok, const char *text)
{
   (void)data;
   completed++;
   accepted = ok;
   puts(text);
   ecore_main_loop_quit();
}
static Eina_Bool deadline(void *data)
{
   (void)data;
   ecore_main_loop_quit();
   return ECORE_CALLBACK_CANCEL;
}
static const char *const html =
   "<!DOCTYPE html>\n<html><head><meta charset=\"UTF-8\"></head><body>\n"
   "<p><strong>Bold</strong> <em>it</em> <a href=\"https://example.invalid/\">link</a></p>\n"
   "</body></html>\n";

static void send_one(Eflmail_Account *account, const Eflmail_Smtp_Cbs *cbs,
                     const Eflmail_Submission *message)
{
   char *error = NULL;
   Eflmail_Smtp *smtp = eflmail_smtp_new_message(account, message, cbs, &error);
   assert(smtp && !error);
   completed = accepted = 0;
   Ecore_Timer *timer = ecore_timer_add(4, deadline, NULL);
   assert(!eflmail_smtp_start(smtp, .4, NULL));
   if (!completed) ecore_main_loop_begin();
   ecore_timer_del(timer);
   assert(completed == 1 && accepted);
   eflmail_smtp_free(smtp);
}

static int resolve(void *data,const char *src,const char *alt,char **error)
{ (void)alt;(void)error;Eflmail_Signature *s=data;return !strncmp(src,"cid:",4) && !strcmp(src+4,s->assets[0].cid) ? 0 : -1; }
int main(int argc, char **argv)
{
   if (argc != 3) return 2;
   ecore_con_init();
   Eflmail_Account account = {.smtp_host = argv[1], .smtp_port = atoi(argv[2]),
      .username = "test", .password = "synthetic"};
   Eflmail_Smtp_Cbs cbs = {.done = done};
   static unsigned char notes[] = {'r','i','c','h'};
   Eflmail_Attachment attachments[] = {
      {.name = "notes.txt", .type = "text/plain", .data = notes, .length = sizeof notes},
   };
   Eflmail_Submission message = {
      .from = "Sender <from@example.invalid>", .to = "to@example.invalid",
      .subject = "Rich alternative", .body = "Bold it link\nSecond line", .html_body = html,
   };
   /* Invalid HTML is rejected before any connection is attempted. */
   char *error = NULL;
   Eflmail_Submission bad = message;
   bad.html_body = "bad\x01 control";
   assert(!eflmail_smtp_new_message(&account, &bad, &cbs, &error) && error && strstr(error, "control"));
   free(error); error = NULL;
   bad.html_body = "\xff";
   assert(!eflmail_smtp_new_message(&account, &bad, &cbs, &error) && error && strstr(error, "UTF-8"));
   free(error); error = NULL;
   send_one(&account, &cbs, &message);
   Eflmail_Submission attached = message;
   attached.attachments = attachments;
   attached.attachment_count = 1;
   send_one(&account, &cbs, &attached);
   /* Without HTML the legacy single-part text/plain format is preserved. */
   Eflmail_Submission legacy = message;
   legacy.html_body = NULL;
   send_one(&account, &cbs, &legacy);
   Eflmail_Signature signature={.identity=g_strdup("from@example.invalid"),.count=1};
   Eflmail_Signature_Asset *asset=&signature.assets[0];
   asset->file.name=g_strdup("signature-0.png");asset->file.type=g_strdup("image/png");
   const char *encoded="iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mP8/x8AAwMCAO+jRZkAAAAASUVORK5CYII=";
   assert(!eflmail_base64_decode(encoded,strlen(encoded),&asset->file.data,&asset->file.length));
   char *hash=g_compute_checksum_for_data(G_CHECKSUM_SHA256,asset->file.data,asset->file.length);
   asset->cid=g_strdup_printf("signature-%s@eflmail.invalid",hash);free(hash);
   char *input=g_strdup_printf("<table><tr><td>Company</td><td><img width='174' height='65' src='cid:%s'></td></tr></table>",asset->cid);
   assert(!eflmail_signature_normalize(input,&signature,resolve,&signature,NULL));free(input);assert(eflmail_signature_valid(&signature));
   char *signed_html=eflmail_signature_html(&signature,html,NULL),*signed_plain=eflmail_signature_plain(&signature,message.body);
   Eflmail_Submission signed_message=message;signed_message.signature=&signature;signed_message.html_body=signed_html;signed_message.body=signed_plain;
   send_one(&account,&cbs,&signed_message);
   signed_message.attachments=attachments;signed_message.attachment_count=1;send_one(&account,&cbs,&signed_message);
   signed_message.from="other@example.invalid";
   assert(!eflmail_smtp_new_message(&account,&signed_message,&cbs,&error) && error);free(error);
   free(signed_html);free(signed_plain);eflmail_signature_clear(&signature);
   ecore_con_shutdown();
   return 0;
}
