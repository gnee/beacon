#ifndef EFLMAIL_REPLY_H
#define EFLMAIL_REPLY_H
#include "message.h"
#include "draft.h"
typedef enum { EFLMAIL_REPLY=1,EFLMAIL_REPLY_ALL=2,EFLMAIL_FORWARD=3 } Eflmail_Reply_Mode;
enum { EFLMAIL_REPLY_BAD_THREAD=1,EFLMAIL_REPLY_TRIMMED_THREAD=2,EFLMAIL_REPLY_NO_TARGET=4,EFLMAIL_REPLY_ATTACHMENTS=8 };
/* Worker-only formatting of a loaded immutable message. Explicit originating
 * sending identity; never chooses another account. No network, renderer, SMTP
 * or SQL access. New draft id is supplied by the composer. Output owned/zeroed,
 * unchanged on error. Quote HTML as plain text with libxml NONET, skipping active
 * content. Forward is text-only until B4 attachment composition is available. */
int eflmail_reply_prepare(const Eflmail_Content *,const char *from,Eflmail_Reply_Mode,
   Eflmail_Draft *,unsigned *warnings,char **error);
#endif
