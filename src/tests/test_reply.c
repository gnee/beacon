#include "../reply.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <fcntl.h>
#include <errno.h>
#include <unistd.h>
static Eflmail_Content *parse(const char *text)
{ char *error=NULL;Eflmail_Content *c=eflmail_message_parse(text,strlen(text),&error);if (!c) fprintf(stderr,"Reply fixture parse: %s\n",error ? error : "unknown");assert(c && !error);return c; }
int main(void)
{
 const char raw[]="From: =?UTF-8?B?QXV0ZXVyIGNhZsOp?= <author@example.invalid>\r\nReply-To: Help <reply@example.invalid>\r\nTo: me@EXAMPLE.invalid, recipient@example.invalid\r\nCc: recipient@example.invalid, carbon@example.invalid\r\nBcc: hidden@example.invalid\r\nSubject: Test café\r\nDate: Synthetic date\r\nMessage-ID: <parent@host>\r\nReferences: <root@host> <middle@host>\r\nContent-Type: text/plain; charset=UTF-8\r\n\r\nFirst line\r\n.dot\r\nFin é";
 Eflmail_Content *c=parse(raw);Eflmail_Draft d={0};unsigned warnings=0;char *error=NULL;
 assert(!eflmail_reply_prepare(c,"Me <me@example.invalid>",EFLMAIL_REPLY,&d,&warnings,&error));
 assert(!strcmp(d.to,"\"Help\" <reply@example.invalid>") && !*d.cc && !*d.bcc && !strcmp(d.subject,"Re: Test café"));
 assert(strstr(d.body,"> First line\n> .dot\n> Fin é") && strstr(d.body,"Auteur café"));assert(!strcmp(d.in_reply_to,"<parent@host>") && !strcmp(d.references,"<root@host> <middle@host> <parent@host>"));eflmail_draft_clear(&d);
 assert(!eflmail_reply_prepare(c,"me@example.invalid",EFLMAIL_REPLY_ALL,&d,&warnings,&error));
 assert(strstr(d.to,"reply@example.invalid") && strstr(d.cc,"recipient@example.invalid") && strstr(d.cc,"carbon@example.invalid") && !strstr(d.cc,"me@example.invalid") && !strstr(d.cc,"hidden@example.invalid") && !*d.bcc);
 assert(!strstr(d.cc,"author@example.invalid"));eflmail_draft_clear(&d);
 c->count=1; /* synthetic metadata-only attachment warning, no attachment storage */
 c->attachments=calloc(1,sizeof *c->attachments);assert(c->attachments);
 assert(!eflmail_reply_prepare(c,"me@example.invalid",EFLMAIL_FORWARD,&d,&warnings,&error));
 assert(!strcmp(d.subject,"Fwd: Test café") && !*d.to && !*d.cc && !*d.bcc && !*d.in_reply_to && !*d.references);
 assert((warnings&EFLMAIL_REPLY_ATTACHMENTS) && strstr(d.body,"First line") && !strstr(d.body,"hidden@example.invalid"));eflmail_draft_clear(&d);eflmail_content_unref(c);
 c=parse("From: me@example.invalid\r\nTo: me@example.invalid, sent-recipient@example.invalid\r\nSubject: Re: Existing\r\nIn-Reply-To: <older@host>\r\nMessage-ID: <sent@host>\r\n\r\nSent body");
 assert(!eflmail_reply_prepare(c,"me@example.invalid",EFLMAIL_REPLY,&d,&warnings,&error));assert(!strcmp(d.to,"sent-recipient@example.invalid") && !strcmp(d.subject,"Re: Existing") && !strcmp(d.references,"<older@host> <sent@host>"));eflmail_draft_clear(&d);eflmail_content_unref(c);
 c=parse("From: author@example.invalid\r\nTo: undisclosed-recipients:;\r\n\r\nPrivate delivery");assert(!eflmail_reply_prepare(c,"me@example.invalid",EFLMAIL_REPLY_ALL,&d,&warnings,&error));assert(!strcmp(d.to,"author@example.invalid") && !*d.cc);eflmail_draft_clear(&d);eflmail_content_unref(c);
 c=parse("From: me@example.invalid\r\nTo: me@example.invalid\r\n\r\nSelf");assert(!eflmail_reply_prepare(c,"me@example.invalid",EFLMAIL_REPLY_ALL,&d,&warnings,&error));assert((warnings&EFLMAIL_REPLY_NO_TARGET) && !*d.to);eflmail_draft_clear(&d);eflmail_content_unref(c);
 c=parse("From: author@example.invalid\r\nReply-To: invalid\r\n\r\nDo not guess sender");assert(eflmail_reply_prepare(c,"me@example.invalid",EFLMAIL_REPLY,&d,&warnings,&error)<0 && error);free(error);error=NULL;eflmail_content_unref(c);
 c=parse("From: a@example.invalid\r\nFrom: b@example.invalid\r\n\r\nAmbiguous");assert(eflmail_reply_prepare(c,"me@example.invalid",EFLMAIL_REPLY,&d,&warnings,&error)<0 && error);free(error);error=NULL;eflmail_content_unref(c);
 int listener=socket(AF_INET,SOCK_STREAM,0);assert(listener>=0);struct sockaddr_in a={.sin_family=AF_INET,.sin_addr.s_addr=htonl(INADDR_LOOPBACK)};assert(!bind(listener,(struct sockaddr *)&a,sizeof a));assert(!listen(listener,1));assert(fcntl(listener,F_SETFL,O_NONBLOCK)>=0);socklen_t n=sizeof a;assert(!getsockname(listener,(struct sockaddr *)&a,&n));
 char html[2048];snprintf(html,sizeof html,"From: author@example.invalid\r\nContent-Type: text/html; charset=UTF-8\r\n\r\n<html><head><style>HIDDEN_STYLE</style></head><body><p>Hello &amp; café</p><script>HIDDEN_SCRIPT</script><img src='http://127.0.0.1:%u/pixel' alt='Logo'><a href='https://example.invalid/path'>Link</a><a href='javascript:alert(1)'>Safe text</a><pre>a\n  b</pre></body></html>",ntohs(a.sin_port));
 c=parse(html);assert(!eflmail_reply_prepare(c,"me@example.invalid",EFLMAIL_REPLY,&d,&warnings,&error));
 assert(strstr(d.body,"Hello & café") && strstr(d.body,"Logo") && strstr(d.body,"https://example.invalid/path") && strstr(d.body,"> a\n>   b"));
 assert(!strstr(d.body,"HIDDEN_") && !strstr(d.body,"javascript:"));int connection=accept(listener,NULL,NULL);assert(connection<0 && (errno==EAGAIN || errno==EWOULDBLOCK));close(listener);eflmail_draft_clear(&d);eflmail_content_unref(c);
 char many[8192]="";for(int i=0;i<100;i++){char one[80];snprintf(one,sizeof one,"%sr%d@example.invalid",i ? "," : "",i);strcat(many,one);}
 Eflmail_Content bound={.text="Short",.headers={.from="sender@example.invalid",.to=many}};
 assert(eflmail_reply_prepare(&bound,"me@example.invalid",EFLMAIL_REPLY_ALL,&d,&warnings,&error)<0 && error);free(error);error=NULL;
 char *large=malloc(EFLMAIL_DRAFT_TEXT_MAX);assert(large);memset(large,'x',EFLMAIL_DRAFT_TEXT_MAX-1024);large[EFLMAIL_DRAFT_TEXT_MAX-1024]=0;
 char long_subject[2049];memset(long_subject,'s',2048);long_subject[2048]=0;
 bound=(Eflmail_Content){.text=large,.headers={.from="sender@example.invalid",.subject=long_subject}};
 assert(eflmail_reply_prepare(&bound,"me@example.invalid",EFLMAIL_REPLY,&d,&warnings,&error)<0 && error);free(error);free(large);error=NULL;
 puts("reply/reply-all/forward metadata, routing, privacy, HTML text and no-network checks passed");return 0;
}
