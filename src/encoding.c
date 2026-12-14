#include "encoding.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static const char alphabet[] =
   "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

char *eflmail_base64_encode(const unsigned char *data, size_t length)
{
   if (length > SIZE_MAX - 2) return NULL;
   size_t groups = (length + 2) / 3;
   if (groups > (SIZE_MAX - 1) / 4) return NULL;
   char *out = malloc(groups * 4 + 1);
   if (!out) return NULL;
   size_t n = 0;
   for (size_t i = 0; i < length; i += 3) {
      unsigned int v = (unsigned int)data[i] << 16;
      if (i + 1 < length) v |= (unsigned int)data[i + 1] << 8;
      if (i + 2 < length) v |= data[i + 2];
      out[n++] = alphabet[v >> 18];
      out[n++] = alphabet[(v >> 12) & 63];
      out[n++] = i + 1 < length ? alphabet[(v >> 6) & 63] : '=';
      out[n++] = i + 2 < length ? alphabet[v & 63] : '=';
   }
   out[n] = 0;
   return out;
}

static int value(unsigned char c)
{
   if (c >= 'A' && c <= 'Z') return c - 'A';
   if (c >= 'a' && c <= 'z') return c - 'a' + 26;
   if (c >= '0' && c <= '9') return c - '0' + 52;
   if (c == '+') return 62;
   if (c == '/') return 63;
   return -1;
}

int eflmail_base64_decode(const char *text, size_t length, unsigned char **out, size_t *out_length)
{
   if (!out || !out_length || (length && !text) || length % 4) return -1;
   size_t padding = length ? (text[length - 1] == '=') + (text[length - 2] == '=') : 0;
   if (padding > 2) return -1;
   size_t groups = length / 4;
   if (groups > (SIZE_MAX - 1) / 3) return -1;
   size_t capacity = groups * 3;
   unsigned char *decoded = capacity ? malloc(capacity) : NULL;
   if (capacity && !decoded) return -1;
   size_t n = 0;
   for (size_t i = 0; i < groups; i++) {
      const unsigned char *row = (const unsigned char *)text + i * 4;
      int a = value(row[0]), b = value(row[1]);
      int c = row[2] == '=' ? -2 : value(row[2]);
      int d = row[3] == '=' ? -2 : value(row[3]);
      int last = (i + 1 == groups);
      if (a < 0 || b < 0 || c == -1 || d == -1) goto invalid;
      if (!last && (c < 0 || d < 0)) goto invalid;
      if (last) {
         if (c == -2 && d != -2) goto invalid;
         if (c == -2 && b & 0x0f) goto invalid;
         if (c >= 0 && d == -2 && c & 0x03) goto invalid;
      }
      unsigned int v = (unsigned int)a << 18 | (unsigned int)b << 12 |
         (unsigned int)(c < 0 ? 0 : c) << 6 | (unsigned int)(d < 0 ? 0 : d);
      decoded[n++] = (unsigned char)(v >> 16);
      if (c >= 0) decoded[n++] = (unsigned char)(v >> 8);
      if (d >= 0) decoded[n++] = (unsigned char)v;
   }
   if (!n) { free(decoded); decoded = NULL; }
   *out = decoded;
   *out_length = n;
   return 0;
invalid:
   free(decoded);
   return -1;
}
