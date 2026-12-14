#ifndef EFLMAIL_CONTACT_BOOK_H
#define EFLMAIL_CONTACT_BOOK_H

#include <glib.h>

G_BEGIN_DECLS

/*
 * contact_book.h — worker-side local contact storage (isolated B7 experiment).
 *
 * A blocking, single-thread-owned SQLite-backed contact store intended to be
 * driven from a worker thread. It is NOT ready for UI integration: nothing
 * here may be called from a GUI/main thread, and no UI, Ecore, networking,
 * attachment or mail-send behaviour exists in this module.
 *
 * Scope and limits (see QWEN_TASK.md and README.md):
 *
 * - One opaque Eflmail_Contact_Book handle is bound at open() time to ONE
 *   explicit book id (32 lowercase hex). Books are never silently selected,
 *   merged or switched: every query filters by that book id, and the same
 *   contact id may exist in different books without leakage.
 * - Storage lives in an isolated contacts database (contacts.db) inside an
 *   explicitly supplied, existing, user-owned, private directory. The module
 *   never touches eflmail accounts.sqlite and never migrates it. A database
 *   that is not this module's (wrong application id, unknown or future
 *   schema version, unexpected tables) is refused with
 *   EFLMAIL_CONTACT_BOOK_SCHEMA before any write; no lossy rewrite or
 *   migration is ever performed.
 * - Matching behaviour (Unicode case folding, canonical equivalence,
 *   whitespace collapsing, accent preservation) is inherited unchanged from
 *   the reviewed helper in contacts.c/h. Matching keys are used for search
 *   only; the original display name and e-mail bytes are stored and returned
 *   verbatim and a matching key must never be displayed as or used to send
 *   to a delivery address.
 * - E-mail checking is a light sanity check (valid UTF-8, non-empty, at most
 *   998 bytes, no control characters). It is NOT a full RFC 5322 mailbox
 *   validator; recipient validation remains the caller's separate concern.
 * - One address per row initially; support for multiple addresses per contact
 *   can be added additively later without changing this API's semantics.
 * - All APIs block and are single-threaded per handle. There is no external
 *   synchronization. Calling any operation from a thread other than the one
 *   that opened the book returns EFLMAIL_CONTACT_BOOK_THREAD and does nothing
 *   else.
 * - Search pages are produced by a simple bounded linear worker scan that
 *   examines rows in stable id order until enough matches are found; no
 *   responsiveness claim is made or measured here.
 */

/* Length (excluding NUL) of every hex identifier: book id and contact id. */
#define EFLMAIL_CONTACT_BOOK_ID_LEN 32

/* Maximum stored sizes, in bytes. */
#define EFLMAIL_CONTACT_BOOK_MAX_NAME_BYTES  4096
#define EFLMAIL_CONTACT_BOOK_MAX_EMAIL_BYTES  998

/* Maximum accepted search query size, in bytes. */
#define EFLMAIL_CONTACT_BOOK_MAX_QUERY_BYTES 4096

/* Maximum rows per page; page() rejects larger limits. */
#define EFLMAIL_CONTACT_BOOK_PAGE_LIMIT_MAX  50

typedef enum
{
  /* Operation succeeded. */
  EFLMAIL_CONTACT_BOOK_OK = 0,
  /* A well-formed id (or book) was not present in this book. */
  EFLMAIL_CONTACT_BOOK_NOT_FOUND,
  /* An argument failed validation (bad id, bad limit, invalid UTF-8,
   * oversized or control-character-laden text, ...). */
  EFLMAIL_CONTACT_BOOK_INVALID,
  /* The database was locked by another connection; nothing was changed.
   * The caller may retry later; committed contents are preserved. */
  EFLMAIL_CONTACT_BOOK_BUSY,
  /* The cancellation callback fired before anything was changed.
   * Previously committed contents are preserved. */
  EFLMAIL_CONTACT_BOOK_CANCELLED,
  /* The database file exists but is not a usable version of this module's
   * schema: wrong application id, unknown/future schema version, unexpected
   * tables/columns, or stored values that violate the documented invariants
   * (for example embedded NUL or invalid UTF-8). Nothing is migrated,
   * truncated or rewritten. */
  EFLMAIL_CONTACT_BOOK_SCHEMA,
  /* The operation was attempted from a thread other than the one that owns
   * the handle. Nothing was changed. */
  EFLMAIL_CONTACT_BOOK_THREAD,
  /* A filesystem or database error occurred (missing/inaccessible directory,
   * unopenable database, I/O failure, ...). Nothing was changed. */
  EFLMAIL_CONTACT_BOOK_IO
} Eflmail_ContactBookStatus;

