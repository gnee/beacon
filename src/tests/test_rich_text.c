#define _GNU_SOURCE
#include "../rich_text.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void same(const char *input, const char *expected)
{
   char *got = eflmail_rich_normalize(input);
   if (!got || strcmp(got, expected)) {
      fprintf(stderr, "normalize failed\n input: %s\n want: %s\n  got: %s\n",
         input, expected, got ? got : "(null)");
      abort();
   }
   free(got);
}

static void plain(const char *input, const char *expected)
{
   char *got = eflmail_rich_to_plain(input);
   if (!got || strcmp(got, expected)) {
      fprintf(stderr, "plain failed\n input: %s\n want: %s\n  got: %s\n",
         input, expected, got ? got : "(null)");
      abort();
   }
   free(got);
}

static void contains(const char *haystack, const char *needle)
{
   assert(haystack && strstr(haystack, needle));
}

int main(void)
{
   same("<b>bold</b> <em>it</em> <link>l</link>",
        "<b>bold</b> <em>it</em> <link>l</link>");
   same("<strong>s</strong><em>e</em><link>l</link>",
        "<b>s</b><em>e</em><link>l</link>");
   same("<b><i>x</b>y</i>", "<b><em>x</em></b>y");
   same("<b>a<b>b</b>c</b>", "<b>abc</b>");
   same("<b>x", "<b>x</b>");
   same("a & b < c > d", "a &amp; b &lt; c &gt; d");
   same("&amp;&lt;&gt;&quot;&#39;", "&amp;&lt;&gt;\"'");
   same("<foo>keep</foo>", "keep");
   same("<script>alert(1)</script>", "alert(1)");
   same("<a href=\"https://example.test/?a=1&amp;b=2\" title=\"x\">x</a>",
        "<a href=\"https://example.test/?a=1&amp;b=2\">x</a>");
   same("<a href=\"javascript:alert(1)\">x</a>", "x");
   same("<a href='mailto:user@example.test'>mail</a>",
        "<a href=\"mailto:user@example.test\">mail</a>");
   same("2 < 3", "2 &lt; 3");
   same("<br><ps><tab>", "<br><ps><tab>");
   same("<tab/>", "<tab>");
   /* Elementary escapes precomposed accents as named HTML 4 entities. */
   same("&eacute;", "\xc3\xa9");
   same("Final A snapshot<br/>Fin &eacute;", "Final A snapshot<br>Fin \xc3\xa9");
   same("&frac12;&rarr;&AElig;&apos;", "\xc2\xbd\xe2\x86\x92\xc3\x86'");
   same("&nosuch;", "&amp;nosuch;");
   same("&amp;eacute;", "&amp;eacute;");

   plain("<b>Hello</b><br>world &amp; all", "Hello\nworld & all");
   plain("<i>caf&#233;</i>", "caf\xc3\xa9");
   plain("Final A snapshot<br/>Fin &eacute;", "Final A snapshot\nFin \xc3\xa9");
   plain("caf&eacute;", "caf\xc3\xa9");
   /* Paragraph separators and line breaks both map to one plain newline. */
   plain("A<ps/>B", "A\nB");
   plain("A<ps>B<br/>C", "A\nB\nC");
   plain("<a href=\"https://example.test\">link</a>", "link");
   plain("<script>bad()</script>safe", "bad()safe");

   char *html = eflmail_rich_to_html(
      "<b>x &amp; y</b><br><a href=\"https://e.test\">link</a>");
   assert(html);
   contains(html, "<!DOCTYPE html>");
   contains(html, "<meta charset=\"UTF-8\">");
   contains(html, "<strong>x &amp; y</strong><br>");
   contains(html, "<a href=\"https://e.test\">link</a>");
   contains(html, "</p>\n</body></html>\n");
   assert(!strstr(html, "<script"));
   free(html);
   html = eflmail_rich_to_html("<script>alert(1)</script>");
   assert(html && !strstr(html, "<script") && strstr(html, "alert(1)"));
   free(html);

   char *markup = eflmail_rich_from_plain("a & b < c\nline2\r\nline3");
   assert(markup && !strcmp(markup, "a &amp; b &lt; c<br>line2<br>line3"));
   plain(markup, "a & b < c\nline2\nline3");
   free(markup);

   assert(eflmail_rich_url_valid("https://example.test/a"));
   assert(eflmail_rich_url_valid("http://example.test"));
   assert(eflmail_rich_url_valid("mailto:user@example.test"));
   assert(eflmail_rich_url_valid("HTTPS://EXAMPLE.TEST"));
   assert(!eflmail_rich_url_valid("javascript:alert(1)"));
   assert(!eflmail_rich_url_valid("file:///etc/passwd"));
   assert(!eflmail_rich_url_valid("https://example.test/a b"));
   assert(!eflmail_rich_url_valid("https://example.test/\"x"));
   assert(!eflmail_rich_url_valid("https://"));
   assert(!eflmail_rich_url_valid(NULL));

   assert(!eflmail_rich_normalize("\xff"));
   assert(!eflmail_rich_from_plain("\xff"));
   char *empty = eflmail_rich_normalize(NULL);
   assert(empty && !*empty);
   free(empty);

   puts("rich-text ok");
   return 0;
}
