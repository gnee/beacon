#ifndef EFLMAIL_RICH_TEXT_H
#define EFLMAIL_RICH_TEXT_H
/* Restricted rich-text model shared by the composer, drafts and SMTP.
 *
 * The editor uses Elementary entry markup. Only inline emphasis, underline,
 * safe web/mail links, line/paragraph breaks and tabs survive normalization.
 * Unknown tags are dropped; their text content is retained. No HTML, scripts,
 * remote resources or local paths are accepted from the editor. */
#define EFLMAIL_RICH_URL_MAX 4096u
/* Markup expansion bound: escaping &, < and > costs at most five bytes per
 * byte and <br> at most four, so five times the 8 MiB durable draft
 * plain-text budget lets every legacy plain draft still derive its canonical
 * markup instead of becoming unloadable. */
#define EFLMAIL_RICH_TEXT_MAX (5u * 8u * 1024u * 1024u)

/* Canonical Entry markup: allowed tags balanced, text entity-escaped.
 * Returns NULL for invalid UTF-8 or when the output exceeds the limit. */
char *eflmail_rich_normalize(const char *markup);
/* Plain UTF-8 text, no formatting tags. NULL is treated as empty. */
char *eflmail_rich_to_plain(const char *markup);
/* Complete UTF-8 HTML document with a plain body fragment; links retained. */
char *eflmail_rich_to_html(const char *markup);
/* Entry markup for plain text (escapes &, < and >, keeps line breaks). */
char *eflmail_rich_from_plain(const char *plain);
/* http(s):// or mailto: only, bounded and free of controls/quotes. */
int eflmail_rich_url_valid(const char *url);
/* Non-zero when the canonical markup carries emphasis or links that a plain
 * text body cannot represent. */
int eflmail_rich_has_formatting(const char *markup);
#endif
