/* test_contact_book.c
 *
 * GLib tests for the isolated B7 worker-side contact book module.
 *
 * All tests use temporary databases inside freshly created private
 * directories; nothing outside the temp dir is touched and no real contact
 * data is used. The tests are grouped by the validation slices required by
 * QWEN_TASK.md:
 *
 *   1. CRUD / restart, stable updates, book isolation, missing ids,
 *      invalid inputs, quote/SQL-like roundtrip, file permissions,
 *      wrong-thread refusal.
 *   2. Bounded paging and search (page boundaries, filtering beyond the
 *      first page, Unicode/canonical-equivalent matching, cancellation,
 *      busy preservation, schema refusal).
 */

#include "../contact_book.h"

#include <sqlite3.h>

#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define ASSERT_STATUS(actual, expected)                                    \
  G_STMT_START {                                                           \
    Eflmail_ContactBookStatus _st = (actual);                              \
    if (_st != (expected))                                                 \
      g_test_message ("line %d: expected status %d, got %d",              \
                      __LINE__, (int) (expected), (int) _st);             \
    g_assert_true (_st == (expected));                                     \
  } G_STMT_END

#define TEST_BOOK_A "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"
#define TEST_BOOK_B "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb"

/* ------------------------------------------------------------------ */
/* Temporary directory helpers                                         */
/* ------------------------------------------------------------------ */

typedef struct
{
  char *dir;     /* private (0700) temp directory */
  char *db_path; /* <dir>/contacts.db */
} TestDir;

static void
test_dir_init (TestDir *td)
{
  td->dir = g_dir_make_tmp ("contact-book-XXXXXX", NULL);
  g_assert_nonnull (td->dir);

  /* g_dir_make_tmp() already uses 0700; make the intent explicit. */
  g_assert_cmpint (chmod (td->dir, 0700), ==, 0);

  td->db_path = g_build_filename (td->dir, "contacts.db", NULL);
}

static void
test_dir_cleanup (TestDir *td)
{
  char *journal = g_build_filename (td->dir, "contacts.db-journal", NULL);

  unlink (td->db_path);
  unlink (journal);
  g_free (journal);
  rmdir (td->dir);
  g_free (td->dir);
  g_free (td->db_path);
  td->dir = NULL;
  td->db_path = NULL;
}

/* ------------------------------------------------------------------ */
/* Contact helpers                                                     */
/* ------------------------------------------------------------------ */

static char *
new_id (void)
{
  char *id = g_new (char, EFLMAIL_CONTACT_BOOK_ID_LEN + 1);

  g_assert_true (eflmail_contact_book_generate_id (id));
  g_assert_cmpuint (strlen (id), ==, EFLMAIL_CONTACT_BOOK_ID_LEN);
  return id;
}

static Eflmail_ContactBookStatus
save_contact (Eflmail_Contact_Book *book,
              const char           *id,
              const char           *name,
              const char           *email)
{
  Eflmail_Contact        c;
  Eflmail_ContactBookStatus st;

  memset (&c, 0, sizeof c);
  g_strlcpy (c.id, id, sizeof c.id);
  c.display_name = (name != NULL) ? g_strdup (name) : NULL;
  c.email = g_strdup (email);

  st = eflmail_contact_book_save (book, &c, NULL, NULL);

  g_free (c.display_name);
  g_free (c.email);
  return st;
}

/* g_qsort_with_data() comparator for NULL-terminated arrays of char *. */
static gint
compare_strings (gconstpointer a, gconstpointer b, gpointer user_data)
{
  (void) user_data;
  return g_strcmp0 (*(char *const *) a, *(char *const *) b);
}

/* Collects every id in the book (optionally filtered by @query) by walking
 * pages of 50 until has_more is clear. Returns a NULL-terminated array of
 * g_strdup'ed ids (g_strfreev to release). Fails the test on any error. */
static char **
collect_all_ids (Eflmail_Contact_Book *book, const char *query)
{
  GPtrArray *ids = g_ptr_array_new_with_free_func (g_free);
  char       cursor[EFLMAIL_CONTACT_BOOK_ID_LEN + 1] = "";
  gboolean   have_cursor = FALSE;

  for (;;)
    {
      Eflmail_ContactPage      page = { NULL, 0, FALSE };
      Eflmail_ContactBookStatus st;
      gboolean                 has_more;
      guint                    count;
      guint                    i;

      st = eflmail_contact_book_page (book,
                                      have_cursor ? cursor : NULL,
                                      50, query, NULL, NULL, &page);
      g_assert_cmpint (st, ==, EFLMAIL_CONTACT_BOOK_OK);

      has_more = page.has_more;
      count    = page.count;

      for (i = 0; i < count; i++)
        g_ptr_array_add (ids, g_strdup (page.items[i].id));

      if (count > 0)
        {
          g_strlcpy (cursor, page.items[count - 1].id, sizeof cursor);
          have_cursor = TRUE;
        }

      eflmail_contact_book_page_free (&page);

      if (!has_more)
        break;

      g_assert_cmpuint (count, >, 0); /* has_more with no rows: stop anyway */
    }

  g_ptr_array_add (ids, NULL);
  return (char **) g_ptr_array_free (ids, FALSE);
}

static void
assert_ids_eq (char **actual, const char *const *expected)
{
  gsize i;

  for (i = 0; expected[i] != NULL; i++)
    {
      g_assert_nonnull (actual[i]);
      g_assert_cmpstr (actual[i], ==, expected[i]);
    }

  g_assert_null (actual[i]);
}

/* ------------------------------------------------------------------ */
/* Slice 1: CRUD / restart                                             */
/* ------------------------------------------------------------------ */

static void
test_crud_roundtrip_and_restart (void)
{
  TestDir                td;
  Eflmail_Contact_Book  *book = NULL;
  char                  *id1, *id2, *id3;
  Eflmail_Contact        loaded = { { 0 }, NULL, NULL };

  test_dir_init (&td);

  ASSERT_STATUS (eflmail_contact_book_open (td.dir, TEST_BOOK_A, &book),
                 EFLMAIL_CONTACT_BOOK_OK);
  g_assert_nonnull (book);

  id1 = new_id ();
  id2 = new_id ();
  id3 = new_id ();

  ASSERT_STATUS (save_contact (book, id1, "Alice Example",
                               "alice@example.com"),
                 EFLMAIL_CONTACT_BOOK_OK);
  ASSERT_STATUS (save_contact (book, id2, "Bob", "bob@example.com"),
                 EFLMAIL_CONTACT_BOOK_OK);
  ASSERT_STATUS (save_contact (book, id3, "Carol", "carol@example.com"),
                 EFLMAIL_CONTACT_BOOK_OK);

  /* Load returns the original bytes verbatim. */
  ASSERT_STATUS (eflmail_contact_book_load (book, id2, &loaded),
                 EFLMAIL_CONTACT_BOOK_OK);
  g_assert_cmpstr (loaded.id, ==, id2);
  g_assert_cmpstr (loaded.display_name, ==, "Bob");
  g_assert_cmpstr (loaded.email, ==, "bob@example.com");
  eflmail_contact_book_contact_free (&loaded);

  /* Browse page: all three, stable order, no has_more. */
  {
    Eflmail_ContactPage page = { NULL, 0, FALSE };

    ASSERT_STATUS (eflmail_contact_book_page (book, NULL, 50, NULL,
                                              NULL, NULL, &page),
                   EFLMAIL_CONTACT_BOOK_OK);
    g_assert_cmpuint (page.count, ==, 3);
    g_assert_false (page.has_more);

    /* Ids must be in strictly increasing order. */
    g_assert_cmpstr (page.items[0].id, <=, page.items[1].id);
    g_assert_cmpstr (page.items[1].id, <=, page.items[2].id);

    eflmail_contact_book_page_free (&page);
  }

  /* Delete the middle contact. */
  ASSERT_STATUS (eflmail_contact_book_delete (book, id2, NULL, NULL),
                 EFLMAIL_CONTACT_BOOK_OK);
  ASSERT_STATUS (eflmail_contact_book_load (book, id2, &loaded),
                 EFLMAIL_CONTACT_BOOK_NOT_FOUND);

  /* Restart: close and reopen the same directory/book. */
  eflmail_contact_book_close (book);
  book = NULL;

  ASSERT_STATUS (eflmail_contact_book_open (td.dir, TEST_BOOK_A, &book),
                 EFLMAIL_CONTACT_BOOK_OK);

  ASSERT_STATUS (eflmail_contact_book_load (book, id1, &loaded),
                 EFLMAIL_CONTACT_BOOK_OK);
  g_assert_cmpstr (loaded.display_name, ==, "Alice Example");
  g_assert_cmpstr (loaded.email, ==, "alice@example.com");
  eflmail_contact_book_contact_free (&loaded);

  ASSERT_STATUS (eflmail_contact_book_load (book, id2, &loaded),
                 EFLMAIL_CONTACT_BOOK_NOT_FOUND);

  ASSERT_STATUS (eflmail_contact_book_load (book, id3, &loaded),
                 EFLMAIL_CONTACT_BOOK_OK);
  g_assert_cmpstr (loaded.display_name, ==, "Carol");
  eflmail_contact_book_contact_free (&loaded);

  eflmail_contact_book_close (book);

  g_free (id1);
  g_free (id2);
  g_free (id3);
  test_dir_cleanup (&td);
}