/* Opaque handle, bound to one book id and owned by the opening thread. */
typedef struct _Eflmail_Contact_Book Eflmail_Contact_Book;

/*
 * A contact row.
 *
 * - @id: stable 32-lowercase-hex contact id plus NUL. Stable across edits
 *   and restarts; it is never derived from the name or the address.
 * - @display_name: owned NUL-terminated UTF-8 text, may be empty (a loaded
 *   row never has a NULL here). Original bytes are preserved verbatim.
 * - @email: owned NUL-terminated UTF-8 text, non-empty. Original bytes are
 *   preserved verbatim; this is a delivery address, never a matching key.
 *
 * Ownership: functions that return contacts (load, page) allocate @display_name
 * and @email with g_strdup() and hand ownership to the caller. Release them
 * with eflmail_contact_book_contact_free(). An Eflmail_ContactPage owns its
 * whole items array; release it with eflmail_contact_book_page_free().
 */
typedef struct
{
  char   id[EFLMAIL_CONTACT_BOOK_ID_LEN + 1];
  char  *display_name;
  char  *email;
} Eflmail_Contact;

/*
 * One bounded page of contacts, in stable increasing id order.
 *
 * - @items: array of @count contacts (NULL when @count is 0). The page owns
 *   the array and every contact's strings.
 * - @count: number of returned rows; always <= the requested limit (max 50).
 * - @has_more: TRUE when at least one further row (matching the query, if
 *   any) exists beyond this page.
 */
typedef struct
{
  Eflmail_Contact *items;
  guint            count;
  gboolean         has_more;
} Eflmail_ContactPage;

/*
 * Cancellation callback. Return TRUE to abort the operation. The operation
 * checks it before writing and while scanning, and preserves previously
 * committed contents when it reports cancellation.
 */
typedef gboolean (*Eflmail_ContactBookCancelFn) (void *user_data);

/*
 * eflmail_contact_book_contact_free():
 * @contact: (nullable) (transfer full): a contact returned by load() or
 *   page(), or a caller-allocated zeroed struct.
 *
 * Releases the owned @display_name and @email strings. Safe to call on a
 * zeroed or already-freed struct. Does not free the struct itself when it is
 * an element of a page's items array (use eflmail_contact_book_page_free()
 * for whole pages).
 */
void eflmail_contact_book_contact_free (Eflmail_Contact *contact);

/*
 * eflmail_contact_book_page_free():
 * @page: (nullable) (transfer full): a page returned by page().
 *
 * Frees every contact in the page and the items array itself, then zeroes
 * the struct. Safe to call on a zeroed page.
 */
void eflmail_contact_book_page_free (Eflmail_ContactPage *page);

/*
 * eflmail_contact_book_generate_id():
 * @out_id: (out): buffer of at least 33 bytes.
 *
 * Generates a fresh contact id: 32 random lowercase hex characters plus NUL,
 * from the system CSPRNG (getrandom(2), falling back to /dev/urandom).
 * Ids are stable across edits and restarts once saved, and are not derived
 * from any contact field.
 *
 * Return value: %TRUE on success; %FALSE only if the system RNG is
 * unavailable (in which case @out_id is left untouched).
 */
gboolean eflmail_contact_book_generate_id (char out_id[EFLMAIL_CONTACT_BOOK_ID_LEN + 1]);

