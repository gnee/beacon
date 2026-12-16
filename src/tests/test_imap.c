#include "../imap.h"

#include <Eina.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures = 0;

#define CHECK(cond, ...) do { \
   if (!(cond)) { \
      failures++; \
      printf("FAIL %s:%d: ", __func__, __LINE__); \
      printf(__VA_ARGS__); \
      printf("\n"); \
   } \
} while (0)

static void
test_tagged_ok(void)
{
   Eflmail_Imap_Parser *p = eflmail_imap_parser_new(0);
   Eflmail_Imap_Response r;

   CHECK(eflmail_imap_parser_feed(p,
         "A001 OK [READ-WRITE] Login completed\r\n",
         strlen("A001 OK [READ-WRITE] Login completed\r\n")) == 0, "feed");
   CHECK(eflmail_imap_parser_next(p, &r) == 1, "response queued");
   CHECK(r.kind == EFLMAIL_IMAP_TAGGED, "kind = %d", r.kind);
   CHECK(r.tag && !strcmp(r.tag, "A001"), "tag = %s", r.tag ? r.tag : "(null)");
   CHECK(r.name && !strcmp(r.name, "OK"), "name = %s", r.name ? r.name : "(null)");
   CHECK(r.rest && !strcmp(r.rest, "[READ-WRITE] Login completed"),
         "rest = %s", r.rest ? r.rest : "(null)");
   eflmail_imap_response_free(&r);
   eflmail_imap_parser_free(p);
}

static void
test_untagged_numbered(void)
{
   Eflmail_Imap_Parser *p = eflmail_imap_parser_new(0);
   Eflmail_Imap_Response r;

   CHECK(eflmail_imap_parser_feed(p, "* 12 EXISTS\r\n",
         strlen("* 12 EXISTS\r\n")) == 0, "feed");
   CHECK(eflmail_imap_parser_next(p, &r) == 1, "response queued");
   CHECK(r.kind == EFLMAIL_IMAP_UNTAGGED, "kind = %d", r.kind);
   CHECK(r.tag == NULL, "tag should be NULL");
   CHECK(r.number == 12, "number = %ld", r.number);
   CHECK(r.name && !strcmp(r.name, "EXISTS"), "name = %s",
         r.name ? r.name : "(null)");
   eflmail_imap_response_free(&r);
   eflmail_imap_parser_free(p);
}

static void
test_untagged_preauth(void)
{
   Eflmail_Imap_Parser *p = eflmail_imap_parser_new(0);
   Eflmail_Imap_Response r;

   CHECK(eflmail_imap_parser_feed(p,
         "* PREAUTH [CAPABILITY IMAP4rev1] already logged in\r\n",
         strlen("* PREAUTH [CAPABILITY IMAP4rev1] already logged in\r\n")) == 0,
         "feed");
   CHECK(eflmail_imap_parser_next(p, &r) == 1, "response queued");
   CHECK(r.kind == EFLMAIL_IMAP_UNTAGGED, "kind = %d", r.kind);
   CHECK(r.number == -1, "number = %ld (expected -1)", r.number);
   CHECK(r.name && !strcmp(r.name, "PREAUTH"), "name = %s",
         r.name ? r.name : "(null)");
   CHECK(r.rest && !strcmp(r.rest, "[CAPABILITY IMAP4rev1] already logged in"),
         "rest = %s", r.rest ? r.rest : "(null)");
   eflmail_imap_response_free(&r);
   eflmail_imap_parser_free(p);
}

static void
test_continuation(void)
{
   Eflmail_Imap_Parser *p = eflmail_imap_parser_new(0);
   Eflmail_Imap_Response r;

   CHECK(eflmail_imap_parser_feed(p, "+ id name\r\n",
         strlen("+ id name\r\n")) == 0, "feed");
   CHECK(eflmail_imap_parser_next(p, &r) == 1, "response queued");
   CHECK(r.kind == EFLMAIL_IMAP_CONT, "kind = %d", r.kind);
   CHECK(r.rest && !strcmp(r.rest, "id name"), "rest = %s",
         r.rest ? r.rest : "(null)");
   eflmail_imap_response_free(&r);
   eflmail_imap_parser_free(p);
}

static void
test_fragmented_input(void)
{
   Eflmail_Imap_Parser *p = eflmail_imap_parser_new(0);
   const char *stream =
      "* 1 EXISTS\r\n"
      "+ go ahead\r\n"
      "A002 BAD bogus command\r\n";
   Eflmail_Imap_Response r;
   size_t i;

   /* Feed one byte at a time, splitting even the CRLF pairs. */
   for (i = 0; stream[i]; i++)
      CHECK(eflmail_imap_parser_feed(p, stream + i, 1) == 0,
            "feed byte %zu", i);

   CHECK(eflmail_imap_parser_next(p, &r) == 1, "first response");
   CHECK(r.kind == EFLMAIL_IMAP_UNTAGGED && r.number == 1 &&
         r.name && !strcmp(r.name, "EXISTS"), "first = untagged 1 EXISTS");
   eflmail_imap_response_free(&r);

   CHECK(eflmail_imap_parser_next(p, &r) == 1, "second response");
   CHECK(r.kind == EFLMAIL_IMAP_CONT && r.rest && !strcmp(r.rest, "go ahead"),
         "second = continuation");
   eflmail_imap_response_free(&r);

   CHECK(eflmail_imap_parser_next(p, &r) == 1, "third response");
   CHECK(r.kind == EFLMAIL_IMAP_TAGGED && r.tag && !strcmp(r.tag, "A002") &&
         r.name && !strcmp(r.name, "BAD"), "third = tagged BAD");
   eflmail_imap_response_free(&r);

   CHECK(eflmail_imap_parser_next(p, &r) == 0, "queue should be empty");
   eflmail_imap_parser_free(p);
}

