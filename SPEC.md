# eflmail: product specification

## Objective

A lightweight, usable mail and calendar client in C with EFL/Elementary,
covering a deliberately smaller feature set than Thunderbird. Low CPU/RAM
usage must not come at the cost of delayed new-mail notifications or a frozen UI.

### Priority constraints (user-confirmed 2026-12-14)

These three constraints outrank convenience and apply to every increment:

1. **EFL/Elementary first.** Every visible window, control, menu, dialog, status
   message and interaction uses Elementary/EFL. Only the protected HTML rendering
   surface may embed WebKitGTK; no parallel GTK/other UI toolkit is introduced for
   application chrome.
2. **Substantially lighter than Thunderbird.** Everyday CPU, RAM and disk use must
   be much lower than Thunderbird on comparable accounts/mailboxes. Bound caches,
   pages and workers; no busy polling. D2a measures the whole process tree,
   including the HTML renderer, against the same workloads in Thunderbird and
   records the numerical budgets rather than assuming a visual or synthetic-test
   gain.
3. **Full Enlightenment desktop integration.** Notifications use the service used
   by Enlightenment; the persistent tray icon provides Show/Hide and Quit; relaunch
   activates the existing instance; file choosers, tray behavior and notification
   display are verified on the actual desktop, with documented fallbacks.

## Confirmed scope

- IMAP reading and SMTP sending, with an IMAP client implemented using Ecore
  networking as previously requested.
- Account configuration; folder and message lists; reading a message; composing
  and sending a plain-text message. One account must work end to end before
  attempting simultaneous multi-account support.
- TLS with certificate verification, explicit error states, timeouts and
  reconnection. IMAP IDLE for timely new-mail detection on supporting servers;
  a documented fallback on servers without IDLE.
- Lazy loading of message bodies and bounded caches. No full mailbox mirror.
- A local ICS calendar with basic event reading/writing, plus an optional remote
  ICS feed in read-only mode. Remote feeds do not imply CalDAV write support.
- Unit tests for configuration, decoding/parsing, calendar data and protocol
  state machines, integrated with Meson.

## MVP defaults

Use the existing project as the starting point. Plain-text mail display and
composition are sufficient for this version; detect unsupported message types
and display an honest fallback rather than silently presenting invalid content.
Advanced HTML rendering, OAuth provider registration, address books, complex
recurrence rules, remote calendar editing and complete offline synchronization
are outside this first milestone set. Document unsupported features.

These are scope defaults, not a claim that the features have already been built.
Record any requirement that needs changing instead of silently omitting it.

## Completion evidence

1. A fresh Meson build succeeds and produces the application executable.
2. Registered, meaningful tests pass, including deterministic fixtures for
   IMAP parsing/IDLE/reconnect and SMTP transaction success/failure.
3. Automated tests run without real credentials, outside network services,
   or delivery of real mail.
4. A GUI smoke check starts a usable window without crashing; any visual checks
   that could not be made are listed as pending, not passed.
5. Local ICS round-trip and remote-feed parsing are covered by fixtures.
6. User documentation explains build/run/configuration, limitations, and a
   separate manual real-account acceptance checklist.

A working mock transaction does not establish real-provider compatibility.
Real-account verification remains a separate user-assisted acceptance step.

## Phase 2 — Thunderbird replacement (agreed product scope, 2026-12-12)

Execution priority approved 2026-12-14: reliable reading/mailbox actions (B0/B2),
plain-text Gmail sending/Sent (B6a), persistent-account registry/selected-account
startup (C1a), complete rich composition/attachments/signature sending (B4/B5/B6b),
concurrent account sessions and the additional provider (C1b/C2),
contacts/notifications/background integration (B7/C3/C4), then daily-use
acceptance (D2a). Advanced search, drag/drop/clipboard and Thunderbird migration
follow; migration acceptance is D2b. This changes ordering, not feature scope.
C4 owns background/Quit lifecycle and must preserve B3's draft-save barriers.
C1a saved-account listing, selected-account offline restart and opt-in reconnect
are locally accepted, and the B4 attachment slice now passes **78/78** tests.
Rich text/links (B4), signatures (B5) and rich payload integration (B6b) are
next. C1b concurrent sessions/trees, C2, B7/C3/C4 and D2a remain. See PLAN.md
for the executable checklist and separately authorized live steps.

This section defines the next product target; it does not claim implementation
or acceptance. The MVP scope above is historical. The user agreed to consolidate
this scope and prepare the delivery roadmap in PLAN.md. Remaining details are
resolved at their relevant implementation step; they do not reopen agreed needs.
This scope was consolidated in a planning-only session. Implementation status
and verification evidence are tracked in PLAN.md and PROGRESS.md.