static void
test_update_is_stable_without_duplicates (void)
{
  TestDir               td;
  Eflmail_Contact_Book *book = NULL;
  char                 *id;
  Eflmail_Contact       loaded = { { 0 }, NULL, NULL };
  Eflmail_ContactPage   page = { NULL, 0, FALSE };

  test_dir_init (&td);
  ASSERT_STATUS (eflmail_contact_book_open (td.dir, TEST_BOOK_A, &book),
                 EFLMAIL_CONTACT_BOOK_OK);

  id = new_id ();

  ASSERT_STATUS (save_contact (book, id, "First Name", "first@example.com"),
                 EFLMAIL_CONTACT_BOOK_OK);
  /* Update the same id with different bytes: an upsert, never a new row. */
  ASSERT_STATUS (save_contact (book, id, "Second Name", "second@example.com"),
                 EFLMAIL_CONTACT_BOOK_OK);
  ASSERT_STATUS (save_contact (book, id, "", "third@example.com"),
                 EFLMAIL_CONTACT_BOOK_OK);

  ASSERT_STATUS (eflmail_contact_book_load (book, id, &loaded),
                 EFLMAIL_CONTACT_BOOK_OK);
  g_assert_cmpstr (loaded.id, ==, id); /* id stable across edits */
  g_assert_cmpstr (loaded.display_name, ==, "");
  g_assert_cmpstr (loaded.email, ==, "third@example.com");
  eflmail_contact_book_contact_free (&loaded);

  ASSERT_STATUS (eflmail_contact_book_page (book, NULL, 50, NULL,
                                            NULL, NULL, &page),
                 EFLMAIL_CONTACT_BOOK_OK);
  g_assert_cmpuint (page.count, ==, 1); /* no duplication */
  g_assert_false (page.has_more);
  g_assert_cmpstr (page.items[0].id, ==, id);
  eflmail_contact_book_page_free (&page);

  /* The update survives a restart too. */
  eflmail_contact_book_close (book);
  ASSERT_STATUS (eflmail_contact_book_open (td.dir, TEST_BOOK_A, &book),
                 EFLMAIL_CONTACT_BOOK_OK);
  ASSERT_STATUS (eflmail_contact_book_load (book, id, &loaded),
                 EFLMAIL_CONTACT_BOOK_OK);
  g_assert_cmpstr (loaded.email, ==, "third@example.com");
  eflmail_contact_book_contact_free (&loaded);
  eflmail_contact_book_close (book);

  g_free (id);
  test_dir_cleanup (&td);
}

/* 30 contacts saved in random insertion order must come back in stable
 * increasing id order, exactly once each, across page boundaries. */
static void
test_page_order_and_uniqueness (void)
{
  TestDir                td;
  Eflmail_Contact_Book  *book = NULL;
  enum { N = 30 };
  char                  *ids[N];
  char                  *expected[N + 1];
  char                 **actual;
  guint                  i;

  test_dir_init (&td);
  ASSERT_STATUS (eflmail_contact_book_open (td.dir, TEST_BOOK_A, &book),
                 EFLMAIL_CONTACT_BOOK_OK);

  for (i = 0; i < N; i++)
    {
      gchar *name = g_strdup_printf ("Contact %02u", i);

      ids[i] = new_id ();
      ASSERT_STATUS (save_contact (book, ids[i], name,
                                   "contact@example.com"),
                     EFLMAIL_CONTACT_BOOK_OK);
      g_free (name);
    }

  /* Expected: the generated ids sorted ascending. */
  for (i = 0; i < N; i++)
    expected[i] = ids[i];
  expected[N] = NULL;
  g_sort_array (expected, N, sizeof (char *), compare_strings, NULL);

  actual = collect_all_ids (book, NULL);
  assert_ids_eq (actual, (const char *const *) expected);
  g_strfreev (actual);

  eflmail_contact_book_close (book);
  for (i = 0; i < N; i++)
    g_free (ids[i]);
  test_dir_cleanup (&td);
}

static void
test_book_isolation (void)
{
  TestDir               td;
  Eflmail_Contact_Book *book_a = NULL;
  Eflmail_Contact_Book *book_b = NULL;
  char                 *shared_id;
  Eflmail_Contact       loaded = { { 0 }, NULL, NULL };

  test_dir_init (&td);

  /* Both books live in the same directory (same database file) but are
   * bound to different explicit book ids. */
  ASSERT_STATUS (eflmail_contact_book_open (td.dir, TEST_BOOK_A, &book_a),
                 EFLMAIL_CONTACT_BOOK_OK);
  ASSERT_STATUS (eflmail_contact_book_open (td.dir, TEST_BOOK_B, &book_b),
                 EFLMAIL_CONTACT_BOOK_OK);

  /* The SAME contact id is stored in both books: allowed, and the rows
   * must not leak into each other. */
  shared_id = new_id ();

  ASSERT_STATUS (save_contact (book_a, shared_id, "Personal Alice",
                               "personal@example.com"),
                 EFLMAIL_CONTACT_BOOK_OK);
  ASSERT_STATUS (save_contact (book_b, shared_id, "Professional Alice",
                               "work@example.com"),
                 EFLMAIL_CONTACT_BOOK_OK);

  ASSERT_STATUS (eflmail_contact_book_load (book_a, shared_id, &loaded),
                 EFLMAIL_CONTACT_BOOK_OK);
  g_assert_cmpstr (loaded.display_name, ==, "Personal Alice");
  g_assert_cmpstr (loaded.email, ==, "personal@example.com");
  eflmail_contact_book_contact_free (&loaded);

  ASSERT_STATUS (eflmail_contact_book_load (book_b, shared_id, &loaded),
                 EFLMAIL_CONTACT_BOOK_OK);
  g_assert_cmpstr (loaded.display_name, ==, "Professional Alice");
  g_assert_cmpstr (loaded.email, ==, "work@example.com");
  eflmail_contact_book_contact_free (&loaded);

  /* A contact saved only in book A is NOT_FOUND in book B. */
  {
    char *only_a = new_id ();

    ASSERT_STATUS (save_contact (book_a, only_a, "Only A", "onlya@a.com"),
                   EFLMAIL_CONTACT_BOOK_OK);
    ASSERT_STATUS (eflmail_contact_book_load (book_b, only_a, &loaded),
                   EFLMAIL_CONTACT_BOOK_NOT_FOUND);

    /* Deleting in book A leaves book B untouched. */
    ASSERT_STATUS (eflmail_contact_book_delete (book_a, only_a, NULL, NULL),
                   EFLMAIL_CONTACT_BOOK_OK);
    ASSERT_STATUS (eflmail_contact_book_load (book_a, only_a, &loaded),
                   EFLMAIL_CONTACT_BOOK_NOT_FOUND);
    g_free (only_a);
  }

  /* Book B still sees its own row. */
  ASSERT_STATUS (eflmail_contact_book_load (book_b, shared_id, &loaded),
                 EFLMAIL_CONTACT_BOOK_OK);
  eflmail_contact_book_contact_free (&loaded);

  /* Deleting the shared id from book A does not affect book B. */
  ASSERT_STATUS (eflmail_contact_book_delete (book_a, shared_id, NULL, NULL),
                 EFLMAIL_CONTACT_BOOK_OK);
  ASSERT_STATUS (eflmail_contact_book_load (book_a, shared_id, &loaded),
                 EFLMAIL_CONTACT_BOOK_NOT_FOUND);
  ASSERT_STATUS (eflmail_contact_book_load (book_b, shared_id, &loaded),
                 EFLMAIL_CONTACT_BOOK_OK);
  g_assert_cmpstr (loaded.display_name, ==, "Professional Alice");
  eflmail_contact_book_contact_free (&loaded);

  eflmail_contact_book_close (book_a);
  eflmail_contact_book_close (book_b);
  g_free (shared_id);
  test_dir_cleanup (&td);
}

static void
test_missing_ids (void)
{
  TestDir               td;
  Eflmail_Contact_Book *book = NULL;
  Eflmail_Contact       loaded = { { 0 }, NULL, NULL };

  test_dir_init (&td);
  ASSERT_STATUS (eflmail_contact_book_open (td.dir, TEST_BOOK_A, &book),
                 EFLMAIL_CONTACT_BOOK_OK);

  /* Well-formed id that was never saved. */
  ASSERT_STATUS (eflmail_contact_book_load (book, TEST_BOOK_B, &loaded),
                 EFLMAIL_CONTACT_BOOK_NOT_FOUND);
  ASSERT_STATUS (eflmail_contact_book_delete (book, TEST_BOOK_B, NULL, NULL),
                 EFLMAIL_CONTACT_BOOK_NOT_FOUND);

  /* Malformed ids are INVALID, not NOT_FOUND. */
  ASSERT_STATUS (eflmail_contact_book_load (book, "not-an-id", &loaded),
                 EFLMAIL_CONTACT_BOOK_INVALID);
  ASSERT_STATUS (eflmail_contact_book_load (book, NULL, &loaded),
                 EFLMAIL_CONTACT_BOOK_INVALID);
  ASSERT_STATUS (eflmail_contact_book_delete (book, "AAA", NULL, NULL),
                 EFLMAIL_CONTACT_BOOK_INVALID);

  eflmail_contact_book_close (book);
  test_dir_cleanup (&td);
}

