#define _GNU_SOURCE
#include "../ui_compose.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static int failures,finished;
#define CHECK(x) do { if (!(x)) { failures++;fprintf(stderr,"Format UI check %d: %s\n",__LINE__,#x); } } while (0)

static Eina_Bool exercise(void *data)
{
   (void)data;
   Evas_Object *parent=elm_win_util_standard_add("format-test","Format");
   evas_object_show(parent);
   Eflmail_Compose *c=eflmail_compose_open(parent,NULL,NULL,NULL);assert(c);
   CHECK(c->bold_button && c->italic_button && c->underline_button && c->link_button && c->unlink_button);
   elm_entry_entry_set(c->body,"Hello world");
   elm_entry_select_all(c->body);
   CHECK(!eflmail_compose_format(c,"b") && !strcmp(elm_entry_entry_get(c->body),"<b>Hello world</b>"));
   elm_entry_select_all(c->body);
   CHECK(!eflmail_compose_format(c,"b") && !strcmp(elm_entry_entry_get(c->body),"Hello world"));
   elm_entry_select_all(c->body);
   CHECK(!eflmail_compose_format(c,"i") && !strcmp(elm_entry_entry_get(c->body),"<em>Hello world</em>"));
   elm_entry_select_all(c->body);
   CHECK(!eflmail_compose_format(c,"u") && !strcmp(elm_entry_entry_get(c->body),"<link><em>Hello world</em></link>"));
   elm_entry_select_all(c->body);
   CHECK(!eflmail_compose_link(c,"https://example.invalid/?a=1&b=2") &&
      !strcmp(elm_entry_entry_get(c->body),"<a href=\"https://example.invalid/?a=1&amp;b=2\"><link><em>Hello world</em></link></a>"));
   char *text=elm_entry_markup_to_utf8(elm_entry_entry_get(c->body));
   CHECK(text && !strcmp(text,"Hello world"));free(text);
   int failed=9;
   char *html=eflmail_compose_body_html(c,&failed);
   CHECK(html && !failed && strstr(html,"<em>Hello world</em>") && strstr(html,"<u><em>") &&
      strstr(html,"href=\"https://example.invalid/?a=1&amp;b=2\""));
   free(html);
   elm_entry_select_all(c->body);
   CHECK(!eflmail_compose_link(c,NULL) && !strcmp(elm_entry_entry_get(c->body),"<link><em>Hello world</em></link>"));
   CHECK(eflmail_compose_link(c,"javascript:alert(1)")<0 && strstr(elm_object_text_get(c->status),"http"));
   CHECK(eflmail_compose_link(c,"https://")<0);
   elm_entry_select_none(c->body);
   CHECK(eflmail_compose_format(c,"b")<0 && strstr(elm_object_text_get(c->status),"Select text"));
   CHECK(eflmail_compose_link(c,NULL)<0 && strstr(elm_object_text_get(c->status),"Select exactly one link"));
   /* Without a selection a link inserts the address as its own text. */
   CHECK(!eflmail_compose_link(c,"mailto:user@example.invalid") &&
      !strcmp(elm_entry_entry_get(c->body),"<link><em>Hello world</em></link><a href=\"mailto:user@example.invalid\">mailto:user@example.invalid</a>"));
   /* The native dialog applies a trimmed address or leaves the editor unchanged. */
   elm_entry_select_all(c->body);
   evas_object_smart_callback_call(c->link_button,"clicked",NULL);CHECK(c->link_dialog);
   Evas_Object *entry=evas_object_data_get(c->link_dialog,"eflmail-link-entry");
   Evas_Object *ok=evas_object_data_get(c->link_dialog,"eflmail-link-ok");
   CHECK(entry && ok);
   elm_entry_entry_set(entry,"javascript:bad");
   evas_object_smart_callback_call(ok,"clicked",NULL);CHECK(c->link_dialog && !strstr(elm_entry_entry_get(c->body),"javascript"));
   elm_entry_entry_set(entry,"  https://dialog.example.invalid/  ");
   /* Focus moved to the dialog, so reselect the body text programmatically. */
   elm_entry_select_all(c->body);
   evas_object_smart_callback_call(ok,"clicked",NULL);
   CHECK(!c->link_dialog && strstr(elm_entry_entry_get(c->body),"<a href=\"https://dialog.example.invalid/\">"));
   text=elm_entry_markup_to_utf8(elm_entry_entry_get(c->body));
   CHECK(text && strstr(text,"Hello world") && strstr(text,"mailto:user@example.invalid"));free(text);
   evas_object_smart_callback_call(c->link_button,"clicked",NULL);CHECK(c->link_dialog);
   evas_object_del(c->link_dialog);CHECK(!c->link_dialog);
   /* Unformatted text produces no HTML alternative. */
   elm_entry_entry_set(c->body,"Plain text");
   failed=9;html=eflmail_compose_body_html(c,&failed);CHECK(!html && !failed);
   /* Locked editors refuse changes and disable the toolbar. */
   c->result=1;eflmail_compose_send_allowed(c,1);
   CHECK(eflmail_compose_format(c,"b")<0 && elm_object_disabled_get(c->bold_button) && elm_object_disabled_get(c->link_button));
   c->result=0;eflmail_compose_send_allowed(c,1);CHECK(!elm_object_disabled_get(c->bold_button));
   /* Closing the editor also deletes an open link dialog. */
   evas_object_smart_callback_call(c->link_button,"clicked",NULL);CHECK(c->link_dialog);
   evas_object_del(c->win);
   finished=1;evas_object_del(parent);elm_exit();return ECORE_CALLBACK_CANCEL;
}

int main(int argc,char **argv)
{
   elm_init(argc,argv);
   Ecore_Timer *timer=ecore_timer_add(.01,exercise,NULL);(void)timer;
   elm_run();
   elm_shutdown();
   fprintf(stderr,"Format UI: %s\n",failures ? "FAILED" : "passed");
   return !finished || failures;
}