/*
 * eflmail_contact_book_open():
 * @dir_path: a path to an EXISTING directory that is owned by the current
 *   user and not accessible to group/other (e.g. mode 0700).
 * @book_id: the explicit book id: exactly 32 lowercase hex characters. Books
 *   are never selected implicitly; pass the id of the book to use.
 * @out_book: (out): receives the new handle on success.
 *
 * Opens (creating if needed) the isolated contacts database
 * "<dir_path>/contacts.db" bound to @book_id. The directory must already
 * exist, be user-owned and private, otherwise %EFLMAIL_CONTACT_BOOK_IO is
 * returned. A new or empty database file is created owner-only (0600) and
 * initialised with this module's schema; an existing file is re-tightened
 * to 0600. A file that is not this module's database (foreign application
 * id, unknown/future schema version, unexpected tables) is refused with
 * %EFLMAIL_CONTACT_BOOK_SCHEMA before any write, without migration or
 * rewrite. accounts.sqlite is never opened, created or migrated by this
 * module; the contacts database is this experiment's integration proposal
 * only, pending main-developer review.
 *
 * The returned handle is owned by the calling thread for its whole lifetime.
 *
 * Return value: %EFLMAIL_CONTACT_BOOK_OK on success; otherwise one of
 * %EFLMAIL_CONTACT_BOOK_INVALID (bad arguments),
 * %EFLMAIL_CONTACT_BOOK_IO (directory/file problems),
 * %EFLMAIL_CONTACT_BOOK_SCHEMA (wrong/unexpected database), with
 * *out_book set to %NULL.
 */
Eflmail_ContactBookStatus
eflmail_contact_book_open (const char         *dir_path,
                           const char         *book_id,
                           Eflmail_Contact_Book **out_book);

/*
 * eflmail_contact_book_close():
 * @book: a handle, or %NULL.
 *
 * Closes the database and frees the handle. Must be called from the owning
 * thread; a close attempted from any other thread is refused (a warning is
 * logged and nothing happens) so the handle cannot be freed unsafely.
 */
void eflmail_contact_book_close (Eflmail_Contact_Book *book);

/*
 * eflmail_contact_book_save():
 * @book: a handle.
 * @contact: the contact to store. @contact->id must be exactly 32 lowercase
 *   hex characters (use eflmail_contact_book_generate_id() for new
 *   contacts); @contact->display_name may be %NULL or empty and must be
 *   valid UTF-8 of at most %EFLMAIL_CONTACT_BOOK_MAX_NAME_BYTES bytes;
 *   @contact->email must be valid UTF-8, non-empty, at most
 *   %EFLMAIL_CONTACT_BOOK_MAX_EMAIL_BYTES bytes and free of control
 *   characters (see the header note: this is not an RFC mailbox validator).
 *   Original bytes are stored verbatim; no normalisation is applied.
 * @cancel: (nullable) (scope call): checked before writing and inside the
 *   write transaction.
 * @cancel_data: opaque data for @cancel.
 *
 * Inserts the contact, or replaces the row with the same id in this book
 * (upsert). The contact id is stable across updates: updating an existing
 * id never duplicates the row and never changes the id. The write is a
 * single transaction; if it is cancelled, busy or fails, the previously
 * committed contents are preserved.
 *
 * Return value: %EFLMAIL_CONTACT_BOOK_OK on success; otherwise
 * %EFLMAIL_CONTACT_BOOK_INVALID, _THREAD, _CANCELLED, _BUSY, _SCHEMA or _IO.
 */
Eflmail_ContactBookStatus
eflmail_contact_book_save (Eflmail_Contact_Book        *book,
                           const Eflmail_Contact       *contact,
                           Eflmail_ContactBookCancelFn  cancel,
                           void                       *cancel_data);

