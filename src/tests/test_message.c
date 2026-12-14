#include "../message.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int failures;
#define CHECK(x) do { if (!(x)) { failures++; fprintf(stderr,"FAIL %d: %s\n", __LINE__, #x); } } while (0)
int main(void)
{
   struct { const char *raw, *expected; } cases[] = {
      {"Subject:\r\n =?UTF-8?B?Q2Fmw6k=?=\r\nContent-Type: text/plain;\r\n charset=UTF-8\r\nContent-Transfer-Encoding: base64\r\n\r\nQ2Fmw6k=", "Café"},
      {"Subject: Plain\r\n\r\nHello\r\nworld", "Hello\nworld"},
      {"Content-Type: text/plain; charset=UTF-8\r\nContent-Transfer-Encoding: base64\r\n\r\nQm9uam91ciDDqQ==\r\n", "Bonjour é"},
      {"Content-Type: text/plain; charset=\"iso-8859-1\"\r\nContent-Transfer-Encoding: quoted-printable\r\n\r\ncaf=E9=\r\n!", "café!"},
      {"Content-Type: text/html\r\n\r\n<b>HTML</b>", "HTML message: use View HTML to display formatting."},
      {"Content-Type: multipart/mixed; boundary=test\r\n\r\n--test", NULL},
      {"Content-Transfer-Encoding: base64\r\n\r\n!!!!", NULL},
      {"Content-Transfer-Encoding: base64\r\n\r\na===", NULL},
      {"Content-Transfer-Encoding: quoted-printable\r\n\r\n=GG", NULL},
      {"Content-Type: text/plain; charset=unknown\r\n\r\nText", NULL},
      {"missing separator", NULL},
      {"Content-Type: text/plain; charset=utf-8\r\n\r\n\xff", NULL},
   };
   for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++)
   {
      char *error = NULL, *text = eflmail_message_decode(cases[i].raw, strlen(cases[i].raw), &error);
      if (cases[i].expected) CHECK(text && !error && !strcmp(text, cases[i].expected));
      else CHECK(!text && error);
      free(text); free(error);
   }
   struct { const char *raw, *expected; } headers[] = {
      {"=?UTF-8?B?Q2Fmw6k=?=", "Café"},
      {"=?iso-8859-1?Q?caf=E9?= =?UTF-8?Q?_test?=", "café test"},
      {"Plain <test@example.invalid>", "Plain <test@example.invalid>"},
      {"Synthetic\tmetadata", "Synthetic metadata"},
      {"=?UTF-8?Q?Synthetic=09metadata=0D=0Aline?=", "Synthetic metadata line"},
      {"Bad\177control", "Bad control"},
      {"=?UTF-8?Q?bad=XX?=", "(unsupported encoded header)"},
   };
   for (size_t i = 0; i < sizeof headers / sizeof headers[0]; i++)
   {
      char *value = eflmail_header_decode(headers[i].raw);
      CHECK(value && !strcmp(value, headers[i].expected));
      free(value);
   }
   char *big = calloc(EFLMAIL_BODY_MAX + 2, 1), *error;
   char *text = eflmail_message_decode(big, EFLMAIL_BODY_MAX + 1, &error);
   CHECK(!text && error); free(text); free(error); free(big);
   return failures ? 1 : 0;
}
