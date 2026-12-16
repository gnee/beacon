#define _GNU_SOURCE
#include "../attachment_preview.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static Eflmail_Attachment image(const char *name,const char *type,const char *cid,
   const void *data,size_t length)
{
   Eflmail_Attachment a={0};
   a.name=(char *)name; a.type=(char *)type; a.cid=(char *)cid;
   a.data=(unsigned char *)data; a.length=length;
   return a;
}

static void basic(void)
{
   static const unsigned char four[]={0,1,2,255};
   static unsigned char large[BEACON_PREVIEW_IMAGE_MAX+1];
   Eflmail_Attachment parts[]={
      image("already.png","image/png","already",four,sizeof four),
      image("photo & \"one\".jpg","image/jpeg",NULL,four,sizeof four),
      image("doc.pdf","application/pdf",NULL,four,sizeof four),
      image("vector.svg","image/svg+xml",NULL,four,sizeof four),
      image("empty.png","image/png",NULL,four,0),
      image("huge.png","image/png",NULL,large,sizeof large),
      image("odd.png","image/png","bad\"cid",four,sizeof four),
      image("used.png","image/png","used-elsewhere",four,sizeof four),
   };
   Eflmail_Content content={.html=(char *)"<p><img src=\"cid:already\"></p><p>cid:used-elsewhere</p>",
      .attachments=parts,.count=sizeof parts/sizeof parts[0]};
   Eflmail_Preview preview={0};
   char *error=NULL;
   assert(!eflmail_attachment_preview_build(&content,content.html,&preview,&error));
   assert(!error && preview.count==2 && preview.html);
   assert(preview.images[0].attachment==1);
   assert(!strncmp(preview.images[0].cid,"beacon-preview-",strlen("beacon-preview-")));
   assert(strstr(preview.html,"photo &amp; &quot;one&quot;.jpg"));
   assert(strstr(preview.html,"image/jpeg, 4 bytes"));
   assert(strstr(preview.html,"cid:beacon-preview-"));
   assert(!strstr(preview.html,"already.png"));
   assert(!strstr(preview.html,"doc.pdf") && !strstr(preview.html,"vector.svg"));
   assert(preview.images[1].attachment==6 && strchr(preview.images[1].cid,'"')==NULL);
   assert(!strstr(preview.html,"bad\"cid") && strstr(preview.html,"odd.png"));
   assert(eflmail_attachment_preview_find(&preview,1)==&preview.images[0]);
   assert(eflmail_attachment_preview_find(&preview,0)==NULL);
   assert(eflmail_attachment_preview_available(&content));
   eflmail_attachment_preview_clear(&preview);
   assert(!preview.html && !preview.images && !preview.count);
   eflmail_attachment_preview_clear(&preview);
   free(error);
}

static void count_limit(void)
{
   static const unsigned char four[]={0,1,2,255};
   Eflmail_Attachment parts[20];
   for (size_t i=0;i<20;i++) parts[i]=image("tiny.png","image/png",NULL,four,sizeof four);
   Eflmail_Content content={.attachments=parts,.count=20};
   Eflmail_Preview preview={0};
   assert(!eflmail_attachment_preview_build(&content,NULL,&preview,NULL));
   assert(preview.count==BEACON_PREVIEW_COUNT_MAX && preview.html);
   eflmail_attachment_preview_clear(&preview);
}

static void total_limit(void)
{
   size_t length=7u*1024u*1024u;
   unsigned char *data=malloc(length);
   assert(data);
   Eflmail_Attachment parts[5];
   for (size_t i=0;i<5;i++) parts[i]=image("large.png","image/png",NULL,data,length);
   Eflmail_Content content={.attachments=parts,.count=5};
   Eflmail_Preview preview={0};
   assert(!eflmail_attachment_preview_build(&content,NULL,&preview,NULL));
   assert(preview.count==4);
   eflmail_attachment_preview_clear(&preview);
   free(data);
}

static void parsed_message(void)
{
   const char *raw="Content-Type: multipart/mixed; boundary=x\r\n\r\n"
      "--x\r\nContent-Type: text/html\r\n\r\n<p>Hello</p>\r\n"
      "--x\r\nContent-Type: image/png\r\nContent-Disposition: attachment; filename=photo.png\r\n"
      "Content-Transfer-Encoding: base64\r\n\r\niVBORw0KGgo=\r\n--x--";
   char *error=NULL;
   Eflmail_Content *content=eflmail_message_parse(raw,strlen(raw),&error);
   assert(content && !error && content->html && content->count==1);
   Eflmail_Preview preview={0};
   assert(!eflmail_attachment_preview_build(content,content->html,&preview,&error));
   assert(!error && preview.count==1 && preview.images[0].attachment==0);
   assert(strstr(preview.html,"photo.png") && strstr(preview.html,"image/png, 8 bytes"));
   eflmail_attachment_preview_clear(&preview);
   eflmail_content_unref(content);
   free(error);

   Eflmail_Content empty={0};
   assert(!eflmail_attachment_preview_available(&empty));
   assert(!eflmail_attachment_preview_build(&empty,NULL,&preview,NULL));
   assert(!preview.count && !preview.html);
   assert(eflmail_attachment_preview_build(NULL,NULL,&preview,NULL)<0);
   assert(eflmail_attachment_preview_build(&empty,NULL,NULL,NULL)<0);
}

int main(void)
{
   basic();
   count_limit();
   total_limit();
   parsed_message();
   return 0;
}
