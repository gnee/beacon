/* Deterministic loopback tests for the Ecore_Con IMAP connection.
 *
 * A mock IMAP server (ecore_con_server_add on 127.0.0.1) scripts greetings,
 * LOGIN and LIST replies; the client connection is driven by
 * an Ecore timer deadline. Only loopback sockets and synthetic credentials
 * are used; no outside service is contacted.
 */

#ifndef _GNU_SOURCE
# define _GNU_SOURCE
#endif

#include "../connection.h"

#include <Elementary.h>
#include <Ecore.h>
#include <Ecore_Con.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>

static int failures = 0;

#define CHECK(cond, ...) \
   do { if (!(cond)) { failures++; printf("FAIL %s:%d: ", __func__, __LINE__); \
        printf(__VA_ARGS__); printf("\n"); } } while (0)

/* ---- Mock IMAP server ---- */

typedef enum
{
   MOCK_LOGIN_OK = 0, /* * OK greeting, A001 OK, then LIST replies */
   MOCK_LOGIN_NO,     /* * OK greeting, A001 NO [AUTHENTICATE] ... */
   MOCK_PREAUTH,      /* * PREAUTH greeting: LOGIN is skipped      */
   MOCK_SILENT,
   MOCK_BYE,
   MOCK_LIST_NO,
   MOCK_MALFORMED,
   MOCK_METADATA,
   MOCK_EMPTY,
   MOCK_SELECT_NO,
   MOCK_FETCH_NO,
   MOCK_BODY,
   MOCK_BODY_NO,
   MOCK_BODY_HTML,
   MOCK_BODY_BIG,
   MOCK_UID_VALID,
   MOCK_UID_RESELECT,
   MOCK_UID_ZERO,
   MOCK_UID_OVERFLOW,
   MOCK_UID_CONFLICT
} Mock_Mode;

typedef struct
{
   Mock_Mode mode;
   Eina_Strbuf *sb;     /* buffers partial client lines */
   Eina_List *received; /* complete lines the client sent */
   int selections;
   int client_adds;     /* debug: CLIENT_ADD events seen */
} Mock;

