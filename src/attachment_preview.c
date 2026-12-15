#include "attachment_preview.h"
#include <glib.h>
#include <string.h>

static int fail(char **error, const char *message)
{
   if (error && !*error) *error = g_strdup(message);
   return -1;
}

int eflmail_attachment_image_supported(const Eflmail_Attachment *attachment)
{
   if (!attachment || !attachment->type) return 0;
   return !strcmp(attachment->type,"image/png") ||
      !strcmp(attachment->type,"image/jpeg") ||
      !strcmp(attachment->type,"image/gif") ||
      !strcmp(attachment->type,"image/webp") ||
      !strcmp(attachment->type,"image/avif");
}

static int cid_safe(const char *cid)
{
   if (!cid || !*cid) return 0;
   for (const unsigned char *p=(const unsigned char *)cid; *p; p++) {
      if ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') ||
          (*p >= '0' && *p <= '9') || *p == '.' || *p == '_' ||
          *p == '@' || *p == '+' || *p == '-') continue;
      return 0;
   }
   return 1;
}

static int referenced(const char *html, const char *cid)
{
   return html && cid && *cid && strstr(html,cid);
}

static char *generated_cid(const Eflmail_Attachment *attachment, size_t index)
{
   char *hash = g_compute_checksum_for_data(G_CHECKSUM_SHA256,
      attachment->data, attachment->length);
   char *cid = hash ? g_strdup_printf("eflmail-preview-%zu-%s",index,hash) : NULL;
   g_free(hash);
   return cid;
}

static char *figure(const Eflmail_Attachment *attachment, const char *cid)
{
   char *name = g_markup_escape_text(attachment->name && *attachment->name ?
      attachment->name : "image",-1);
   if (!name) return NULL;
   char *html = g_strdup_printf(
      "<div style=\"margin:12px 0\">"
      "<div style=\"font-size:90%%;color:#555;margin-bottom:4px\">%s - %s, %zu bytes</div>"
      "<div><img src=\"cid:%s\" alt=\"%s\" style=\"max-width:100%%;height:auto\"></div>"
      "</div>",name,attachment->type,attachment->length,cid,name);
   g_free(name);
   return html;
}

static int candidate(const Eflmail_Attachment *attachment)
{
   return eflmail_attachment_image_supported(attachment) &&
      attachment->length > 0 && attachment->length <= EFLMAIL_PREVIEW_IMAGE_MAX;
}

int eflmail_attachment_preview_available(const Eflmail_Content *content)
{
   if (!content) return 0;
   size_t total = 0, count = 0;
   for (size_t i=0;i<content->count;i++) {
      const Eflmail_Attachment *attachment = &content->attachments[i];
      if (!candidate(attachment)) continue;
      if (count >= EFLMAIL_PREVIEW_COUNT_MAX) break;
      if (attachment->length > EFLMAIL_PREVIEW_TOTAL_MAX - total) continue;
      total += attachment->length;
      count++;
   }
   return count > 0;
}

int eflmail_attachment_preview_build(const Eflmail_Content *content,
   const char *html, Eflmail_Preview *out, char **error)
{
   if (error) *error = NULL;
   if (!content || !out) return fail(error,"Attachment preview needs a message.");
   memset(out,0,sizeof *out);
   GString *snippet = NULL;
   size_t total = 0;
   for (size_t i=0;i<content->count;i++) {
      const Eflmail_Attachment *attachment = &content->attachments[i];
      if (!candidate(attachment)) continue;
      if (referenced(html,attachment->cid)) continue;
      if (out->count >= EFLMAIL_PREVIEW_COUNT_MAX) break;
      if (attachment->length > EFLMAIL_PREVIEW_TOTAL_MAX - total) continue;
      char *cid = cid_safe(attachment->cid) ? g_strdup(attachment->cid) :
         generated_cid(attachment,i);
      if (!cid) goto fail_build;
      /* Generated CIDs cannot collide by construction; a sender-supplied CID
       * may still equal one, so check the selected set explicitly. */
      for (size_t j=0;j<out->count;j++)
         if (!strcmp(out->images[j].cid,cid)) {
            g_free(cid);
            cid = generated_cid(attachment,i);
            if (!cid) goto fail_build;
            break;
         }
      char *part = figure(attachment,cid);
      if (!part) { g_free(cid); goto fail_build; }
      Eflmail_Preview_Image *next = g_realloc(out->images,
         (out->count+1)*sizeof *next);
      if (!next) { g_free(part); g_free(cid); goto fail_build; }
      out->images = next;
      Eflmail_Preview_Image *image = &out->images[out->count++];
      image->attachment = i;
      image->cid = cid;
      image->type = attachment->type;
      image->data = attachment->data;
      image->length = attachment->length;
      total += attachment->length;
      if (!snippet) snippet = g_string_new(
         "<div style=\"margin-top:18px;padding-top:10px;border-top:1px solid #b5b5b5\">"
         "<div style=\"font-weight:bold;margin-bottom:6px\">Attachments</div>");
      g_string_append(snippet,part);
      g_free(part);
   }
   if (out->count) {
      g_string_append(snippet,"</div>");
      out->html = g_string_free(snippet,FALSE);
   } else if (snippet) g_string_free(snippet,TRUE);
   return 0;

fail_build:
   if (snippet) g_string_free(snippet,TRUE);
   eflmail_attachment_preview_clear(out);
   return fail(error,"Attachment preview could not be prepared.");
}

const Eflmail_Preview_Image *eflmail_attachment_preview_find(
   const Eflmail_Preview *preview, size_t attachment)
{
   if (!preview) return NULL;
   for (size_t i=0;i<preview->count;i++)
      if (preview->images[i].attachment == attachment) return &preview->images[i];
   return NULL;
}

void eflmail_attachment_preview_clear(Eflmail_Preview *preview)
{
   if (!preview) return;
   for (size_t i=0;i<preview->count;i++) g_free(preview->images[i].cid);
   g_free(preview->images);
   g_free(preview->html);
   memset(preview,0,sizeof *preview);
}
