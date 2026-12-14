#include "../message.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
int main(void)
{
 const char raw[]="From: Author <author@example.invalid>\r\nTo: me@example.invalid\r\nCc: other@example.invalid\r\nReply-To: reply@example.invalid\r\nSubject: =?UTF-8?B?Q2Fmw6k=?=\r\nMessage-ID: <parent@host>\r\nReferences: <root@host>\r\n\t<middle@host>\r\nContent-Type: multipart/alternative; boundary=x\r\n\r\n--x\r\nFrom: forged@example.invalid\r\nContent-Type: text/plain\r\n\r\nQuoted body\r\n--x--\r\n";
 char *error=NULL;Eflmail_Content *c=eflmail_message_parse(raw,sizeof raw-1,&error);assert(c && !error);
 assert(!strcmp(c->headers.from,"Author <author@example.invalid>") && !strcmp(c->headers.reply_to,"reply@example.invalid"));
 assert(!strcmp(c->headers.message_id,"<parent@host>") && !strcmp(c->headers.references,"<root@host> <middle@host>") && !c->headers.ambiguous);
 assert(c->text && strstr(c->text,"Quoted body"));eflmail_content_unref(c);
 const char duplicate[]="From: a@example.invalid\r\nFrom: b@example.invalid\r\n\r\nStill readable";
 c=eflmail_message_parse(duplicate,sizeof duplicate-1,&error);assert(c && !error && c->headers.ambiguous && strstr(c->text,"Still readable"));eflmail_content_unref(c);return 0;
}