static Eina_Bool
on_mock_event(void *data, int type, void *ev)
{
   Mock *m = data;

   /* ECORE_CON_EVENT_* are extern int variables, not enum constants,
    * so they cannot be used as case labels. */
   if (type == ECORE_CON_EVENT_CLIENT_ADD)
   {
      Ecore_Con_Event_Client_Add *e = ev;
      const char *greet;

      m->client_adds++;
      if (m->mode == MOCK_SILENT) return ECORE_CALLBACK_RENEW;
      if (m->mode == MOCK_BYE || m->mode == MOCK_MALFORMED)
      {
         const char *reply = m->mode == MOCK_BYE ? "* BYE Maintenance\r\n" : "broken\r\n";
         ecore_con_client_send(e->client, reply, strlen(reply));
         return ECORE_CALLBACK_RENEW;
      }
      greet =
         (m->mode == MOCK_PREAUTH)
         ? "* PREAUTH [CAPABILITY IMAP4rev1] already logged in\r\n"
         : "* OK [CAPABILITY IMAP4rev1] Server ready\r\n";
      ecore_con_client_send(e->client, greet, strlen(greet));
   }
   else if (type == ECORE_CON_EVENT_CLIENT_DATA)
   {
      Ecore_Con_Event_Client_Data *e = ev;
      const char *s, *eol;
      char *line;

      eina_strbuf_append_length(m->sb, e->data, e->size);
      s = eina_strbuf_string_get(m->sb);
      eol = strstr(s, "\r\n");
      while (eol) /* retain and process every complete command */
      {
         line = strndup(s, eol - s);
         eina_strbuf_remove(m->sb, 0, eol - s + 2);

         if (strstr(line, "LOGIN"))
            CHECK(!strcmp(line, "A001 LOGIN \"test user\" \"s\\\"e\\\\cret\""),
                  "LOGIN must quote/escape synthetic credentials");
         if (strstr(line, "LOGIN"))
         {
            const char *reply =
               (m->mode == MOCK_LOGIN_NO)
               ? "A999 OK Unrelated tag\r\nA001 NO [AUTHENTICATE] Invalid credentials\r\n"
               : "A001 OK [READ-WRITE] Login completed\r\n";
            ecore_con_client_send(e->client, reply, strlen(reply));
         }
         else if (!strcmp(line, "A006 CAPABILITY"))
         {
            const char *reply = "* CAPABILITY IMAP4rev1\r\nA006 OK Capabilities\r\n";
            ecore_con_client_send(e->client, reply, strlen(reply));
         }
         else if (strstr(line, "LIST"))
         {
            CHECK(!strcmp(line, "A002 LIST \"\" \"*\""), "invalid LIST command");
            CHECK(m->mode != MOCK_LOGIN_NO, "LIST after rejected login");
            const char *reply =
               "* LIST (\\HasChildren \\nOsElEcT) \"/\" \"[Provider]\"\r\n"
               "* LIST (\\NonExistent) \"/\" \"Virtual parent\"\r\n"
               "* LIST (\\HasNoChildren) \"/\" INBOX\r\n"
               "* LIST (\\NoSelectExtra \\HasNoChildren) \"/\" \"Work Projects\"\r\n"
               "* LIST () NIL Flat\r\n"
               "* LIST () \".\" \"With\\\"Quote\"\r\n"
               "* LIST () \".\" {7}\r\nLiteral\r\n"
               "A002 OK [READ-WRITE] List completed\r\n";
            if (m->mode == MOCK_LIST_NO) reply = "A002 NO Listing rejected\r\n";
            ecore_con_client_send(e->client, reply, strlen(reply));
         }
         else if (strstr(line, "EXAMINE"))
         {
            CHECK(!strcmp(line, "A003 EXAMINE \"INBOX\""), "EXAMINE syntax");
            const char *reply = m->mode == MOCK_EMPTY ? "* 0 EXISTS\r\nA003 OK Selected\r\n" :
               m->mode == MOCK_SELECT_NO ? "A003 NO Fixture select rejected\r\n" :
               "* 100 EXISTS\r\nA003 OK Selected\r\n";
            m->selections++;
            if (m->mode >= MOCK_UID_VALID) {
               const char *identity = m->mode == MOCK_UID_VALID ? "* OK [UIDVALIDITY 4294967295] Valid\r\n" :
                  m->mode == MOCK_UID_ZERO ? "* OK [UIDVALIDITY 0] Invalid\r\n" :
                  m->mode == MOCK_UID_OVERFLOW ? "* OK [UIDVALIDITY 4294967296] Invalid\r\n" :
                  m->mode == MOCK_UID_CONFLICT ? "* OK [UIDVALIDITY 7] First\r\n* OK [UIDVALIDITY 8] Conflicting\r\n" :
                  m->selections == 1 ? "* OK [UIDVALIDITY 71] First\r\n" : "";
               if (m->mode == MOCK_UID_RESELECT && m->selections > 1)
                  reply = "* 100 EXISTS\r\nA003 OK [UIDVALIDITY 72] Reset\r\n";
               if (*identity) ecore_con_client_send(e->client,identity,strlen(identity));
            }
            ecore_con_client_send(e->client, reply, strlen(reply));
         }
         else if (strstr(line, "UID FETCH"))
         {
            CHECK(!strcmp(line, "A005 UID FETCH 901 (UID BODY.PEEK[]<0.4194305>)") || (m->mode==MOCK_BODY_BIG && strstr(line,"<0.67108865>")), "partial BODY.PEEK syntax");
            if (m->mode == MOCK_BODY_NO)
            {
               const char *reply = "A005 NO Body fixture rejected\r\n";
               ecore_con_client_send(e->client, reply, strlen(reply));
            }
            else
            {
               const char *raw = m->mode == MOCK_BODY_HTML ?
                  "Content-Type: text/html\r\n\r\n<b>Unsupported</b>" :
                  "Content-Type: text/plain; charset=UTF-8\r\nContent-Transfer-Encoding: base64\r\n\r\nQ2Fmw6k=";
               size_t n = m->mode == MOCK_BODY_BIG ? 4194305 : strlen(raw);
               char prefix[128];
               int len = snprintf(prefix, sizeof prefix, "* 51 FETCH (UID 901 BODY[]<0> {%zu}\r\n", n);
               ecore_con_client_send(e->client, prefix, len);
               if (m->mode == MOCK_BODY_BIG)
               {
                  char *large = malloc(n); memset(large, 'x', n); memcpy(large,"Subject: Large\r\n\r\n",18);
                  ecore_con_client_send(e->client, large, n); free(large);
               }
               else ecore_con_client_send(e->client, raw, n);
               const char *tail = ")\r\nA005 OK Body complete\r\n";
               ecore_con_client_send(e->client, tail, strlen(tail));
            }
         }
         else if (strstr(line, "FETCH"))
         {
            CHECK(!strcmp(line, "A004 FETCH 51:100 (UID FLAGS RFC822.SIZE BODY.PEEK[HEADER.FIELDS (SUBJECT FROM DATE)])"),
                  "bounded metadata-only FETCH syntax");
            if (m->mode == MOCK_FETCH_NO)
            {
               const char *reply = "A004 NO Fixture fetch rejected\r\n";
               ecore_con_client_send(e->client, reply, strlen(reply));
            }
            else
            {
               const char *headers = "Subject: Local fixture\r\n continuation\r\nFrom: Test <test@example.invalid>\r\nDate: Fri, 11 Dec 2026 10:00:00 +0000\r\n\r\n";
               char reply[2048];
               int n = snprintf(reply, sizeof reply,
                  "* 51 FETCH (UID 901 FLAGS (\\Seen \\dRaFt) RFC822.SIZE 456 BODY[HEADER.FIELDS (SUBJECT FROM DATE)] {%zu}\r\n%s)\r\n"
                  "* 52 FETCH (BODY[HEADER.FIELDS (SUBJECT FROM DATE)] {2}\r\n\r\n UID 902 FLAGS (\\Drafted) RFC822.SIZE 12)\r\n"
                  "A004 OK Metadata complete\r\n", strlen(headers), headers);
               /* Fragment the literal response at arbitrary boundaries. */
               ecore_con_client_send(e->client, reply, 17);
               ecore_con_client_send(e->client, reply + 17, n - 17);
            }
         }
         else CHECK(0, "unexpected client command");
         m->received = eina_list_append(m->received, line);
         s = eina_strbuf_string_get(m->sb);
         eol = strstr(s, "\r\n");
      }
   }
   return ECORE_CALLBACK_RENEW;
}