### Confirmed user requirements

- Launching without a configured account opens a welcome screen with an explicit
  “Ajouter un compte” action; never populate the normal application with sample
  folders or messages. Keep fixtures in automated tests and, optionally, an
  explicitly requested demo mode, clearly identified as synthetic and offline.
  Entering a configured account (including configuration, authentication and
  empty-mailbox errors) must clear all demo rows and reading content; examples
  must never appear among an actual account's data. This welcome is also the
  entry point for account creation/selection as persistent account storage and
  OAuth setup are introduced. Before an account is configured, setup errors must
  keep this welcome empty rather than loading examples.
- Replace Thunderbird for personal and professional mail in one C/EFL client,
  integrated with Enlightenment and substantially lighter in everyday use.
- Support all accounts currently used in Thunderbird eventually. Start with
  Gmail: configuration inspection identified two Gmail IMAP/SMTP accounts using
  OAuth2 and implicit TLS, plus another IMAP account and local folders. No mail
  content, passwords or tokens were inspected or imported.
- Design account identity, connection state and stored data for multiple
  accounts from the outset; validate one Gmail account before simultaneous use.
- Present separate mailboxes and folder trees for each account. A unified inbox
  is not required for this phase. Keep the active account and sending identity
  visible when reading, replying or composing.
- Match the familiar Thunderbird account navigation: a persistent left sidebar
  contains every configured account as an expandable group with its folders
  underneath. Restore configured accounts and their folder trees on startup;
  users must not re-enter an address, choose a saved account in a setup dialog
  or manually connect each account after every launch. Automatically reconnect
  enabled accounts using protected saved credentials/refresh tokens. Request
  authorization again only when required (for example revoked/expired grants or
  unavailable secrets), with account-specific errors that preserve other accounts
  and cached mail. C1a now lists saved accounts and restores the selected one
  offline or reconnects it only when enabled; automatically restoring all enabled
  accounts in expandable per-account folder trees remains C1b.
- Display HTML messages with their formatting and layout, rather than requiring
  plain-text reading. Support multipart alternatives and embedded images with
  explicit fallbacks for unsupported content. Choose the rendering component
  with both faithful display and resource use in mind. Scripts and other active
  content must not execute. The final reading experience must embed HTML in the
  main EFL reading pane, rather than requiring a separate window. The A7 helper
  window is a validated interim solution. Its replacement must preserve script
  denial, default remote-resource blocking, explicit consent, message/account
  isolation, responsiveness and measured renderer resource use.
- In the final reading interface, show attachments directly within the main
  message pane, with filename, size, local availability and explicit Save/Open
  actions. Reading attachment metadata must not require a separate list window.
  The A6 attachment window is interim. Destination selection may use a native
  file chooser; opening remains a separate explicit choice after complete save,
  with no automatic execution and the existing overwrite/path protections.
- Block remote images by default. Provide an explicit action to load them for
  the current message and a persistent option to allow trusted senders. Embedded
  message images do not require remote loading. Apply the default block to other
  remotely fetched rendering resources too, including CSS backgrounds and fonts.
- Search sender, subject and message body, with a choice between the current
  folder and the entire active account. Search must not be restricted to the
  currently displayed page. Distinguish complete results from results limited
  to locally available data when offline; never imply that uncached messages
  have been searched. Server search and local indexing details remain design
  choices to evaluate against responsiveness and resource budgets.
- Priority update: the user rarely uses search and explicitly defers the
  remaining B1 work until after the first daily-use delivery. Preserve the
  existing local folder sender/subject search and its honest limitations.
  Full search remains a later requirement, not a blocker for mailbox actions,
  composition, Gmail sending or persistent multi-account startup.
- Draft compositions use A5 durable user-data storage, separately from evictable
  cache and server Drafts. B3 preserves account-scoped draft
  identity, From/To/Cc/Bcc/Subject, plain-text body and threading across restart and cache
  clearing. Unfinished recipient input is saveable; restoring never sends.
  Unsupported/corrupt formats stay intact and are reported, not overwritten.
  Native Save/Restore/New draft uses a worker with the explicitly selected
  account, including configured IMAP accounts before header synchronization.
  Normal close retains modified text before deleting the editor; failed saves
  leave the text and window available. An open editor keeps its original account
  on main-account changes. Restore never clears pending/uncertain sending state.
  Version 2 retains reply threading and reads version 1 drafts. Version 3 adds
  bounded, validated ordinary-file attachments with exact-byte round trips.
  Rich text, signatures and final Quit/background integration remain subsequent
  increments.
