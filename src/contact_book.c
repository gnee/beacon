/* contact_book.c
 *
 * Worker-side local contact storage for the isolated B7 experiment.
 *
 * A blocking, single-thread-owned SQLite contact store. See contact_book.h
 * and QWEN_TASK.md for the contract. Key invariants:
 *
 * - The handle is bound to one explicit book id; every statement filters by
 *   that book id, so books never merge or leak into each other.
 * - Original display name / e-mail bytes are stored verbatim. The
 *   normalised matching keys from contacts.c are used for search only.
 * - Existing databases are validated (application id, schema version,
 *   table shape) before any write; a foreign or unknown-schema database is
 *   refused, never migrated or rewritten.
 * - Writes run in transactions; cancellation, busy and errors preserve the
 *   previously committed contents.
 * - Listing is bounded (max 50 rows per page) and never hydrates the whole
 *   book; search is a bounded linear worker scan in stable id order.
 */

#define _GNU_SOURCE

#include "contact_book.h"

#include "contacts.h"

#include <sqlite3.h>

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#ifdef __linux__
#include <sys/random.h>
#endif

#define APP_ID         "eflmail-contact-book"
#define SCHEMA_VERSION "1"
#define DB_FILENAME    "contacts.db"

#define SQL_BEGIN_IMMEDIATE "BEGIN IMMEDIATE;"
#define SQL_COMMIT          "COMMIT;"
#define SQL_ROLLBACK        "ROLLBACK;"

struct _Eflmail_Contact_Book
{
  sqlite3  *db;
  char      book_id[EFLMAIL_CONTACT_BOOK_ID_LEN + 1];
  pthread_t owner_thread;
};

/* ------------------------------------------------------------------ */
/* Small helpers                                                       */
/* ------------------------------------------------------------------ */

static gboolean
is_hex_id (const char *s)
{
  gsize i;

  if (s == NULL)
    return FALSE;

  if (strlen (s) != EFLMAIL_CONTACT_BOOK_ID_LEN)
    return FALSE;

  for (i = 0; i < EFLMAIL_CONTACT_BOOK_ID_LEN; i++)
    {
      char c = s[i];

      if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))
        continue;

      return FALSE;
    }

  return TRUE;
}

/* Email control characters: C0 controls and DEL (U+0000-U+001F, U+007F)
 * plus C1 controls (U+0080-U+009F). Precondition: @email is valid UTF-8
 * and NUL-terminated. */
static gboolean
email_has_control_char (const char *email)
{
  const char *p;

  for (p = email; *p != '\0'; p = g_utf8_next_char (p))
    {
      gunichar uc = g_utf8_get_char (p);

      if (uc < 0x20 || (uc >= 0x7F && uc <= 0x9F))
        return TRUE;
    }

  return FALSE;
}

static gboolean
valid_stored_name (const char *name, gsize len)
{
  return len <= (gsize) EFLMAIL_CONTACT_BOOK_MAX_NAME_BYTES &&
         g_utf8_validate (name, (gssize) len, NULL);
}

static gboolean
valid_stored_email (const char *email, gsize len)
{
  if (len == 0 || len > (gsize) EFLMAIL_CONTACT_BOOK_MAX_EMAIL_BYTES)
    return FALSE;

  if (!g_utf8_validate (email, (gssize) len, NULL))
    return FALSE;

  return !email_has_control_char (email);
}

/* Defensive scan: SQLite TEXT values cannot contain NUL, but a hand-crafted
 * or corrupt database might smuggle one in through another column type.
 * Refuse instead of truncating. */
static gboolean
contains_nul (const char *data, gsize len)
{
  gsize i;

  for (i = 0; i < len; i++)
    {
      if (data[i] == '\0')
        return TRUE;
    }

  return FALSE;
}

static gboolean
thread_is_owner (Eflmail_Contact_Book *book)
{
  return pthread_equal (book->owner_thread, pthread_self());
}

static void
warn_sqlite (Eflmail_Contact_Book *book, const char *what)
{
  g_warning ("contact_book: %s failed: %s", what,
             book->db != NULL ? sqlite3_errmsg (book->db) : "no database");
}

/* ------------------------------------------------------------------ */
/* Input validation                                                    */
/* ------------------------------------------------------------------ */

/* Validates the fields of a contact offered for save(). NULL display_name
 * is accepted and stored as an empty string. */
static Eflmail_ContactBookStatus
validate_contact_for_save (const Eflmail_Contact *contact)
{
  gsize len;

  if (!is_hex_id (contact->id))
    return EFLMAIL_CONTACT_BOOK_INVALID;

  if (contact->display_name != NULL)
    {
      len = strlen (contact->display_name);

      if (!valid_stored_name (contact->display_name, len))
        return EFLMAIL_CONTACT_BOOK_INVALID;
    }

  if (contact->email == NULL)
    return EFLMAIL_CONTACT_BOOK_INVALID;

  len = strlen (contact->email);

  if (!valid_stored_email (contact->email, len))
    return EFLMAIL_CONTACT_BOOK_INVALID;

  return EFLMAIL_CONTACT_BOOK_OK;
}