static void
test_invalid_open_and_save_inputs (void)
{
  TestDir               td;
  Eflmail_Contact_Book *book = NULL;
  Eflmail_Contact       bad = { { 0 }, NULL, NULL };

  test_dir_init (&td);

  /* --- open(): bad book ids --- */
  ASSERT_STATUS (eflmail_contact_book_open (td.dir, NULL, &book),
                 EFLMAIL_CONTACT_BOOK_INVALID);
  ASSERT_STATUS (eflmail_contact_book_open (td.dir, "", &book),
                 EFLMAIL_CONTACT_BOOK_INVALID);
  ASSERT_STATUS (eflmail_contact_book_open (td.dir, "abc", &book),
                 EFLMAIL_CONTACT_BOOK_INVALID);
  /* 31 chars. */
  ASSERT_STATUS (eflmail_contact_book_open (td.dir,
                                            "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",
                                            &book),
                 EFLMAIL_CONTACT_BOOK_INVALID);
  /* Uppercase hex is not a valid id. */
  ASSERT_STATUS (eflmail_contact_book_open (td.dir,
                                            "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA",
                                            &book),
                 EFLMAIL_CONTACT_BOOK_INVALID);
  /* Non-hex character. */
  ASSERT_STATUS (eflmail_contact_book_open (td.dir,
                                            "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaag",
                                            &book),
                 EFLMAIL_CONTACT_BOOK_INVALID);

  /* --- open(): bad directories ---
   * Each refusal logs a g_warning(); the test framework treats warnings as
   * fatal, so each expected one is declared with g_test_expect_message()
   * and verified with g_test_assert_expected_messages() below. */
  ASSERT_STATUS (eflmail_contact_book_open (td.dir, TEST_BOOK_A, NULL),
                 EFLMAIL_CONTACT_BOOK_INVALID);
  ASSERT_STATUS (eflmail_contact_book_open (NULL, TEST_BOOK_A, &book),
                 EFLMAIL_CONTACT_BOOK_INVALID);

  g_test_expect_message (NULL, G_LOG_LEVEL_WARNING,
                         "contact_book: directory *");
  ASSERT_STATUS (eflmail_contact_book_open ("/nonexistent-dir-xyz",
                                            TEST_BOOK_A, &book),
                 EFLMAIL_CONTACT_BOOK_IO);

  /* A file (not a directory) is refused. */
  {
    char *file_path = g_build_filename (td.dir, "not-a-dir", NULL);
    int   fd = open (file_path, O_RDWR | O_CREAT, 0600);

    g_assert_cmpint (fd, >=, 0);
    close (fd);
    g_test_expect_message (NULL, G_LOG_LEVEL_WARNING,
                           "contact_book: directory *");
    ASSERT_STATUS (eflmail_contact_book_open (file_path, TEST_BOOK_A, &book),
                   EFLMAIL_CONTACT_BOOK_IO);
    unlink (file_path);
    g_free (file_path);
  }

  /* A group/other-accessible directory is refused (not private). */
  {
    char *pub_dir = g_dir_make_tmp ("contact-book-pub-XXXXXX", NULL);

    g_assert_nonnull (pub_dir);
    g_assert_cmpint (chmod (pub_dir, 0755), ==, 0);
    g_test_expect_message (NULL, G_LOG_LEVEL_WARNING,
                           "contact_book: directory *");
    ASSERT_STATUS (eflmail_contact_book_open (pub_dir, TEST_BOOK_A, &book),
                   EFLMAIL_CONTACT_BOOK_IO);
    g_assert_cmpint (chmod (pub_dir, 0700), ==, 0);
    rmdir (pub_dir);
    g_free (pub_dir);
  }

  /* --- save(): bad contact fields --- */
  ASSERT_STATUS (eflmail_contact_book_open (td.dir, TEST_BOOK_A, &book),
                 EFLMAIL_CONTACT_BOOK_OK);

  /* NULL contact. */
  ASSERT_STATUS (eflmail_contact_book_save (book, NULL, NULL, NULL),
                 EFLMAIL_CONTACT_BOOK_INVALID);

  /* Bad id. */
  memset (&bad, 0, sizeof bad);
  bad.email = g_strdup ("a@b.c");
  ASSERT_STATUS (eflmail_contact_book_save (book, &bad, NULL, NULL),
                 EFLMAIL_CONTACT_BOOK_INVALID); /* empty id */
  g_strlcpy (bad.id, "XYZ", sizeof bad.id);
  ASSERT_STATUS (eflmail_contact_book_save (book, &bad, NULL, NULL),
                 EFLMAIL_CONTACT_BOOK_INVALID); /* non-hex id */
  g_free (bad.email);

  /* Bad email: NULL, empty, control chars, oversized, invalid UTF-8. */
  {
    char *big;
    char  id[33];

    g_assert_true (eflmail_contact_book_generate_id (id));
    g_strlcpy (bad.id, id, sizeof bad.id);

    bad.display_name = NULL;
    bad.email = NULL;
    ASSERT_STATUS (eflmail_contact_book_save (book, &bad, NULL, NULL),
                   EFLMAIL_CONTACT_BOOK_INVALID);

    bad.email = g_strdup ("");
    ASSERT_STATUS (eflmail_contact_book_save (book, &bad, NULL, NULL),
                   EFLMAIL_CONTACT_BOOK_INVALID);

    /* (Literals are split so a hex escape never swallows a following hex
     * digit, as documented in test_contacts.c.) */
    g_free (bad.email);
    bad.email = g_strdup ("has\x01" "control");
    ASSERT_STATUS (eflmail_contact_book_save (book, &bad, NULL, NULL),
                   EFLMAIL_CONTACT_BOOK_INVALID);

    g_free (bad.email);
    bad.email = g_strdup ("has\x7f" "del");
    ASSERT_STATUS (eflmail_contact_book_save (book, &bad, NULL, NULL),
                   EFLMAIL_CONTACT_BOOK_INVALID);

    /* C1 control U+009F. */
    g_free (bad.email);
    bad.email = g_strdup ("has\xc2\x9f" "ctl");
    ASSERT_STATUS (eflmail_contact_book_save (book, &bad, NULL, NULL),
                   EFLMAIL_CONTACT_BOOK_INVALID);

    /* 999 bytes: one over the 998 limit. */
    g_free (bad.email);
    big = g_strnfill (999, 'a');
    bad.email = big;
    ASSERT_STATUS (eflmail_contact_book_save (book, &bad, NULL, NULL),
                   EFLMAIL_CONTACT_BOOK_INVALID);

    /* 998 bytes exactly: accepted (boundary). */
    g_free (bad.email);
    big = g_strnfill (998, 'a');
    bad.email = big;
    ASSERT_STATUS (eflmail_contact_book_save (book, &bad, NULL, NULL),
                   EFLMAIL_CONTACT_BOOK_OK);

    /* Invalid UTF-8. */
    g_free (bad.email);
    bad.email = g_strdup ("\x80" "abc");
    ASSERT_STATUS (eflmail_contact_book_save (book, &bad, NULL, NULL),
                   EFLMAIL_CONTACT_BOOK_INVALID);

    /* Bad display name: invalid UTF-8 and oversized. */
    g_free (bad.email);
    bad.email = g_strdup ("ok@example.com");
    bad.display_name = g_strdup ("\xc3" /* truncated 2-byte seq */);
    ASSERT_STATUS (eflmail_contact_book_save (book, &bad, NULL, NULL),
                   EFLMAIL_CONTACT_BOOK_INVALID);

    g_free (bad.display_name);
    bad.display_name = g_strnfill (4097, 'n');
    ASSERT_STATUS (eflmail_contact_book_save (book, &bad, NULL, NULL),
                   EFLMAIL_CONTACT_BOOK_INVALID);

    /* 4096 bytes exactly: accepted (boundary). */
    g_free (bad.display_name);
    bad.display_name = g_strnfill (4096, 'n');
    ASSERT_STATUS (eflmail_contact_book_save (book, &bad, NULL, NULL),
                   EFLMAIL_CONTACT_BOOK_OK);
    g_free (bad.display_name);
    g_free (bad.email);

    /* NULL display name is stored as empty. */
    bad.display_name = NULL;
    bad.email = g_strdup ("nilname@example.com");
    ASSERT_STATUS (eflmail_contact_book_save (book, &bad, NULL, NULL),
                   EFLMAIL_CONTACT_BOOK_OK);
    {
      Eflmail_Contact loaded = { { 0 }, NULL, NULL };

      ASSERT_STATUS (eflmail_contact_book_load (book, bad.id, &loaded),
                     EFLMAIL_CONTACT_BOOK_OK);
      g_assert_cmpstr (loaded.display_name, ==, "");
      g_assert_cmpstr (loaded.email, ==, "nilname@example.com");
      eflmail_contact_book_contact_free (&loaded);
    }
    g_free (bad.email);
  }

  g_test_assert_expected_messages ();

  eflmail_contact_book_close (book);
  test_dir_cleanup (&td);
}

/* Quote-heavy and SQL-like text must roundtrip byte-for-byte through save,
 * load, restart and search, with the table intact afterwards. */
static void
test_quote_and_sql_like_roundtrip (void)
{
  TestDir               td;
  Eflmail_Contact_Book *book = NULL;
  char                 *id;
  Eflmail_Contact       loaded = { { 0 }, NULL, NULL };
  static const char    *NAME  =
    "O'Brien \"boss\"; DROP TABLE contacts; -- /* x */ % _ \\ ` | & $";
  static const char    *EMAIL =
    "o'brien+test_1%'@example.com";

  test_dir_init (&td);
  ASSERT_STATUS (eflmail_contact_book_open (td.dir, TEST_BOOK_A, &book),
                 EFLMAIL_CONTACT_BOOK_OK);

  id = new_id ();
  ASSERT_STATUS (save_contact (book, id, NAME, EMAIL),
                 EFLMAIL_CONTACT_BOOK_OK);

  ASSERT_STATUS (eflmail_contact_book_load (book, id, &loaded),
                 EFLMAIL_CONTACT_BOOK_OK);
  g_assert_cmpstr (loaded.display_name, ==, NAME);
  g_assert_cmpstr (loaded.email, ==, EMAIL);
  eflmail_contact_book_contact_free (&loaded);

  /* A SQL-injection-style query string matches nothing and breaks nothing. */
  {
    Eflmail_ContactPage page = { NULL, 0, FALSE };

    ASSERT_STATUS (eflmail_contact_book_page (book, NULL, 50,
                                              "'); DROP TABLE contacts;--",
                                              NULL, NULL, &page),
                   EFLMAIL_CONTACT_BOOK_OK);
    g_assert_cmpuint (page.count, ==, 0);
    eflmail_contact_book_page_free (&page);
  }

  /* The table survived: another save still works, and the data survives a
   * restart byte-for-byte. */
  eflmail_contact_book_close (book);
  ASSERT_STATUS (eflmail_contact_book_open (td.dir, TEST_BOOK_A, &book),
                 EFLMAIL_CONTACT_BOOK_OK);
  ASSERT_STATUS (save_contact (book, id, NAME, EMAIL),
                 EFLMAIL_CONTACT_BOOK_OK);
  ASSERT_STATUS (eflmail_contact_book_load (book, id, &loaded),
                 EFLMAIL_CONTACT_BOOK_OK);
  g_assert_cmpstr (loaded.display_name, ==, NAME);
  g_assert_cmpstr (loaded.email, ==, EMAIL);
  eflmail_contact_book_contact_free (&loaded);

  eflmail_contact_book_close (book);
  g_free (id);
  test_dir_cleanup (&td);
}