/* ---- Result capture ---- */

typedef struct
{
   Eflmail_Connection *conn;
   int mailbox_calls, metadata_calls, reselect;
   uint32_t validities[2];
   int want_body;
   int body_calls;
   int expect_body_error,large_retry;
   int want_metadata;
   int message_count;
   int login_calls;
   int failed;
   int login_ok;           /* -1 = not yet reported */
   char *login_error;
   const char **folder_names;
   int folder_count;       /* -1 = not yet reported */
   Eina_List *statuses;
} Result;

static void
cb_status(void *data, const char *status)
{
   Result *r = data;
   r->statuses = eina_list_append(r->statuses, strdup(status));
   if (!strcmp(status, "Listing rejected") || !strncmp(status, "Fixture ", 8) || strstr(status,"UIDVALIDITY")) r->failed = 1;
}

static void
cb_login(void *data, int ok, const char *error)
{
   Result *r = data;
   CHECK(eflmail_connection_online(r->conn)==!!ok,"transport authentication state disagrees with login");
   r->login_calls++;
   r->login_ok = ok;
   r->login_error = error ? strdup(error) : NULL;
}

static void
cb_folders(void *data, const char **names, int count)
{
   Result *r = data;
   int i;

   r->folder_count = count;
   r->folder_names = calloc(count + 1, sizeof *r->folder_names);
   if (!r->folder_names) return;
   for (i = 0; i < count; i++)
      r->folder_names[i] = strdup(names[i]);
   if (r->want_metadata)
      CHECK(eflmail_connection_select(r->conn, "INBOX") == 0, "select must start from folders callback");
}