/*
 * eflmail_contact_book_load():
 * @book: a handle.
 * @id: exactly 32 lowercase hex characters.
 * @out_contact: (out): caller-allocated struct; must be zeroed
 *   (e.g. Eflmail_Contact c = {0};) or previously released with
 *   eflmail_contact_book_contact_free(). On success its id, display_name
 *   and email are filled with owned copies of the stored bytes (the stored
 *   values are re-validated on read; corrupt stored data is refused with
 *   %EFLMAIL_CONTACT_BOOK_SCHEMA and never silently truncated).
 *
 * Return value: %EFLMAIL_CONTACT_BOOK_OK when found;
 * %EFLMAIL_CONTACT_BOOK_NOT_FOUND when the id is absent from this book;
 * otherwise %EFLMAIL_CONTACT_BOOK_INVALID, _THREAD, _SCHEMA or _IO.
 */
Eflmail_ContactBookStatus
eflmail_contact_book_load (Eflmail_Contact_Book  *book,
                           const char            *id,
                           Eflmail_Contact       *out_contact);

/*
 * eflmail_contact_book_delete():
 * @book: a handle.
 * @id: exactly 32 lowercase hex characters.
 * @cancel: (nullable) (scope call): checked before writing and inside the
 *   delete transaction.
 * @cancel_data: opaque data for @cancel.
 *
 * Deletes the contact with @id from this book only. Other books are
 * unaffected. The delete is transactional; cancellation, busy or failure
 * preserve previously committed contents.
 *
 * Return value: %EFLMAIL_CONTACT_BOOK_OK when a row was deleted;
 * %EFLMAIL_CONTACT_BOOK_NOT_FOUND when the id is absent from this book;
 * otherwise %EFLMAIL_CONTACT_BOOK_INVALID, _THREAD, _CANCELLED, _BUSY,
 * _SCHEMA or _IO.
 */
Eflmail_ContactBookStatus
eflmail_contact_book_delete (Eflmail_Contact_Book        *book,
                             const char                  *id,
                             Eflmail_ContactBookCancelFn  cancel,
                             void                       *cancel_data);

/*
 * eflmail_contact_book_page():
 * @book: a handle.
 * @after_id: %NULL to start from the beginning of the book, or exactly 32
 *   lowercase hex characters; rows with an id <= @after_id are skipped
 *   (exclusive cursor).
 * @limit: 1..%EFLMAIL_CONTACT_BOOK_PAGE_LIMIT_MAX (50).
 * @query: %NULL to browse all contacts in the book. Otherwise a search
 *   query: valid UTF-8 of at most %EFLMAIL_CONTACT_BOOK_MAX_QUERY_BYTES
 *   bytes, matched with contact_matches() against each row's display name
 *   and e-mail (a term may match either field; accents are preserved;
 *   canonically equivalent spellings match). An empty or whitespace-only
 *   query matches nothing.
 * @cancel: (nullable) (scope call): checked while scanning.
 * @cancel_data: opaque data for @cancel.
 * @out_page: (out): receives the page. On any non-OK return the page is
 *   zeroed and owns nothing.
 *
 * Returns at most @limit rows in stable increasing id order, with @has_more
 * set when at least one further row exists beyond the page. Browsing fetches
 * at most limit+1 rows from SQLite (no whole-book hydration). A search
 * streams rows in id order on the calling worker thread, examining every row
 * after @after_id until enough matches are found or the book is exhausted;
 * matching rows later in the book are never skipped. The whole book is never
 * held in memory. This is a blocking linear scan: no responsiveness claim is
 * made. Never call from a GUI thread.
 *
 * Return value: %EFLMAIL_CONTACT_BOOK_OK on success; otherwise
 * %EFLMAIL_CONTACT_BOOK_INVALID, _THREAD, _CANCELLED, _BUSY, _SCHEMA or _IO.
 */
Eflmail_ContactBookStatus
eflmail_contact_book_page (Eflmail_Contact_Book        *book,
                           const char                  *after_id,
                           guint                        limit,
                           const char                  *query,
                           Eflmail_ContactBookCancelFn  cancel,
                           void                       *cancel_data,
                           Eflmail_ContactPage         *out_page);

G_END_DECLS

#endif /* EFLMAIL_CONTACT_BOOK_H */