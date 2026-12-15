#define _GNU_SOURCE
#include "rich_text.h"
#include <glib.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
   char *data;
   size_t len, cap;
   int failed;
} Buf;

static int buf_add(Buf *b, const char *text, size_t n)
{
   if (b->failed) return -1;
   if (n > EFLMAIL_RICH_TEXT_MAX - b->len) { b->failed = 1; return -1; }
   if (b->len + n + 1 > b->cap) {
      size_t cap = b->cap ? b->cap : 256;
      while (cap < b->len + n + 1) cap *= 2;
      char *next = realloc(b->data, cap);
      if (!next) { b->failed = 1; return -1; }
      b->data = next; b->cap = cap;
   }
   memcpy(b->data + b->len, text, n);
   b->len += n; b->data[b->len] = 0;
   return 0;
}
static int buf_puts(Buf *b, const char *text)
{ return buf_add(b, text, strlen(text)); }
static int buf_putc(Buf *b, char c)
{ return buf_add(b, &c, 1); }

static size_t utf8_encode(unsigned long cp, char out[4])
{
   if (cp < 0x80) { out[0] = (char)cp; return 1; }
   if (cp < 0x800) {
      out[0] = (char)(0xc0 | (cp >> 6)); out[1] = (char)(0x80 | (cp & 0x3f)); return 2;
   }
   if (cp < 0x10000) {
      out[0] = (char)(0xe0 | (cp >> 12)); out[1] = (char)(0x80 | ((cp >> 6) & 0x3f));
      out[2] = (char)(0x80 | (cp & 0x3f)); return 3;
   }
   out[0] = (char)(0xf0 | (cp >> 18)); out[1] = (char)(0x80 | ((cp >> 12) & 0x3f));
   out[2] = (char)(0x80 | ((cp >> 6) & 0x3f)); out[3] = (char)(0x80 | (cp & 0x3f)); return 4;
}

/* HTML 4 named character references plus apos, sorted by name for binary
 * search. Elementary's entry markup emits these (e.g. &eacute; for the
 * precomposed e-acute) beside numeric references; anything else stays text. */