/* NULL query means browse; otherwise the query must be valid UTF-8 bounded
 * to EFLMAIL_CONTACT_BOOK_MAX_QUERY_BYTES. Empty/whitespace-only queries are
 * accepted here and simply match nothing (contact_matches() semantics). */
static Eflmail_ContactBookStatus
validate_query (const char *query)
{
  if (query == NULL)
    return EFLMAIL_CONTACT_BOOK_OK;

  if (strlen (query) > (gsize) EFLMAIL_CONTACT_BOOK_MAX_QUERY_BYTES)
    return EFLMAIL_CONTACT_BOOK_INVALID;

  if (!g_utf8_validate (query, -1, NULL))
    return EFLMAIL_CONTACT_BOOK_INVALID;

  return EFLMAIL_CONTACT_BOOK_OK;
}

/* ------------------------------------------------------------------ */
/* Directory and database-file preparation                             */
/* ------------------------------------------------------------------ */

static gboolean
dir_is_usable (const char *dir_path)
{
  struct stat st;

  if (stat (dir_path, &st) != 0)
    return FALSE;

  if (!S_ISDIR (st.st_mode))
    return FALSE;

  /* Must be owned by the current user ... */
  if (st.st_uid != getuid ())
    return FALSE;

  /* ... and private: no group/other access bits at all. */
  if ((st.st_mode & (S_IRWXG | S_IRWXO)) != 0)
    return FALSE;

  return TRUE;
}

/* Prepares the database file inside @dir_path. Returns:
 *  - *file_existed = FALSE: a new (or empty) owner-only file was created;
 *    the caller must initialise the schema.
 *  - *file_existed = TRUE: an existing regular file; the caller must
 *    validate the schema before any write.
 * Refuses symlinks and non-regular files so the module cannot be pointed at
 * arbitrary files. */
static Eflmail_ContactBookStatus
prepare_db_file (const char *dir_path, gboolean *file_existed)
{
  char *path;
  struct stat lst;
  int   fd;

  path = g_build_filename (dir_path, DB_FILENAME, NULL);

  if (lstat (path, &lst) == 0)
    {
      if (S_ISLNK (lst.st_mode) || !S_ISREG (lst.st_mode))
        {
          g_warning ("contact_book: refusing non-regular database file %s",
                     path);
          g_free (path);
          return EFLMAIL_CONTACT_BOOK_IO;
        }

      /* A zero-byte file holds no data; treat it as new so a failed earlier
       * create can be retried. */
      *file_existed = (lst.st_size > 0);
    }
  else if (errno != ENOENT)
    {
      g_warning ("contact_book: cannot stat %s: %s", path, g_strerror (errno));
      g_free (path);
      return EFLMAIL_CONTACT_BOOK_IO;
    }
  else
    {
      /* Create the file owner-only before SQLite sees it, so the file never
       * exists with looser permissions. fchmod defeats a restrictive umask. */
      fd = open (path, O_RDWR | O_CREAT | O_CLOEXEC, 0600);

      if (fd < 0)
        {
          g_warning ("contact_book: cannot create %s: %s",
                     path, g_strerror (errno));
          g_free (path);
          return EFLMAIL_CONTACT_BOOK_IO;
        }

      if (fchmod (fd, 0600) != 0)
        {
          g_warning ("contact_book: cannot set 0600 on %s: %s",
                     path, g_strerror (errno));
          close (fd);
          g_free (path);
          return EFLMAIL_CONTACT_BOOK_IO;
        }

      close (fd);
      *file_existed = FALSE;
    }

  g_free (path);
  return EFLMAIL_CONTACT_BOOK_OK;
}

/* Re-tighten an existing database file to owner-only (protective; never
 * loosens). Failures are not fatal: the file was already accepted. */
static void
tighten_db_file (const char *dir_path)
{
  char *path = g_build_filename (dir_path, DB_FILENAME, NULL);

  if (chmod (path, 0600) != 0)
    g_warning ("contact_book: cannot re-tighten %s to 0600: %s",
               path, g_strerror (errno));

  g_free (path);
}

/* ------------------------------------------------------------------ */
/* Schema handling                                                     */
/* ------------------------------------------------------------------ */

static Eflmail_ContactBookStatus
run_sql_no_params (Eflmail_Contact_Book *book, const char *sql)
{
  int rc = sqlite3_exec (book->db, sql, NULL, NULL, NULL);

  if (rc == SQLITE_BUSY)
    {
      warn_sqlite (book, sql);
      return EFLMAIL_CONTACT_BOOK_BUSY;
    }

  if (rc != SQLITE_OK)
    {
      warn_sqlite (book, sql);
      return EFLMAIL_CONTACT_BOOK_IO;
    }

  return EFLMAIL_CONTACT_BOOK_OK;
}

static Eflmail_ContactBookStatus
commit_or_rollback (Eflmail_Contact_Book *book)
{
  Eflmail_ContactBookStatus status = run_sql_no_params (book, SQL_COMMIT);
  /* SQLite leaves a failed COMMIT's transaction active (notably BUSY when
   * another connection holds a read lock). Never expose tentative changes
   * or let a subsequent operation inherit that transaction. */
  if (status != EFLMAIL_CONTACT_BOOK_OK)
    run_sql_no_params (book, SQL_ROLLBACK);
  return status;
}

