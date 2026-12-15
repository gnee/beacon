# Local contacts and recipient completion (B7)

The matching helper and blocking SQLite contact-book module were recovered from
Qwen's isolated workspace `../eflmail-qwen-b7-queued` on 2026-12-14 after an
independent source review and reproduction of its tests. The earlier helper
workspace is `../eflmail-qwencode-contacts`. The successor workspace
`../eflmail-qwen-b7-async-20261214-082441` was stopped without delivering its
asynchronous adapter; no code was recovered from that unfinished task.

`src/contacts.c` implements Unicode canonical-equivalent, case-folded matching
with whitespace normalization. Accents remain significant. Matching keys are
never delivery addresses; the original address bytes are preserved.

`src/contact_book.c` provides save, load, delete, stable cursor pages and search
in a separate `contacts.db`. Each handle requires an explicit 32-character
lowercase hexadecimal book id and an existing private, user-owned directory.
Every operation is scoped to that book. Database handles belong to their opening
thread. All storage operations block and run through the asynchronous controller
below. The account mail database and its schema are unchanged.

Names are bounded to 4,096 UTF-8 bytes, addresses to 998 bytes and pages to 50
contacts. Each row has one address. Search streams rows in id order with bounded
memory, but remains a linear scan; large-book response times are unmeasured.
Address validation in storage is a light sanity check. The manager and completion
flow additionally validate mailboxes through the existing recipient parser.

Review corrected three gaps before accepting the recovered source:

- Failed SQLite COMMIT now rolls back before returning, including save/delete
  contention. A shared reader lock reproduces the original defect: the failed
  save returned BUSY while the same handle still read its tentative changes.
- Cancelled or failed pages release the retained rows' strings. Cancellation
  after a row was accumulated reproduced a 56-byte leak across browse/search
  with the original implementation.
- Schema validation checks the contact composite primary key and column types,
  the metadata shape and known schema objects. Unexpected tables, triggers and
  missing key constraints are refused without rewriting database contents.

The original 22 matching and 17 storage cases remain. Three added cases cover
partial-page cancellation cleanup, failed-COMMIT rollback/reuse/restart, and
unexpected-schema refusal with byte preservation. Both registered suites pass
normally and under ASan/UBSan with leak detection enabled. Tests create temporary
databases and never read real contacts, Thunderbird profiles or live accounts.

## Asynchronous controller

`src/contact_work.c/h` wraps this storage for native widgets. Creating a
controller requires an absolute directory and one explicit book id and performs
no I/O. Each accepted operation opens, uses and closes the book on a worker;
storage handles never cross threads. The controller does not choose a default
book or path. The UI supplies the selected scope explicitly.

The main-loop API accepts SAVE, LOAD, DELETE and bounded PAGE requests (a NULL
query browses; a non-NULL query searches). Request strings are copied on submit.
There is one active worker and at most eight queued operations per controller.
Submit returns acceptance only; the result reports actual storage/commit status,
the bound book id and the caller's serial. Results are borrowed for the callback.
Original address bytes and stable ids are preserved.

PAGE is latest-wins: a new request cancels/suppresses previous active or queued
pages, including completed pages whose delivery is still pending. Accepted
mutations and LOAD requests keep FIFO order. Rejecting invalid input or a full
queue leaves accepted work untouched; storage errors are never retried silently.
Explicit page cancellation also preserves queued writes. Busy and schema errors
remain visible storage results, with no fallback book or schema rewrite.

Callbacks may enqueue work or free the controller. Free detaches callbacks,
cancels queued work and requests cancellation of its active operation; an already
committed write stays committed. The contact editor waits for the write
result before declaring Save complete or closing normally. Shutdown
must drain `eflmail_contact_work_active()` while Ecore remains initialized.

The private-fixture worker suite holds database open off-thread while checking
main-loop heartbeat progress, then covers CRUD/restart/book isolation, stable
pages, Unicode matching, copied input, queue saturation/replacement, stale result
suppression, busy/error preservation, owner destruction and reentrant callbacks.
It also verifies that an unknown schema is refused without changing file bytes.

## Native manager and book selection

Contacts opens an Elementary manager for the selected saved account. The same
button in the composer opens the original editor account's book, even after the
main account changes. A visible checkbox selects account contacts (the default)
or shared contacts for all accounts. The user chose to support both scopes.
Book ids are stable SHA-256 namespace-derived ids, separate from account ids;
the shared namespace is deliberately identical across accounts. There is no
implicit fallback to a different book. Data lives in the same private application
directory as account history, in the separate `contacts.db` file.

New, Save, Cancel and a two-step Delete operate on one contact. Saving validates
one bare email address and a recipient-compatible display name; original input
is preserved in storage. Unsaved edits prevent browsing or changing books.
Normal close saves valid edits and waits for completion; failed saves keep the
window available. Newer edits made during an in-flight save remain dirty.
Main-window close waits for the contact save, then for draft save. Abrupt process
termination still loses unsaved edits. Search and First/More return at most 50
contacts per page. SQLite operations remain off the UI loop.

A profile-based composer resolves its canonical saved-account identity on a
worker before enabling contacts. This does not read draft payloads, require a
first draft save or grant permission to send. Opening the welcome screen alone
does not enumerate contact books. `EFLMAIL_CONTACTS=0` disables the new UI and is
set for older synthetic fixtures; the contact UI fixture enables it explicitly
with a temporary private directory.

## To/Cc/Bcc completion

Type at least two characters in the current recipient fragment. After a short
debounce, at most ten matching contacts are shown from the visibly selected book.
Select a row, then choose Use contact or press Enter in the list. Escape dismisses
suggestions. Ambiguous names are never resolved by guessing the first address.
Changing the field, caret, book or account context invalidates stale results.
Save/restore, attachment loading and pending/accepted/uncertain submission disable
completion until editing is allowed again.

The pure `recipient_completion` helper recognizes quoted names, comments and
angle addresses. Insertion replaces the fragment at the caret, preserves the
other recipients and leaves the other fields untouched. It escapes native Entry
markup and validates the entire resulting field with the submission recipient
parser. Duplicate addresses follow that parser's normalization and deduplication.
An invalid legacy contact or invalid remaining recipient input produces an error
without changing the field. Bcc keeps its existing envelope-only semantics.

## Validation and limits

`recipient-completion` covers Unicode, quotes/commas, fragment replacement,
deduplication, cursor bounds, invalid addresses and book namespace isolation.
`contacts-ui` uses a private database and two real processes to test CRUD/restart,
account/shared isolation, invalid edits retained on close, ambiguous suggestions,
To/Cc/Bcc insertion, stale results after switching books, profile identity
resolution and contact/draft close barriers. It holds database open on a worker
while the main loop progresses and asserts that storage never opens on the UI
thread. The same fixture passes under strict ASan/UBSan with the documented EFL
global leak exclusion.

No existing contacts or Thunderbird profiles were read or imported. Optional
Thunderbird import is deferred; remote contact sync is outside B7. Native tests
run under Xvfb; physical desktop usability and large-book performance remain
unverified. This increment does not complete daily-use or provider acceptance.


## Suggestion viewport

The suggestion list reserves vertical space from its rows, with a 168px maximum
viewport. Its width follows the composer. Long labels are clipped rather than
widening it, and horizontal scrollbars are disabled so their overlay cannot
swallow a click on the last visible row. The native regression types through
Evas keyboard events, checks visible list/row geometry after layout, then clicks
the bottom visible row and Use contact. It includes a long display name,
field/account/book isolation and restart checks.