typedef struct { char name[10]; unsigned short cp; } Named_Entity;
static const Named_Entity named_entities[] = {
   {"AElig",198},
   {"Aacute",193},
   {"Acirc",194},
   {"Agrave",192},
   {"Alpha",913},
   {"Aring",197},
   {"Atilde",195},
   {"Auml",196},
   {"Beta",914},
   {"Ccedil",199},
   {"Chi",935},
   {"Dagger",8225},
   {"Delta",916},
   {"ETH",208},
   {"Eacute",201},
   {"Ecirc",202},
   {"Egrave",200},
   {"Epsilon",917},
   {"Eta",919},
   {"Euml",203},
   {"Gamma",915},
   {"Iacute",205},
   {"Icirc",206},
   {"Igrave",204},
   {"Iota",921},
   {"Iuml",207},
   {"Kappa",922},
   {"Lambda",923},
   {"Mu",924},
   {"Ntilde",209},
   {"Nu",925},
   {"OElig",338},
   {"Oacute",211},
   {"Ocirc",212},
   {"Ograve",210},
   {"Omega",937},
   {"Omicron",927},
   {"Oslash",216},
   {"Otilde",213},
   {"Ouml",214},
   {"Phi",934},
   {"Pi",928},
   {"Prime",8243},
   {"Psi",936},
   {"Rho",929},
   {"Scaron",352},
   {"Sigma",931},
   {"THORN",222},
   {"Tau",932},
   {"Theta",920},
   {"Uacute",218},
   {"Ucirc",219},
   {"Ugrave",217},
   {"Upsilon",933},
   {"Uuml",220},
   {"Xi",926},
   {"Yacute",221},
   {"Yuml",376},
   {"Zeta",918},
   {"aacute",225},
   {"acirc",226},
   {"acute",180},
   {"aelig",230},
   {"agrave",224},
   {"alefsym",8501},
   {"alpha",945},
   {"amp",38},
   {"and",8743},
   {"ang",8736},
   {"apos",39},
   {"aring",229},
   {"asymp",8776},
   {"atilde",227},
   {"auml",228},
   {"bdquo",8222},
   {"beta",946},
   {"brvbar",166},
   {"bull",8226},
   {"cap",8745},
   {"ccedil",231},
   {"cedil",184},
   {"cent",162},
   {"chi",967},
   {"circ",710},
   {"clubs",9827},
   {"cong",8773},
   {"copy",169},
   {"crarr",8629},
   {"cup",8746},
   {"curren",164},
   {"dArr",8659},
   {"dagger",8224},
   {"darr",8595},
   {"deg",176},
   {"delta",948},
   {"diams",9830},
   {"divide",247},
   {"eacute",233},
   {"ecirc",234},
   {"egrave",232},
   {"empty",8709},
   {"emsp",8195},
   {"ensp",8194},
   {"epsilon",949},
   {"equiv",8801},
   {"eta",951},
   {"eth",240},
   {"euml",235},
   {"euro",8364},
   {"exist",8707},
   {"fnof",402},
   {"forall",8704},
   {"frac12",189},
   {"frac14",188},
   {"frac34",190},
   {"frasl",8260},
   {"gamma",947},
   {"ge",8805},
   {"gt",62},
   {"hArr",8660},
   {"harr",8596},
   {"hearts",9829},
   {"hellip",8230},
   {"iacute",237},
   {"icirc",238},
   {"iexcl",161},
   {"igrave",236},
   {"image",8465},
   {"infin",8734},
   {"int",8747},
   {"iota",953},
   {"iquest",191},
   {"isin",8712},
   {"iuml",239},
   {"kappa",954},
   {"lArr",8656},
   {"lambda",955},
   {"lang",9001},
   {"laquo",171},
   {"larr",8592},
   {"lceil",8968},
   {"ldquo",8220},
   {"le",8804},
   {"lfloor",8970},
   {"lowast",8727},
   {"loz",9674},
   {"lrm",8206},
   {"lsaquo",8249},
   {"lsquo",8216},
   {"lt",60},
   {"macr",175},
   {"mdash",8212},
   {"micro",181},
   {"middot",183},
   {"minus",8722},
   {"mu",956},
   {"nabla",8711},
   {"nbsp",160},
   {"ndash",8211},
   {"ne",8800},
   {"ni",8715},
   {"not",172},
   {"notin",8713},
   {"nsub",8836},
   {"ntilde",241},
   {"nu",957},
   {"oacute",243},
   {"ocirc",244},
   {"oelig",339},
   {"ograve",242},
   {"oline",8254},
   {"omega",969},
   {"omicron",959},
   {"oplus",8853},
   {"or",8744},
   {"ordf",170},
   {"ordm",186},
   {"oslash",248},
   {"otilde",245},
   {"otimes",8855},
   {"ouml",246},
   {"para",182},
   {"part",8706},
   {"permil",8240},
   {"perp",8869},
   {"phi",966},
   {"pi",960},
   {"piv",982},
   {"plusmn",177},
   {"pound",163},
   {"prime",8242},
   {"prod",8719},
   {"prop",8733},
   {"psi",968},
   {"quot",34},
   {"rArr",8658},
   {"radic",8730},
   {"rang",9002},
   {"raquo",187},
   {"rarr",8594},
   {"rceil",8969},
   {"rdquo",8221},
   {"real",8476},
   {"reg",174},
   {"rfloor",8971},
   {"rho",961},
   {"rlm",8207},
   {"rsaquo",8250},
   {"rsquo",8217},
   {"sbquo",8218},
   {"scaron",353},
   {"sdot",8901},
   {"sect",167},
   {"shy",173},
   {"sigma",963},
   {"sigmaf",962},
   {"sim",8764},
   {"spades",9824},
   {"sub",8834},
   {"sube",8838},
   {"sum",8721},
   {"sup",8835},
   {"sup1",185},
   {"sup2",178},
   {"sup3",179},
   {"supe",8839},
   {"szlig",223},
   {"tau",964},
   {"there4",8756},
   {"theta",952},
   {"thetasym",977},
   {"thinsp",8201},
   {"thorn",254},
   {"tilde",732},
   {"times",215},
   {"trade",8482},
   {"uArr",8657},
   {"uacute",250},
   {"uarr",8593},
   {"ucirc",251},
   {"ugrave",249},
   {"uml",168},
   {"upsih",978},
   {"upsilon",965},
   {"uuml",252},
   {"weierp",8472},
   {"xi",958},
   {"yacute",253},
   {"yen",165},
   {"yuml",255},
   {"zeta",950},
   {"zwj",8205},
   {"zwnj",8204},
};