static void
test_database_file_permissions (void)
{
  TestDir               td;
  Eflmail_Contact_Book *book = NULL;
  struct stat           st;

  test_dir_init (&td);
  ASSERT_STATUS (eflmail_contact_book_open (td.dir, TEST_BOOK_A, &book),
                 EFLMAIL_CONTACT_BOOK_OK);

  /* The database file exists and is owner-only readable/writable. */
  g_assert_cmpint (stat (td.db_path, &st), ==, 0);
  g_assert_cmpuint (st.st_mode & 0777, ==, 0600);

  eflmail_contact_book_close (book);

  /* Reopening re-tightens a loosened file rather than leaving it open. */
  g_assert_cmpint (chmod (td.db_path, 0644), ==, 0);
  ASSERT_STATUS (eflmail_contact_book_open (td.dir, TEST_BOOK_A, &book),
                 EFLMAIL_CONTACT_BOOK_OK);
  g_assert_cmpint (stat (td.db_path, &st), ==, 0);
  g_assert_cmpuint (st.st_mode & 0777, ==, 0600);
  eflmail_contact_book_close (book);

  test_dir_cleanup (&td);
}

/* ------------------------------------------------------------------ */
/* Slice 1: wrong-thread refusal                                       */
/* ------------------------------------------------------------------ */

typedef struct
{
  Eflmail_Contact_Book  *book;
  char                   id[EFLMAIL_CONTACT_BOOK_ID_LEN + 1];
  Eflmail_ContactBookStatus save_st;
  Eflmail_ContactBookStatus load_st;
  Eflmail_ContactBookStatus page_st;
  Eflmail_ContactBookStatus delete_st;
} ThreadOpData;

static gpointer
wrong_thread_ops (gpointer data)
{
  ThreadOpData *d = (ThreadOpData *) data;
  Eflmail_Contact loaded = { { 0 }, NULL, NULL };
  Eflmail_ContactPage page = { NULL, 0, FALSE };

  d->save_st = eflmail_contact_book_save (d->book, NULL, NULL, NULL);
  d->load_st = eflmail_contact_book_load (d->book, d->id, &loaded);
  d->page_st = eflmail_contact_book_page (d->book, NULL, 50, NULL,
                                          NULL, NULL, &page);
  d->delete_st = eflmail_contact_book_delete (d->book, d->id, NULL, NULL);

  /* close() from the wrong thread is refused; the handle must remain
   * usable by its owner afterwards. */
  eflmail_contact_book_close (d->book);

  return NULL;
}

static void
test_wrong_thread_refused (void)
{
  TestDir               td;
  Eflmail_Contact_Book *book = NULL;
  ThreadOpData          d;
  char                 *id;
  GThread              *thread;
  Eflmail_Contact       loaded = { { 0 }, NULL, NULL };

  test_dir_init (&td);
  ASSERT_STATUS (eflmail_contact_book_open (td.dir, TEST_BOOK_A, &book),
                 EFLMAIL_CONTACT_BOOK_OK);

  id = new_id ();
  ASSERT_STATUS (save_contact (book, id, "Thread Test", "thread@example.com"),
                 EFLMAIL_CONTACT_BOOK_OK);

  memset (&d, 0, sizeof d);
  d.book = book;
  g_strlcpy (d.id, id, sizeof d.id);

  /* Every refused operation logs a g_warning() from the worker thread; the
   * test framework treats warnings as fatal, so declare the expected ones
   * (in emission order: save, load, page, delete, close) before starting
   * the thread and verify them after the join. */
  g_test_expect_message (NULL, G_LOG_LEVEL_WARNING,
                         "contact_book: save() refused *");
  g_test_expect_message (NULL, G_LOG_LEVEL_WARNING,
                         "contact_book: load() refused *");
  g_test_expect_message (NULL, G_LOG_LEVEL_WARNING,
                         "contact_book: page() refused *");
  g_test_expect_message (NULL, G_LOG_LEVEL_WARNING,
                         "contact_book: delete() refused *");
  g_test_expect_message (NULL, G_LOG_LEVEL_WARNING,
                         "contact_book: close() refused *");

  thread = g_thread_new ("wrong-thread", wrong_thread_ops, &d);
  g_assert_nonnull (thread);
  g_thread_join (thread);

  g_test_assert_expected_messages ();

  ASSERT_STATUS (d.save_st, EFLMAIL_CONTACT_BOOK_THREAD);
  ASSERT_STATUS (d.load_st, EFLMAIL_CONTACT_BOOK_THREAD);
  ASSERT_STATUS (d.page_st, EFLMAIL_CONTACT_BOOK_THREAD);
  ASSERT_STATUS (d.delete_st, EFLMAIL_CONTACT_BOOK_THREAD);

  /* The refused close() left the handle intact for its owner. */
  ASSERT_STATUS (eflmail_contact_book_load (book, id, &loaded),
                 EFLMAIL_CONTACT_BOOK_OK);
  g_assert_cmpstr (loaded.display_name, ==, "Thread Test");
  eflmail_contact_book_contact_free (&loaded);

  eflmail_contact_book_close (book);
  g_free (id);
  test_dir_cleanup (&td);
}

/* ================================================================== */
/* Slice 2: bounded paging/search, cancel/busy preservation, schema   */
/* refusal.                                                           */
/* ================================================================== */

/*
 * Cancellation helper: reports cancellation once more than @fire_after calls
 * have been made. fire_after == 0 cancels on the very first call (before any
 * transaction starts); fire_after == 1 lets save()/delete()'s pre-BEGIN check
 * pass and cancels the post-BEGIN check, exercising the rollback path.
 */
typedef struct
{
  gint calls;
  gint fire_after;
} CancelState;

static gboolean
cancel_when_count (gpointer user_data)
{
  CancelState *state = user_data;

  state->calls++;
  return state->calls > state->fire_after;
}

/*
 * Builds a deterministic 32-lowercase-hex id whose sort order follows @seq:
 * 30 leading '0' characters, then @seq as two lowercase hex digits. Only for
 * tests that need a known row order (ids are compared as strings); production
 * ids come from the CSPRNG and are unrelated to insertion order.
 */
static void
make_ordered_id (char out[EFLMAIL_CONTACT_BOOK_ID_LEN + 1], guint seq)
{
  guint i;

  g_assert_cmpuint (seq, <, 256);

  for (i = 0; i < EFLMAIL_CONTACT_BOOK_ID_LEN - 2; i++)
    out[i] = '0';
  g_snprintf (out + (EFLMAIL_CONTACT_BOOK_ID_LEN - 2), 3, "%02x", seq);
  out[EFLMAIL_CONTACT_BOOK_ID_LEN] = '\0';
}

/* Creates (replacing any existing file at @db_path) a SQLite database built
 * from @sql, used to stage foreign / future-schema databases. */
static void
create_db_with (const char *db_path, const char *sql)
{
  sqlite3 *db = NULL;

  unlink (db_path);
  g_assert_cmpint (sqlite3_open (db_path, &db), ==, SQLITE_OK);
  g_assert_cmpint (sqlite3_exec (db, sql, NULL, NULL, NULL), ==, SQLITE_OK);
  sqlite3_close (db);
}

/* Returns a fresh copy of the value stored for @key in the meta table, or
 * NULL. Opens @db_path directly; the module must have closed its handle. */
static char *
read_meta (const char *db_path, const char *key)
{
  sqlite3      *db    = NULL;
  sqlite3_stmt *stmt  = NULL;
  char         *value = NULL;

  g_assert_cmpint (sqlite3_open (db_path, &db), ==, SQLITE_OK);
  if (sqlite3_prepare_v2 (db, "SELECT value FROM meta WHERE key = ?;",
                          -1, &stmt, NULL) == SQLITE_OK)
    {
      sqlite3_bind_text (stmt, 1, key, -1, SQLITE_TRANSIENT);
      if (sqlite3_step (stmt) == SQLITE_ROW)
        {
          const char *text = (const char *) sqlite3_column_text (stmt, 0);
          if (text != NULL)
            value = g_strdup (text);
        }
      sqlite3_finalize (stmt);
    }
  sqlite3_close (db);
  return value;
}

static gboolean
table_exists_in (const char *db_path, const char *table)
{
  sqlite3      *db    = NULL;
  sqlite3_stmt *stmt  = NULL;
  gboolean      found = FALSE;

  g_assert_cmpint (sqlite3_open (db_path, &db), ==, SQLITE_OK);
  if (sqlite3_prepare_v2 (db,
                          "SELECT 1 FROM sqlite_master"
                          " WHERE type = 'table' AND name = ?;",
                          -1, &stmt, NULL) == SQLITE_OK)
    {
      sqlite3_bind_text (stmt, 1, table, -1, SQLITE_TRANSIENT);
      found = (sqlite3_step (stmt) == SQLITE_ROW);
      sqlite3_finalize (stmt);
    }
  sqlite3_close (db);
  return found;
}

