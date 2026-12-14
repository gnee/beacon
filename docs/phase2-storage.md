# Persistent storage contract — A2

A3 uses this worker-only module for Google account setup; A4 connects header
synchronization and keyset page reads to the mail UI. See [history.md](history.md)
for the wire/UI contract. A5 adds transactional raw bodies and protected retention; see [offline.md](offline.md).

## Identity and ownership

A caller supplies an explicit database path inside a private directory. The
module never reads a Thunderbird profile, scans accounts or chooses a real user
data path. Each SQLite handle belongs to the thread that opened it. It is a
synchronous API for a storage worker, not a blocking API to call from an Ecore
socket/UI callback. Wrong-thread use is rejected.

Account IDs are 128 random bits encoded as 32 lowercase hex characters, unrelated
to labels/login names. Creating two accounts with identical endpoints/login
still creates distinct identities. Renaming a label keeps its ID. Changing an
authentication principal is not an implicit metadata edit or merge.

The account structure has no password, refresh/access token or configuration-file
path fields. A3 uses the account ID to address secrets in Secret Service.
Schema 3 adds an immutable unique Google subject binding, independent of protected
credentials. An email reassigned to another Google subject cannot claim cached
mail, including after credentials are revoked or missing. Creating metadata and
its subject binding is transactional. Generic IMAP accounts keep separate IDs.
Database files must be owned by the caller, regular and inaccessible to other
users; new files are 0600. Symlinks are rejected. The database is not encrypted;
protect the enclosing directory and backups as private mail metadata.

## Transaction and resource boundaries

Use foreign keys, explicit schema/application versions, rollback journals and
FULL synchronization. Initialization validates a consistent read snapshot, then
rechecks versions under the SQLite writer lock and applies all required upgrades
in one transaction. Concurrent first openers cannot act on a stale empty schema; future or
foreign schemas fail before changing database settings. A bounded busy timeout
returns an actionable busy error rather than waiting on the UI. The SQLite page
cache is bounded separately from the account/message result pages; this is not
an agreed offline retention budget.

Header synchronization will write a bounded batch and its checkpoint atomically.
Mailbox UIDVALIDITY changes increment an epoch, invalidate remote memberships
and reset checkpoint coverage together. Local message records remain detached
for later offline-retention reconciliation; a reused UID must never resolve to
old content. Check epochs for writes and page reads. INBOX spelling is
case-insensitive; preserve every other mailbox wire name exactly.

Messages and remote memberships are separate. A verified Gmail X-GM-MSGID can
link label memberships within one account; its unsigned 64-bit decimal text
must not pass through a signed SQLite integer. No RFC Message-ID deduplication
and no cross-account merging. Flags belong to memberships until provider-aware
unread reconciliation is implemented in C1.

Page APIs use stable ID/UID cursors with hard result limits, not whole-mailbox
arrays. Cancellation observed before COMMIT rolls back a batch, while cancellation after
a successful commit cannot undo it. An interrupted writer must leave either
committed rows plus their checkpoint, or neither. No server mutation occurs.

## Schema 2 API

Schema 1 contained only account metadata; schema 2 upgrades it transactionally
with mailboxes, canonical message headers and remote memberships. A checked-in
schema-1 SQL fixture exercises upgrade/preservation and a deliberately conflicting
table exercises rollback of a partly executed migration. Unknown newer versions
are rejected without rewriting the file.

`mailbox_observe` requires a nonzero server UIDVALIDITY, returns an opaque mailbox
ID, epoch and checkpoint, and resets memberships/coverage together on a change.
`batch_begin/put/commit` admits at most 100 header puts; any rejected put aborts
the entire batch. Cancellation is an independent atomic flag checked before puts
and before entering COMMIT. Once COMMIT starts, its actual result wins over late
cancellation. Closing an unfinished handle rolls back. Last UID, opaque cursor
and an explicit complete/partial coverage flag commit with the rows, never by
separate progress writes.

Message pages use descending UID keyset cursors, maximum 100 rows, within a
consistent read snapshot. Account pages are limited to 32. Cross-account IDs and
stale epochs are rejected; clients must clear returned owned strings before reuse.
No database-size-dependent list allocation or whole-mailbox widget loading is
required. Scope changes invalidate page results at the UI boundary in A4.


## Session boundary