static void
cb_messages(void *data, const Eflmail_Message *messages, int count)
{
   Result *r = data;
   r->message_count = count;
   r->metadata_calls++;
   CHECK(r->mailbox_calls >= r->metadata_calls,"mailbox identity precedes metadata");
   CHECK(count == 0 || count == 2, "metadata count");
   if (count != 2) return;
   CHECK(messages[0].uid == 901 && messages[0].size == 456 && messages[0].seen,
         "UID/size/flags");
   CHECK(messages[0].draft && !messages[1].draft,"exact case-insensitive Draft flag");
   CHECK(!strcmp(messages[0].subject, "Local fixture continuation"), "unfolded subject");
   CHECK(!strcmp(messages[0].from, "Test <test@example.invalid>"), "sender");
   CHECK(messages[1].uid == 902 && messages[1].size == 12 && !messages[1].seen,
         "metadata attributes after literal");
   CHECK(!strcmp(messages[1].subject, "(no subject)"), "missing header fallback");
   if (r->reselect && r->metadata_calls == 1)
      CHECK(!eflmail_connection_select(r->conn,"INBOX"),"reselect after UIDVALIDITY reset");
   if (r->want_body)
      CHECK(!eflmail_connection_fetch_body(r->conn, 901), "body request must start");
}

static void
cb_mailbox(void *data, const char *mailbox, uint32_t validity)
{
   Result *r = data;
   CHECK(!strcmp(mailbox,"INBOX"),"selected mailbox name");
   CHECK(r->mailbox_calls < 2,"bounded mailbox callbacks");
   if (r->mailbox_calls < 2) r->validities[r->mailbox_calls] = validity;
   r->mailbox_calls++;
}

static void
cb_body(void *data, unsigned long uid, const char *body, const char *error)
{
   Result *r = data;
   r->body_calls++;
   CHECK(uid == 901, "body UID");
   if (r->large_retry && r->body_calls==1) {
      CHECK(!body && error && strstr(error,"Retrieve larger"),"visible retrieval limit");
      CHECK(!eflmail_connection_fetch_large(r->conn,0,uid),"explicit larger retrieval"); return;
   }
   if (r->large_retry) { CHECK(body && !error && strlen(body)==4194305-18,"complete larger body decoded"); return; }
   if (r->expect_body_error) CHECK(!body && error, "body error");
   else CHECK(body && !error && (!strcmp(body, "Café") || !strcmp(body,"HTML message: use View HTML to display formatting.")), "decoded body");
   /* The second callback must be synchronous from the cache: no extra network
    * command is accepted after result_done below ends the scenario. */
   if (r->body_calls == 1)
      CHECK(!eflmail_connection_fetch_body(r->conn, 901), "cached body request");
}

static Eina_Bool
result_done(void *data)
{
   Result *r = data;
   if (r->reselect) return r->metadata_calls >= 2 || r->failed;
   if (r->want_body) return r->body_calls >= 2 || r->failed || r->login_ok == 0;
   return (r->want_metadata ? r->message_count >= 0 : r->folder_names != NULL) ||
      (r->login_ok == 0) || r->failed;
}

static void
free_result(Result *r)
{
   char *s;
   int i;

   free(r->login_error);
   for (i = 0; i < r->folder_count; i++)
      free((char *)r->folder_names[i]);
   free(r->folder_names);
   EINA_LIST_FREE(r->statuses, s) free(s);
}