/* Recognizes a semicolon-terminated entity at s and writes its UTF-8 value.
 * Returns bytes consumed, or 0 when the text is not a supported entity. */
static size_t entity_decode(const char *s, size_t n, char out[4], size_t *out_len)
{
   if (!n || s[0] != '&') return 0;
   if (n >= 4 && s[1] == '#') {
      size_t i = 2;
      int hex = 0;
      if (s[i] == 'x' || s[i] == 'X') { hex = 1; i++; }
      size_t digits = i;
      unsigned long cp = 0;
      while (i < n && i - digits < 8) {
         unsigned digit;
         if (s[i] >= '0' && s[i] <= '9') digit = (unsigned)(s[i] - '0');
         else if (hex && s[i] >= 'a' && s[i] <= 'f') digit = (unsigned)(s[i] - 'a' + 10);
         else if (hex && s[i] >= 'A' && s[i] <= 'F') digit = (unsigned)(s[i] - 'A' + 10);
         else break;
         cp = cp * (hex ? 16u : 10u) + digit;
         if (cp > 0x10fffful) return 0;
         i++;
      }
      if (i == digits || i >= n || s[i] != ';' || !cp || (cp >= 0xd800 && cp <= 0xdfff)) return 0;
      *out_len = utf8_encode(cp, out);
      return i + 1;
   }
   size_t end = 1;
   while (end < n && end < 10 && ((s[end] >= 'a' && s[end] <= 'z') ||
          (s[end] >= 'A' && s[end] <= 'Z') || (s[end] >= '0' && s[end] <= '9'))) end++;
   if (end >= n || s[end] != ';' || end < 3) return 0;
   char name[10];
   memcpy(name, s + 1, end - 1); name[end - 1] = 0;
   size_t lo = 0, hi = sizeof named_entities / sizeof *named_entities;
   while (lo < hi) {
      size_t mid = lo + (hi - lo) / 2;
      int order = strcmp(named_entities[mid].name, name);
      if (!order) { *out_len = utf8_encode(named_entities[mid].cp, out); return end + 1; }
      if (order < 0) lo = mid + 1; else hi = mid;
   }
   return 0;
}

static int add_entity(Buf *b, const char *entity)
{ return buf_puts(b, entity); }

static int add_text(Buf *b, const char *s, size_t n, int escape)
{
   size_t i = 0;
   while (i < n) {
      char decoded[4]; size_t decoded_len = 0;
      size_t used = entity_decode(s + i, n - i, decoded, &decoded_len);
      if (used) {
         if (escape && decoded_len == 1) {
            if (decoded[0] == '&') { if (add_entity(b, "&amp;")) return -1; i += used; continue; }
            if (decoded[0] == '<') { if (add_entity(b, "&lt;")) return -1; i += used; continue; }
            if (decoded[0] == '>') { if (add_entity(b, "&gt;")) return -1; i += used; continue; }
         }
         if (buf_add(b, decoded, decoded_len)) return -1;
         i += used; continue;
      }
      char c = s[i++];
      if (escape) {
         if (c == '&') { if (add_entity(b, "&amp;")) return -1; continue; }
         if (c == '<') { if (add_entity(b, "&lt;")) return -1; continue; }
         if (c == '>') { if (add_entity(b, "&gt;")) return -1; continue; }
      }
      if (buf_putc(b, c)) return -1;
   }
   return 0;
}

typedef struct {
   int closing;
   int recognized;
   int empty;
   char tag;
   char href[EFLMAIL_RICH_URL_MAX + 1];
} Tag;