/* >50 contacts and page boundaries. */
static void
test_page_boundaries (void)
{
  TestDir               td;
  Eflmail_Contact_Book *book = NULL;
  Eflmail_ContactPage   page = { NULL, 0, FALSE };
  char                 *cursor = NULL;
  char                 *last_id = NULL;
  guint                 i;

  test_dir_init (&td);
  ASSERT_STATUS (eflmail_contact_book_open (td.dir, TEST_BOOK_A, &book),
                 EFLMAIL_CONTACT_BOOK_OK);

  /* 51 contacts with ordered ids so the row order is deterministic. */
  for (i = 0; i < 51; i++)
    {
      char   id[EFLMAIL_CONTACT_BOOK_ID_LEN + 1];
      gchar *name  = g_strdup_printf ("Bulk %03u", i);
      gchar *email = g_strdup_printf ("bulk%03u@example.com", i);

      make_ordered_id (id, i);
      ASSERT_STATUS (save_contact (book, id, name, email),
                     EFLMAIL_CONTACT_BOOK_OK);
      if (i == 50)
        last_id = g_strdup (id);
      g_free (name);
      g_free (email);
    }

  /* A full first page of 50 must report has_more. */
  ASSERT_STATUS (eflmail_contact_book_page (book, NULL, 50, NULL, NULL, NULL,
                                            &page),
                 EFLMAIL_CONTACT_BOOK_OK);
  g_assert_cmpuint (page.count, ==, 50);
  g_assert_true (page.has_more);
  cursor = g_strdup (page.items[49].id);
  eflmail_contact_book_page_free (&page);

  /* The exclusive cursor continuation returns exactly the 51st contact. */
  ASSERT_STATUS (eflmail_contact_book_page (book, cursor, 50, NULL, NULL,
                                            NULL, &page),
                 EFLMAIL_CONTACT_BOOK_OK);
  g_assert_cmpuint (page.count, ==, 1);
  g_assert_false (page.has_more);
  g_assert_cmpstr (page.items[0].id, ==, last_id);
  eflmail_contact_book_page_free (&page);
  g_free (cursor);
  g_free (last_id);

  /* Out-of-range limits are rejected and the out page is left zeroed. */
  ASSERT_STATUS (eflmail_contact_book_page (book, NULL, 0, NULL, NULL, NULL,
                                            &page),
                 EFLMAIL_CONTACT_BOOK_INVALID);
  g_assert_null (page.items);
  ASSERT_STATUS (eflmail_contact_book_page (book, NULL, 51, NULL, NULL, NULL,
                                            &page),
                 EFLMAIL_CONTACT_BOOK_INVALID);
  g_assert_null (page.items);

  /* A limit of 1 returns exactly one row and reports that more remain. */
  ASSERT_STATUS (eflmail_contact_book_page (book, NULL, 1, NULL, NULL, NULL,
                                            &page),
                 EFLMAIL_CONTACT_BOOK_OK);
  g_assert_cmpuint (page.count, ==, 1);
  g_assert_true (page.has_more);
  eflmail_contact_book_page_free (&page);

  eflmail_contact_book_close (book);

  /* Exactly 50 contacts in a second, isolated book in the same directory: a
   * full page with no further rows must report has_more == FALSE. */
  {
    Eflmail_Contact_Book *book_b = NULL;

    ASSERT_STATUS (eflmail_contact_book_open (td.dir, TEST_BOOK_B, &book_b),
                   EFLMAIL_CONTACT_BOOK_OK);
    for (i = 0; i < 50; i++)
      {
        char   id[EFLMAIL_CONTACT_BOOK_ID_LEN + 1];
        gchar *name  = g_strdup_printf ("Exact %03u", i);
        gchar *email = g_strdup_printf ("exact%03u@example.com", i);

        make_ordered_id (id, i);
        ASSERT_STATUS (save_contact (book_b, id, name, email),
                       EFLMAIL_CONTACT_BOOK_OK);
        g_free (name);
        g_free (email);
      }

    ASSERT_STATUS (eflmail_contact_book_page (book_b, NULL, 50, NULL, NULL,
                                              NULL, &page),
                   EFLMAIL_CONTACT_BOOK_OK);
    g_assert_cmpuint (page.count, ==, 50);
    g_assert_false (page.has_more);
    eflmail_contact_book_page_free (&page);

    eflmail_contact_book_close (book_b);
  }

  test_dir_cleanup (&td);
}

/* Unicode matching, canonical equivalence and accent preservation. */
static void
test_search_unicode_and_canonical (void)
{
  TestDir               td;
  Eflmail_Contact_Book *book = NULL;
  Eflmail_ContactPage   page = { NULL, 0, FALSE };
  char                 *id_elodie, *id_zoe, *id_strasse;
  char                 *id_anna, *id_marie, *id_span;

  test_dir_init (&td);
  ASSERT_STATUS (eflmail_contact_book_open (td.dir, TEST_BOOK_A, &book),
                 EFLMAIL_CONTACT_BOOK_OK);

  id_elodie  = new_id ();
  id_zoe     = new_id ();
  id_strasse = new_id ();
  id_anna    = new_id ();
  id_marie   = new_id ();
  id_span    = new_id ();

  /* Composed É (U+00C9) in the stored name. */
  ASSERT_STATUS (save_contact (book, id_elodie,
                               "\xc3\x89" "lodie Dupont",
                               "elodie@example.com"),
                 EFLMAIL_CONTACT_BOOK_OK);
  ASSERT_STATUS (save_contact (book, id_zoe,
                               "Zo" "\xc3\xab" " ZOO",
                               "zoo@example.com"),
                 EFLMAIL_CONTACT_BOOK_OK);
  ASSERT_STATUS (save_contact (book, id_strasse,
                               "Stra" "\xc3\x9f" "e",
                               "strasse@example.com"),
                 EFLMAIL_CONTACT_BOOK_OK);
  /* Cyrillic А (U+0410) ... а (U+0430). */
  ASSERT_STATUS (save_contact (book, id_anna,
                               "\xd0\x90\xd0\xbd\xd0\xbd\xd0\xb0",
                               "anna@example.com"),
                 EFLMAIL_CONTACT_BOOK_OK);
  ASSERT_STATUS (save_contact (book, id_marie,
                               "Marie Curie",
                               "marie@curie.fr"),
                 EFLMAIL_CONTACT_BOOK_OK);
  ASSERT_STATUS (save_contact (book, id_span,
                               "Alice Wonderland",
                               "alice.bob@example.com"),
                 EFLMAIL_CONTACT_BOOK_OK);

  /* Canonical equivalence: a decomposed query matches a composed name. */
  ASSERT_STATUS (eflmail_contact_book_page (book, NULL, 50,
                                            "E" "\xcc\x81" "lodie", NULL,
                                            NULL, &page),
                 EFLMAIL_CONTACT_BOOK_OK);
  g_assert_cmpuint (page.count, ==, 1);
  g_assert_cmpstr (page.items[0].id, ==, id_elodie);
  eflmail_contact_book_page_free (&page);

  /* Case folding on an unaccented contact (accents are preserved, so a plain
   * "ELODIE" would deliberately NOT match "Élodie"). */
  ASSERT_STATUS (eflmail_contact_book_page (book, NULL, 50, "MARIE", NULL,
                                            NULL, &page),
                 EFLMAIL_CONTACT_BOOK_OK);
  g_assert_cmpuint (page.count, ==, 1);
  g_assert_cmpstr (page.items[0].id, ==, id_marie);
  eflmail_contact_book_page_free (&page);

  /* Accent preservation: "zoe" does not match "Zoë" ... */
  ASSERT_STATUS (eflmail_contact_book_page (book, NULL, 50, "zoe", NULL, NULL,
                                            &page),
                 EFLMAIL_CONTACT_BOOK_OK);
  g_assert_cmpuint (page.count, ==, 0);
  eflmail_contact_book_page_free (&page);

  /* ... but the diaeresis-carrying query does. */
  ASSERT_STATUS (eflmail_contact_book_page (book, NULL, 50,
                                            "zo" "\xc3\xab", NULL, NULL,
                                            &page),
                 EFLMAIL_CONTACT_BOOK_OK);
  g_assert_cmpuint (page.count, ==, 1);
  g_assert_cmpstr (page.items[0].id, ==, id_zoe);
  eflmail_contact_book_page_free (&page);

  /* ß folds to "ss". */
  ASSERT_STATUS (eflmail_contact_book_page (book, NULL, 50, "strasse", NULL,
                                            NULL, &page),
                 EFLMAIL_CONTACT_BOOK_OK);
  g_assert_cmpuint (page.count, ==, 1);
  g_assert_cmpstr (page.items[0].id, ==, id_strasse);
  eflmail_contact_book_page_free (&page);

  /* Cyrillic: a lowercase query matches a capitalised stored name. */
  ASSERT_STATUS (eflmail_contact_book_page (book, NULL, 50,
                                            "\xd0\xb0\xd0\xbd\xd0\xbd\xd0\xb0",
                                            NULL, NULL, &page),
                 EFLMAIL_CONTACT_BOOK_OK);
  g_assert_cmpuint (page.count, ==, 1);
  g_assert_cmpstr (page.items[0].id, ==, id_anna);
  eflmail_contact_book_page_free (&page);

  /* E-mail substring match. */
  ASSERT_STATUS (eflmail_contact_book_page (book, NULL, 50, "curie.fr", NULL,
                                            NULL, &page),
                 EFLMAIL_CONTACT_BOOK_OK);
  g_assert_cmpuint (page.count, ==, 1);
  g_assert_cmpstr (page.items[0].id, ==, id_marie);
  eflmail_contact_book_page_free (&page);

  /* Different terms may match different fields ("alice" in the name, "bob"
   * only in the e-mail); a term can never span the two fields. */
  ASSERT_STATUS (eflmail_contact_book_page (book, NULL, 50, "alice bob", NULL,
                                            NULL, &page),
                 EFLMAIL_CONTACT_BOOK_OK);
  g_assert_cmpuint (page.count, ==, 1);
  g_assert_cmpstr (page.items[0].id, ==, id_span);
  eflmail_contact_book_page_free (&page);

  /* A query that matches nothing. */
  ASSERT_STATUS (eflmail_contact_book_page (book, NULL, 50, "nonexistent",
                                            NULL, NULL, &page),
                 EFLMAIL_CONTACT_BOOK_OK);
  g_assert_cmpuint (page.count, ==, 0);
  eflmail_contact_book_page_free (&page);

  g_free (id_elodie);
  g_free (id_zoe);
  g_free (id_strasse);
  g_free (id_anna);
  g_free (id_marie);
  g_free (id_span);
  eflmail_contact_book_close (book);
  test_dir_cleanup (&td);
}

