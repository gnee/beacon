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

B7 remains open: no contact manager widgets, To/Cc/Bcc autocomplete, async
controller, account-sharing decision or contact import is implemented here.
The source is available for that later integration, rather than introducing
blocking database calls into the composer. This recovery does not change send
behavior or complete the daily-use delivery.