static void
test_malformed_lines(void)
{
   Eflmail_Imap_Parser *p = eflmail_imap_parser_new(0);
   Eflmail_Imap_Response r;

   /* No space after the tag, no leading marker: malformed. */
   CHECK(eflmail_imap_parser_feed(p, "oops\r\nA003\r\n",
         strlen("oops\r\nA003\r\n")) == 0, "feed");
   CHECK(eflmail_imap_parser_next(p, &r) == 1, "first queued");
   CHECK(r.kind == EFLMAIL_IMAP_MALFORMED && r.rest &&
         !strcmp(r.rest, "oops"), "first malformed, rest = %s",
         r.rest ? r.rest : "(null)");
   eflmail_imap_response_free(&r);
   CHECK(eflmail_imap_parser_next(p, &r) == 1, "second queued");
   CHECK(r.kind == EFLMAIL_IMAP_MALFORMED, "second malformed");
   eflmail_imap_response_free(&r);
   eflmail_imap_parser_free(p);
}

static void
test_literal(void)
{
   Eflmail_Imap_Parser *p = eflmail_imap_parser_new(0);
   Eflmail_Imap_Response r;

   CHECK(eflmail_imap_parser_feed(p, "* 4 FETCH {3}\r\n",
         strlen("* 4 FETCH {3}\r\n")) == 0, "feed");
   CHECK(eflmail_imap_parser_next(p, &r) == 0, "not queued before literal");
   CHECK(eflmail_imap_parser_feed(p, "abc", 3) == 0, "feed literal");
   CHECK(eflmail_imap_parser_next(p, &r) == 0, "not queued before tail CRLF");
   CHECK(eflmail_imap_parser_feed(p, "\r\n", 2) == 0, "feed tail");
   CHECK(eflmail_imap_parser_next(p, &r) == 1, "response queued");
   CHECK(r.kind == EFLMAIL_IMAP_UNTAGGED && r.number == 4 &&
         r.name && !strcmp(r.name, "FETCH"), "kind/number/name");
   CHECK(r.literal && !strcmp(r.literal, "abc") && r.literal_len == 3,
         "literal = %s (len %lu)", r.literal ? r.literal : "(null)",
         (unsigned long)r.literal_len);
   eflmail_imap_response_free(&r);
   eflmail_imap_parser_free(p);
}

static void
test_literal_fragmented(void)
{
   Eflmail_Imap_Parser *p = eflmail_imap_parser_new(0);
   Eflmail_Imap_Response r;

   CHECK(eflmail_imap_parser_feed(p, "* 5 BODY {2}\r\n",
         strlen("* 5 BODY {2}\r\n")) == 0, "feed");
   CHECK(eflmail_imap_parser_feed(p, "x", 1) == 0, "feed 1");
   CHECK(eflmail_imap_parser_feed(p, "y\r\n", 3) == 0, "feed 2 + tail");
   CHECK(eflmail_imap_parser_next(p, &r) == 1, "response queued");
   CHECK(r.literal && !strcmp(r.literal, "xy") && r.literal_len == 2,
         "literal = %s", r.literal ? r.literal : "(null)");
   eflmail_imap_response_free(&r);
   eflmail_imap_parser_free(p);
}

static void
test_bounded_buffer(void)
{
   Eflmail_Imap_Parser *p = eflmail_imap_parser_new(16);
   Eflmail_Imap_Response r;

   /* 20 bytes with no CRLF exceed the 16-byte bound. */
   CHECK(eflmail_imap_parser_feed(p, "AAAAAAAAAAAAAAAAAAAA", 20) == -1,
         "overflow must report -1");
   CHECK(eflmail_imap_parser_feed(p, "BBBB\r\n", 6) == -1,
         "parser stays failed after overflow");
   CHECK(eflmail_imap_parser_next(p, &r) == 0, "nothing queued");
   eflmail_imap_parser_free(p);
}