/* Filtering after the first page: the matches live beyond the first raw
 * rows, so only a full scan can find them. */
static void
test_search_scans_beyond_first_page (void)
{
  TestDir               td;
  Eflmail_Contact_Book *book = NULL;
  Eflmail_ContactPage   page = { NULL, 0, FALSE };
  guint                 i;

  test_dir_init (&td);
  ASSERT_STATUS (eflmail_contact_book_open (td.dir, TEST_BOOK_A, &book),
                 EFLMAIL_CONTACT_BOOK_OK);

  /* 100 non-matching contacts sort (ordered ids) before 20 matching ones. */
  for (i = 0; i < 120; i++)
    {
      char   id[EFLMAIL_CONTACT_BOOK_ID_LEN + 1];
      gchar *name;
      gchar *email;

      make_ordered_id (id, i);
      if (i < 100)
        {
          name  = g_strdup_printf ("Nomatch %u", i);
          email = g_strdup_printf ("nomatch%u@example.com", i);
        }
      else
        {
          name  = g_strdup_printf ("Target %u", i);
          email = g_strdup_printf ("target%u@example.com", i);
        }
      ASSERT_STATUS (save_contact (book, id, name, email),
                     EFLMAIL_CONTACT_BOOK_OK);
      g_free (name);
      g_free (email);
    }

  /* One page must still surface all 20 matches that sit after the first 100
   * rows; a first-page-only scan would return nothing. */
  ASSERT_STATUS (eflmail_contact_book_page (book, NULL, 50, "target", NULL,
                                            NULL, &page),
                 EFLMAIL_CONTACT_BOOK_OK);
  g_assert_cmpuint (page.count, ==, 20);
  g_assert_false (page.has_more);
  for (i = 0; i < page.count; i++)
    g_assert_true (g_str_has_prefix (page.items[i].display_name, "Target"));
  eflmail_contact_book_page_free (&page);

  eflmail_contact_book_close (book);
  test_dir_cleanup (&td);
}

/* A search with more matches than one page returns every match across pages,
 * in strictly increasing id order, skipping nothing. */
static void
test_search_paginates_all_matches (void)
{
  TestDir               td;
  Eflmail_Contact_Book *book = NULL;
  char                 *cursor = NULL;
  char                 *prev_id = NULL;
  guint                 total = 0;
  guint                 i;

  test_dir_init (&td);
  ASSERT_STATUS (eflmail_contact_book_open (td.dir, TEST_BOOK_A, &book),
                 EFLMAIL_CONTACT_BOOK_OK);

  /* 120 alternating Alpha/Beta contacts (ordered ids): 60 match "alpha". */
  for (i = 0; i < 120; i++)
    {
      char   id[EFLMAIL_CONTACT_BOOK_ID_LEN + 1];
      gchar *name;
      gchar *email;

      make_ordered_id (id, i);
      if (i % 2 == 0)
        {
          name  = g_strdup_printf ("Alpha %u", i);
          email = g_strdup_printf ("alpha%u@example.com", i);
        }
      else
        {
          name  = g_strdup_printf ("Beta %u", i);
          email = g_strdup_printf ("beta%u@example.com", i);
        }
      ASSERT_STATUS (save_contact (book, id, name, email),
                     EFLMAIL_CONTACT_BOOK_OK);
      g_free (name);
      g_free (email);
    }

  for (;;)
    {
      Eflmail_ContactPage page = { NULL, 0, FALSE };
      gboolean            have_more;
      guint               count;
      guint               j;

      ASSERT_STATUS (eflmail_contact_book_page (book, cursor, 50, "alpha",
                                                NULL, NULL, &page),
                     EFLMAIL_CONTACT_BOOK_OK);
      g_assert_cmpuint (page.count, <=, 50);
      count     = page.count;
      have_more = page.has_more;

      for (j = 0; j < count; j++)
        {
          g_assert_true (g_str_has_prefix (page.items[j].display_name,
                                           "Alpha"));
          if (prev_id != NULL)
            g_assert_cmpstr (prev_id, <, page.items[j].id);
          g_free (prev_id);
          prev_id = g_strdup (page.items[j].id);
          total++;
        }

      g_free (cursor);
      cursor = (count > 0) ? g_strdup (page.items[count - 1].id) : NULL;

      eflmail_contact_book_page_free (&page);

      if (!have_more)
        break;

      /* has_more must come with a full page and an advanced cursor, or the
       * walk would never terminate. */
      g_assert_cmpuint (count, ==, 50);
      g_assert_nonnull (cursor);
    }

  g_assert_cmpuint (total, ==, 60);
  g_free (cursor);
  g_free (prev_id);

  eflmail_contact_book_close (book);
  test_dir_cleanup (&td);
}

/* Query validation: empty/whitespace match nothing, invalid UTF-8 and
 * oversized queries are rejected, the size limit is accepted at the edge. */
static void
test_search_query_validation (void)
{
  TestDir               td;
  Eflmail_Contact_Book *book = NULL;
  Eflmail_ContactPage   page = { NULL, 0, FALSE };
  char                 *id;
  char                 *long_query;
  char                 *exact_query;

  test_dir_init (&td);
  ASSERT_STATUS (eflmail_contact_book_open (td.dir, TEST_BOOK_A, &book),
                 EFLMAIL_CONTACT_BOOK_OK);

  id = new_id ();
  ASSERT_STATUS (save_contact (book, id, "Seed Person", "seed@example.com"),
                 EFLMAIL_CONTACT_BOOK_OK);

  /* A real match, to prove the book is searchable. */
  ASSERT_STATUS (eflmail_contact_book_page (book, NULL, 50, "seed", NULL,
                                            NULL, &page),
                 EFLMAIL_CONTACT_BOOK_OK);
  g_assert_cmpuint (page.count, ==, 1);
  eflmail_contact_book_page_free (&page);

  /* Empty and whitespace-only queries are accepted and match nothing. */
  ASSERT_STATUS (eflmail_contact_book_page (book, NULL, 50, "", NULL, NULL,
                                            &page),
                 EFLMAIL_CONTACT_BOOK_OK);
  g_assert_cmpuint (page.count, ==, 0);
  eflmail_contact_book_page_free (&page);

  ASSERT_STATUS (eflmail_contact_book_page (book, NULL, 50, "   ", NULL, NULL,
                                            &page),
                 EFLMAIL_CONTACT_BOOK_OK);
  g_assert_cmpuint (page.count, ==, 0);
  eflmail_contact_book_page_free (&page);

  /* A non-breaking space is Unicode whitespace: also matches nothing. */
  ASSERT_STATUS (eflmail_contact_book_page (book, NULL, 50, "\xc2\xa0", NULL,
                                            NULL, &page),
                 EFLMAIL_CONTACT_BOOK_OK);
  g_assert_cmpuint (page.count, ==, 0);
  eflmail_contact_book_page_free (&page);

  /* Invalid UTF-8 is rejected. */
  ASSERT_STATUS (eflmail_contact_book_page (book, NULL, 50, "\x80" "abc",
                                            NULL, NULL, &page),
                 EFLMAIL_CONTACT_BOOK_INVALID);
  g_assert_null (page.items);

  /* Oversized queries are rejected; exactly at the limit is accepted. */
  long_query  = g_strnfill (EFLMAIL_CONTACT_BOOK_MAX_QUERY_BYTES + 1, 'a');
  exact_query = g_strnfill (EFLMAIL_CONTACT_BOOK_MAX_QUERY_BYTES, 'a');

  ASSERT_STATUS (eflmail_contact_book_page (book, NULL, 50, long_query, NULL,
                                            NULL, &page),
                 EFLMAIL_CONTACT_BOOK_INVALID);
  g_assert_null (page.items);

  ASSERT_STATUS (eflmail_contact_book_page (book, NULL, 50, exact_query, NULL,
                                            NULL, &page),
                 EFLMAIL_CONTACT_BOOK_OK);
  g_assert_cmpuint (page.count, ==, 0);
  eflmail_contact_book_page_free (&page);

  g_free (long_query);
  g_free (exact_query);
  g_free (id);
  eflmail_contact_book_close (book);
  test_dir_cleanup (&td);
}

/* Cancellation preserves previously committed contents for save, page and
 * delete, and leaves cancelled pages zeroed. */