static Eflmail_ContactBookStatus
init_schema (Eflmail_Contact_Book *book)
{
  Eflmail_ContactBookStatus status;

  status = run_sql_no_params (book, "BEGIN;");

  if (status != EFLMAIL_CONTACT_BOOK_OK)
    return status;

  status = run_sql_no_params (book,
    "CREATE TABLE meta ("
    "  key   TEXT PRIMARY KEY,"
    "  value TEXT NOT NULL"
    ");");

  if (status == EFLMAIL_CONTACT_BOOK_OK)
    status = run_sql_no_params (book,
      "CREATE TABLE contacts ("
      "  id           TEXT NOT NULL,"
      "  book_id      TEXT NOT NULL,"
      "  display_name TEXT NOT NULL,"
      "  email        TEXT NOT NULL,"
      "  PRIMARY KEY (book_id, id)"
      ");");

  if (status == EFLMAIL_CONTACT_BOOK_OK)
    status = run_sql_no_params (book,
      "INSERT INTO meta (key, value) VALUES "
      "('app_id', '" APP_ID "'), ('schema_version', '" SCHEMA_VERSION "');");

  if (status == EFLMAIL_CONTACT_BOOK_OK)
    status = commit_or_rollback (book);
  else
    run_sql_no_params (book, SQL_ROLLBACK);

  return status;
}

/* Fetches one meta value; returns NULL when the key is absent. */
static char *
get_meta (Eflmail_Contact_Book *book, const char *key)
{
  sqlite3_stmt *stmt;
  char         *value = NULL;
  int           rc;

  rc = sqlite3_prepare_v2 (book->db,
                           "SELECT value FROM meta WHERE key = ?;",
                           -1, &stmt, NULL);

  if (rc != SQLITE_OK)
    return NULL;

  sqlite3_bind_text (stmt, 1, key, -1, SQLITE_TRANSIENT);
  rc = sqlite3_step (stmt);

  if (rc == SQLITE_ROW)
    {
      const char *text = (const char *) sqlite3_column_text (stmt, 0);

      if (text != NULL)
        value = g_strdup (text);
    }

  sqlite3_finalize (stmt);
  return value;
}

static gboolean
table_exists (Eflmail_Contact_Book *book, const char *name)
{
  sqlite3_stmt *stmt;
  gboolean      exists = FALSE;
  int           rc;

  rc = sqlite3_prepare_v2 (book->db,
                           "SELECT 1 FROM sqlite_master"
                           " WHERE type = 'table' AND name = ?;",
                           -1, &stmt, NULL);

  if (rc != SQLITE_OK)
    return FALSE;

  sqlite3_bind_text (stmt, 1, name, -1, SQLITE_TRANSIENT);

  if (sqlite3_step (stmt) == SQLITE_ROW)
    exists = TRUE;

  sqlite3_finalize (stmt);
  return exists;
}

/* Checks that the contacts table has exactly the four expected columns. */
static gboolean
contacts_table_shape_ok (Eflmail_Contact_Book *book)
{
  static const char *const expected[] = { "id", "book_id",
                                          "display_name", "email" };
  sqlite3_stmt *stmt;
  gboolean      ok = TRUE;
  guint         found = 0;
  int           rc;

  rc = sqlite3_prepare_v2 (book->db,
                           "SELECT COUNT(*) FROM pragma_table_info"
                           "('contacts');",
                           -1, &stmt, NULL);

  if (rc != SQLITE_OK)
    return FALSE;

  if (sqlite3_step (stmt) == SQLITE_ROW &&
      sqlite3_column_int (stmt, 0) != 4)
    ok = FALSE;

  sqlite3_finalize (stmt);

  if (!ok)
    return FALSE;

  rc = sqlite3_prepare_v2 (book->db,
      "SELECT \"name\", type, \"notnull\", pk FROM pragma_table_info"
                           "('contacts');",
                           -1, &stmt, NULL);

  if (rc != SQLITE_OK)
    return FALSE;

  while (sqlite3_step (stmt) == SQLITE_ROW)
    {
      const char *col = (const char *) sqlite3_column_text (stmt, 0);
      guint       i;

      if (col == NULL)
        {
          ok = FALSE;
          break;
        }

      for (i = 0; i < G_N_ELEMENTS (expected); i++)
        {
          if (g_strcmp0 (col, expected[i]) == 0)
            {
              const char *type = (const char *) sqlite3_column_text (stmt, 1);
              int pk = i == 0 ? 2 : i == 1 ? 1 : 0;
              if (!type || g_ascii_strcasecmp (type, "TEXT") ||
                  sqlite3_column_int (stmt, 2) != 1 ||
                  sqlite3_column_int (stmt, 3) != pk)
                ok = FALSE;
              found++;
              break;
            }
        }

      if (i == G_N_ELEMENTS (expected))
        {
          ok = FALSE; /* unexpected column */
          break;
        }
    }

  sqlite3_finalize (stmt);

  return ok && found == G_N_ELEMENTS (expected);
}