The Ecore IMAP session reports mailbox name/UIDVALIDITY before header callbacks,
including empty mailboxes. Missing UIDVALIDITY is explicitly zero, not a guessed
persistent identity. Malformed, zero, oversized or conflicting response codes
fail selection. A subsequent EXAMINE resets this session identity before reading
its new response. Storage itself refuses unknown UIDVALIDITY and old epochs.

The session callback performs no SQLite I/O. A4 copies a bounded header window
into the cancellable history worker and waits for commit before continuing.
Selected-session serials scope on-demand body requests to their mailbox.

## Schema 4 scan and profile APIs

Schema 4 adds scan revisions to mailboxes/memberships and opaque configuration
profile mappings for generic IMAP. `history_start` advances the scan revision and
resets its coverage/high UID; `history_batch` checks that revision before any puts.
Final commit reconciles obsolete memberships atomically with complete coverage.
`history_page` filters current confirmed rows, rejects old revisions and supports
adjacent newer/older UID keysets in descending display order. Old unconfirmed
records remain on disk until reconciliation; retention of detached canonical
records is an A5 decision. Checkpoints never authorize resuming an old sequence
number against a changed server snapshot.

The A4 worker retains Google identity bindings and refuses changed generic IMAP
principals at an existing profile key. Tests cover actual v3->v4 upgrade preserving
Google bindings/headers and rollback after a deliberately conflicting second ALTER,
in addition to existing v1/v2/future-schema protections.

## Schema 5 body storage

Raw complete bodies, budget settings, offline policies, independent pin references
and download failures are account-scoped. Manual/ALL pins survive ordinary cache
clear and eviction, including when a remote membership is retired. Latest-N pins
track the configured moving UID window. Header commits refresh policy protection
atomically; body commits/eviction/retry preserve transaction cancellation rules.

The default 1,000,000,000-byte budget applies only to unprotected raw payload.
Policy/manual protection is a separate accounting category and can exceed it.
Cached bodies remain keyed by canonical local message ID, never by an unscoped
UID or configuration filename. Read lookup validates mailbox generation first.
Clearing cache touches no header, policy, protected payload or network endpoint.
SQLite's shared file may retain free pages for reuse; payload budgets are not a
physical database-file cap. Disk-full injection tests never fill the real disk.

## Schema 6 durable local data and mandatory draft retention

`local_payloads(account_id,id,kind,raw)` is a separate, account-isolated durable
store: kind 0 unsent local draft, kind 1 local-only import. Its typed bounded
worker API atomically replaces bytes without allowing a kind change. LRU, cache
clear and offline-policy code never delete or reclassify these records. The future
B3/D1 producers must use this store; their editing/autosave/import workflows are
not supplied by this storage increment.

`draft_bodies` records mandatory retention of cached IMAP Draft copies by
canonical message ID. The `body_protection` view combines it with optional pins
for all eviction/quota/clear/read-availability paths. Cached drafts retain that
protection across unpin/policy changes and remote retirement; they are not made
evictable just because a later header lacks the Draft flag. Schema 6 upgrades
existing cached flags transactionally and preserves accounts/headers/budgets/pins.
A conflicting final view causes complete migration rollback.

Account payload accounting is disjoint: evictable bodies, offline-protected bodies
(excluding drafts), draft bodies plus local draft payloads, and local-only imports.
UI counts byte payloads; SQLite overhead/free pages are additional disk usage.
The 1,000,000,000-byte default is configurable and applies only to the first group.

Schema 7 adds the durable per-account/draft submission journal. Each attempt has
a random identity, snapshot digest and pending/rejected/accepted/uncertain state.
A writer transaction checks the exact saved snapshot before claiming it; active,
accepted or uncertain attempts prevent a second claim and changed draft writes.
Only durable rejection permits an explicit retry. Cache budgets/clear do not
remove these records. The schema-6 migration preserves drafts and rolls back
completely on conflict. See [submission persistence](smtp-submission.md).


## Schema 8 account restoration

`account_preferences` stores an optional absolute generic profile reference and
a default-off startup reconnect flag. `startup_selection` stores one selected
account. Selection and its setting commit atomically; profile references must
match the existing IMAP profile hash and provider. Migration preserves all earlier
mail/draft/submission data and rolls back on conflict. Listing uses metadata
only; credentials are loaded separately on explicit/opt-in connection. See
[saved accounts](accounts.md) for identity guards and restart behavior.
