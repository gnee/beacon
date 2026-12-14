# Complete-history browsing — A4

Selecting a valid IMAP folder synchronizes its headers from newest to oldest in
50-message sequence windows. Only one window is requested at a time; the next
waits for its SQLite commit. The user can browse while older headers arrive.
Bodies use BODY.PEEK only after selection and keep the existing eight-body
memory cache; persistent body retention/offline policy remains A5.

The list contains at most 50 items, ordered by descending UID (server arrival
order, not the Date header). **Older** and **Newer** use adjacent UID keyset
queries; **Newest** returns to the first page. **Reload** restarts reconciliation
of the selected folder. The synchronization line distinguishes incomplete and
complete header coverage. If Older reaches headers not yet synchronized, the
current page remains visible until the next page is available. Folder switches
cancel pending storage work and discard previous page/body requests.

## Identity, storage and interruption

Google uses its verified A3 account ID. Generic IMAP configurations are mapped
using a SHA-256 digest of their canonical configuration-file path, with no raw
path or password in SQLite. Different files stay separate even if their login
and server match. Reopening the same file preserves the local account ID;
changing its IMAP principal at that path is rejected. Use a separate config file
for another account. Moving a file creates a separate profile; automatic profile
migration is not implemented. Labels are not identifiers.

The worker opens the private account database described in
[phase2-storage.md](phase2-storage.md). GUI/socket callbacks perform no database
I/O. There is one worker request plus at most one waiting 50-header network
batch; reads cannot drop a header batch already in flight. One visible page,
one bounded wire batch and the worker's bounded input/result replace a mailbox
array. SQLite's page cache remains capped at 2 MiB per handle.

UIDVALIDITY/generation isolate reused UIDs. An independent scan revision rejects
page/batch requests from an older reconciliation of the same generation. Each
committed window marks its memberships and advances the checkpoint atomically.
Only rows confirmed in the current scan are presented as fresh. Previous records
remain on disk during an interrupted scan; completing the scan prunes obsolete
memberships, retaining canonical records for A5's retention policy. The UI starts
a fresh reconciliation after reconnect/reselection; it does not resume a stale
sequence offset or claim that cached headers are an offline mailbox.

EXPUNGE invalidates the wire traversal. Its remaining replies are discarded,
the mailbox is reselected, and paging returns to the newest confirmed view.
UIDVALIDITY changes also discard previous body requests/cache. An EXISTS increase
during traversal does not shift existing sequence numbers: finish that snapshot,
then reconcile the newly reported messages. The page UI resets when the new
selected-session revision arrives; viewport preservation across changes is not
implemented. Missing, duplicate, out-of-range or misordered header replies cannot
mark a scan complete. A server missing UIDVALIDITY explicitly shows history
unavailable; legacy latest-50 reads remain for compatibility, without persistence.
Storage errors stop synchronization and show an error; Reload retries while the
connection is usable. Malformed/authentication-rejected sessions require a fresh
connection after fixing the reported problem.

For authenticated Google accounts, X-GM-EXT-1 enables requested X-GM-MSGID values.
Their unsigned 64-bit decimal text remains intact through storage and can link
label memberships within that account. Advertising the extension never changes
a generic account's identity or turns it into a verified Google account. See
[Google's IMAP extension specification](https://developers.google.com/workspace/gmail/imap/imap-extensions)
(reviewed 2026-12-12). There is no cross-account deduplication.

## Local acceptance

- `store`: 10,000 sparse-UID rows, forward/reverse keyset boundaries, restart,
  stale scan/UIDVALIDITY rejection, interrupted transactions, reconciliation,
  distinct stable IMAP profiles, simultaneous first opens and schema-1/2/3
  upgrades/rollback.
- `history`: loopback IMAP + worker + real temporary SQLite. Static 10,000-row
  history, 9,999 survivors after EXPUNGE, 10,001 rows after an arrival, incomplete
  and duplicate metadata rejected, unsigned Gmail identifiers and generic
  extension compatibility. Bodies are fetched on demand with session scoping.
- `history-ui`: production callbacks visit every UID once, keep <=50 list items,
  navigate backward/forward/newest, read an older wire batch's body, switch to an
  archive, handle UIDVALIDITY reuse, switch during worker/fetch activity, and
  close during storage work. Endpoints and credentials are synthetic.

The direct desktop run passed and its raised-window capture was inspected at
`/tmp/eflmail-a4-ui/history-inbox.png`: folder/list/reader layout and paging controls
render correctly on the installed Enlightenment theme. In that run, Linux peak
RSS was 50,872 KiB at the first page and 57,140 KiB after visiting 10,000 messages
(6,268 KiB growth). The ordinary fixture rejects growth above 32 MiB; sanitizer
allocator quarantine is excluded from that comparison. These measurements cover
this synthetic scenario, not an agreed global Thunderbird replacement budget.
No live provider, real mail or real email delivery was used. A3's account-popup
visual validation remains separate and unverified by this mail-view capture.

## Live A8 findings and synthetic regressions

After user-assisted Gmail login, the saved-account reconnect after restart
succeeded. A separate folder-navigation screenshot exposed a namespace-parent
selection failure. The flat online folder list now excludes exact LIST flags
Noselect and NonExistent, case-insensitively; selectable children and lookalike
flag names remain. The regression fixture failed with 7 instead of 5 folders
before the correction and passes afterwards. The actual provider LIST flags were
not captured; the subsequent user retry with the rebuilt application passed
folder navigation, oldest/newest browsing and complete header synchronization.

Single-line decoded header metadata now normalizes C0/DEL controls to spaces.
Legal header tabs previously reached the strict store unchanged and could abort
a history batch. The 10,000-header loopback fixture now supplies tabbed Subject
and Date fields in every row. Body newlines/tabs and strict storage validation
are unchanged. This corrects a reproduced synthetic defect; the live Invalid
storage input screenshot alone does not establish which exact field failed,
but the subsequent rebuilt-application retry completed synchronization without
that error. No live mailbox data
was copied into fixtures or documentation.