/* A real deadline lets asynchronous connect/resolve work complete. A fixed
 * iteration count can expire in milliseconds on a busy/nonblocking loop. */
static Eina_Bool
poll_result(void *data)
{
   if (!result_done(data)) return ECORE_CALLBACK_RENEW;
   ecore_main_loop_quit();
   return ECORE_CALLBACK_RENEW;
}

static Eina_Bool
deadline_reached(void *data)
{
   (void)data;
   ecore_main_loop_quit();
   return ECORE_CALLBACK_RENEW;
}

static Eina_Bool
listener_ready(void *data)
{
   if (ecore_con_server_fd_get(data) >= 0) ecore_main_loop_quit();
   return ECORE_CALLBACK_RENEW;
}

/* Run one scenario: mock server + real connection over loopback. */
static void
run_scenario(Mock_Mode mode, Result *res)
{
   Mock mock = {.mode=mode,.sb=eina_strbuf_new()};
   Eflmail_Connection_Cbs cbs = {0};
   Eflmail_Connection *conn;
   Ecore_Con_Server *srv;
   Ecore_Event_Handler *h1, *h2;
   char *s_dummy;
   Ecore_Timer *poll, *deadline;
   int port;

   cbs.user_data = res;
   cbs.on_status = cb_status;
   cbs.on_login = cb_login;
   cbs.on_folders = cb_folders;
   cbs.on_messages = cb_messages;
   cbs.on_body = cb_body;
   cbs.on_mailbox_selected = cb_mailbox;

   srv = ecore_con_server_add(ECORE_CON_REMOTE_TCP, "127.0.0.1", 0, &mock);
   CHECK(srv != NULL, "mock server_add failed");
   if (!srv) { eina_strbuf_free(mock.sb); return; }
   /* Listening setup is asynchronous; query the kernel-assigned port only
    * after the socket exists. No reservation/rebind race or shared ports. */
   poll = ecore_timer_add(0.001, listener_ready, srv);
   deadline = ecore_timer_add(2.0, deadline_reached, NULL);
   ecore_main_loop_begin();
   ecore_timer_del(poll);
   ecore_timer_del(deadline);
   struct sockaddr_in addr;
   socklen_t addrlen = sizeof addr;
   port = 0;
   if (getsockname(ecore_con_server_fd_get(srv),
                   (struct sockaddr *)&addr, &addrlen) == 0)
      port = ntohs(addr.sin_port);
   CHECK(port > 0, "ephemeral listening port unavailable: %d", port);
   conn = eflmail_connection_new("127.0.0.1", port, 0, "test user", "s\"e\\cret", &cbs);
   CHECK(conn != NULL, "connection_new failed");
   res->conn = conn;
   CHECK(!eflmail_connection_online(conn),"new transport must be offline before authentication");

   h1 = ecore_event_handler_add(ECORE_CON_EVENT_CLIENT_ADD, on_mock_event, &mock);
   h2 = ecore_event_handler_add(ECORE_CON_EVENT_CLIENT_DATA, on_mock_event, &mock);
   CHECK(h1 != NULL && h2 != NULL, "mock event handlers not registered");

   if (conn)
      eflmail_connection_options_set(conn, mode == MOCK_SILENT ? 0.05 : 1.0, NULL);
   if (conn)
      CHECK(eflmail_connection_start(conn) == 0, "connection_start failed");

   poll = ecore_timer_add(0.001, poll_result, res);
   deadline = ecore_timer_add(2.0, deadline_reached, NULL);
   ecore_main_loop_begin();
   ecore_timer_del(poll);
   ecore_timer_del(deadline);
   CHECK(result_done(res), "scenario %d exceeded two-second deadline", mode);

   CHECK(mock.client_adds == 1, "exactly one loopback client expected");
   if (mode == MOCK_PREAUTH)
   {
      Eina_List *l;
      char *line;
      EINA_LIST_FOREACH(mock.received, l, line)
         CHECK(!strstr(line, "LOGIN"), "PREAUTH must skip LOGIN");
   }
   ecore_event_handler_del(h1);
   ecore_event_handler_del(h2);
   eflmail_connection_free(conn);
   ecore_con_server_del(srv);
   EINA_LIST_FREE(mock.received, s_dummy) free(s_dummy);
   eina_strbuf_free(mock.sb);
}