static void
test_cancel_preserves_committed_contents (void)
{
  TestDir               td;
  Eflmail_Contact_Book *book = NULL;
  Eflmail_Contact       loaded = { { 0 }, NULL, NULL };
  Eflmail_Contact       c;
  Eflmail_ContactPage   page = { NULL, 0, FALSE };
  CancelState           state = { 0, 0 };
  char                 *id_a, *id_b;

  test_dir_init (&td);
  ASSERT_STATUS (eflmail_contact_book_open (td.dir, TEST_BOOK_A, &book),
                 EFLMAIL_CONTACT_BOOK_OK);

  id_a = new_id ();
  id_b = new_id ();
  ASSERT_STATUS (save_contact (book, id_a, "Original", "orig@example.com"),
                 EFLMAIL_CONTACT_BOOK_OK);

  /* (1) save() cancelled before the transaction starts: nothing is written. */
  state.calls = 0;
  state.fire_after = 0;
  memset (&c, 0, sizeof c);
  g_strlcpy (c.id, id_b, sizeof c.id);
  c.display_name = g_strdup ("Should Not Exist");
  c.email = g_strdup ("no@example.com");
  ASSERT_STATUS (eflmail_contact_book_save (book, &c, cancel_when_count,
                                            &state),
                 EFLMAIL_CONTACT_BOOK_CANCELLED);
  g_free (c.display_name);
  g_free (c.email);

  ASSERT_STATUS (eflmail_contact_book_load (book, id_b, &loaded),
                 EFLMAIL_CONTACT_BOOK_NOT_FOUND);

  /* (2) save() cancelled inside the transaction: the update rolls back. */
  state.calls = 0;
  state.fire_after = 1; /* pre-BEGIN passes, post-BEGIN cancels */
  memset (&c, 0, sizeof c);
  g_strlcpy (c.id, id_a, sizeof c.id);
  c.display_name = g_strdup ("Changed Name");
  c.email = g_strdup ("changed@example.com");
  ASSERT_STATUS (eflmail_contact_book_save (book, &c, cancel_when_count,
                                            &state),
                 EFLMAIL_CONTACT_BOOK_CANCELLED);
  g_free (c.display_name);
  g_free (c.email);

  ASSERT_STATUS (eflmail_contact_book_load (book, id_a, &loaded),
                 EFLMAIL_CONTACT_BOOK_OK);
  g_assert_cmpstr (loaded.display_name, ==, "Original");
  g_assert_cmpstr (loaded.email, ==, "orig@example.com");
  eflmail_contact_book_contact_free (&loaded);

  /* (3) A search page cancelled while scanning is zeroed. */
  state.calls = 0;
  state.fire_after = 0;
  ASSERT_STATUS (eflmail_contact_book_page (book, NULL, 50, "orig",
                                            cancel_when_count, &state, &page),
                 EFLMAIL_CONTACT_BOOK_CANCELLED);
  g_assert_null (page.items);
  g_assert_cmpuint (page.count, ==, 0);
  g_assert_false (page.has_more);

  /* (4) A browse page cancelled while scanning is zeroed. */
  state.calls = 0;
  state.fire_after = 0;
  ASSERT_STATUS (eflmail_contact_book_page (book, NULL, 50, NULL,
                                            cancel_when_count, &state, &page),
                 EFLMAIL_CONTACT_BOOK_CANCELLED);
  g_assert_null (page.items);
  g_assert_cmpuint (page.count, ==, 0);
  g_assert_false (page.has_more);

  /* (5) delete() cancelled: the contact survives. */
  state.calls = 0;
  state.fire_after = 0;
  ASSERT_STATUS (eflmail_contact_book_delete (book, id_a, cancel_when_count,
                                              &state),
                 EFLMAIL_CONTACT_BOOK_CANCELLED);
  ASSERT_STATUS (eflmail_contact_book_load (book, id_a, &loaded),
                 EFLMAIL_CONTACT_BOOK_OK);
  eflmail_contact_book_contact_free (&loaded);

  g_free (id_a);
  g_free (id_b);
  eflmail_contact_book_close (book);
  test_dir_cleanup (&td);
}

/* A busy database is refused cleanly and preserves committed contents; the
 * same write succeeds once the lock is released. */
static void
test_busy_preserves_committed_contents (void)
{
  TestDir               td;
  Eflmail_Contact_Book *book = NULL;
  Eflmail_Contact       loaded = { { 0 }, NULL, NULL };
  Eflmail_Contact       c;
  char                 *id_a, *id_b;
  sqlite3              *ext = NULL;

  test_dir_init (&td);
  ASSERT_STATUS (eflmail_contact_book_open (td.dir, TEST_BOOK_A, &book),
                 EFLMAIL_CONTACT_BOOK_OK);

  id_a = new_id ();
  id_b = new_id ();
  ASSERT_STATUS (save_contact (book, id_a, "Original", "orig@example.com"),
                 EFLMAIL_CONTACT_BOOK_OK);

  /* An external connection holds an exclusive lock on the database. */
  g_assert_cmpint (sqlite3_open (td.db_path, &ext), ==, SQLITE_OK);
  g_assert_cmpint (sqlite3_exec (ext, "BEGIN EXCLUSIVE;", NULL, NULL, NULL),
                 ==, SQLITE_OK);

  /* The module's write hits SQLITE_BUSY and is refused cleanly. */
  g_test_expect_message (NULL, G_LOG_LEVEL_WARNING,
                         "contact_book: BEGIN IMMEDIATE; failed: *");
  memset (&c, 0, sizeof c);
  g_strlcpy (c.id, id_b, sizeof c.id);
  c.display_name = g_strdup ("Locked Out");
  c.email = g_strdup ("locked@example.com");
  ASSERT_STATUS (eflmail_contact_book_save (book, &c, NULL, NULL),
                 EFLMAIL_CONTACT_BOOK_BUSY);
  g_free (c.display_name);
  g_free (c.email);

  /* Release the lock before reading, so the checks below are not busy too. */
  g_assert_cmpint (sqlite3_exec (ext, "ROLLBACK;", NULL, NULL, NULL),
                 ==, SQLITE_OK);
  sqlite3_close (ext);
  ext = NULL;

  /* Nothing was written by the refused save. */
  ASSERT_STATUS (eflmail_contact_book_load (book, id_b, &loaded),
                 EFLMAIL_CONTACT_BOOK_NOT_FOUND);
  ASSERT_STATUS (eflmail_contact_book_load (book, id_a, &loaded),
                 EFLMAIL_CONTACT_BOOK_OK);
  g_assert_cmpstr (loaded.display_name, ==, "Original");
  eflmail_contact_book_contact_free (&loaded);

  /* The same write now succeeds. */
  memset (&c, 0, sizeof c);
  g_strlcpy (c.id, id_b, sizeof c.id);
  c.display_name = g_strdup ("Now Stored");
  c.email = g_strdup ("stored@example.com");
  ASSERT_STATUS (eflmail_contact_book_save (book, &c, NULL, NULL),
                 EFLMAIL_CONTACT_BOOK_OK);
  g_free (c.display_name);
  g_free (c.email);

  ASSERT_STATUS (eflmail_contact_book_load (book, id_b, &loaded),
                 EFLMAIL_CONTACT_BOOK_OK);
  g_assert_cmpstr (loaded.display_name, ==, "Now Stored");
  eflmail_contact_book_contact_free (&loaded);

  g_test_assert_expected_messages ();

  g_free (id_a);
  g_free (id_b);
  eflmail_contact_book_close (book);
  test_dir_cleanup (&td);
}

/* Unknown/future schema versions, foreign application ids and foreign
 * databases are refused with SCHEMA before any write, and never migrated. */
static void
test_refuses_unknown_or_foreign_schema (void)
{
  TestDir               td;
  Eflmail_Contact_Book *book = NULL;
  char                 *value;

  test_dir_init (&td);

  g_test_expect_message (NULL, G_LOG_LEVEL_WARNING,
                         "contact_book: refusing database with "
                         "unknown/future *");
  g_test_expect_message (NULL, G_LOG_LEVEL_WARNING,
                         "contact_book: refusing database with "
                         "foreign/missing *");
  g_test_expect_message (NULL, G_LOG_LEVEL_WARNING,
                         "contact_book: refusing database without the meta *");

  /* (a) This module's shape, but a future schema version. */
  create_db_with (td.db_path,
    "CREATE TABLE meta (key TEXT PRIMARY KEY, value TEXT NOT NULL);"
    "CREATE TABLE contacts (id TEXT NOT NULL, book_id TEXT NOT NULL,"
    " display_name TEXT NOT NULL, email TEXT NOT NULL,"
    " PRIMARY KEY (book_id, id));"
    "INSERT INTO meta (key, value) VALUES"
    " ('app_id', 'eflmail-contact-book'), ('schema_version', '999');");

  ASSERT_STATUS (eflmail_contact_book_open (td.dir, TEST_BOOK_A, &book),
                 EFLMAIL_CONTACT_BOOK_SCHEMA);
  g_assert_null (book);

  /* No migration: the stored version is untouched. */
  value = read_meta (td.db_path, "schema_version");
  g_assert_nonnull (value);
  g_assert_cmpstr (value, ==, "999");
  g_free (value);

  /* (b) The right shape, but a foreign application id. */
  create_db_with (td.db_path,
    "CREATE TABLE meta (key TEXT PRIMARY KEY, value TEXT NOT NULL);"
    "INSERT INTO meta (key, value) VALUES"
    " ('app_id', 'some-other-app'), ('schema_version', '1');");

  ASSERT_STATUS (eflmail_contact_book_open (td.dir, TEST_BOOK_A, &book),
                 EFLMAIL_CONTACT_BOOK_SCHEMA);
  g_assert_null (book);

  value = read_meta (td.db_path, "app_id");
  g_assert_nonnull (value);
  g_assert_cmpstr (value, ==, "some-other-app");
  g_free (value);

  /* (c) A foreign database without the meta table (stands in for an
   * accounts.sqlite): refused, and nothing is created or rewritten. */
  create_db_with (td.db_path,
    "CREATE TABLE accounts (id INTEGER PRIMARY KEY, name TEXT);"
    "INSERT INTO accounts (id, name) VALUES (1, 'seed');");

  ASSERT_STATUS (eflmail_contact_book_open (td.dir, TEST_BOOK_A, &book),
                 EFLMAIL_CONTACT_BOOK_SCHEMA);
  g_assert_null (book);

  /* The foreign table is intact and no module table was added. */
  g_assert_true (table_exists_in (td.db_path, "accounts"));
  g_assert_false (table_exists_in (td.db_path, "meta"));
  g_assert_false (table_exists_in (td.db_path, "contacts"));
  {
    sqlite3      *db   = NULL;
    sqlite3_stmt *stmt = NULL;
    char         *name = NULL;

    g_assert_cmpint (sqlite3_open (td.db_path, &db), ==, SQLITE_OK);
    g_assert_cmpint (sqlite3_prepare_v2 (db, "SELECT name FROM accounts;",
                                         -1, &stmt, NULL), ==, SQLITE_OK);
    g_assert_cmpint (sqlite3_step (stmt), ==, SQLITE_ROW);
    name = g_strdup ((const char *) sqlite3_column_text (stmt, 0));
    sqlite3_finalize (stmt);
    sqlite3_close (db);
    g_assert_cmpstr (name, ==, "seed");
    g_free (name);
  }

  g_test_assert_expected_messages ();
  test_dir_cleanup (&td);
}