static gboolean
schema_objects_ok (Eflmail_Contact_Book *book)
{
  sqlite3_stmt *stmt = NULL;
  /* Only the two tables and their implicit primary-key indexes are known.
   * In particular, an unexpected trigger must never run during a save. */
  const char *sql =
    "SELECT COUNT(*) FROM sqlite_schema WHERE NOT ("
    " (type='table' AND name IN ('meta','contacts')) OR"
    " (type='index' AND sql IS NULL AND tbl_name IN ('meta','contacts')));";
  if (sqlite3_prepare_v2 (book->db, sql, -1, &stmt, NULL) != SQLITE_OK)
    return FALSE;
  gboolean ok = sqlite3_step (stmt) == SQLITE_ROW && sqlite3_column_int (stmt, 0) == 0;
  sqlite3_finalize (stmt);
  if (!ok) return FALSE;
  sql = "SELECT name, type, \"notnull\", pk FROM pragma_table_info('meta') ORDER BY cid;";
  if (sqlite3_prepare_v2 (book->db, sql, -1, &stmt, NULL) != SQLITE_OK)
    return FALSE;
  const char *names[] = {"key", "value"};
  for (int i = 0; i < 2; i++)
    {
      if (sqlite3_step (stmt) != SQLITE_ROW) { ok = FALSE; break; }
      const char *name = (const char *) sqlite3_column_text (stmt, 0);
      const char *type = (const char *) sqlite3_column_text (stmt, 1);
      if (g_strcmp0 (name, names[i]) || !type || g_ascii_strcasecmp (type, "TEXT") ||
          sqlite3_column_int (stmt, 2) != i || sqlite3_column_int (stmt, 3) != !i)
        { ok = FALSE; break; }
    }
  if (ok && sqlite3_step (stmt) != SQLITE_DONE) ok = FALSE;
  sqlite3_finalize (stmt);
  return ok;
}

/* Validates an existing database before any write. Any mismatch is a
 * SCHEMA error: the module never migrates, rewrites or "repairs" a database
 * it does not fully recognise (this is what protects foreign files such as
 * accounts.sqlite from being touched). */
static Eflmail_ContactBookStatus
validate_existing_schema (Eflmail_Contact_Book *book)
{
  char *app_id;
  char *version;

  if (!table_exists (book, "meta"))
    {
      g_warning ("contact_book: refusing database without the meta table "
                 "(foreign or unknown schema); no writes performed");
      return EFLMAIL_CONTACT_BOOK_SCHEMA;
    }

  app_id  = get_meta (book, "app_id");
  version = get_meta (book, "schema_version");

  if (app_id == NULL || g_strcmp0 (app_id, APP_ID) != 0)
    {
      g_warning ("contact_book: refusing database with foreign/missing "
                 "application id; no writes performed");
      g_free (app_id);
      g_free (version);
      return EFLMAIL_CONTACT_BOOK_SCHEMA;
    }

  g_free (app_id);

  if (version == NULL || g_strcmp0 (version, SCHEMA_VERSION) != 0)
    {
      g_warning ("contact_book: refusing database with unknown/future "
                 "schema version '%s'; no writes performed",
                 version != NULL ? version : "(missing)");
      g_free (version);
      return EFLMAIL_CONTACT_BOOK_SCHEMA;
    }

  g_free (version);

  if (!table_exists (book, "contacts") ||
      !contacts_table_shape_ok (book) || !schema_objects_ok (book))
    {
      g_warning ("contact_book: refusing database with unexpected contacts "
                 "table; no writes performed");
      return EFLMAIL_CONTACT_BOOK_SCHEMA;
    }

  return EFLMAIL_CONTACT_BOOK_OK;
}

/* ------------------------------------------------------------------ */
/* Row decoding                                                        */
/* ------------------------------------------------------------------ */

/* Decodes and re-validates one (id, display_name, email) row. Stored values
 * are checked against every save-time invariant plus embedded NUL; corrupt
 * data is refused with SCHEMA and never silently truncated. On success the
 * strings are freshly allocated and owned by the caller. */
static Eflmail_ContactBookStatus
decode_row (sqlite3_stmt *stmt, Eflmail_Contact *out)
{
  const unsigned char *id    = sqlite3_column_text (stmt, 0);
  const unsigned char *name  = sqlite3_column_text (stmt, 1);
  const unsigned char *email = sqlite3_column_text (stmt, 2);
  int                  id_len, name_len, email_len;

  if (id == NULL || name == NULL || email == NULL)
    return EFLMAIL_CONTACT_BOOK_SCHEMA;

  id_len    = sqlite3_column_bytes (stmt, 0);
  name_len  = sqlite3_column_bytes (stmt, 1);
  email_len = sqlite3_column_bytes (stmt, 2);

  if (id_len != EFLMAIL_CONTACT_BOOK_ID_LEN ||
      !is_hex_id ((const char *) id) ||
      contains_nul ((const char *) id, (gsize) id_len))
    return EFLMAIL_CONTACT_BOOK_SCHEMA;

  if (contains_nul ((const char *) name, (gsize) name_len) ||
      !valid_stored_name ((const char *) name, (gsize) name_len))
    return EFLMAIL_CONTACT_BOOK_SCHEMA;

  if (contains_nul ((const char *) email, (gsize) email_len) ||
      !valid_stored_email ((const char *) email, (gsize) email_len))
    return EFLMAIL_CONTACT_BOOK_SCHEMA;

  memcpy (out->id, id, (size_t) id_len);
  out->id[id_len] = '\0';
  out->display_name = g_strndup ((const char *) name, (gsize) name_len);
  out->email        = g_strndup ((const char *) email, (gsize) email_len);

  if (out->display_name == NULL || out->email == NULL)
    {
      g_free (out->display_name);
      g_free (out->email);
      out->display_name = NULL;
      out->email = NULL;
      return EFLMAIL_CONTACT_BOOK_IO; /* out of memory */
    }

  return EFLMAIL_CONTACT_BOOK_OK;
}