/* ---- Tests ---- */

static void
test_login_success_and_listing(void)
{
   Result res = { .login_ok = -1, .folder_count = -1 };

   run_scenario(MOCK_LOGIN_OK, &res);

   CHECK(res.login_ok == 1,
         "login did not succeed (login_ok = %d)", res.login_ok);
   CHECK(res.folder_count == 5,
         "expected 5 folders (got %d)", res.folder_count);
   if (res.folder_count == 5)
   {
      CHECK(res.folder_names &&
            !strcmp(res.folder_names[0], "INBOX"),
            "folder 0 = %s", res.folder_names ? res.folder_names[0] : "(null)");
      CHECK(res.folder_names &&
            !strcmp(res.folder_names[1], "Work Projects"),
            "folder 1 = %s", res.folder_names ? res.folder_names[1] : "(null)");
   }
   if (res.folder_count == 5)
   {
      CHECK(!strcmp(res.folder_names[2], "Flat"), "NIL delimiter");
      CHECK(!strcmp(res.folder_names[3], "With\"Quote"), "escaped quoted mailbox");
      CHECK(!strcmp(res.folder_names[4], "Literal"), "literal mailbox");
   }
   free_result(&res);
}

static void
test_login_failure(void)
{
   Result res = { .login_ok = -1, .folder_count = -1 };

   run_scenario(MOCK_LOGIN_NO, &res);

   CHECK(res.login_ok == 0,
         "expected login failure (login_ok = %d)", res.login_ok);
   CHECK(res.login_error && strstr(res.login_error, "Invalid credentials"),
         "error = %s", res.login_error ? res.login_error : "(null)");
   free_result(&res);
}

static void
test_preauth_skips_login(void)
{
   Result res = { .login_ok = -1, .folder_count = -1 };

   run_scenario(MOCK_PREAUTH, &res);

   CHECK(res.login_ok == 1,
         "PREAUTH should report login ok (login_ok = %d)", res.login_ok);
   CHECK(res.folder_count == 5,
         "expected 5 folders (got %d)", res.folder_count);
   free_result(&res);
}

static void
test_error_modes(void)
{
   Mock_Mode modes[] = {MOCK_SILENT, MOCK_BYE, MOCK_LIST_NO, MOCK_MALFORMED};
   for (size_t i = 0; i < sizeof modes / sizeof modes[0]; i++)
   {
      Result res = { .login_ok = -1, .folder_count = -1 };
      run_scenario(modes[i], &res);
      CHECK(res.login_calls == 1, "login must be reported once");
      CHECK(res.folder_count == -1, "no folders after protocol failure");
      if (modes[i] == MOCK_SILENT)
         CHECK(res.login_error && strstr(res.login_error, "timed out"), "timeout reported");
      free_result(&res);
   }
}

static void
test_metadata(void)
{
   Mock_Mode modes[] = {MOCK_METADATA, MOCK_EMPTY, MOCK_SELECT_NO, MOCK_FETCH_NO};
   for (size_t i = 0; i < sizeof modes / sizeof modes[0]; i++)
   {
      Result res = { .login_ok = -1, .folder_count = -1,
                     .want_metadata = 1, .message_count = -1 };
      run_scenario(modes[i], &res);
      CHECK(res.login_ok == 1, "metadata authentication");
      CHECK(res.message_count == (i == 0 ? 2 : i == 1 ? 0 : -1), "metadata outcome");
      CHECK(res.failed == (i >= 2), "explicit metadata failure");
      if (i < 2) CHECK(res.mailbox_calls == 1 && !res.validities[0], "missing UIDVALIDITY remains unknown");
      free_result(&res);
   }
}

