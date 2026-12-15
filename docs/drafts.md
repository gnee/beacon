# Durable local drafts

The native Elementary composer supports Save draft, Restore and New draft using
A5 durable storage. The selected account at opening is displayed and remains
bound to this editor when the main account changes. Google/offline local drafting
is available; explicit plain-text Google Send now uses protected token refresh and
the durable attempt journal. Saving/restoring never sends
and never changes server Drafts.

`eflmail_draft_save` stores a versioned UTF-8 JSON payload in A5's
`local_payloads`, kind `EFLMAIL_LOCAL_DRAFT`. The stable pair `(account_id, id)`
identifies a draft. Updating it atomically replaces its saved payload; generating
a fresh id creates an independent draft. No credentials or account configuration
are serialized. From, To, Cc, Bcc, Subject, plain-text body, In-Reply-To and
References are preserved,
including unfinished recipient input. Address validation belongs to submission,
not saving. Saving is not permission to send.

`eflmail_draft_load` restores all fields and identity after reopening the store.
It returns owned strings. Failure leaves the output unchanged and does not alter
the stored bytes. Unknown versions, unsupported fields, invalid UTF-8, embedded
NUL and invalid field types are rejected; they are never silently migrated or
rewritten. The plain-text fields keep their aggregate 8 MiB budget. Version 2
adds validated threading fields; version 1 remains readable with empty threading
fields. Version 3 adds an `attachments` array of `name`, `type`, `size` and
base64 `data`. Decoding is strict, every entry is revalidated, encoded size and
decoded length must agree, and the list obeys the 10-file/8-MiB-per-file/10-MiB-total
limits. Unknown entry fields, invalid names/types, non-canonical base64 and
future versions are rejected while the stored payload is left untouched.

Version 4 adds `body_markup`, the canonical Elementary entry markup of the body
(bold, italic, underline, http/https/mailto links, line and paragraph breaks,
tabs). Saving normalizes the markup and keeps the plain body exactly as
provided; a caller that provides only a plain body gets its markup derived.
Loading accepts versions 1-3 by deriving the markup from the plain body (every
line ending maps to `<br>`), and requires version 4 markup to be already
canonical and to derive back to the stored plain body modulo line endings (CRLF
and lone CR both normalize to LF). Markup written before the `<em>`/`<link>`
rename (`<i>`/`<u>`) is accepted on load when it derives to the same plain body
and is canonicalized on the next save. The derived markup is bounded independently
from the plain fields so that escaping expansion (at most five bytes per byte
for `&amp;`) never makes a previously valid draft unloadable or unsavable;
content whose markup expansion exceeds this bound is rejected explicitly. Signature-bearing drafts use version 5: an additional strict versioned signature
snapshot stores the identity, sanitized HTML, derived plain text and exact CID
image bytes. It is separate from the editable body and must match the saved From
identity. Profiles updated after saving never replace this restored snapshot.
Drafts without signatures remain version 4; versions 1–4 remain readable. See
[signatures](signatures.md) for limits and MIME delivery.

`eflmail_draft_list` returns at most 32 draft ids per page, ordered by id within
one account, with an explicit continuation flag. It does not load payloads,
include local-only imports or enumerate server Drafts memberships. Ordering is
stable identity order, not a last-edited or recency order. An import's kind cannot
be changed by saving a draft under the same id.

All store operations must run on the owning worker. The API does no network I/O,
contains no UI calls and does not choose an account implicitly. The composer
captures text on the main loop, then uses the worker for all database I/O.
Normal editor close saves modified text before deletion; main-window close waits
for that save. Failures keep the editor and text, cancel the pending close and
allow retry. Saved records are retained; New does not delete the previous draft.
No discard/delete operation or periodic autosave is introduced. Abrupt process
termination may lose edits since the latest completed save. C4's background main
window/explicit Quit behavior remains a separate milestone; Quit must reuse this
save barrier.

Draft records are durable user data. Cache eviction, budget reduction and cache
clearing leave them intact. Committed content survives cancelled/locked updates.
Tests use disposable stores and `.invalid` fixture addresses only. They check
field and attachment round trips, update/restart recovery, account isolation,
bounded listing, import separation, malformed/future data retention,
cancelled/busy updates, thread ownership, UTF-8/size limits and survival after
cache clearing.


The `draft_work` controller exposes one asynchronous Save/Load/List request at a
time, bound to one explicit account. It snapshots submitted text, opens and closes
SQLite in the worker and returns borrowed results on the Ecore main loop. A
second request is refused while busy. Detaching the controller cancels pending
work and prevents callbacks into a destroyed UI; a commit already completed is
retained. Application shutdown must drain active workers. Directory ownership
and private permissions are checked before opening the existing account store.
List previews are decoded on the worker, one bounded payload at a time, and
truncate each displayed subject to 512 UTF-8 bytes. Rows remain bounded to 32.
An explicit IMAP profile key and secret-free metadata can bootstrap the same A5
account binding before any headers exist. A changed principal fails closed.
These paths are exercised through the composer as well as independent tests.

The native picker requires an unchanged/saved editor. It cannot apply a draft
while SMTP is pending or uncertain, including a list opened before that state or
a LOAD completing later. New and Send cannot reset an uncertain delivery result.
Local saving remains allowed; uncertain editors stay read-only and Send blocked.

Generic multiple-recipient Send validates the submission, commits a local
snapshot and only then starts the prepared SMTP object for that explicit click.
Changing text, closing, going offline, changing accounts, a failed save or losing
permission before completion cancels the unsent intent. Permission is checked
again before transport starts. Started/uncertain operations are not automatically
replayed or reset. No send intent is restored from disk. To/Cc/Bcc are validated
and deduplicated for generic SMTP; Bcc is envelope-only, absent from wire headers.
Schema 7 adds a durable attempt journal before any SMTP connection. Restore
retains accepted/uncertain/interrupted send locks across restart, and locked
drafts refuse changed saved bytes. An identical Save remains allowed. Normal
close cancels active SMTP and waits for the outcome write; a failed write or
forced exit leaves the attempt blocked. Only a durably rejected attempt permits
an explicit retry. See [submission persistence](smtp-submission.md) and
[composition semantics](composition.md). Gmail Send refreshes the original account's
protected grant; Check Sent views Gmail's provider-managed copy without APPEND.
Real-provider delivery remains a separately authorized acceptance step.

Validation is synthetic: temporary stores, loopback SMTP sink/listener and private
Xvfb. Captured composer and picker were inspected with the native EFL theme.
No physical desktop/manual/live-provider acceptance is implied.
