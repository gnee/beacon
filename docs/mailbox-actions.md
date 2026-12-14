# B2 mailbox actions — semantics and implementation

B1's remaining search work is deferred and is not a prerequisite. Implement
daily-use actions in small tested increments, starting with explicit read/unread
for one selected message. Automated validation uses loopback accounts only;
implementation approval does not authorize mutations of the user's real mailbox.

| Action | Required behavior |
| --- | --- |
| Read/unread | Add/remove only `\Seen` for one UID in the exact selected account/folder/UIDVALIDITY/session. Preserve all other flags. Opening a body remains `BODY.PEEK` and does not change read state automatically. |
| Gmail labels | Labels can coexist; a message may belong to several folders. Removing one label is not deletion. Bind cross-label identity with account-scoped X-GM-MSGID. |
| Gmail archive | Remove Inbox membership while retaining the message and other labels; do not implement archive by marking `\Deleted`. |
| Trash | A separate explicit action, targeting a discovered Trash special-use folder/label, never a translated-name guess. Generic IMAP needs verified provider capabilities and destination semantics. |
| Permanent deletion | Not exposed in this delivery. No EXPUNGE, CLOSE, `\Deleted`, automatic empty-Trash or permanent-delete command. Gmail deletion settings can otherwise make those operations irreversible. |
| Sent | Gmail SMTP already stores sent mail; do not append another server copy. Generic IMAP Sent-copy behavior remains B6 work with explicit provider handling. |
| Offline | No server action and no hidden offline mutation queue in the first increment. Cached read flags are stale until reconciliation. |
| Failure/reconnect | No optimistic success or automatic replay after ambiguous transport failure. Re-read authoritative flags after reconnect; a dropped acknowledgement may mean the server applied an action. |
| Unread counts | Never present a displayed-page count as an account total. Account-wide counts must deduplicate Gmail identities and state incomplete/stale coverage. |

Sources checked before implementation (public documentation only):