- Support Reply, Reply all and Forward, multiple recipients and To/Cc/Bcc fields.
  Reply behavior must respect Reply-To and message threading headers, avoid
  duplicate recipients and omit Bcc recipients from transmitted message headers.
  Use the originating account by default for replies/forwards and display the
  selected sending identity clearly before submission.
  B3 provides native Reply/Reply all/Forward using loaded source content and
  worker preparation. Reply-To takes precedence; Reply all excludes the explicit
  own identity and never copies Bcc. Missing usable sender identity requires an
  explicit address, not a guess. Forward starts a new conversation and warns that
  only text is copied; attachments/rich formatting belong to B4. HTML quoting
  never fetches resources. Generic SMTP supports multiple recipients, validates
  all before DATA and omits Bcc headers. B6a adds an explicit verified-TLS XOAUTH2
  transport with account identity checks and typed delivery outcomes. Gmail Send
  now refreshes the original editor account's protected grant and validates its
  identity, expiry and saved snapshot before submission. Explicit Check Sent
  discovers the same account's special-use folder; Gmail supplies the copy and
  the app never duplicates it with APPEND. The local attempt
  journal commits before SMTP opens and retains accepted, uncertain and pending
  replay locks across restart; only durable rejection permits an explicit retry.
  Storage failures never bypass that gate. Synthetic integration covers the full
  receive/reply/send/Sent route; real-provider delivery acceptance stays separate.
- Provide configurable signatures per account/sending identity. Use the correct
  signature when composing or replying, including after an identity change,
  without silently duplicating signatures or discarding user edits.
- Support an HTML signature for the professional account, retaining its
  formatting, clickable links, logo and images when composing and sending. This
  is required even though inserting arbitrary inline images in the editor is
  not. Support embedded signature assets via MIME Content-ID for local image
  files; never send references to local filesystem paths. Inspection of the
  user-supplied HTML file was authorized and is recorded below. This permission
  does not extend to reading arbitrary mail or profile data. Apply the
  same active-content and remote-resource restrictions as in the composer;
  remote signature assets must not be fetched silently.
- Inspection of the user-provided professional signature HTML confirmed a
  table-based layout and two remotely hosted HTTPS images, with declared sizes
  174 x 65 and 88 x 88. No script tags were found. No remote assets were fetched.
  Import must preserve this layout and image sizing. The user chose embedded
  delivery: explicitly acquire these assets during signature setup/import, store
  local copies and send them as MIME-related parts referenced by Content-ID in
  the signature HTML. Do not fetch them again on every compose/send or leave
  remote image dependencies in the imported signature. Report import/download
  failures explicitly; recipient-side image display cannot be guaranteed.
- Provide rich-text composition, prioritizing insertion/editing of clickable
  links. Include basic text formatting such as bold, italic and lists. Allow
  images to be sent as ordinary file attachments; inserting images inline in
  the body is not required for this phase. Preserve formatting, links and
  attachments when saving and reopening drafts. Generate a plain-text alternative
  alongside HTML for recipient compatibility. Do not enable scripts or remote
  rendering resources in the composer.
- Desired composition conveniences: drag and drop local files to add attachments,
  and paste clipboard text or images. Pasted images become attachments; inline
  image insertion remains unnecessary. Prefer these improvements after the
  essential compose/send workflow is reliable. Dropping/pasting must never send
  a message automatically. Show added attachments and allow removal before
  sending; report unreadable files and unsupported clipboard data clearly.
- Provide desktop notifications for newly received mail, integrated with the
  notification service used by Enlightenment and identifying the account.
  Avoid notifying for historical mail during initial synchronization/import or
  repeating notifications after reconnect/restart. Show the sender and subject
  together with the account identity; escape untrusted text for notification
  markup. Message-body previews are not required. Sound and click behavior
  remain to be agreed.
- Display a per-account unread-message counter inside the client. Keep counts
  consistent with server flags and local updates, without counting one Gmail
  message multiple times because it has multiple labels. Distinguish stale or
  incomplete counts during offline use/synchronization. A desktop/tray unread
  badge is not required by this decision.
