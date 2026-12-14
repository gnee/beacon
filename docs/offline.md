# Offline storage and body cache — A5

The default is **on demand**, with **1 Go / 1 GB = 1,000,000,000 bytes per
account** for evictable message bodies. This is **not a total storage limit**.
Protected offline content is counted separately and may exceed 1 GB. Headers,
metadata, database indexes and reusable database pages also occupy disk space.
The interface distinguishes evictable cache, protected offline copies, unsent
or retained drafts and local-only imports. These categories are disjoint: a
cached Draft body with an offline pin is charged only to drafts, never twice.
Draft/import payloads do not reduce the evictable allowance.

Open **Offline…** to change the cache budget (decimal MB) or retention:

- **On demand** caches complete bodies as you read them; unprotected copies use LRU
  eviction when the budget is exceeded. A zero budget disables unprotected caching.
- **Keep latest N messages** protects the highest N UIDs in a folder, independently
  of unreliable message Date headers. Protection follows that moving window.
- **Keep all messages** protects every known member of that folder, without an
  age-based eviction. A folder may inherit its account default or override it.
- **Keep selected offline** adds a manual pin; releasing it does not remove any
  protection still supplied by folder/account retention. Changes to retention
  explicitly release the policy protection being replaced; manual pins remain.

Account defaults apply to discovered folders without overrides. A configured
account download pass visits folders sequentially, applies the effective policy,
then returns to the original folder. Selecting another folder pauses the pass.
**Download configured folders** starts another pass; existing complete bodies are
reused. The account-level pending/unavailable counts cover known folder members,
with Gmail canonical bodies counted once. Unvisited/unknown server folders are
not reported as fully available offline.

**Pause downloads** starts no new body fetches; an already running body may finish.
**Resume / retry** clears recorded download failures for the current folder and
continues missing bodies. On restart, persistent retention and complete bodies
are reused: the resume checkpoint is each committed message. An interrupted
message is re-fetched, rather than saving unsafe partial bytes. Never infer full
offline availability merely because the pending count is zero: blocked/unavailable
bodies and incomplete header coverage are shown separately.

## Offline reading

**Work offline** disconnects the session and opens cached folders/headers/bodies.
For a generic IMAP configuration, explicit offline startup is also supported:

```sh
build/eflmail --offline /path/to/private/account.conf
```

The account welcome offers **Open configuration offline** and **Open cached
Google account (offline)**. The latter uses the entered email to look up local
metadata, without browser authorization, keyring access or token refresh. Offline
startup makes no IMAP connection. Google reconnect uses the existing protected
OAuth flow; generic reconnect reloads the supplied configuration. Composition
cannot send while the application is offline.

Cached header pages may be from an incomplete synchronization and are labelled
accordingly. Missing bodies explicitly say they are not downloaded/unavailable
offline. List badges distinguish cached/protected/pending/unavailable/online-only
content. Requests remain scoped to account, mailbox and UIDVALIDITY generation;
reused UIDs never resolve to the previous message's body. Retired protected
canonical records remain stored rather than being silently evicted; they are
not presented as a fresh message under a reused UID.

## Clearing and disk-space behavior

**Clear unprotected cache** deletes only recoverable body copies without any
manual, policy or mandatory Draft protection. Durable local drafts/imports live
in a separate table that cache operations never touch. It preserves all those
data, headers, policies and every
message on the server. It issues no server mutation, including STORE, EXPUNGE,
DELETE, MOVE or APPEND. Other accounts' copies are unaffected. A body being read
online can be cached again after the clear operation finishes.

Budgets count raw body payload bytes; they are not a physical limit on the shared
SQLite file. Deleted database pages can remain allocated for reuse. Protected
content has no automatic eviction limit. When SQLite reports full storage, the
body transaction rolls back, existing protected content stays intact, and new
downloads stop with an error until the user frees space/retries. Increasing the
evictable budget cannot create physical disk space. No message is silently
reported downloaded when its body could not commit.

## Durable drafts and local-only imports

Schema 6 separates `local_payloads` from recoverable `bodies`. Its worker-only
`eflmail_store_local_put/get` API requires an explicit immutable kind, stable
32-hex ID and account. Draft payloads may be empty; imported-message payloads
must not be empty. Each payload is bounded to 64 MiB with atomic replacement,
private database permissions, cancellation and full-disk rollback. There is no
cache-based deletion API for these records. Future B3/D1 producers must use this
API, never `body_put` or optional pins for irreplaceable user data.

Cached server messages carrying the exact, case-insensitive IMAP `\Draft` flag
are also retained independently of pins. Flags are propagated through the history
worker; already cached bodies become protected during a header commit. There is
no eager download of every uncached server draft. Once recorded, Draft retention
survives unpin, policy changes, mailbox retirement and missing/removed server
flags; missing flags do not prove a draft was sent or safely discarded. Explicit
send/discard lifecycle handling belongs to B3. The displayed draft usage includes
these retained copies and local unsent drafts. Other server data is not reclassified
from a localized folder name or a lookalike flag such as `\Drafted`.

Draft autosave/editing and the local-import workflow are **not implemented yet**.
The counters measure persisted data, not unsaved composer RAM. Only fixtures
create local draft/import payloads at this stage; normal accounts are never
populated with synthetic records. No actual user mail or source profile is read.

## Boundaries and verification

Bodies are private raw RFC822 BLOBs stored transactionally in the same 0600 local
database as account-isolated headers. No credentials enter that database. A
worker handles cache I/O and decoding; the main loop holds bounded requests, one
pending raw write and the existing 50-row page. Exact RFC822.SIZE is checked when
provided before marking raw bytes complete. Tagged failure returns no partial
bytes. Body read/failed-download reporting is separate from header progress.

A6 uses a 4 MiB automatic retrieval bound, with an explicit larger-message action up to 64 MiB; see [MIME reading](mime.md). An oversized or
refused body is explicitly unavailable, not a successful offline download. Raw
bytes already cached can be re-decoded by subsequent MIME support. There is no
claim that unsupported MIME/attachments are already rendered by A5.

Local tests use actual temporary SQLite files and synthetic loopback peers:
`cache` checks LRU, pins, account isolation, quota, cancellation, restart/resume,
retry, UID reuse, v4 migration rollback and deterministic SQLITE_FULL via a private
SQLite page limit (the filesystem is not actually filled). `offline` checks the
worker and queued raw writes. `offline-ui` checks interruption/restart, latest-N
and manual protection, separate counters, clear-cache command monitoring, account
folder passes, GUI/CLI offline reading and cached Google access with an absent
D-Bus service and no network connection. Desktop captures and final regression/
sanitizer results are recorded in PROGRESS.md. No real account or mail delivery
is part of these tests.

Expanded A5 acceptance: `storage-classes` uses real temporary SQLite to verify
all four categories, zero-budget writes, eviction/clear retention, account
isolation, typed replacement, restart, cancellation/interruption, injected FULL
and v5 upgrade/rollback. `connection`/`history` exercise exact Draft flag parsing
and persistence. `offline` verifies worker handoff of the new counters;
`offline-ui` seeds synthetic durable payloads, resumes, clears cache, checks their
retention after restart and captures separate counters plus scrollable controls.
These are local fixture checks, not provider/import/draft-editor acceptance.