/* ------------------------------------------------------------------ */
/* Public API: lifecycle                                               */
/* ------------------------------------------------------------------ */

gboolean
eflmail_contact_book_generate_id (char out_id[EFLMAIL_CONTACT_BOOK_ID_LEN + 1])
{
  static const char hex[] = "0123456789abcdef";
  unsigned char     bytes[16];
  guint             i;
  int               fd;
  ssize_t           got;

  got = 0;

#ifdef __linux__
  got = getrandom (bytes, sizeof (bytes), 0);
#endif

  if (got != (ssize_t) sizeof (bytes))
    {
      /* Fallback for kernels without getrandom(2). */
      fd = open ("/dev/urandom", O_RDONLY | O_CLOEXEC);

      if (fd < 0)
        return FALSE;

      got = read (fd, bytes, sizeof (bytes));
      close (fd);
    }

  if (got != (ssize_t) sizeof (bytes))
    return FALSE;

  for (i = 0; i < sizeof (bytes); i++)
    {
      out_id[2 * i]     = hex[bytes[i] >> 4];
      out_id[2 * i + 1] = hex[bytes[i] & 0x0F];
    }

  out_id[EFLMAIL_CONTACT_BOOK_ID_LEN] = '\0';
  return TRUE;
}

Eflmail_ContactBookStatus
eflmail_contact_book_open (const char            *dir_path,
                           const char            *book_id,
                           Eflmail_Contact_Book **out_book)
{
  Eflmail_Contact_Book *book;
  Eflmail_ContactBookStatus status;
  gboolean              file_existed;
  char                 *db_path;
  int                  rc;

  if (out_book == NULL)
    return EFLMAIL_CONTACT_BOOK_INVALID;

  *out_book = NULL;

  if (dir_path == NULL || !is_hex_id (book_id))
    return EFLMAIL_CONTACT_BOOK_INVALID;

  if (!dir_is_usable (dir_path))
    {
      g_warning ("contact_book: directory '%s' must exist, be user-owned "
                 "and private (no group/other bits)", dir_path);
      return EFLMAIL_CONTACT_BOOK_IO;
    }

  status = prepare_db_file (dir_path, &file_existed);

  if (status != EFLMAIL_CONTACT_BOOK_OK)
    return status;

  book = g_new0 (Eflmail_Contact_Book, 1);
  memcpy (book->book_id, book_id, EFLMAIL_CONTACT_BOOK_ID_LEN);
  book->book_id[EFLMAIL_CONTACT_BOOK_ID_LEN] = '\0';
  book->owner_thread = pthread_self ();

  db_path = g_build_filename (dir_path, DB_FILENAME, NULL);

  rc = sqlite3_open_v2 (db_path, &book->db,
                        SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, NULL);

  if (rc != SQLITE_OK)
    {
      g_warning ("contact_book: cannot open %s: %s", db_path,
                 book->db != NULL ? sqlite3_errmsg (book->db) : "unknown");
      if (book->db != NULL)
        sqlite3_close (book->db);
      g_free (book);
      g_free (db_path);
      return EFLMAIL_CONTACT_BOOK_IO;
    }

  g_free (db_path);

  /* Surface locks promptly instead of queueing: the caller owns retries. */
  sqlite3_busy_timeout (book->db, 0);

  /* Protective: owner-only, whether the file is new or pre-existing. */
  tighten_db_file (dir_path);

  if (file_existed)
    status = validate_existing_schema (book);
  else
    status = init_schema (book);

  if (status != EFLMAIL_CONTACT_BOOK_OK)
    {
      sqlite3_close (book->db);
      g_free (book);
      return status;
    }

  *out_book = book;
  return EFLMAIL_CONTACT_BOOK_OK;
}

void
eflmail_contact_book_close (Eflmail_Contact_Book *book)
{
  if (book == NULL)
    return;

  if (!thread_is_owner (book))
    {
      g_warning ("contact_book: close() refused from a non-owner thread; "
                 "close the book from the thread that opened it");
      return;
    }

  sqlite3_close (book->db);
  g_free (book);
}

/* ------------------------------------------------------------------ */
/* Public API: contact data                                            */
/* ------------------------------------------------------------------ */

void
eflmail_contact_book_contact_free (Eflmail_Contact *contact)
{
  if (contact == NULL)
    return;

  g_free (contact->display_name);
  g_free (contact->email);
  contact->display_name = NULL;
  contact->email = NULL;
}

void
eflmail_contact_book_page_free (Eflmail_ContactPage *page)
{
  guint i;

  if (page == NULL)
    return;

  for (i = 0; i < page->count; i++)
    eflmail_contact_book_contact_free (&page->items[i]);

  g_free (page->items);
  page->items = NULL;
  page->count = 0;
  page->has_more = FALSE;
}