static void
test_bodies(void)
{
   Mock_Mode modes[] = {MOCK_BODY, MOCK_BODY_NO, MOCK_BODY_HTML, MOCK_BODY_BIG};
   for (size_t i = 0; i < sizeof modes / sizeof modes[0]; i++)
   {
      Result res = { .login_ok = -1, .folder_count = -1, .message_count = -1,
                     .want_metadata = 1, .want_body = 1, .expect_body_error = i == 1 || i == 3 };
      run_scenario(modes[i], &res);
      CHECK(res.body_calls == 2, "fetch and cache callbacks");
      free_result(&res);
   }
}

static void
test_uidvalidity(void)
{
   Result large={.login_ok=-1,.folder_count=-1,.message_count=-1,.want_metadata=1,.want_body=1,.large_retry=1};
   run_scenario(MOCK_BODY_BIG,&large); CHECK(large.body_calls==2,"large retrieval completes"); free_result(&large);
   Mock_Mode modes[] = {MOCK_UID_VALID,MOCK_UID_RESELECT,MOCK_UID_ZERO,MOCK_UID_OVERFLOW,MOCK_UID_CONFLICT};
   for (size_t i=0;i<sizeof modes/sizeof modes[0];i++) {
      Result res = {.login_ok=-1,.folder_count=-1,.message_count=-1,.want_metadata=1,.reselect=i==1};
      run_scenario(modes[i],&res);
      if (i<2) {
         CHECK(!res.failed && res.message_count==2,"valid selection identity");
         CHECK(res.validities[0]==(i ? 71U : UINT32_MAX),"full unsigned UIDVALIDITY");
         if (i) CHECK(res.mailbox_calls==2 && res.validities[1]==72,"identity reset on reselect");
      } else CHECK(res.failed && !res.mailbox_calls && !res.metadata_calls,"invalid identity cannot precede metadata");
      free_result(&res);
   }
}

/* Invoked by the independent Python TLS loopback fixture. */
static void
test_tls(const char *host, int port, const char *ca, int expect_ok)
{
   Result res = { .login_ok = -1, .folder_count = -1 };
   Eflmail_Connection_Cbs cbs = { .user_data = &res,
      .on_status = cb_status, .on_login = cb_login, .on_folders = cb_folders };
   Eflmail_Connection *conn = eflmail_connection_new(host, port, 1,
                                                    "test", "synthetic", &cbs);
   CHECK(conn != NULL, "TLS connection allocation");
   if (!conn) return;
   res.conn=conn;CHECK(!eflmail_connection_online(conn),"TLS transport is offline before authentication");
   CHECK(eflmail_connection_options_set(conn, 1.0, strcmp(ca,"-") ? ca : NULL) == 0, "TLS options");
   eflmail_connection_start(conn);
   Ecore_Timer *poll = ecore_timer_add(0.001, poll_result, &res);
   Ecore_Timer *deadline = ecore_timer_add(2.0, deadline_reached, NULL);
   ecore_main_loop_begin();
   ecore_timer_del(poll);
   ecore_timer_del(deadline);
   CHECK(result_done(&res), "TLS scenario deadline");
   CHECK(res.login_ok == expect_ok, "TLS login outcome expected %d, got %d",
         expect_ok, res.login_ok);
   if (expect_ok) CHECK(res.folder_count == 1, "TLS folder listing");
   eflmail_connection_free(conn);
   free_result(&res);
}

typedef struct
{
   Eflmail_Connection *conn;
   const char *mode;
   int updates, logins, changes, body, requested;
} Monitor_Result;

static void
monitor_status(void *data, const char *status)
{
   Monitor_Result *r = data;
   if (!strcmp(r->mode, "idle-body") && !r->requested && !strcmp(status, "Connected — IDLE"))
   {
      r->requested = 1;
      CHECK(!eflmail_connection_fetch_body(r->conn, 901), "body queued during IDLE");
   }
}