- B2's first action is explicit per-message Read/Unread while connected, after
  folder synchronization. Opening a message remains non-mutating BODY.PEEK.
  Verify the selected identity and authoritative server flags before updating
  the local mirror; preserve Draft/other flags and protected contents. Disable
  offline actions rather than silently queueing writes. Ambiguous results require
  reconciliation, never automatic replay. Per-message unread markers are not an
  account-wide unread count. Archive, label removal, Trash and Sent semantics
  remain distinct as documented in docs/mailbox-actions.md.
  Explicit Gmail Trash is implemented as an additive system-label request,
  followed by canonical-id/UID verification in the unique special-use Trash
  folder and read-only restoration. Missing/ambiguous destinations, unsupported
  generic IMAP, offline state and Draft/source Trash/Drafts/Junk are refused.
  Reconnect verifies uncertain writes without replay and refuses changed provider
  capabilities/destination. Local mirroring is atomic, retires stale cached views
  and preserves protected bodies/local data. Provider retention still applies;
  permanent deletion, empty Trash and restore-from-Trash are not implemented.
  External UID/FLAGS notifications now persist Seen across canonical label copies
  through the local worker. Missing/ambiguous identity, unknown UID or bounded-
  queue overflow falls back to read-only header resynchronization. Ordinary
  updates preserve the loaded body/selection. Delayed local observations check
  scan revision as well as mailbox epoch, including after a new scan with the
  same UIDVALIDITY. Counters describe current-epoch cached folder memberships
  (including Trash/Junk), not a full provider inventory; stored-folder/scan
  coverage, conflicting flags and offline/updating/stale states remain explicit.
- Closing the main window keeps the application running in the background for
  mail reception and notifications. Provide an explicit Quit command that stops
  background work and exits. Ensure a discoverable way to reopen the window
  (at least relaunching the application must activate the existing instance),
  without duplicate connections or notifications. Confirm handling of unsaved
  editors/pending sends before implementing close/quit behavior; hiding a window
  must not silently discard a draft. Background operation must meet idle resource
  targets, not rely on busy polling. Automatic session startup is not yet agreed.
- Provide a persistent application icon in Enlightenment's taskbar notification
  area/system tray, including while the main window is hidden, so the background
  client remains accessible. Its left-click menu must contain Show/Hide
  and Quit; label the visibility action according to the current window state.
  No additional menu entries are required initially. Relaunch activation
  remains available if the tray host is unavailable. Verify actual integration
  on the user's Enlightenment desktop rather than assuming a supported tray
  protocol. The icon does not imply a numeric unread badge or automatic startup.
- Provide an address book and recipient autocomplete in To/Cc/Bcc fields,
  matching contact names and email addresses. Allow explicit selection when
  names are ambiguous and keep the chosen address visible. Start with a local,
  persistent address book supporting contact creation, editing and deletion.
  Remote contact synchronization is deferred. Thunderbird contact import and
  sharing contacts between accounts remain to be agreed; do not assume
  authorization to read existing contact data.
  B7's recovered foundation provides tested Unicode matching and explicit-book
  SQLite CRUD/paging/search, isolated from account storage. It is blocking and
  not connected to the UI; the async adapter and contact/autocomplete widgets
  remain unimplemented. Recovery and review limits are in docs/contacts.md.
- Make the entire message history accessible, including archives. Replace the
  current last-50-message restriction with progressive, cancellable navigation;
  do not keep an entire mailbox's messages or widgets resident in RAM. A4 uses
  50-header wire batches and visible pages, worker-side SQLite and UID keyset
  navigation. Selection changes/EXPUNGE restart a scoped scan; complete coverage
  requires all bounded batches to commit. Header persistence does not imply the
  body/offline retention policy planned in A5; see docs/history.md.
- Load bodies and attachments on demand, with persistent local caching.
  Offline retention must be configurable by account/folder, including full
  offline retention when selected. Display what is downloaded, pending or only
  available online. Do not silently evict content selected for offline retention.
  The default evictable cache budget is 1 Go (1,000,000,000 bytes) per account.
  Show evictable-cache space and protected offline space separately; explicitly
  state that 1 Go is not a total storage limit because protected content may
  exceed it. Clearing the cache removes only local unprotected copies, never
  protected offline content or messages on the server.
  Unsent drafts and messages imported only locally are durable user data, never
  evictable cache, independently of offline pin/policy settings. Changing the
  cache budget, releasing offline pins or clearing cache must not remove them.
  Show evictable cache, protected offline copies, unsent drafts and local-only
  imports as separate storage usages. Default cache budget is exactly
  1,000,000,000 bytes per account and remains user-configurable. The storage
  foundation must preserve these distinctions before later draft/import flows
  write data; do not imply those later workflows already exist.
- Support importing Thunderbird local folders: some messages may exist only
  locally. Preserve source files, folder structure, message contents and relevant
  flags; report unsupported data and failed imports. Repeated imports must not
  silently duplicate messages. Do not remove the Thunderbird profile.
