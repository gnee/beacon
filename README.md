# Beacon

A C/Elementary mail and calendar client: independent accounts, Google OAuth or
generic IMAP, complete paged history, persistent/offline bodies, MIME attachments
and optional protected HTML reading in the main pane on X11, with Elementary
controls and an isolated WebKit surface. Plain-text SMTP, local
ICS editing and read-only HTTP(S) calendar feeds remain available.

EFL/Elementary is the first choice for every visible control; only the protected
HTML surface may embed WebKitGTK. The client targets substantially lower CPU, RAM
and disk use than Thunderbird on comparable workloads and full integration with
the actual Enlightenment desktop: native notifications, a persistent tray icon
and single-instance relaunch. D2a records comparative measurements and budgets.

The first daily-use delivery follows the approved order in [PLAN.md](PLAN.md).
Its [workflow acceptance checklist](docs/daily-use-acceptance.md) distinguishes
delivered foundations from remaining sending, account and desktop work.

The application is named **Beacon**. Its executable, data directory
(`$XDG_DATA_HOME/beacon`), D-Bus/SNI names, keyring schema, environment variables
and desktop entry all use the Beacon identity; no legacy runtime identifier is
kept. The C library API retains its existing `eflmail_*` symbol names.

## Build and run

Dependencies: C compiler, Meson >=1.4, Ninja, EFL/Elementary >=1.22 (tested on 1.29),
libcurl >=7.85, SQLite >=3.37, libsecret >=0.20, GIO, json-c >=0.15 and
libxml2 >=2.10 (safe, network-free HTML-to-text quoting).
IMAP TLS additionally requires OpenSSL development headers/libraries >=1.1.1.
Tests additionally require Python 3, the OpenSSL command-line tool, X11 development headers, `xvfb-run`,
`dbus-run-session` and `gnome-keyring-daemon`. Keyring tests use an isolated
service; no outside account is required. Optional HTML reading needs both
`webkit2gtk-4.1` and `webkit2gtk-web-extension-4.1` >=2.42; its native input tests
also use XTest development headers. Missing HTML dependencies preserve the
plain-text/attachment reader with an explicit unavailable-renderer state.
Native embedding currently requires Ecore_X, Linux pidfd support and libc
`posix_spawn_file_actions_addclosefrom_np`; Wayland embedding is unverified.

```sh
meson setup build                # only for a new build directory
meson compile -C build
meson test -C build --print-errorlogs
build/beacon                    # restore saved accounts; welcome if none
build/beacon --demo             # explicit synthetic/offline demo
build/beacon --offline /path/to/private/account.conf # cached messages only
```

Normal startup restores up to eight accounts into expandable folder trees and
reconnects enabled accounts independently; see [saved accounts](docs/accounts.md).
“Ajouter un compte” asks for an email address and password, detects server
settings and saves a private profile. Advanced server settings remain available;
see [automatic account setup](docs/account-setup.md). Google uses browser sign-in
and requires your own registered
Desktop app client and an unlocked Secret Service keyring; see
[Google setup](docs/google-oauth.md). Plain-text Gmail OAuth sending is integrated
with durable attempt guards and explicit Sent viewing. Sample folders/messages
appear only with `--demo` or inside tests. Opening a configuration clears demo
content before parsing/connecting, including errors and empty accounts.

To use a configured account directly, pass its private configuration file:

```sh
build/beacon /path/to/private/account.conf
```

Configuration example (reserved, nonfunctional domains):

```ini
name = Example
imap_host = imap.example.invalid
imap_port = 993
imap_tls = true
smtp_host = smtp.example.invalid
smtp_port = 465
smtp_tls = true
username = user@example.invalid
```

Supply the password through `BEACON_PASSWORD` in the launching environment,
using a private prompt or secret manager. A `password` key is also supported;
keep any such file outside Git and readable only by its owner. Configuration
uses `#` comments and trims values. The wizard's managed `password_base64` field
preserves literal `#` and leading/trailing whitespace; encoding does not encrypt
the password. Both protocols use the same credentials.
The Account popup shows connection details without the password. Editing the
configuration requires restarting the application.

## Using the application

- Select a folder to synchronize its full header history in batches of 50.
  Older/Newer/Newest browse one persistent page at a time; Reload reconciles the
  folder again. Bodies are fetched on selection with BODY.PEEK, without marking
  mail read. Folder changes cancel the previous history operation. See
  [history browsing](docs/history.md) for identity and interruption behavior.
- **Offline…** configures on-demand/latest-N/all retention, manual pins and a
  default 1 GB evictable cache per account. Protected offline space is counted
  separately and can exceed 1 GB: this is not a total limit. Clearing cache never
  removes protected content, durable drafts/local-only imports or server messages.
  Storage distinguishes all four categories. Periodic draft autosave and import
  UI remain later milestones. Work offline/Reconnect and
  explicit cached-account startup are described in [offline storage](docs/offline.md).
