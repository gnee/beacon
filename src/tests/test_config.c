#include "../config.h"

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
test_valid_full(void)
{
   Eflmail_Account acc;
   char *err = NULL;
   const char *text =
      "name = personal\n"
      "imap_host = imap.example.org\n"
      "imap_port = 1993\n"
      "imap_tls = true\n"
      "smtp_host = smtp.example.org\n"
      "smtp_port = 1465\n"
      "smtp_tls = false\n"
      "username = user@example.org\n"
      "password = secret\n";

   CHECK(eflmail_config_parse_text(text, &acc, &err) == 0,
         "parse failed: %s", err ? err : "(none)");
   CHECK(acc.name && !strcmp(acc.name, "personal"), "name");
   CHECK(acc.imap_host && !strcmp(acc.imap_host, "imap.example.org"),
         "imap_host");
   CHECK(acc.imap_port == 1993, "imap_port = %d", acc.imap_port);
   CHECK(acc.imap_tls == 1, "imap_tls = %d", acc.imap_tls);
   CHECK(acc.smtp_host && !strcmp(acc.smtp_host, "smtp.example.org"),
         "smtp_host");
   CHECK(acc.smtp_port == 1465, "smtp_port = %d", acc.smtp_port);
   CHECK(acc.smtp_tls == 0, "smtp_tls = %d", acc.smtp_tls);
   CHECK(acc.username && !strcmp(acc.username, "user@example.org"),
         "username");
   CHECK(acc.password && !strcmp(acc.password, "secret"), "password");
   eflmail_account_free(&acc);
   free(err);
}

static void
test_defaults(void)
{
   Eflmail_Account acc;
   char *err = NULL;
   const char *text =
      "name = x\n"
      "imap_host = h\n"
      "smtp_host = h\n"
      "username = u\n";

   CHECK(eflmail_config_parse_text(text, &acc, &err) == 0,
         "parse failed: %s", err ? err : "(none)");
   CHECK(acc.imap_port == 993, "default imap_port = %d", acc.imap_port);
   CHECK(acc.smtp_port == 465, "default smtp_port = %d", acc.smtp_port);
   CHECK(acc.imap_tls == 1, "default imap_tls = %d", acc.imap_tls);
   CHECK(acc.smtp_tls == 1, "default smtp_tls = %d", acc.smtp_tls);
   CHECK(acc.password == NULL, "password should stay NULL");
   eflmail_account_free(&acc);
   free(err);
}

static void
test_missing_required(void)
{
   Eflmail_Account acc;
   char *err = NULL;

   CHECK(eflmail_config_parse_text("imap_host = h\n", &acc, &err) == -1,
         "should fail with only imap_host");
   CHECK(err && strstr(err, "required"), "error should mention required: %s",
         err ? err : "(none)");
   free(err);

   err = NULL;
   CHECK(eflmail_config_parse_text(
            "name = x\nimap_host = h\nsmtp_host = h\n", &acc, &err) == -1,
         "should fail with missing username");
   free(err);
}

static void
test_invalid_port(void)
{
   Eflmail_Account acc;
   char *err = NULL;
   const char *base =
      "name = x\nimap_host = h\nsmtp_host = h\nusername = u\n";

   err = NULL;
   CHECK(eflmail_config_parse_text("name = x\nimap_host = h\nsmtp_host = h\n"
            "username = u\nimap_port = abc\n", &acc, &err) == -1,
         "non-numeric port accepted");
   CHECK(err && strstr(err, "imap_port"), "error should mention imap_port");
   free(err);

   err = NULL;
   CHECK(eflmail_config_parse_text("name = x\nimap_host = h\nsmtp_host = h\n"
            "username = u\nimap_port = 0\n", &acc, &err) == -1,
         "port 0 accepted");
   free(err);

   err = NULL;
   CHECK(eflmail_config_parse_text("name = x\nimap_host = h\nsmtp_host = h\n"
            "username = u\nsmtp_port = 70000\n", &acc, &err) == -1,
         "port 70000 accepted");
   free(err);

   /* boundary values are valid */
   CHECK(eflmail_config_parse_text("name = x\nimap_host = h\nsmtp_host = h\n"
            "username = u\nimap_port = 1\nsmtp_port = 65535\n",
            &acc, &err) == 0, "boundary ports rejected: %s",
         err ? err : "(none)");
   free(err);
   (void)base;
}

static void
test_invalid_tls(void)
{
   Eflmail_Account acc;
   char *err = NULL;

   CHECK(eflmail_config_parse_text(
            "name = x\nimap_host = h\nsmtp_host = h\nusername = u\n"
            "imap_tls = maybe\n", &acc, &err) == -1,
         "non-boolean tls accepted");
   CHECK(err && strstr(err, "imap_tls"), "error should mention imap_tls");
   free(err);

   /* alternate booleans accepted */
   CHECK(eflmail_config_parse_text(
            "name = x\nimap_host = h\nsmtp_host = h\nusername = u\n"
            "smtp_tls = no\nimap_tls = 1\n", &acc, &err) == 0,
         "alternate booleans rejected: %s", err ? err : "(none)");
   CHECK(acc.smtp_tls == 0 && acc.imap_tls == 1, "boolean values");
   free(err);
}