- [Gmail IMAP extensions](https://developers.google.com/workspace/gmail/imap/imap-extensions): label operations, message identity and special-use folders.
- [Gmail IMAP settings](https://developers.google.com/workspace/gmail/api/reference/rest/v1/ImapSettings): deletion/expunge settings can archive, trash or permanently delete.
- [Gmail client settings](https://support.google.com/mail/answer/78892?hl=en): SMTP Sent copies are automatic; avoid duplicate uploads.
- [IMAP specification](https://www.rfc-editor.org/rfc/rfc9051.html): UID-scoped flag changes and selection/read-only behavior.

First transport increment must preserve read-only normal browsing, validate a
temporary writable selection and UID identity, handle IDLE and reconcile via
the existing header-history pipeline. Do not mark B2 complete before its broader
label/archive/trash/count acceptance passes. B0 open checks stay recorded.

## First implemented slice

The compact Elementary Read/Unread action is enabled online after folder header
synchronization and body-loading work has settled. Message rows show an unread
marker. Success preserves the displayed page, selection and decoded body.
Temporary SELECT requires fresh matching UIDVALIDITY, explicit read/write access
and permanent Seen permission. UID FETCH checks the actual top-level UID/FLAGS
before and after a Seen-only STORE; EXAMINE must restore acknowledged read-only
access before confirmation. Nested/quoted UID/FLAGS tokens cannot confirm it.

An existing SQLite worker mirrors only server-confirmed Seen changes, using the
stored scope and canonical message identity across label memberships. It retains
Draft, other flags and protected bodies. Local-save failure is explicitly shown
and requires reconciliation. No network write is stored for later replay.

Validation is synthetic: 18 loopback protocol scenarios, four native UI server
scenarios, reopened disk flags and storage isolation/protection tests. A real
Enlightenment synthetic success capture was inspected. No real Gmail or generic
account mutation has been tested. Full B2 remains open for label/archive/trash,
unsolicited external flag reconciliation and correctly scoped unread totals.

## Archive and custom-label local mirror

The current Gmail transport and native controls support explicit Archive and
removal of the current custom label. Server checks precede mutation; confirmation
resolves the canonical provider id in the destination and restores the original
read-only selection. Reconnect verifies an uncertain outcome without repeating
the write. This is a partial B2 implementation; the separate Trash increment is
described below.

Local application of confirmed metadata is now one SQLite transaction. Scope and
provider checks, destination UIDVALIDITY observation/reset, source membership
removal, destination membership insertion, canonical Seen propagation and draft
retention commit together. Cancellation before commit, stale identity or a later
write/commit failure rolls back the entire operation, including the destination.
The public standalone mailbox-observe API keeps its own transaction contract.

The new labels-atomic fixture independently reproduced the prior destination
mutation on cancellation. It now covers ten cancellation/failure cases with
whole-database snapshot preservation, including cancellation after an epoch write,
injected later failure and a reader preventing COMMIT. It also checks other labels
and accounts, bodies/pins/durable local data, successful epoch changes, restart,
zero-budget eviction/cache clearing and idempotent reconciliation when the
original source membership has already vanished. It uses private SQLite hooks
and temporary stores; no server action or actual account is involved.

Targeted storage, protocol/UI/history regression and leak-enabled storage memory
checks pass. The pre-Trash full regression passed 63/63; the latest full suite
including Trash passes 66/66. The normal-close UI fixture
waits for acknowledged IDLE and completed requests; server resets are still hard
failures, with client output and final-command diagnostics retained. B2 remains
open for broader external-state reconciliation,
unread-count acceptance and separately authorized provider/manual checks. Passing
local Archive fixtures does not establish safety for an untested live provider.

## Explicit Gmail Trash

Design checked against primary provider documentation on 2026-12-14:
[Gmail IMAP extensions](https://developers.google.com/workspace/gmail/imap/imap-extensions)
documents special-use discovery, canonical ids and additive label STORE;
[Gmail labels](https://developers.google.com/workspace/gmail/api/guides/labels)
identifies TRASH as manually applicable. The selected IMAP implementation combines
these mechanisms: one UID-scoped `+X-GM-LABELS` for the system Trash label, then
read-only verification in the unique discovered `\\Trash` folder. This is a
design inference from the documented mechanisms; live behavior is unverified.
It does not replace the required Ecore IMAP implementation with the Gmail API.

Never guess a localized path, create a destination or use a delete flag/expunge
fallback. Missing/ambiguous/inconsistent Trash roles, unsupported generic IMAP,
Draft messages and source Trash/Drafts/Junk disable the action. Verify source
UID/UIDVALIDITY, canonical id and writable access before the one additive write.
Confirm the canonical id and Trash membership at a unique destination UID, then
restore the original read-only selection. Refusal leaves the local mirror alone;
uncertainty is reported and reconnect only verifies, never rewrites.

After confirmation, the local transaction retires stale cached memberships for
that account-local message, records the verified Trash UID and marks affected
mailboxes incomplete for resynchronization. This does not claim that custom
labels were removed on the provider; a new authoritative scan owns those views.
Bodies, pins and durable local drafts/imports survive. No permanent-delete,
empty-Trash or restore-from-Trash UI is introduced. Gmail's own retention still
applies; the action tooltip must explain that this is different from Archive.
The native **More → Move to Trash** button uses the existing Ecore/SQLite worker
and has no optimistic removal or offline queue. Tests check disabled offline and
Draft controls even on a direct callback. The protocol matrix has 27 cases,
including changed/missing destination or lost Gmail capability on reconnect;
storage has 13 rollback/refusal cases plus restart/protection/idempotence checks.
Three native workflows cover success, refusal and dropped-ack reconciliation,
and reopen the database to verify the Trash UID. These local checks and the full
66-test regression pass (exit 0). Strict ASan/UBSan storage checks pass with leak
detection; transport/native checks pass with EFL leak checks disabled as recorded
in PROGRESS.md. No live or physical-desktop acceptance implied. Optional Xvfb
image capture remains unresolved; its XGetImage failure is separate from the
passing native geometry/control assertions.

## External flags and unread coverage

Unsolicited FETCH/FLAGS can arrive without EXISTS or EXPUNGE. A valid UID and
top-level FLAGS may update the local Seen mirror for the selected session only;
this never sends STORE. Sequence-only events cannot safely identify an old UID,
so coalesce them into a read-only header resynchronization. Header-scan/action
boundaries defer ambiguous observations rather than apply them to another
mailbox. Ordinary UID-scoped updates preserve loaded bodies and selection.
The native queue holds at most 50 pending UID updates, coalesces the latest value
per UID and runs one local observation at a time. Overflow, declined observations
or an unknown UID requires reconciliation. Local writes check mailbox generation
and scan revision transactionally; a delayed event cannot overwrite a newer scan.
Quoted/nested flag values and duplicate UID attributes never update Seen directly.
See [RFC9051 FETCH responses](https://www.rfc-editor.org/rfc/rfc9051.html#section-7.5.2)
for the unsolicited notification and identity distinction.

The counter describes cached headers in this account across all stored folders
(including Trash/Junk), deduplicated by account-local canonical message identity.
Only memberships in current mailbox epochs count; detached protected payloads and
local-only drafts/imports are outside this server-mail count. Conflicting copies
are uncertain, not confirmed unread. It is not a server-wide
Inbox total. Show stored-folder/incomplete-scan coverage and offline/updating/
stale states; one completed folder does not prove complete account coverage.
No implicit provider-folder scan, body download or server mutation is introduced
to obtain a cosmetically complete number. New tests cover old/unloaded rows,
cross-label/account isolation, restart and interrupted scans: 10 protocol cases,
160-row count fixtures and five native readiness-controlled workflows. Source
generation/revision changes, offline/stale callbacks and queue overflow are
explicitly tested. Final full regression passes **69/69**, exit 0. Strict
ASan/UBSan storage checks pass with leaks enabled; transport/native checks pass
with the documented EFL leak exclusion. Provider/manual checks remain separate.