- Compose opens a plain-text editor with one From identity and multiple To/Cc/Bcc
  recipients (comma-separated addresses or named mailboxes). The login may need
  changing to your sender address. Generic Send reports SMTP acceptance or
  rejection; Bcc is never included in transmitted headers. Acceptance does not prove
  delivery. A disconnect after DATA reports uncertainty and disables resending
  for that saved draft, including after restart. Each attempt is recorded before
  connecting; accepted, uncertain and interrupted attempts cannot be resent.
  Only a recorded rejection permits an explicit retry. Closing the editor cancels
  its pending connection and records the outcome; it cannot retract a message
  already accepted by the server. **Save draft**, **Restore…** and **New draft**
  use the displayed account's durable local storage, including offline/Google
  drafting. **Attach file…** adds up to 10 regular files within an 8 MiB per-file
  and 10 MiB total limit; entries are listed and removable, round-trip in drafts
  and are sent as multipart/mixed. Close saves modified text first; failed saves
  keep the editor open.
  Main-account changes keep an existing editor bound to its original account.
  Restoring never sends. Reply uses Reply-To when present; Reply all excludes
  your explicit identity. Forward copies text into a new conversation, with a
  visible warning that formatting, images and attachments are not copied yet.
  See [draft storage](docs/drafts.md) and [composition](docs/composition.md).
  Gmail Send refreshes the original account's protected authorization per explicit
  click. **Check Sent** opens the discovered Sent folder for the same account;
  Gmail stores that copy, so the app does not upload another. Local validation
  uses fixtures; real-provider delivery acceptance remains separate.
- **Signature settings…** configures a signature for the draft account and From
  identity. Import HTML with local images, or explicitly opt in to one-time HTTPS
  image acquisition. Signatures survive draft restore and send as embedded CID
  assets alongside formatted text and attachments. See [signatures](docs/signatures.md).
- **Contacts** opens the local contact manager. Choose an account-specific or
  shared book; the composer uses the original account's book. Type two characters
  in To/Cc/Bcc, select a suggestion and choose **Use contact** or Enter.
  Existing contact data is never imported automatically. See [contacts](docs/contacts.md).
- Calendar opens the local ICS list/editor. New event, Save event and Delete
  event save atomically. Use `YYYYMMDD` for all-day events (end is exclusive),
  `YYYYMMDDTHHMMSSZ` for UTC or `YYYYMMDDTHHMMSS` for floating local time. Start
  and end must share a format, and edited events must end after their start.
  Selecting an event fills the editor. Load local calendar reloads the file.
- The default file is `$XDG_DATA_HOME/beacon/calendar.ics`, or
  `$HOME/.local/share/beacon/calendar.ics`. `BEACON_CALENDAR_FILE` overrides it.
  File errors are displayed; failed loads cannot overwrite the original file.
- Enter an HTTP(S) ICS URL and use Refresh feed to view it read-only. Refresh
  is manual; the URL/feed is not persisted. Failed refreshes keep the previous
  calendar visible. Load local calendar returns to local editing. There is no
  remote write, CalDAV editing or automatic import into the local file.

## Limits and connection policy

Up to eight independent accounts, each watching its selected mailbox, are supported.
Implicit TLS verifies both
certificate chain and hostname. Google OAuth is implemented in phase A3.
STARTTLS, complete search, folder editing and provider/manual archive/trash acceptance remain
pending. Explicit Read/Unread and local sender/subject search are available. A4–A7 add paged history, persistent/offline retention, nested MIME,
attachments and protected HTML. SMTP uses advertised AUTH PLAIN when a password
is configured. Gmail uses verified-TLS XOAUTH2 with a freshly renewed token for
the original draft account. Both paths use durable submission/restart guards.
Gmail Sent copies are provider-managed and viewed through special-use discovery.
See [SMTP submission](docs/smtp-submission.md).
Plain TCP settings exist for loopback fixtures, not real credentials.

The reader supports nested multipart mixed/alternative/related, plain text/HTML,
binary/CID attachments, RFC2047 headers, RFC2231 filenames, base64/quoted-printable
and iconv text charsets. See [MIME reading](docs/mime.md) and the
[protected HTML reader](docs/html-reader.md). Unsupported types
and encodings show explicit fallbacks. Limits are 1,024 folders, 50 headers per
wire batch/visible page, 4 MiB automatic raw retrieval (explicitly up to 64 MiB) and eight decoded text cache entries. Selecting
a mailbox or reconnecting clears that body cache. IMAP responses with multiple
literals are unsupported. Body decoding runs in a worker.