- Keep the UI responsive during synchronization, large-folder browsing and
  import. Low idle CPU and bounded memory must be demonstrated by measurements;
  numerical budgets and representative mailbox sizes remain to be agreed.

### Supporting implementation scope

The roadmap includes message flags, Gmail label/archive/trash semantics,
persistent drafts, Sent handling, protected secrets and account setup as support
for the agreed replacement workflows. Exact mutation semantics, draft recovery,
attachment interactions and keyboard behavior must be documented at the relevant
step. No irreversible server action is inferred from this planning approval.

Gmail OAuth must include browser authorization, token renewal, revocation/error
handling and protected token storage. Review the current Google application
registration and scope requirements before selecting IMAP/SMTP versus a Gmail
API adapter; do not assume public distribution is already authorized. Keep the
account model independent of that choice and retain generic IMAP support. A3 uses
system-browser desktop authorization with PKCE S256 and a loopback callback,
requests `openid email https://mail.google.com/`, verifies the selected identity,
and persists refresh credentials only in Secret Service. Saved-account connection
now also uses the C1a saved-account list and selected-account restoration without
email re-entry, offline by default with opt-in reconnection. Concurrent restored
sessions remain C1b. Failed/cancelled secret
storage never starts a session. Revocation retains local mail; Google SMTP is
handled in B6. External registration and verification remain prerequisites;
see `docs/google-oauth.md` for setup, persistence boundaries and test limits.

### Current HTML integration choice (A7)

Delivery B0 must use Elementary/EFL for every visible control, image permission,
link confirmation and status message. Only the HTML rendering surface may use
embedded WebKitGTK. Keep the renderer in a separate process with the existing
request filter, CSP, script denial, offline override and account/sender isolation.
Visual consistency does not establish a resource saving: measure the EFL host
and the WebKit process tree separately, at matching sample times.
Keep reading controls compact, with infrequent large-message retrieval behind
More. An empty or hidden attachment pane must stay collapsed and cannot be
reopened by dragging its splitter; visible attachments remain resizable.

The main UI remains EFL/Elementary with Ecore IMAP. A7 validated a separate
protected reading window. B0 now embeds a separate WebKitGTK surface through an
owned X11 socket in the reading pane, with Elementary controls and a private,
bounded IPC protocol. The older standalone helper remains a reference fallback
for tests; the application keeps plain text when native embedding is unavailable.
WPE/Evas embedding is unavailable locally; Wayland embedding is not validated.
HTML acceptance requires actual layout/network/lifecycle checks and process-tree
resource measurements; no memory budget has been agreed. Missing renderer/filter
leaves plain text and attachments accessible.

### Decisions and acceptance still pending

B1's first implemented search slice is local sender/subject matching in the
current folder, across all stored header pages, using literal normalized Unicode
text without case sensitivity. Result pages are bounded to 50 and read-only.
The interface states that bodies (including stored bodies), server-only mail,
local-only drafts/imports and attachment contents are outside this first slice.
Stored/confirmed header counts and last scan completeness describe local coverage;
even a complete last scan does not prove that the server is current while offline.
Cancel, close and account/folder changes must cancel or detach outstanding work.
Body/server/account-wide search and opening results remain deferred B1 work;
do not continue these increments before the daily-use delivery solely because
B1 is unchecked.

- Offline defaults are on demand with a 1 Go evictable-cache budget per account;
  protected data is counted separately and may exceed it. Users can change
  account/folder retention and budget; local LRU applies only to unprotected data.
- Refine attachment open/save behavior, the visual layout and keyboard shortcuts.
  Preserve the agreed Enlightenment tray/menu and notification requirements.
- Resolve contact sharing/import, notification sound/click behavior and draft/quit
  interactions at their relevant steps. Automatic startup is deferred.
- Keep existing calendar functionality working; expanding calendar support is
  outside this mail-focused phase.
- Inventory local-folder format and volume separately if needed; the permission
  granted so far covers configuration inspection, not reading/importing mail.
- Define performance budgets and a migration checklist against Thunderbird.
  Compare startup, idle CPU, whole-process RSS/PSS (including the HTML renderer),
  disk footprint and new-mail latency with Thunderbird on the same machine and
  comparable fixed workloads; the client must be substantially lighter in everyday
  use. Demonstrate full-history navigation, account isolation, restart persistence,
  offline reads and interruption/resumption using synthetic fixtures first.
- Live-account access, importing actual messages and real mail sending remain
  separate actions requiring explicit authorization. Never commit credentials,
  tokens, mail content or private profile details into the repository.