static void
monitor_login(void *data, int ok, const char *error)
{
   Monitor_Result *r = data;
   (void)error;
   if (ok) r->logins++;
}

static void
monitor_folders(void *data, const char **names, int count)
{
   Monitor_Result *r = data;
   CHECK(count == 1 && !strcmp(names[0], "INBOX"), "monitor folder list");
   CHECK(!eflmail_connection_select(r->conn, "INBOX"), "monitor select");
}

static void
monitor_messages(void *data, const Eflmail_Message *messages, int count)
{
   Monitor_Result *r = data;
   r->updates++;
   CHECK(count == (r->updates == 1 ? 1 : 2), "unsolicited/reconnect refresh metadata");
   CHECK(messages[0].uid == 901, "monitor message uid");
   if (!strcmp(r->mode, "busy-update") && r->updates == 1)
      CHECK(!eflmail_connection_fetch_body(r->conn, 901), "body before unsolicited update");
}

static void
monitor_change(void *data, unsigned long count)
{
   Monitor_Result *r = data;
   CHECK(count == 2, "unsolicited message count");
   r->changes++;
}

static void
monitor_body(void *data, unsigned long uid, const char *body, const char *error)
{
   Monitor_Result *r = data;
   CHECK(uid == 901 && body && !strcmp(body, "Monitor body") && !error, "body after DONE");
   r->body++;
}

static Eina_Bool
monitor_done(void *data)
{
   Monitor_Result *r = data;
   if (r->updates >= 2 || (!strcmp(r->mode, "idle-body") && r->body)) ecore_main_loop_quit();
   return ECORE_CALLBACK_RENEW;
}

static void
test_monitor(int port, const char *mode)
{
   Monitor_Result res = {.mode = mode};
   Eflmail_Connection_Cbs cbs = {.user_data = &res, .on_status = monitor_status,
      .on_login = monitor_login, .on_folders = monitor_folders,
      .on_messages = monitor_messages, .on_mailbox_change = monitor_change,
      .on_body = monitor_body};
   res.conn = eflmail_connection_new("127.0.0.1", port, 0, "test", "synthetic", &cbs);
   CHECK(res.conn, "monitor allocation");
   if (!res.conn) return;
   eflmail_connection_options_set(res.conn, 0.5, NULL);
   eflmail_connection_monitor_options_set(res.conn, 0.03, 0.03, 0.03);
   CHECK(!eflmail_connection_start(res.conn), "monitor start");
   Ecore_Timer *poll = ecore_timer_add(0.001, monitor_done, &res);
   Ecore_Timer *deadline = ecore_timer_add(3, deadline_reached, NULL);
   ecore_main_loop_begin();
   ecore_timer_del(poll); ecore_timer_del(deadline);
   CHECK(res.updates == 2 || res.body == 1, "automatic mailbox refresh/body completes");
   CHECK(res.logins == (!strcmp(mode, "reconnect") ? 2 : 1), "reconnect authentication");
   if (!strcmp(mode, "idle") || !strcmp(mode, "poll")) CHECK(res.changes == 1, "change callback");
   eflmail_connection_free(res.conn);
}

int
main(int argc, char **argv)
{
   eina_init();
   ecore_con_init(); /* also initializes Ecore: the event loop */

   if (argc == 4 && !strcmp(argv[1], "--monitor"))
      test_monitor(atoi(argv[2]), argv[3]);
   else if (argc == 6 && !strcmp(argv[1], "--tls"))
      test_tls(argv[2], atoi(argv[3]), argv[4], atoi(argv[5]));
   else
   {
   test_uidvalidity();
   test_bodies();
   test_metadata();
   test_error_modes();
   test_login_failure();
   test_login_success_and_listing();
   test_preauth_skips_login();
   }

   ecore_con_shutdown();
   eina_shutdown();

   if (failures)
   {
      printf("%d check(s) failed\n", failures);
      return 1;
   }
   printf("all connection checks passed\n");
   return 0;
}