static void
test_comments_and_blank_lines(void)
{
   Eflmail_Account acc;
   char *err = NULL;
   const char *text =
      "# full comment\n"
      "\n"
      "name = x   # trailing comment\n"
      "  imap_host = h  \t\n"
      "\n"
      "smtp_host = h\n"
      "username = u\n"
      "   \n";

   CHECK(eflmail_config_parse_text(text, &acc, &err) == 0,
         "parse with comments failed: %s", err ? err : "(none)");
   CHECK(acc.name && !strcmp(acc.name, "x"), "name with comment = %s",
         acc.name ? acc.name : "(null)");
   CHECK(acc.imap_host && !strcmp(acc.imap_host, "h"), "whitespace trim");
   eflmail_account_free(&acc);
   free(err);
}

static void
test_malformed_lines(void)
{
   Eflmail_Account acc;
   char *err = NULL;

   CHECK(eflmail_config_parse_text("name = x\njust a word\n", &acc, &err)
            == -1, "line without '=' accepted");
   CHECK(err && strstr(err, "'='"), "error should mention '='");
   free(err);

   err = NULL;
   CHECK(eflmail_config_parse_text("name = x\n = value\n", &acc, &err)
            == -1, "empty key accepted");
   free(err);

   err = NULL;
   CHECK(eflmail_config_parse_text("name =\n", &acc, &err) == -1,
         "empty name accepted");
   free(err);
}

static void
test_unknown_keys_ignored(void)
{
   Eflmail_Account acc;
   char *err = NULL;

   CHECK(eflmail_config_parse_text(
            "name = x\nimap_host = h\nsmtp_host = h\nusername = u\n"
            "future_feature = 42\n", &acc, &err) == 0,
         "unknown key rejected: %s", err ? err : "(none)");
   eflmail_account_free(&acc);
   free(err);
}

static void
test_last_duplicate_wins(void)
{
   Eflmail_Account acc;
   char *err = NULL;

   CHECK(eflmail_config_parse_text(
            "name = first\nimap_host = h\nsmtp_host = h\nusername = u\n"
            "imap_host = second\n", &acc, &err) == 0,
         "parse failed: %s", err ? err : "(none)");
   CHECK(acc.imap_host && !strcmp(acc.imap_host, "second"),
         "duplicate imap_host = %s", acc.imap_host ? acc.imap_host : "(null)");
   eflmail_account_free(&acc);
   free(err);
}

static void
test_parse_file_missing(void)
{
   Eflmail_Account acc;
   char *err = NULL;

   CHECK(eflmail_config_parse_file("/nonexistent/eflmail-test.conf", &acc,
            &err) == -1, "missing file should fail");
   CHECK(err && strstr(err, "cannot open"), "error should mention open");
   free(err);
}

static void
test_empty_text(void)
{
   Eflmail_Account acc;
   char *err = NULL;

   CHECK(eflmail_config_parse_text("", &acc, &err) == -1,
         "empty text should fail (missing required keys)");
   free(err);
}

static void test_managed_password(void)
{
   Eflmail_Account account;char *error=NULL;
   const char *prefix="name=x\nimap_host=h\nsmtp_host=h\nusername=u\npassword_base64=";
   char text[512];snprintf(text,sizeof text,"%sICMgc2VjcmV0ID0gIA==\n",prefix);
   CHECK(!eflmail_config_parse_text(text,&account,&error) && account.password && !strcmp(account.password," # secret =  "),"literal password roundtrip");
   eflmail_account_free(&account);free(error);
   const char *bad[]={"A===","AA=A","AB==","AAAA","AAB=","not_base64","===="};
   for (size_t i=0;i<sizeof bad/sizeof bad[0];i++) {
      error=NULL;snprintf(text,sizeof text,"%s%s\n",prefix,bad[i]);
      CHECK(eflmail_config_parse_text(text,&account,&error)<0,"reject invalid encoded password");
      CHECK(error && !strstr(error,bad[i]),"do not echo encoded secret");eflmail_account_free(&account);free(error);
   }
}

int
main(void)
{
   test_managed_password();
   test_valid_full();
   test_defaults();
   test_missing_required();
   test_invalid_port();
   test_invalid_tls();
   test_comments_and_blank_lines();
   test_malformed_lines();
   test_unknown_keys_ignored();
   test_last_duplicate_wins();
   test_parse_file_missing();
   test_empty_text();

   if (failures)
   {
      printf("%d check(s) failed\n", failures);
      return 1;
   }
   printf("all config checks passed\n");
   return 0;
}