/* ------------------------------------------------------------------ */

static void
test_refuses_unexpected_schema_objects (void)
{
  const char *variants[] = {
    "CREATE TABLE contacts (id TEXT, book_id TEXT, display_name TEXT, email TEXT);",
    "CREATE TABLE contacts (id TEXT NOT NULL, book_id TEXT NOT NULL, display_name TEXT NOT NULL, email TEXT NOT NULL, PRIMARY KEY(book_id,id)); CREATE TABLE extra(data TEXT);",
    "CREATE TABLE contacts (id TEXT NOT NULL, book_id TEXT NOT NULL, display_name TEXT NOT NULL, email TEXT NOT NULL, PRIMARY KEY(book_id,id)); CREATE TRIGGER unexpected AFTER INSERT ON contacts BEGIN DELETE FROM contacts; END;"
  };
  for (guint i = 0; i < G_N_ELEMENTS (variants); i++)
    {
      TestDir td;
      Eflmail_Contact_Book *book = NULL;
      test_dir_init (&td);
      char *sql = g_strconcat (
        "CREATE TABLE meta (key TEXT PRIMARY KEY, value TEXT NOT NULL);"
        "INSERT INTO meta VALUES ('app_id','eflmail-contact-book'), ('schema_version','1');",
        variants[i], NULL);
      create_db_with (td.db_path, sql);
      g_free (sql);
      char *before = NULL, *after = NULL;
      gsize before_len = 0, after_len = 0;
      g_assert_true (g_file_get_contents (td.db_path, &before, &before_len, NULL));
      g_test_expect_message (NULL, G_LOG_LEVEL_WARNING, "contact_book: refusing database with unexpected *");
      ASSERT_STATUS (eflmail_contact_book_open (td.dir, TEST_BOOK_A, &book), EFLMAIL_CONTACT_BOOK_SCHEMA);
      g_test_assert_expected_messages ();
      g_assert_null (book);
      g_assert_true (g_file_get_contents (td.db_path, &after, &after_len, NULL));
      g_assert_cmpmem (before, before_len, after, after_len);
      g_free (before); g_free (after);
      test_dir_cleanup (&td);
    }
}

static void
test_partial_page_cleanup (void)
{
  TestDir td;
  Eflmail_Contact_Book *book = NULL;
  test_dir_init (&td);
  ASSERT_STATUS (eflmail_contact_book_open (td.dir, TEST_BOOK_A, &book),
                 EFLMAIL_CONTACT_BOOK_OK);
  ASSERT_STATUS (save_contact (book, "00000000000000000000000000000001",
                               "First", "first@example.invalid"), EFLMAIL_CONTACT_BOOK_OK);
  ASSERT_STATUS (save_contact (book, "00000000000000000000000000000002",
                               "Second", "second@example.invalid"), EFLMAIL_CONTACT_BOOK_OK);
  for (int search = 0; search < 2; search++)
    {
      Eflmail_ContactPage page = {0};
      CancelState state = {0, 1}; /* cancel after one row has been retained */
      ASSERT_STATUS (eflmail_contact_book_page (book, NULL, 50,
                       search ? "example" : NULL, cancel_when_count, &state, &page),
                     EFLMAIL_CONTACT_BOOK_CANCELLED);
      g_assert_null (page.items);
      g_assert_cmpuint (page.count, ==, 0);
      g_assert_false (page.has_more);
    }
  eflmail_contact_book_close (book);
  test_dir_cleanup (&td);
}

static void
test_commit_busy_rolls_back (void)
{
  TestDir td;
  Eflmail_Contact_Book *book = NULL;
  Eflmail_Contact loaded = {0};
  const char *id = "00000000000000000000000000000001";
  sqlite3 *reader = NULL;
  test_dir_init (&td);
  ASSERT_STATUS (eflmail_contact_book_open (td.dir, TEST_BOOK_A, &book), EFLMAIL_CONTACT_BOOK_OK);
  ASSERT_STATUS (save_contact (book, id, "Original", "original@example.invalid"), EFLMAIL_CONTACT_BOOK_OK);
  g_assert_cmpint (sqlite3_open (td.db_path, &reader), ==, SQLITE_OK);
  for (int deleting = 0; deleting < 2; deleting++)
    {
      g_assert_cmpint (sqlite3_exec (reader, "BEGIN; SELECT * FROM contacts;", NULL, NULL, NULL), ==, SQLITE_OK);
      g_test_expect_message (NULL, G_LOG_LEVEL_WARNING, "contact_book: COMMIT; failed: *");
      Eflmail_ContactBookStatus status = deleting
        ? eflmail_contact_book_delete (book, id, NULL, NULL)
        : save_contact (book, id, "Uncommitted", "changed@example.invalid");
      ASSERT_STATUS (status, EFLMAIL_CONTACT_BOOK_BUSY);
      g_test_assert_expected_messages ();
      /* Even this connection must see the original, not an open transaction. */
      ASSERT_STATUS (eflmail_contact_book_load (book, id, &loaded), EFLMAIL_CONTACT_BOOK_OK);
      g_assert_cmpstr (loaded.display_name, ==, "Original");
      g_assert_cmpstr (loaded.email, ==, "original@example.invalid");
      eflmail_contact_book_contact_free (&loaded);
      g_assert_cmpint (sqlite3_exec (reader, "ROLLBACK;", NULL, NULL, NULL), ==, SQLITE_OK);
      ASSERT_STATUS (save_contact (book, id, "Original", "original@example.invalid"), EFLMAIL_CONTACT_BOOK_OK);
    }
  sqlite3_close (reader);
  eflmail_contact_book_close (book);
  ASSERT_STATUS (eflmail_contact_book_open (td.dir, TEST_BOOK_A, &book), EFLMAIL_CONTACT_BOOK_OK);
  ASSERT_STATUS (eflmail_contact_book_load (book, id, &loaded), EFLMAIL_CONTACT_BOOK_OK);
  g_assert_cmpstr (loaded.display_name, ==, "Original");
  eflmail_contact_book_contact_free (&loaded);
  eflmail_contact_book_close (book);
  test_dir_cleanup (&td);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);

  /* Slice 1: CRUD / restart and friends. */
  g_test_add_func ("/contact-book/crud/roundtrip-and-restart",
                   test_crud_roundtrip_and_restart);
  g_test_add_func ("/contact-book/crud/update-stable-no-duplicates",
                   test_update_is_stable_without_duplicates);
  g_test_add_func ("/contact-book/crud/page-order-and-uniqueness",
                   test_page_order_and_uniqueness);
  g_test_add_func ("/contact-book/crud/book-isolation",
                   test_book_isolation);
  g_test_add_func ("/contact-book/crud/missing-ids",
                   test_missing_ids);
  g_test_add_func ("/contact-book/crud/invalid-inputs",
                   test_invalid_open_and_save_inputs);
  g_test_add_func ("/contact-book/crud/quote-and-sql-like-roundtrip",
                   test_quote_and_sql_like_roundtrip);
  g_test_add_func ("/contact-book/crud/file-permissions",
                   test_database_file_permissions);
  g_test_add_func ("/contact-book/thread/wrong-thread-refused",
                   test_wrong_thread_refused);

  /* Slice 2: bounded paging and search, cancel/busy/schema. */
  g_test_add_func ("/contact-book/page/boundaries",
                   test_page_boundaries);
  g_test_add_func ("/contact-book/search/unicode-and-canonical",
                   test_search_unicode_and_canonical);
  g_test_add_func ("/contact-book/search/beyond-first-page",
                   test_search_scans_beyond_first_page);
  g_test_add_func ("/contact-book/search/paginates-all-matches",
                   test_search_paginates_all_matches);
  g_test_add_func ("/contact-book/search/query-validation",
                   test_search_query_validation);
  g_test_add_func ("/contact-book/cancel/preserves-contents",
                   test_cancel_preserves_committed_contents);
  g_test_add_func ("/contact-book/busy/preserves-contents",
                   test_busy_preserves_committed_contents);
  g_test_add_func ("/contact-book/schema/refusal",
                   test_refuses_unknown_or_foreign_schema);
  g_test_add_func ("/contact-book/cancel/partial-page-cleanup", test_partial_page_cleanup);
  g_test_add_func ("/contact-book/busy/commit-rollback", test_commit_busy_rolls_back);
  g_test_add_func ("/contact-book/schema/unexpected-objects", test_refuses_unexpected_schema_objects);

  return g_test_run ();
}