IDLE renews every 25 minutes. Without IDLE, NOOP checks the selected mailbox
every 30 seconds; other mailboxes are not watched. Established sessions retry
transient failures after 1, 2, 4, 8 and 16 seconds, stopping after five consecutive
failed attempts. Authentication/protocol rejections and initial connection
failures require intervention/restart. SMTP never retries automatically.

ICS is bounded to 1 MiB and 512 events. UTC, floating times and all-day dates,
text escaping and folded lines are supported. Recurrence, named timezones,
alarms, attendees and unrecognized properties/components make a local calendar
read-only, protecting unsupported information from lossy rewriting. Remote
models are always read-only. Feeds use a cancellable worker, a 15-second timeout,
verified HTTPS, no embedded URL credentials and at most three HTTPS redirects.
HTTP provides no transport confidentiality; use HTTPS for private feeds.

## Verification

The compact Read/Unread action explicitly changes the selected message's server
read flag while online, after folder synchronization. It verifies the result
and saves it locally; merely opening a message does not mark it read. Offline
writes and automatic retries of uncertain outcomes are disabled. Under **More**,
Gmail provides Archive, Remove this label and **Move to Trash**, with canonical
identity/destination verification and local data retained. Trash requires a unique
server-advertised destination; Gmail's normal 30-day Trash retention applies.
No permanent deletion or empty-Trash action is exposed. Source Trash/Drafts/Junk
and draft messages are refused. External Seen notifications now update cached
headers across Gmail labels without a manual refresh or server write. UID-less,
ambiguous or unknown-message updates trigger a read-only header resynchronization.
Loaded bodies and selection stay intact for ordinary UID updates. Counts describe
all stored folders (including Trash/Junk), deduplicate label copies and show
incomplete scans, unconfirmed headers and offline/updating/stale states. They
are partial cached counts, not a live complete server inventory. Provider/manual
acceptance remains B2 work. See
[mailbox actions](docs/mailbox-actions.md) for precise behavior and test limits.

`Search…` searches sender/subject across all locally stored headers in the current
folder. It shows local/offline coverage and 50-result pages. This first B1 slice
returns read-only results; bodies and server-only mail are not searched yet.

The Meson suite uses disposable loopback IMAP/SMTP/HTTP(S) servers, temporary
certificates, synthetic credentials and temporary calendar files. The SMTP
fixture is a sink: it never relays or delivers mail. Tests include a single
configured account reading through IMAP and submitting through the composition
UI, plus protocol rejection, timeout, TLS, IDLE/reconnect and ICS cases.

Desktop captures and interaction checks are recorded in [PROGRESS.md](PROGRESS.md).
Xvfb exercises callbacks and window closure, but its layout differs on this
machine; it is not used as visual proof. User-assisted A8 reading acceptance
passed on one selected Gmail account: OAuth/restart, history, MIME/HTML,
attachment save, offline restart, reconnect and automatic new-message arrival.
This does not validate every provider/message type or exact IDLE latency. The
separate [manual account checklist](docs/manual-acceptance.md) distinguishes those
live results from synthetic tests and unperformed extended checks. No real mail
was sent and no server mutation was requested.


Phase 2 design and dependency/setup blockers are recorded in
[phase2-design.md](docs/phase2-design.md). The roadmap in PLAN.md distinguishes
implemented MVP behavior from the planned Thunderbird replacement features.


The account-isolated SQLite foundation is documented in
[phase2-storage.md](docs/phase2-storage.md). It stores nonsecret account metadata,
mailbox epochs, headers and transactional checkpoints through a bounded,
worker-only API. Google accounts can explicitly reconnect using saved protected
authorization. A4 persists and pages header history; A5 adds raw body caching,
protected offline retention and cached startup without a network connection.
Missing/blocked bodies and incomplete header snapshots remain explicit.
Storage tests use actual temporary databases with synthetic records, including
process interruption, restart, migration, cancellation and account isolation.

MIME reading, retrieval bounds and attachment actions: [docs/mime.md](docs/mime.md).

The message list uses five columns: attachment indicator, subject, read/unread,
correspondent and local date. It sits above the resizable reading pane. Principal
actions use icons from the current Elementary theme while keeping their labels;
full row values and download availability remain available in tooltips.

The **☰ Settings** menu at the top right groups account setup, saved accounts,
offline storage settings and **Layout**. Layout selects three columns or a list above the reader;
the choice is saved for the next startup. Account rows carry green/red connection
indicators you can click to connect or disconnect, with detailed tooltips. New
accounts default to online at startup; explicit offline preferences are retained. See
[layout settings](docs/layout.md).