static int ascii_space(char c)
{ return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

static int href_value(const char *s, size_t n, char out[EFLMAIL_RICH_URL_MAX + 1])
{
   size_t i = 0;
   while (i < n) {
      if (i + 4 <= n && !g_ascii_strncasecmp(s + i, "href", 4) &&
          (i == 0 || ascii_space(s[i - 1]) || s[i - 1] == '/')) {
         size_t j = i + 4;
         while (j < n && ascii_space(s[j])) j++;
         if (j >= n || s[j] != '=') return 0;
         j++;
         while (j < n && ascii_space(s[j])) j++;
         if (j >= n) return 0;
         char quote = 0;
         if (s[j] == '"' || s[j] == '\'') quote = s[j++];
         size_t start = j;
         while (j < n && (quote ? s[j] != quote : !ascii_space(s[j]))) j++;
         size_t len = j - start;
         if (!len || len > EFLMAIL_RICH_URL_MAX) return 0;
         Buf decoded = {0};
         if (add_text(&decoded, s + start, len, 0) || !decoded.data) { free(decoded.data); return 0; }
         size_t decoded_len = decoded.len;
         if (decoded_len > EFLMAIL_RICH_URL_MAX || !eflmail_rich_url_valid(decoded.data)) {
            free(decoded.data); return 0;
         }
         memcpy(out, decoded.data, decoded_len + 1);
         free(decoded.data);
         return 1;
      }
      i++;
   }
   return 0;
}

/* Returns 1 for a tag-like construct, 0 for a literal '<'. */
static int parse_tag(const char *s, size_t n, size_t *used, Tag *t)
{
   if (n < 3 || s[0] != '<') return 0;
   size_t end = 1;
   while (end < n && s[end] != '>') end++;
   if (end >= n) return 0;
   size_t i = 1;
   if (i >= end || ascii_space(s[i])) return 0;
   memset(t, 0, sizeof *t);
   if (s[i] == '/') { t->closing = 1; i++; if (i >= end || ascii_space(s[i])) return 0; }
   size_t start = i;
   while (i < end && ((s[i] >= 'a' && s[i] <= 'z') || (s[i] >= 'A' && s[i] <= 'Z') ||
          (s[i] >= '0' && s[i] <= '9') || s[i] == '_' || s[i] == '-')) i++;
   size_t name_len = i - start;
   if (!name_len || name_len >= 16) return 0;
   char name[16];
   for (size_t k = 0; k < name_len; k++) name[k] = (char)g_ascii_tolower(s[start + k]);
   name[name_len] = 0;
   const char *rest = s + i;
   size_t rest_len = end - i;
   *used = end + 1;
   if (!strcmp(name, "br")) { t->recognized = t->empty = 1; t->tag = 'r'; }
   else if (!strcmp(name, "ps")) { t->recognized = t->empty = 1; t->tag = 'p'; }
   else if (!strcmp(name, "tab")) { t->recognized = t->empty = 1; t->tag = 't'; }
   else if (!strcmp(name, "b") || !strcmp(name, "strong")) { t->recognized = 1; t->tag = 'b'; }
   else if (!strcmp(name, "i") || !strcmp(name, "em")) { t->recognized = 1; t->tag = 'e'; }
   else if (!strcmp(name, "u") || !strcmp(name, "link") || !strcmp(name, "underline")) { t->recognized = 1; t->tag = 'l'; }
   else if (!strcmp(name, "a")) {
      t->recognized = 1; t->tag = 'a';
      if (!t->closing && !href_value(rest, rest_len, t->href)) t->recognized = 0;
   }
   if (t->closing && t->empty) t->recognized = 0;
   return 1;
}

static int emit_open(Buf *b, const Tag *t)
{
   switch (t->tag) {
      case 'b': return buf_puts(b, "<b>");
      case 'e': return buf_puts(b, "<em>");
      case 'l': return buf_puts(b, "<link>");
      case 'a': {
         if (buf_puts(b, "<a href=\"")) return -1;
         for (const char *p = t->href; *p; p++) {
            if (*p == '&') { if (buf_puts(b, "&amp;")) return -1; }
            else if (*p == '"') { if (buf_puts(b, "&quot;")) return -1; }
            else if (*p == '<') { if (buf_puts(b, "&lt;")) return -1; }
            else if (*p == '>') { if (buf_puts(b, "&gt;")) return -1; }
            else if (buf_putc(b, *p)) return -1;
         }
         return buf_puts(b, "\">");
      }
      case 'r': return buf_puts(b, "<br>");
      case 'p': return buf_puts(b, "<ps>");
      case 't': return buf_puts(b, "<tab>");
   }
   return 0;
}
static int emit_close(Buf *b, char tag)
{
   switch (tag) {
      case 'b': return buf_puts(b, "</b>");
      case 'e': return buf_puts(b, "</em>");
      case 'l': return buf_puts(b, "</link>");
      case 'a': return buf_puts(b, "</a>");
   }
   return 0;
}

typedef struct { char tag; int emitted; } Open;
static int stack_has(const Open *stack, int depth, char tag)
{
   for (int i = 0; i < depth; i++) if (stack[i].tag == tag) return 1;
   return 0;
}

char *eflmail_rich_normalize(const char *markup)
{
   if (!markup) markup = "";
   size_t n = strnlen(markup, EFLMAIL_RICH_TEXT_MAX + 1);
   if (n > EFLMAIL_RICH_TEXT_MAX || !g_utf8_validate(markup, (gssize)n, NULL)) return NULL;
   Buf out = {0};
   Open stack[64];
   int depth = 0;
   size_t i = 0;
   while (i < n && !out.failed) {
      if (markup[i] != '<') {
         size_t start = i;
         while (i < n && markup[i] != '<') i++;
         add_text(&out, markup + start, i - start, 1);
         continue;
      }
      Tag t; size_t used = 0;
      if (!parse_tag(markup + i, n - i, &used, &t)) {
         buf_puts(&out, "&lt;"); i++;
         continue;
      }
      i += used;
      if (!t.recognized) continue;
      if (t.empty) { if (!t.closing) emit_open(&out, &t); continue; }
      if (t.closing) {
         int pos = -1;
         for (int k = depth - 1; k >= 0; k--) if (stack[k].tag == t.tag) { pos = k; break; }
         if (pos < 0) continue;
         while (depth > pos + 1) {
            Open top = stack[--depth];
            if (top.emitted) emit_close(&out, top.tag);
         }
         Open top = stack[--depth];
         if (top.emitted) emit_close(&out, top.tag);
         continue;
      }
      int emitted = !stack_has(stack, depth, t.tag);
      if (depth < (int)G_N_ELEMENTS(stack)) {
         stack[depth].tag = t.tag; stack[depth].emitted = emitted; depth++;
      } else emitted = 0;
      if (emitted) emit_open(&out, &t);
   }
   while (depth > 0) {
      Open top = stack[--depth];
      if (top.emitted) emit_close(&out, top.tag);
   }
   if (out.failed) { free(out.data); return NULL; }
   if (!out.data) out.data = strdup("");
   return out.data;
}

char *eflmail_rich_to_plain(const char *markup)
{
   char *normal = eflmail_rich_normalize(markup);
   if (!normal) return NULL;
   Buf out = {0};
   size_t n = strlen(normal), i = 0;
   while (i < n && !out.failed) {
      if (normal[i] != '<') {
         size_t start = i;
         while (i < n && normal[i] != '<') i++;
         add_text(&out, normal + start, i - start, 0);
         continue;
      }
      Tag t; size_t used = 0;
      if (!parse_tag(normal + i, n - i, &used, &t)) { buf_putc(&out, '<'); i++; continue; }
      i += used;
      if (!t.recognized) continue;
      if (t.empty && !t.closing && (t.tag == 'r' || t.tag == 'p')) buf_putc(&out, '\n');
      else if (t.empty && !t.closing && t.tag == 't') buf_putc(&out, '\t');
   }
   free(normal);
   if (out.failed) { free(out.data); return NULL; }
   if (!out.data) out.data = strdup("");
   return out.data;
}

int eflmail_rich_has_formatting(const char *markup)
{
   char *normal = eflmail_rich_normalize(markup);
   if (!normal) return 0;
   int found = strstr(normal,"<b>") || strstr(normal,"<em>") || strstr(normal,"<link>") || strstr(normal,"<a ");
   free(normal);
   return !!found;
}

static int html_tag(Buf *out, const Tag *t)
{
   if (t->empty) {
      if (t->closing) return 0;
      if (t->tag == 'r') return buf_puts(out, "<br>");
      if (t->tag == 'p') return buf_puts(out, "</p>\n<p>");
      if (t->tag == 't') return buf_puts(out, "&#9;");
      return 0;
   }
   if (t->closing) {
      if (t->tag == 'b') return buf_puts(out, "</strong>");
      if (t->tag == 'e') return buf_puts(out, "</em>");
      if (t->tag == 'l') return buf_puts(out, "</u>");
      if (t->tag == 'a') return buf_puts(out, "</a>");
      return 0;
   }
   if (t->tag == 'b') return buf_puts(out, "<strong>");
   if (t->tag == 'e') return buf_puts(out, "<em>");
   if (t->tag == 'l') return buf_puts(out, "<u>");
   if (t->tag == 'a') {
      if (buf_puts(out, "<a href=\"")) return -1;
      for (const char *p = t->href; *p; p++) {
         if (*p == '&') { if (buf_puts(out, "&amp;")) return -1; }
         else if (*p == '"') { if (buf_puts(out, "&quot;")) return -1; }
         else if (*p == '<') { if (buf_puts(out, "&lt;")) return -1; }
         else if (*p == '>') { if (buf_puts(out, "&gt;")) return -1; }
         else if (buf_putc(out, *p)) return -1;
      }
      return buf_puts(out, "\">");
   }
   return 0;
}

char *eflmail_rich_to_html(const char *markup)
{
   char *normal = eflmail_rich_normalize(markup);
   if (!normal) return NULL;
   Buf out = {0};
   buf_puts(&out, "<!DOCTYPE html>\n<html><head><meta charset=\"UTF-8\"><title></title></head><body>\n<p>");
   size_t n = strlen(normal), i = 0;
   while (i < n && !out.failed) {
      if (normal[i] != '<') {
         size_t start = i;
         while (i < n && normal[i] != '<') i++;
         buf_add(&out, normal + start, i - start);
         continue;
      }
      Tag t; size_t used = 0;
      if (!parse_tag(normal + i, n - i, &used, &t)) { buf_putc(&out, '<'); i++; continue; }
      i += used;
      if (t.recognized) html_tag(&out, &t);
   }
   buf_puts(&out, "</p>\n</body></html>\n");
   free(normal);
   if (out.failed) { free(out.data); return NULL; }
   return out.data;
}

char *eflmail_rich_from_plain(const char *plain)
{
   if (!plain) plain = "";
   size_t n = strnlen(plain, EFLMAIL_RICH_TEXT_MAX + 1);
   if (n > EFLMAIL_RICH_TEXT_MAX || !g_utf8_validate(plain, (gssize)n, NULL)) return NULL;
   Buf out = {0};
   for (size_t i = 0; i < n && !out.failed; i++) {
      if (plain[i] == '\r') {
         if (i + 1 < n && plain[i + 1] == '\n') i++;
         buf_puts(&out, "<br>");
      } else if (plain[i] == '\n') buf_puts(&out, "<br>");
      else if (plain[i] == '&') buf_puts(&out, "&amp;");
      else if (plain[i] == '<') buf_puts(&out, "&lt;");
      else if (plain[i] == '>') buf_puts(&out, "&gt;");
      else buf_putc(&out, plain[i]);
   }
   if (out.failed) { free(out.data); return NULL; }
   if (!out.data) out.data = strdup("");
   return out.data;
}

int eflmail_rich_url_valid(const char *url)
{
   if (!url) return 0;
   size_t n = strnlen(url, EFLMAIL_RICH_URL_MAX + 1);
   if (!n || n > EFLMAIL_RICH_URL_MAX || !g_utf8_validate(url, (gssize)n, NULL)) return 0;
   for (size_t i = 0; i < n; i++) {
      unsigned char c = (unsigned char)url[i];
      if (c < 0x20 || c == 0x7f || c == ' ' || c == '"' || c == '\'' || c == '<' || c == '>' || c == '\\') return 0;
   }
   int http = !g_ascii_strncasecmp(url, "http://", 7) || !g_ascii_strncasecmp(url, "https://", 8);
   int mail = !g_ascii_strncasecmp(url, "mailto:", 7);
   if (!http && !mail) return 0;
   const char *rest = url + (mail ? 7 : !g_ascii_strncasecmp(url, "https://", 8) ? 8 : 7);
   return *rest != 0;
}