static void
test_queue_order_and_empty(void)
{
   Eflmail_Imap_Parser *p = eflmail_imap_parser_new(0);
   Eflmail_Imap_Response r;

   CHECK(eflmail_imap_parser_next(p, &r) == 0, "empty queue");
   CHECK(eflmail_imap_parser_feed(p,
         "* 1 EXISTS\r\n* 2 RECENT\r\nA001 OK done\r\n",
         strlen("* 1 EXISTS\r\n* 2 RECENT\r\nA001 OK done\r\n")) == 0,
         "feed");
   CHECK(eflmail_imap_parser_next(p, &r) == 1 && r.number == 1 &&
         r.name && !strcmp(r.name, "EXISTS"), "order 1");
   eflmail_imap_response_free(&r);
   CHECK(eflmail_imap_parser_next(p, &r) == 1 && r.number == 2 &&
         r.name && !strcmp(r.name, "RECENT"), "order 2");
   eflmail_imap_response_free(&r);
   CHECK(eflmail_imap_parser_next(p, &r) == 1 && r.kind ==
         EFLMAIL_IMAP_TAGGED && r.name && !strcmp(r.name, "OK"), "order 3");
   eflmail_imap_response_free(&r);
   CHECK(eflmail_imap_parser_next(p, &r) == 0, "queue drained");
   eflmail_imap_parser_free(p);
}

static void
test_literal_edges_and_limits(void)
{
   const char *streams[] = {
      "* 1 FETCH (BODY[] {0}\r\n)\r\n",
      "* 1 FETCH (BODY[] {4}\r\na\r\nb)\r\n",
   };
   for (size_t i = 0; i < 2; i++)
   {
      Eflmail_Imap_Parser *p = eflmail_imap_parser_new(256);
      Eflmail_Imap_Response r;
      for (size_t j = 0; streams[i][j]; j++)
         CHECK(!eflmail_imap_parser_feed(p, streams[i] + j, 1), "fragmented literal");
      CHECK(eflmail_imap_parser_next(p, &r), "literal edge response");
      CHECK(r.literal && r.literal_len == (i ? 4 : 0), "literal length");
      CHECK(r.rest && strchr(r.rest, ')'), "nonempty literal tail preserved");
      eflmail_imap_response_free(&r);
      eflmail_imap_parser_free(p);
   }
   const char *bad[] = {
      "* 1 FETCH {999999999999999999999999999}\r\n",
      "* 1 FETCH {1000}\r\n",
      "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA\r\n",
      "* 1 FETCH {0}\r\nAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA",
   };
   for (size_t i = 0; i < 4; i++)
   {
      Eflmail_Imap_Parser *p = eflmail_imap_parser_new(128);
      CHECK(eflmail_imap_parser_feed(p, bad[i], strlen(bad[i])) < 0,
            "over-limit input %zu must fail", i);
      eflmail_imap_parser_free(p);
   }
}

static void test_mailbox_labels(void)
{
   const char *cases[][2]={
      {"Messages envoy&AOk-s","Messages envoyés"},
      {"Corbeille","Corbeille"},{"Drafts &- notes + stuff","Drafts & notes + stuff"},
      {"~peter/mail/&U,BTFw-/&ZeVnLIqe-","~peter/mail/台北/日本語"},
      {"Emoji &2D3eAA-","Emoji 😀"},{"Déjà UTF-8","Déjà UTF-8"},
      {"&AOk-/&APY-","é/ö"},{"", ""},
   };
   for (size_t i=0;i<sizeof cases/sizeof cases[0];i++) {
      char *label=eflmail_imap_mailbox_label(cases[i][0]);
      CHECK(label && !strcmp(label,cases[i][1]),"mailbox label case %zu",i);free(label);
   }
   const char *bad[]={"A & B","&AOk","&A-","&AA-","&AAA-","&AAo-","&AOl-","&2AA-","&3AA-","&2AAAAA-","&AOk=-","&//8-"};
   for (size_t i=0;i<sizeof bad/sizeof bad[0];i++) {
      char *label=eflmail_imap_mailbox_label(bad[i]);
      CHECK(label && !strcmp(label,bad[i]),"invalid mailbox stays unchanged %zu",i);free(label);
   }
   char *long_label=eflmail_imap_mailbox_label("&U,BTF1PwUxdT8FMXU,BTF1PwUxdT8FMXU,BTF1PwUxdT8FMXU,BTF1PwUxdT8FMXU,BTF1PwUxdT8FMXU,BTF1PwUxdT8FMXU,BTF1PwUxc-");
   CHECK(long_label && !strcmp(long_label,"台北台北台北台北台北台北台北台北台北台北台北台北台北台北台北台北台北台北台北台北"),"UTF-8 expansion can exceed encoded length");free(long_label);
   CHECK(!eflmail_imap_mailbox_label(NULL),"NULL mailbox label");
}

int
main(void)
{
   eina_init();

   test_mailbox_labels();
   test_literal_edges_and_limits();
   test_tagged_ok();
   test_untagged_numbered();
   test_untagged_preauth();
   test_continuation();
   test_fragmented_input();
   test_malformed_lines();
   test_literal();
   test_literal_fragmented();
   test_bounded_buffer();
   test_queue_order_and_empty();

   eina_shutdown();

   if (failures)
   {
      printf("%d check(s) failed\n", failures);
      return 1;
   }
   printf("all imap parser checks passed\n");
   return 0;
}