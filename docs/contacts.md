# Local contact foundation (B7)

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
thread. All storage operations block and must run on a worker; no application
UI calls this module yet, and no default contacts path or sharing policy has
been activated. The account mail database and its schema are unchanged.

Names are bounded to 4,096 UTF-8 bytes, addresses to 998 bytes and pages to 50
contacts. Each row has one address. Search streams rows in id order with bounded
memory, but remains a linear scan; large-book response times are unmeasured.
Address validation is a light storage sanity check. A future selection flow must
validate the selected mailbox through the recipient parser before submission.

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

`src/contact_work.c/h` wraps this storage for future native widgets. Creating a
controller requires an absolute directory and one explicit book id and performs
no I/O. Each accepted operation opens, uses and closes the book on a worker;
storage handles never cross threads. No default book/path or account-sharing
policy is activated, and the application does not open real contacts at startup.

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
committed write stays committed. A future contact editor must wait for the write
result before declaring Save complete or destroying its controller. Shutdown
must drain `eflmail_contact_work_active()` while Ecore remains initialized.

The private-fixture worker suite holds database open off-thread while checking
main-loop heartbeat progress, then covers CRUD/restart/book isolation, stable
pages, Unicode matching, copied input, queue saturation/replacement, stale result
suppression, busy/error preservation, owner destruction and reentrant callbacks.
It also verifies that an unknown schema is refused without changing file bytes.

B7 remains open: no contact manager widgets, To/Cc/Bcc autocomplete,
account-sharing decision or contact import is implemented here.
The source is available for that later integration, rather than introducing
blocking database calls into the composer. This recovery does not change send
behavior or complete the daily-use delivery.