Eflmail_ContactBookStatus
eflmail_contact_book_save (Eflmail_Contact_Book        *book,
                           const Eflmail_Contact       *contact,
                           Eflmail_ContactBookCancelFn  cancel,
                           void                       *cancel_data)
{
  Eflmail_ContactBookStatus status;
  sqlite3_stmt             *stmt = NULL;

  if (book == NULL)
    return EFLMAIL_CONTACT_BOOK_INVALID;

  /* Thread ownership is checked before anything else: touching the handle
   * from another thread is a contract violation regardless of arguments. */
  if (!thread_is_owner (book))
    {
      g_warning ("contact_book: save() refused from a non-owner thread");
      return EFLMAIL_CONTACT_BOOK_THREAD;
    }

  if (contact == NULL)
    return EFLMAIL_CONTACT_BOOK_INVALID;

  status = validate_contact_for_save (contact);

  if (status != EFLMAIL_CONTACT_BOOK_OK)
    return status;

  if (cancel != NULL && cancel (cancel_data))
    return EFLMAIL_CONTACT_BOOK_CANCELLED;

  status = run_sql_no_params (book, SQL_BEGIN_IMMEDIATE);

  if (status != EFLMAIL_CONTACT_BOOK_OK)
    return status;

  if (cancel != NULL && cancel (cancel_data))
    {
      run_sql_no_params (book, SQL_ROLLBACK);
      return EFLMAIL_CONTACT_BOOK_CANCELLED;
    }

  {
    int rc = sqlite3_prepare_v2 (book->db,
      "INSERT INTO contacts (id, book_id, display_name, email) VALUES "
      "(?1, ?2, ?3, ?4) "
      "ON CONFLICT(book_id, id) DO UPDATE SET "
      "  display_name = excluded.display_name,"
      "  email        = excluded.email;",
      -1, &stmt, NULL);

    if (rc != SQLITE_OK)
      {
        warn_sqlite (book, "prepare save");
        run_sql_no_params (book, SQL_ROLLBACK);
        return EFLMAIL_CONTACT_BOOK_IO;
      }

    sqlite3_bind_text (stmt, 1, contact->id, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text (stmt, 2, book->book_id, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text (stmt, 3,
                       contact->display_name != NULL
                         ? contact->display_name : "",
                       -1, SQLITE_TRANSIENT);
    sqlite3_bind_text (stmt, 4, contact->email, -1, SQLITE_TRANSIENT);

    rc = sqlite3_step (stmt);
    sqlite3_finalize (stmt);
    stmt = NULL;

    if (rc == SQLITE_BUSY)
      {
        warn_sqlite (book, "save");
        run_sql_no_params (book, SQL_ROLLBACK);
        return EFLMAIL_CONTACT_BOOK_BUSY;
      }

    if (rc != SQLITE_DONE)
      {
        warn_sqlite (book, "save");
        run_sql_no_params (book, SQL_ROLLBACK);
        return EFLMAIL_CONTACT_BOOK_IO;
      }
  }

  return commit_or_rollback (book);
}

Eflmail_ContactBookStatus
eflmail_contact_book_load (Eflmail_Contact_Book *book,
                           const char           *id,
                           Eflmail_Contact      *out_contact)
{
  Eflmail_ContactBookStatus status;
  sqlite3_stmt             *stmt = NULL;
  int                       rc;

  if (book == NULL)
    return EFLMAIL_CONTACT_BOOK_INVALID;

  if (!thread_is_owner (book))
    {
      g_warning ("contact_book: load() refused from a non-owner thread");
      return EFLMAIL_CONTACT_BOOK_THREAD;
    }

  if (out_contact == NULL || !is_hex_id (id))
    return EFLMAIL_CONTACT_BOOK_INVALID;

  rc = sqlite3_prepare_v2 (book->db,
    "SELECT id, display_name, email FROM contacts"
    " WHERE book_id = ?1 AND id = ?2;",
    -1, &stmt, NULL);

  if (rc != SQLITE_OK)
    {
      warn_sqlite (book, "prepare load");
      return EFLMAIL_CONTACT_BOOK_IO;
    }

  sqlite3_bind_text (stmt, 1, book->book_id, -1, SQLITE_TRANSIENT);
  sqlite3_bind_text (stmt, 2, id, -1, SQLITE_TRANSIENT);

  rc = sqlite3_step (stmt);

  if (rc == SQLITE_ROW)
    status = decode_row (stmt, out_contact);
  else if (rc == SQLITE_BUSY)
    {
      warn_sqlite (book, "load");
      status = EFLMAIL_CONTACT_BOOK_BUSY;
    }
  else if (rc == SQLITE_DONE)
    status = EFLMAIL_CONTACT_BOOK_NOT_FOUND;
  else
    {
      warn_sqlite (book, "load");
      status = EFLMAIL_CONTACT_BOOK_IO;
    }

  sqlite3_finalize (stmt);

  if (status != EFLMAIL_CONTACT_BOOK_OK)
    {
      /* Leave the caller's struct untouched/zeroed: never hand back
       * partially decoded data. */
      out_contact->display_name = NULL;
      out_contact->email = NULL;
    }

  return status;
}

Eflmail_ContactBookStatus
eflmail_contact_book_delete (Eflmail_Contact_Book        *book,
                             const char                  *id,
                             Eflmail_ContactBookCancelFn  cancel,
                             void                       *cancel_data)
{
  Eflmail_ContactBookStatus status;
  sqlite3_stmt             *stmt = NULL;
  int                       rc;

  if (book == NULL)
    return EFLMAIL_CONTACT_BOOK_INVALID;

  if (!thread_is_owner (book))
    {
      g_warning ("contact_book: delete() refused from a non-owner thread");
      return EFLMAIL_CONTACT_BOOK_THREAD;
    }

  if (!is_hex_id (id))
    return EFLMAIL_CONTACT_BOOK_INVALID;

  if (cancel != NULL && cancel (cancel_data))
    return EFLMAIL_CONTACT_BOOK_CANCELLED;

  status = run_sql_no_params (book, SQL_BEGIN_IMMEDIATE);

  if (status != EFLMAIL_CONTACT_BOOK_OK)
    return status;

  if (cancel != NULL && cancel (cancel_data))
    {
      run_sql_no_params (book, SQL_ROLLBACK);
      return EFLMAIL_CONTACT_BOOK_CANCELLED;
    }

  rc = sqlite3_prepare_v2 (book->db,
    "DELETE FROM contacts WHERE book_id = ?1 AND id = ?2;",
    -1, &stmt, NULL);

  if (rc != SQLITE_OK)
    {
      warn_sqlite (book, "prepare delete");
      run_sql_no_params (book, SQL_ROLLBACK);
      return EFLMAIL_CONTACT_BOOK_IO;
    }

  sqlite3_bind_text (stmt, 1, book->book_id, -1, SQLITE_TRANSIENT);
  sqlite3_bind_text (stmt, 2, id, -1, SQLITE_TRANSIENT);

  rc = sqlite3_step (stmt);
  sqlite3_finalize (stmt);

  if (rc == SQLITE_BUSY)
    {
      warn_sqlite (book, "delete");
      run_sql_no_params (book, SQL_ROLLBACK);
      return EFLMAIL_CONTACT_BOOK_BUSY;
    }

  if (rc != SQLITE_DONE)
    {
      warn_sqlite (book, "delete");
      run_sql_no_params (book, SQL_ROLLBACK);
      return EFLMAIL_CONTACT_BOOK_IO;
    }

  if (sqlite3_changes (book->db) == 0)
    {
      status = commit_or_rollback (book);
      return status == EFLMAIL_CONTACT_BOOK_OK
        ? EFLMAIL_CONTACT_BOOK_NOT_FOUND : status;
    }

  return commit_or_rollback (book);
}

/* ------------------------------------------------------------------ */
/* Public API: bounded paging / search                                 */
/* ------------------------------------------------------------------ */

static void
page_zero (Eflmail_ContactPage *page)
{
  page->items = NULL;
  page->count = 0;
  page->has_more = FALSE;
}

/* Appends a decoded row to the items array, transferring ownership of the
 * decoded strings to the array. On allocation failure the strings are freed
 * and NULLed and FALSE is returned. */
static gboolean
page_append (GArray *items, Eflmail_Contact *decoded)
{
  if (!g_array_append_val (items, *decoded))
    {
      g_free (decoded->display_name);
      g_free (decoded->email);
      decoded->display_name = NULL;
      decoded->email = NULL;
      return FALSE;
    }

  return TRUE;
}

Eflmail_ContactBookStatus
eflmail_contact_book_page (Eflmail_Contact_Book        *book,
                           const char                  *after_id,
                           guint                        limit,
                           const char                  *query,
                           Eflmail_ContactBookCancelFn  cancel,
                           void                       *cancel_data,
                           Eflmail_ContactPage         *out_page)
{
  Eflmail_ContactBookStatus status;
  GArray                   *items = NULL;
  sqlite3_stmt             *stmt = NULL;
  gboolean                  stopped_early = FALSE;
  int                       rc;

  if (book == NULL)
    return EFLMAIL_CONTACT_BOOK_INVALID;

  if (!thread_is_owner (book))
    {
      g_warning ("contact_book: page() refused from a non-owner thread");
      return EFLMAIL_CONTACT_BOOK_THREAD;
    }

  if (out_page == NULL)
    return EFLMAIL_CONTACT_BOOK_INVALID;

  page_zero (out_page);

  if (limit == 0 || limit > EFLMAIL_CONTACT_BOOK_PAGE_LIMIT_MAX)
    return EFLMAIL_CONTACT_BOOK_INVALID;

  if (after_id != NULL && !is_hex_id (after_id))
    return EFLMAIL_CONTACT_BOOK_INVALID;

  status = validate_query (query);

  if (status != EFLMAIL_CONTACT_BOOK_OK)
    return status;

  items = g_array_new (FALSE, TRUE, sizeof (Eflmail_Contact));

  if (query == NULL)
    {
      /* Browse: at most limit+1 rows leave SQLite, so a full page plus the
       * has_more probe never hydrates more than 51 rows. */
      rc = sqlite3_prepare_v2 (book->db,
        "SELECT id, display_name, email FROM contacts"
        " WHERE book_id = ?1 AND id > ?2"
        " ORDER BY id ASC LIMIT ?3;",
        -1, &stmt, NULL);

      if (rc != SQLITE_OK)
        {
          warn_sqlite (book, "prepare browse page");
          status = EFLMAIL_CONTACT_BOOK_IO;
          goto done;
        }

      sqlite3_bind_text (stmt, 1, book->book_id, -1, SQLITE_TRANSIENT);
      sqlite3_bind_text (stmt, 2, after_id != NULL ? after_id : "",
                         -1, SQLITE_TRANSIENT);
      sqlite3_bind_int (stmt, 3, (int) limit + 1);

      while ((rc = sqlite3_step (stmt)) == SQLITE_ROW)
        {
          Eflmail_Contact decoded = { { 0 }, NULL, NULL };

          if (cancel != NULL && cancel (cancel_data))
            {
              status = EFLMAIL_CONTACT_BOOK_CANCELLED;
              goto done;
            }

          status = decode_row (stmt, &decoded);

          if (status != EFLMAIL_CONTACT_BOOK_OK)
            {
              if (status == EFLMAIL_CONTACT_BOOK_SCHEMA)
                g_warning ("contact_book: corrupt stored row refused "
                           "during browse");
              goto done;
            }

          if (items->len >= (gsize) limit)
            {
              /* One row beyond the page: has_more, not part of the page. */
              out_page->has_more = TRUE;
              g_free (decoded.display_name);
              g_free (decoded.email);
              stopped_early = TRUE;
              break;
            }

          if (!page_append (items, &decoded))
            {
              status = EFLMAIL_CONTACT_BOOK_IO;
              goto done;
            }
        }

      if (!stopped_early)
        {
          if (rc == SQLITE_BUSY)
            {
              warn_sqlite (book, "browse page");
              status = EFLMAIL_CONTACT_BOOK_BUSY;
            }
          else if (rc != SQLITE_DONE)
            {
              warn_sqlite (book, "browse page");
              status = EFLMAIL_CONTACT_BOOK_IO;
            }
          else
            status = EFLMAIL_CONTACT_BOOK_OK;
        }
    }
  else
    {
      /* Search: stream every row after the cursor in stable id order until
       * limit matches are collected plus one more for has_more, or the book
       * is exhausted. Later rows that match are never skipped; the whole
       * book is never held in memory (at most limit+1 contacts are kept). */
      rc = sqlite3_prepare_v2 (book->db,
        "SELECT id, display_name, email FROM contacts"
        " WHERE book_id = ?1 AND id > ?2"
        " ORDER BY id ASC;",
        -1, &stmt, NULL);

      if (rc != SQLITE_OK)
        {
          warn_sqlite (book, "prepare search page");
          status = EFLMAIL_CONTACT_BOOK_IO;
          goto done;
        }

      sqlite3_bind_text (stmt, 1, book->book_id, -1, SQLITE_TRANSIENT);
      sqlite3_bind_text (stmt, 2, after_id != NULL ? after_id : "",
                         -1, SQLITE_TRANSIENT);

      status = EFLMAIL_CONTACT_BOOK_OK;

      while ((rc = sqlite3_step (stmt)) == SQLITE_ROW)
        {
          Eflmail_Contact decoded = { { 0 }, NULL, NULL };

          if (cancel != NULL && cancel (cancel_data))
            {
              status = EFLMAIL_CONTACT_BOOK_CANCELLED;
              goto done;
            }

          status = decode_row (stmt, &decoded);

          if (status != EFLMAIL_CONTACT_BOOK_OK)
            {
              if (status == EFLMAIL_CONTACT_BOOK_SCHEMA)
                g_warning ("contact_book: corrupt stored row refused "
                           "during search");
              goto done;
            }

          if (!contact_matches (decoded.display_name, decoded.email, query))
            {
              g_free (decoded.display_name);
              g_free (decoded.email);
              continue;
            }

          if (items->len >= (gsize) limit)
            {
              out_page->has_more = TRUE;
              g_free (decoded.display_name);
              g_free (decoded.email);
              stopped_early = TRUE;
              break;
            }

          if (!page_append (items, &decoded))
            {
              status = EFLMAIL_CONTACT_BOOK_IO;
              goto done;
            }
        }

      if (status == EFLMAIL_CONTACT_BOOK_OK && !stopped_early)
        {
          if (rc == SQLITE_BUSY)
            {
              warn_sqlite (book, "search page");
              status = EFLMAIL_CONTACT_BOOK_BUSY;
            }
          else if (rc != SQLITE_DONE)
            {
              warn_sqlite (book, "search page");
              status = EFLMAIL_CONTACT_BOOK_IO;
            }
        }
    }

done:
  if (stmt != NULL)
    sqlite3_finalize (stmt);

  if (status != EFLMAIL_CONTACT_BOOK_OK)
    {
      if (items != NULL)
        {
          for (guint i = 0; i < items->len; i++)
            eflmail_contact_book_contact_free (&g_array_index (items, Eflmail_Contact, i));
          g_array_free (items, TRUE);
        }
      page_zero (out_page);
      return status;
    }

  out_page->count = items->len;
  out_page->items = (Eflmail_Contact *) g_array_free (items, FALSE);

  return EFLMAIL_CONTACT_BOOK_OK;
}
