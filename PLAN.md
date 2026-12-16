# Incremental implementation plan

For phase 2, use the approved daily-use execution checklist below; milestone ids
are references, not numeric priority. For the historical MVP, work on the first
unchecked milestone. Each milestone may take several small
increments. Compile and run relevant tests between increments; update PROGRESS.md
with evidence before advancing. Do not implement the whole application in one edit.

- [x] **0. Validate the existing skeleton.** Preserve meson.build and src/main.c.
  Compile, check startup and clean exit in a disposable display where possible,
  and fix only observed startup defects. Acceptance: build succeeds and the
  window can be shown and closed without a crash. Record GUI verification limits.
- [x] **1. Establish test infrastructure and account configuration.** Separate
  logic from widgets. Add a configuration model/parser, validation and tests
  for valid/invalid values. Acceptance: at least one registered test, with
  meaningful positive and negative cases, passes via Meson.
- [x] **2. Add the offline UI shell.** Folder list, message list, reading area,
  connection status and account controls using fixtures. Acceptance: compile
  and smoke check; no network dependency to display the application.
- [x] **3. Implement an incremental IMAP parser.** Tagged, untagged and
  continuation responses, fragmented input and literals. Acceptance: unit tests
  cover fragmented packets, malformed responses and bounded buffering.
- [x] **4. Add IMAP connection/authentication and folder/message metadata.**
  Use the Ecore event loop, TLS verification and explicit errors. Acceptance:
  deterministic loopback server tests for login success/failure and listing;
  integrate the resulting state into the UI without blocking it.
- [x] **5. Add on-demand message retrieval and basic decoding.** Bound caches
  and show loading/error states. Acceptance: fixtures for plain text and common
  encodings; navigating messages does not require fetching every body.
- [x] **6. Add IDLE and reconnect.** Handle unsolicited new-mail updates,
  disconnects and timeouts. Acceptance: a loopback test sends an unsolicited
  update and the state changes without a manual refresh; reconnect is tested.
- [x] **7. Add plain-text composition and SMTP.** Implement the transaction
  and expose send/result states in the UI. Acceptance: success, rejection and
  disconnection are tested against a local mock; no real messages are sent.
- [x] **8. Add local ICS calendar support.** Minimal event list/editor, parser
  and serializer. Acceptance: tested event round-trip and malformed-input cases;
  unsupported recurrence is identified and documented.
- [x] **9. Add read-only remote ICS feed support.** Nonblocking retrieval,
  refresh and error display. Acceptance: deterministic fixture/mock tests for
  valid data, failed retrieval and invalid calendar content.
- [x] **10. Verify the MVP and write usage documentation.** Fresh build,
  complete test suite, GUI smoke check and a real-account checklist. Record
  limitations and evidence; do not equate passing mocks with live mail service
  compatibility. Fix actual regressions before declaring the goal complete.

## Phase 2 — Thunderbird replacement roadmap (2026-12-12)

The user approved consolidating the requirements and preparing this roadmap.
The roadmap was prepared in a planning-only session. Implementation now follows
the delivery order below; evidence is recorded in PROGRESS.md. Live-account access
is separately authorized. Preserve MVP work and validate each small increment.
Open decisions in SPEC.md are resolved at the relevant step, not by repeating
an up-front questionnaire. Do not silently treat suggested defaults as user choices.

### Delivery A — One Gmail account, full history and faithful reading

- [x] **A1 Audit the baseline and record design choices.** Reproduce the build
  and tests; inspect only relevant modules. Document account IDs, mailbox/message
  identity, persistence, threading and cancellation boundaries. Compare Gmail
  access options against current provider rules and the existing Ecore IMAP
  requirement; retain generic IMAP and explain any proposed departure before
  implementing it. Evaluate HTML renderers for maintenance, resource use and
  remote-resource control. Acceptance: short design record, baseline evidence,
  selected dependencies and any provider/user setup blockers identified.
- [x] **A1a Replace implicit demo startup with account onboarding.** Normal
  launch without an account shows “Ajouter un compte” with no sample rows.
  Preserve fixtures for tests and an explicit, clearly labelled `--demo` mode.
  Account setup/connection errors and empty folders must never fall back to demo
  content. Acceptance: normal/demo/configured startup and demo-to-account
  transition tests, zero fixture leakage into configured views, actual desktop
  rendering/interactions checked or explicitly pending. This user-requested
  increment follows the completed A1 audit, before A2.
- [x] **A2 Establish account-isolated persistent storage.** Store account metadata,
  mailbox/message identifiers and synchronization checkpoints; keep secret tokens
  out of ordinary configuration. Acceptance: synthetic account-isolation,
  restart, interrupted-write and schema-upgrade tests; no GUI needs to load all
  messages into memory. Define UIDVALIDITY/change handling for IMAP.
- [x] **A3 Add Google OAuth and protected secrets.** Browser authorization,
  renewal, cancellation, revocation and actionable errors; use a desktop secret
  service and never put tokens in logs or Git. Confirm provider registration and
  required scopes before setup. Acceptance: fake OAuth endpoints exercise flows;
  account setup extends the existing A1a “Ajouter un compte” welcome without
  introducing implicit fixtures, shows usable errors and does not freeze the UI.
  Document any external registration needed rather than bypassing it. Use PKCE
  S256 and verified identity; reconnect refreshes access without password fallback.
  Saved-account connection is explicit; revocation keeps local mail. Google SMTP
  remains B6. Document cross-service save/cancellation boundaries and verify the
  keyring adapter with an isolated service; see docs/google-oauth.md.
  Local acceptance passed; desktop setup/account/connected/revoked captures were
  inspected with software_x11. Live Google consent remains unverified; A8.
- [x] **A4 Add complete-history browsing.** Persist headers and load lists in
  bounded pages, including older messages and archives. Bodies remain on demand.
  Acceptance: synthetic mailbox with at least 10,000 messages can reach its oldest
  message with no missing/duplicate page boundaries, while the widget count and
  in-memory page cache stay bounded. Test mailbox changes during paging.
  Local acceptance passed: 27/27 tests, targeted sanitizers, desktop mail-view
  rendering and measured 10,000-row traversal; see docs/history.md and PROGRESS.md.
  Persistent bodies/offline policy remain A5; live-provider acceptance remains A8.
- [x] **A5 Add persistent body cache and offline policy.** Support configurable
  account/folder offline retention, including all messages when selected. Keep
  pinned data distinct from evictable cache, show progress and unavailable data.
  At this step choose/document default retention and disk-budget behavior.
  Acceptance: restart/offline reads, cancellation/resume, disk-full errors and
  cache eviction tests; pinned data survives eviction and partial work resumes.
  User-selected default: 1 Go evictable cache per account; protected offline data
  counted separately and allowed beyond that budget. UI must explain it is not
  a total limit. Clearing cache must preserve protected content and server mail;
  verify this with local storage checks and loopback command monitoring.
  Expanded acceptance after the user's storage clarification: default exactly 1,000,000,000
  bytes/account, configurable. Unsent drafts and local-only imported messages
  must be intrinsically non-evictable, distinct from offline pins. Show their
  disk usage separately. Acceptance additionally requires typed local-storage
  isolation, retention after zero-budget eviction/cache-clear/policy changes,
  restart, account isolation and migration preservation. Future draft/import
  workflows must use this durable store, never the recoverable body-cache API.
  Do not claim B3 draft editing/autosave or actual import is implemented here.
  Expanded local acceptance passed: 35/35, pure storage leak checks 3/3,
  targeted sanitizers and inspected desktop storage/scrolling captures; PROGRESS.md.
- [x] **A6 Decode real-world MIME and attachments.** Parse nested multipart,
  alternative/related parts, encodings and embedded images with explicit size
  and nesting bounds. Expose attachments for save/open through user actions.
  Acceptance: representative malformed and valid fixtures, including messages
  larger than the old 256-KiB display cap; a limit must produce a visible state
  and an explicit retrieval option, not silently truncate the message.
- [x] **A7 Integrate safe HTML reading.** Preserve normal mail layout, tables,
  links and embedded images. Block scripts, local-file access and automatic
  remote resources; load remote images per message or approved sender. Open
  external links through an explicit user action. Acceptance: real desktop
  captures plus fixture network monitoring prove the default block, opt-in and
  sender preference; switching messages does not leak permissions between them.
  Local engine/input/network checks and actual desktop captures pass. The user
  manually validated activation, layout, embedded image, default remote-image
  block, link offer without automatic browser launch, explicit image consent and
  closure on Enlightenment. Loopback monitoring recorded only /remote.png;
  helper exited 0. The automated desktop injection failure does not reproduce
  manually; its exact cause is unresolved. Private GIO recorder dispatch passes;
  installed browser compatibility remains untested. See docs/html-reader.md.
- [x] **A8 Validate the first Gmail reading delivery.** Re-run relevant regression
  and UI checks, then prepare a user-assisted live-account checklist. With
  separately authorized access, verify login, oldest/newest mail, rendered MIME,
  IDLE, reconnect and restart persistence. Acceptance: distinguish simulated
  passes, live results and untested behavior; no real send is required here.

  Local baseline: 37/37 synthetic tests, strict build, targeted sanitizers and
  inspected desktop rendering. User separately authorized reading checks on one
  selected Gmail account, without sending or server mutations. Live acceptance:
  OAuth login and saved grant reuse after restart; folder navigation; full header
  synchronization (3131 displayed, not independently compared); Older/Newest and
  oldest-message reach/read; selected real plain-text/HTML rendering and image
  consent; attachment listing/save; cached-body reading after offline restart;
  automatic recovery after desktop network interruption; new-message arrival
  without manual refresh, confirmed by user. No exact IDLE latency measured.
  TLS, namespace-folder and header-normalization fixes were tested synthetically
  and the rebuilt actual application was manually retried successfully.
  Scope: this account/environment and observed messages, not all providers/MIME.
  Installed external handlers, independent attachment byte comparison, prolonged
  stability and additional extended checks remain unverified. Detailed evidence
  and limits: PROGRESS.md and docs/manual-acceptance.md. The original A8 authorization
  covered reading only; later development requests do not authorize new live actions.

### First daily-use delivery — approved execution order (2026-12-14)

The user approved this order and requested development. This supersedes the
earlier B3-only/B7-recovery stop boundaries. The account-persistence follow-up
prioritizes C1a startup/registry work before rich composition after the current
SMTP TLS correction; concurrent C1b sessions and C2 remain after composition.
Existing milestone ids remain stable
for references; execute this checklist rather than numeric B/C/D order. Preserve
completed work and deferred requirements. Build and verify each small increment,
record evidence in PROGRESS.md, then proceed to the next independent increment.

1. [ ] **Reliable reading and mailbox actions (B0/B2).** Archive's local transaction
   correction is verified, with destination/source/protected-data rollback tests.
   Complete archive/label/trash/read-unread reconciliation and accurate
   unread states; finish B0's outstanding desktop/attachment checks. A pending
   manual desktop check must not block independent synthetic development, but
   stays a gate for declaring daily-use readiness.
2. [x] **First complete Gmail send path (B6a, local acceptance).** Plain-text OAuth submission,
   correct account/recipients/threading, Sent behavior without duplicate copies,
   rejection/cancellation/uncertainty and restart safeguards. Exercise the entire
   receive/reply/send/Sent path with fixtures before rich composition. Real
   delivery requires a separately authorized user-controlled acceptance step.
   Local acceptance passed at the B6a step with 73/73 plus targeted ASan/UBSan;
   the current suite after C1a passes 76/76. No live send or physical-desktop
   delivery acceptance is claimed.
3. [x] **Persistent accounts and startup (C1a).** Reuse the existing account
   registry and protected Google grants; list saved accounts after restart without
   email re-entry or re-registration. Persist account/profile references and
   startup choices, keep cached accounts accessible offline, and restore/reconnect
   the selected saved account according to its startup setting. Report unavailable/
   revoked grants without losing other accounts or mail. This first slice covers
   registry/restart/account selection; simultaneous sessions remain C1b. Never
   read credentials merely to list accounts.
   Local acceptance passed: schema 8 account preferences/startup selection,
   bounded metadata worker and validated profile loading, saved-account UI and
   selected-account offline/opt-in restoration. The ten native restart workflows
   pass in private stores/keyrings; final full regression on the rebuilt source
   passes **76/76**, exit 0. Listing never opens profiles, keyrings or network.
   Physical-desktop acceptance remains unperformed; C1b concurrent sessions,
   expandable trees and independent sending identities stay open under C1.
   Startup controls, profile constraints and recovery override are documented in
   [saved accounts](docs/accounts.md). The attachment slice implemented alongside
   this work is recorded under B4; rich composition and signatures remain open.
4. [ ] **Complete composition (B4/B5/B6b).** Attachments, basic rich text/links,
   durable MIME drafts, professional HTML signature and CID assets, then verify
   the complete payload through the established send path. Actual signature
   asset acquisition/import remains separately requested.
5. [ ] **Concurrent accounts and additional provider (C1b/C2).** Restore/reconnect
   all enabled accounts with independent sessions, expandable trees and identity/
   failure isolation, then support the additional provider.
   Do not guess its auth requirements or read secrets to discover them.
   Local implementation now includes independent views/sidebar, schema9 folder
   names, background restore and an address/password wizard with Thunderbird/
   HTTPS autoconfig. Native acceptance passes; combined full regression100/100
   and targeted strict ASan/UBSan10/10 pass, exit0. Provider live/physical-desktop checks remain open.
6. [ ] **Daily conveniences (B7/C3/C4).** Build on the recovered contact store
   for asynchronous CRUD/autocomplete; notifications, background reception,
   single-instance/tray and safe explicit Quit. C4 owns lifecycle/quit behavior;
   C1 supplies the account sessions it keeps alive.
7. [ ] **Daily-use acceptance (D2a).** Actual desktop workflows, restart/offline/
   network interruption, draft recovery, authorized provider checks, prolonged
   use and measured whole-process resources. Measure the same workloads in
   Thunderbird as the baseline and demonstrate substantially lower CPU/RAM and
   disk use, including the HTML renderer process tree. Validate existing calendar
   behavior and actual Enlightenment integration (notifications, tray, relaunch).
   Do not wait for Thunderbird import to perform these checks.
   Workflow gate and current evidence: docs/daily-use-acceptance.md.

After this delivery: remaining advanced search (B1), drag/drop/clipboard (B8),
Thunderbird migration (D1) and migration acceptance (D2b). None are removed from
scope. Thunderbird remains available until the relevant replacement/migration
acceptance has actually passed. Local development never implies permission for
live mail mutation/sending, private imports, commits/pushes or system changes.

### Delivery B — Daily reading and writing

Current status (2026-12-15): B3 and contact CRUD/To/Cc/Bcc completion are
locally accepted. Published peer changes through bab906e (native rich formatting,
signatures/data URIs, contact scrollbar correction, inline image attachments and
C3 notification foundation) are now integrated into the separate Codex clone.
C1/C2 adds independent startup sessions and account views, persistent expandable
folder trees, own reply/sending identities and automatic email/password setup.
Native add/retry/restart/cancel and the final strict ASan/UBSan10 targeted suites
pass; combined full regression passes100/100, exit0. Local feature commits
separate sessions, inventory, autoconfig and UI integration. Physical desktop,
actual provider checks and combined C4 integration remain open.

Historical full checkpoints remain useful evidence: B4 attachments78/78,
contact UI83/83, peer integrated composition/contact/image/C3 base93/93.
They do not alone establish the current combined source. OpenCode's subsequent
C4 lifecycle/tray commit is developed in the original repo and still needs
integration with C1's root context and multi-editor close barriers. C3's module
is not yet wired to message arrivals; review/lifetime fixes precede those hooks.
After this C1/C2 gate and reviewed C4 integration, finish C3 connection hooks and
perform D2a desktop/provider/resource acceptance. B0/B2 manual/provider checks
remain explicit; feature implementation alone does not establish daily-use
readiness. Contact import and remaining advanced search stay deferred.

Priority update: remaining B1 search work is explicitly deferred by the user.
Keep its delivered slice working, but skip the unfinished search checkbox when
choosing the next implementation task. Follow B0/B2, B6a, C1a, B4/B5/B6b, C1b/C2,
B7/C3/C4 and D2a as specified above, without making full search a gate.
Search completion stays in the backlog for after the first daily-use delivery.
Do not silently remove other requirements or skip regression validation. B0's
remaining recorded acceptance limits must stay explicit and be addressed before
claiming the daily-use delivery ready; they are not search dependencies.

- [ ] **B0 Integrate HTML and attachments in the main reading pane.** User-confirmed final UX target;
  All buttons, image permissions, link confirmations and status messages must
  use Elementary/EFL; embedded WebKitGTK is limited to the HTML surface. Preserve
  renderer process isolation and every existing protection. Measure host and
  engine resources separately; visual consistency implies no memory saving.
  A7's separate helper remains the working interim implementation. Evaluate a maintained engine/EFL integration,
  retaining process isolation, script denial, default remote-resource blocking,
  explicit consent and sender/account boundaries. Acceptance: actual desktop
  rendering, focus/links/scrolling, resize, message/account switches, lifecycle
  cancellation, hostile-network fixtures and whole-process resource measurements.
  Preserve the functioning helper until the embedded replacement is verified.
  Integrate reading attachments in the same main pane: filename, size, cached/
  unavailable state and explicit Save/Open actions. Keep the existing attachment
  window working until replacement is verified. Acceptance additionally includes
  actual desktop attachment-list interactions, many-attachment scrolling,
  message/account switching, offline availability, private exclusive saves,
  overwrite refusal and no automatic external launch. Native destination choosers
  remain permitted; integrating metadata/actions must not weaken file protections.
  Implemented: inline virtualized attachments, protected native HTML surface,
  Elementary controls/status, bounded IPC and single-owner child lifecycle.
  Synthetic tests cover many attachments, resize, account/model cancellation,
  active close, explicit dispatch and the ten HTML protection scenarios. Actual
  Enlightenment rendering inspected; host/engine sampled separately. Evidence and
  limits are recorded in PROGRESS.md. Full regression passes 40/40. Keep B0 open
  for actual-desktop integrated focus/link/image/keyboard interaction acceptance
  and the isolated post-idle attachment-realization check documented there.
  Added a registered attachment-after-idle synthetic regression: embedded HTML
  stays active through seven seconds without fixture polling, then 64 attachments
  replace it and the last row's native actions survive resize/scroll/teardown.
  New idle path plus normal MIME/handler tests pass 3/3 in private Xvfb, and the
  idle path passes ASan/UBSan (EFL leak checks disabled as documented). The final
  full regression includes both new tests and passes 63/63. Actual
  Enlightenment interaction and the historical desktop-only failure remain open.

- [ ] **B1 DEFERRED — Search folder/account history.** Search sender, subject and body beyond
  loaded pages; make offline coverage explicit. Acceptance: known matches in old
  uncached messages, scoped results, cancellation and offline partial results.
  First slice: local current-folder sender/subject search over all stored headers,
  50-result pages, explicit coverage/limitations and read-only EFL results.
  Verified with old uncached synthetic headers, scoped/paginated/cancelled/partial
  results, Enlightenment rendering and full 42-test regression; see PROGRESS.md.
  Body/server/account-wide search and opening results remain unimplemented.
  Preserve the completed slice; schedule its remaining acceptance after the
  first daily-use delivery, not ahead of B2–B6 or C1.
- [ ] **B2 Implement mailbox actions.** Resolve/readily document Gmail label,
  archive, trash, read/unread and Sent semantics before coding mutations. Keep
  archive/removal from a label distinct from trash/permanent deletion.
  Acceptance: synthetic label and flag updates, failures, reconnect reconciliation
  and accurate unread counts; no accidental permanent-delete command.
  Implemented slices: explicit per-message Read/Unread, verified UID-scoped Seen-only
  writes, read-only restoration, local persistence and Gmail canonical-message
  propagation. Tests include refusal, identity changes, ambiguous acknowledgement,
  no automatic replay and protected draft retention. Semantics and remaining
  label/archive/trash/count work: docs/mailbox-actions.md and PROGRESS.md.
  Archive/custom-label transport, UI and local storage exist. The known destination
  observation transaction defect is fixed: scope/provider checks, destination
  epoch, membership/flag updates and draft retention share one rollback boundary.
  New deterministic tests cover ten failures/cancellations, whole-store rollback,
  protected data, success/idempotence, restart and cache clearing. Targeted pure
  storage/transport/UI/history and leak-enabled storage checks pass; final full
  regression passes 63/63. The normal-close UI fixture now waits for acknowledged
  IDLE and quiescent requests; resets still fail. Explicit Gmail Move to Trash is
  now integrated: discovered special-use destination, verified UID/canonical id,
  one additive label write, read-only restoration, no replay after uncertainty,
  atomic retirement of stale cached views and protected-data retention. The native
  More action refuses offline/Draft/unsupported/ambiguous cases; reconnect refuses
  a changed destination or lost Gmail capability. Normal targeted checks pass:
  27 protocol scenarios, 13 storage failure cases plus restart/retention, three
  native workflows. Final full regression on this increment passes **66/66**,
  exit 0; strict ASan/UBSan storage checks pass with leaks enabled, and transport/
  native checks pass with EFL leak checks disabled as documented. Visual capture
  remains unavailable in the optional Xvfb capture path (XGetImage returns NULL);
  native geometry/interactions pass, with no physical-desktop acceptance implied.
  External Seen/count coverage is now implemented locally: unsolicited UID flags
  update the worker mirror across canonical label copies, while sequence-only,
  ambiguous, overflow and unknown-UID events coalesce into read-only resync.
  A 50-entry queue keeps ordinary updates from replacing bodies/selection; scan
  revision guards prevent delayed observations overwriting newer headers.
  Cached account counts explicitly show stored-folder/incomplete-scan coverage,
  conflicting copies and offline/updating/stale states. Current-epoch memberships
  across all stored folders, including Trash/Junk, count once per canonical id;
  unvisited server folders remain outside the partial count. Targeted protocol,
  count/restart and native checks pass. Final full regression on this update passes
  **69/69**, exit 0. Strict ASan/UBSan storage checks pass with leaks enabled;
  transport/native checks pass with the documented EFL leak exclusion. Live/manual
  acceptance still prevents full B2 completion; it does not block independent
  B6a development now that local regressions pass.
  No permanent-delete/empty-Trash/restore-from-Trash feature is added.
  Details: docs/mailbox-actions.md.
- [x] **B3 Persist compositions and recipient handling.** Implement local drafts,
  To/Cc/Bcc, multiple recipients, Reply/Reply all/Forward and correct account,
  Reply-To/threading behavior. Default to recoverable drafts; agree save/quit
  behavior at this step. Acceptance: restart recovery, recipient deduplication,
  injection rejection and Bcc absence from delivered headers. Persist unsent
  payloads in A5 durable draft storage, never the evictable body cache.
  First limited increment: versioned plain-text draft save/load and bounded
  account-local identity listing through A5, verified on synthetic stores with
  restart, interrupted/locked updates and cache clearing. Native composer
  Save/Restore/New and save-before-close barrier are integrated, with account
  isolation, failed-save retention, edit-during-save and pending/uncertain-send
  guards on synthetic fixtures. Account creation before headers stays on the
  worker. Final Quit/background integration belongs to C4. Multiple recipients,
  Bcc-safe generic SMTP, native Reply/Reply all/text-only Forward, Reply-To,
  account binding and durable threading are implemented with synthetic unit,
  loopback SMTP and native Xvfb interaction tests. Final B3 regression passes
  59/59, including the final reply size/recipient limits. The model sanitizer
  checks pass with leak detection enabled. Native-worker/
  SMTP memory checks pass with leak detection disabled; an Ecore connection-only
  baseline reproduces a library queue leak, so EFL leak cleanliness is not claimed.
  The missing docs/composition.md has been added. See docs/drafts.md and
  PROGRESS.md for evidence and save/close policy (explicit Save and save-before-
  close; no periodic autosave). Physical-desktop reply/composer acceptance and
  live sending remain unperformed; Gmail submission belongs to B6.
- [ ] **B4 Add rich text, links and attachments.** Basic formatting, link insertion
  and editing, file selection/removal, HTML/plain-text alternatives. Ordinary
  images may be attachments; general inline-image editing is unnecessary.
  Acceptance: synthetic MIME round-trips and inspected editor rendering; drafts
  reopen without losing formatting, links or attachments.
  Attachments slice implemented: bounded native file selection/removal, shared
  strict base64, version-3 drafts with exact bytes, multipart/mixed generic SMTP
  and Gmail Send, and explicit editor guards. Unit, wire and native tests cover
  binary/UTF-8/empty files, malformed payloads, add/remove/save/restore/send and
  busy rejection. Full regression passes **78/78**, exit 0; targeted ASan/UBSan
  checks pass with the documented EFL leak exclusion. Rich composition model
  implemented: restricted markup normalization (`src/rich_text.c`), version-4
  drafts storing canonical `body_markup` beside the exact plain body with
  v1-v3 derivation and separate markup bounds, and editor capture/restore
  round-trip. A native Bold/Italic/Underline toolbar and a link dialog apply
  the restricted markup, and a formatted body is submitted as
  `multipart/alternative` with a generated HTML document beside the plain text.
  Physical-desktop formatting acceptance, inline images, signatures and
  CID assets remain open in B4/B5/B6b.
  Reviewed follow-up: attachment file I/O now runs on a worker; Save/Send and
  draft replacement wait for intake, normal close includes the selected file,
  failed reads keep the editor open, and forced destruction detaches callbacks.
  New blocked-read/heartbeat and native close/cancel/error tests pass. Complete
  isolated regression is **80/80**; targeted strict ASan/UBSan is **4/4** with
  the documented EFL leak exclusion. Cross-clone Xvfb allocation is atomic.
  The rich composition model is integrated after cross review; B4 remains
  unchecked.
- [ ] **B5 Add per-account signatures.** Import the supplied professional HTML
  signature, preserve tables/links/image sizes, explicitly acquire its two image
  assets once and embed them through Content-ID. Acceptance: synthetic asset
  import plus draft/send round-trips show no local paths or remote signature
  image dependencies; identity changes do not duplicate signatures or lose edits.
  Use the actual signature assets only during explicitly requested import.
  Implementation checkpoint (2026-12-15, isolated Codex branch): native per-From
  settings and inclusion, worker HTML/image import with explicit HTTPS opt-in,
  atomic account/identity profiles, separate signature state, draft v5 snapshots,
  and related CID MIME for generic and refreshed OAuth SMTP are implemented.
  Normal targeted suites pass; extended Google end-to-end formatted reply/CID/
  attachment/Sent route passes. Final full regression passes **89/89**,
  zero failures, exit 0. ASan/UBSan native/TLS/MIME **3/3**, leak-enabled model/
  drafts **2/2**, final native UI ASan recheck **1/1** pass. Native preview shows
  text/images rather than exact HTML tables. Keep B5 open only for actual
  professional-template import and exact desktop layout acceptance; the
  implementation is locally accepted. No real assets were read.
- [ ] **B6 Complete sending and Sent behavior (B6a then B6b).** Support selected Gmail auth,
  recipients and MIME payloads; determine whether the provider already stores
  Sent before appending, to avoid duplicates. Acceptance: sink tests for accepted,
  rejected, cancelled and uncertain outcomes; never auto-repeat uncertain sends.
  Real mail delivery is a separately authorized user-controlled acceptance step.
  B6a precedes B4/B5: plain-text Gmail OAuth and dependable delivery/Sent state.
  B6b follows them: rich MIME/attachments/signature payload integration and
  draft/send round-trips. Preserve B3's generic SMTP and never replay uncertain sends.
  B6b signature payload checkpoint (2026-12-15): generic SMTP and refreshed
  Google OAuth now carry the saved rich body, HTML signature and CID images
  alongside regular attachments. The extended Google end-to-end fixture covers
  receive/reply/token refresh/SMTP/Sent and compares image bytes to the journal
  snapshot. Local full regression is **89/89**; actual provider/template and
  physical-desktop acceptance remain open.
  B6a transport foundation is implemented: explicit verified-TLS XOAUTH2,
  account-bound From, advertised-mechanism gating, bounded failure-challenge
  exchange and no password fallback. Typed accepted/rejected/uncertain outcomes
  include cancellation and malformed final responses; finished instances never
  restart. The 21-case synthetic TLS suite and existing SMTP matrix pass locally;
  its transport baseline full regression passes **70/70**, exit 0, and strict ASan/UBSan targeted
  SMTP/editor checks pass **6/6** with the documented EFL leak exclusion.
  Durable per-account/draft attempts are now integrated into generic Send: commit
  an exact-snapshot claim before SMTP opens, persist the typed outcome, retain
  pending/accepted/uncertain replay locks across restart, and allow explicit retry
  only after durable rejection. Schema-6 migration, rollback/FULL/cancellation,
  concurrent process claims and eight native workflows pass targeted checks.
  Final full regression passes **72/72**, exit 0. ASan/UBSan pure storage checks
  pass **4/4** with leaks enabled; worker/native checks pass **4/4** with the
  documented EFL leak exclusion. Gmail editor sending and Sent viewing are now
  implemented: original-account saved-grant refresh per explicit Send, copied
  endpoint settings, id/email/expiry/snapshot/permission guards, verified-TLS
  XOAUTH2 through the durable attempt journal, and deferred credential cleanup.
  Concurrent in-process operations on one protected account fail closed through rotation/
  revocation/cancellation; shutdown drains detached work. Check Sent requires the
  original online account and a unique discovered special-use folder. Gmail
  manages its own Sent copy; no duplicate APPEND or automatic resend is issued.
  The new 14-case private-keyring/OAuth/TLS-SMTP/IMAP fixture passes the real
  receive/Reply/send/Sent route plus failure/lifecycle cases. A wire-driven Reply
  control update defect was corrected. Full regression passed **73/73** at that
  step (current suite **76/76** after C1a),
  exit 0; targeted ASan/UBSan Google/editor checks pass **5/5**, with the recorded
  EFL global-leak exclusion. B6a local acceptance is complete. B6b attachment
  payloads are now integrated in both generic and Gmail sending; rich HTML/
  signature payloads remain open. Live-provider/desktop delivery acceptance
  stays separately gated. Details: docs/smtp-submission.md.
  SMTP TLS follow-up: the user-reported certificate failure exposed the legacy
  Ecore backend's missing DNS SNI/default trust. SMTP now follows IMAP's verified
  OpenSSL-over-Ecore policy, with exclusive custom trust and DNS/IP/expiry checks.
  Both TLS fixtures cover six scenarios and XOAUTH2 covers 22. Full suite at that
  step passed **73/73** (current **76/76** after C1a); targeted ASan/UBSan
  TLS/SMTP/native checks pass **7/7** with
  the documented EFL leak exclusion. A restarted application is needed to load
  the rebuilt transport; no actual draft retry or live submission was performed.
- [x] **B7 Add local contacts and autocomplete.** Local persistent contact CRUD,
  name/address matching in To/Cc/Bcc and unambiguous selection. No remote contact
  sync. Decide account-sharing rules and optional Thunderbird contact import
  here. Acceptance: restart, ambiguous names, invalid addresses and UI selection
  tests; existing contact data is not read without authorization.
  Qwen foundation recovered (2026-12-14): Unicode matching and explicit-book
  SQLite CRUD/paging/search were copied from eflmail-qwen-b7-queued into src/,
  with their tests registered in Meson. Independently reproduced the candidate's
  22 matching + 17 storage cases, normal and ASan/UBSan leak-enabled. Fixed
  partial-page error cleanup and failed-COMMIT transaction rollback; tightened
  schema validation to reject unexpected tables/triggers and invalid key shapes.
  Expanded 22 matching + 20 storage cases now pass normal and leak-enabled
  ASan/UBSan; all are registered in the main project's two new test suites.
  Final whole-project regression including these suites passes **61/61**, exit 0. The async
  successor workspace contained no delivered adapter. The user subsequently
  authorized independent work while OpenCode finishes composition: the Codex
  B7 slice now adds an explicit-book asynchronous CRUD/paging/search controller,
  with copied requests, bounded FIFO writes and latest-wins page cancellation.
  Local acceptance passes **81/81** and targeted strict ASan/UBSan; cancellation,
  stale results, callback lifetime and schema preservation are covered. That
  controller was followed by the explicitly requested native manager and
  To/Cc/Bcc completion (2026-12-15). The user chose both account-specific and
  shared books; selection is visible and account scope is the default. New,
  Save, Cancel, confirmed Delete, bounded search/pages, dirty-state isolation
  and normal-close save barriers are implemented. The composer remains pinned
  to its original account; suggestions require explicit selection and stale
  results cannot insert after a field/caret/book change. Profile identity
  resolution runs off-thread without loading draft bodies. Native two-process
  acceptance and strict ASan/UBSan pass; final full regression passes **83/83**,
  zero failures, exit 0 on the Codex feature branch.
  Optional Thunderbird import is deferred; no existing data was read. Large-
  book performance and actual desktop usability remain unverified. This local
  B7 acceptance does not establish D2a daily-use or combined-tree acceptance.
  Visibility follow-up: a user-reported empty suggestion list was reproduced as
  a zero-height viewport despite matching rows. The sizing fix reserves bounded
  vertical space without forcing long-name width. Native regression now checks
  geometry and real keyboard/mouse actions. Full regression passes **89/89**;
  targeted strict ASan/UBSan contacts-ui passes **1/1**.
  Provenance, review changes and integration boundaries: docs/contacts.md.
- [ ] **B8 Add composition conveniences.** Drag files into attachments; paste text
  and paste images as attachments. Acceptance: actual desktop drop/clipboard
  checks, removable attachments, clear errors and no automatic submission.

### Delivery C — Multiple accounts and Enlightenment integration

- [ ] **C1 Enable two Gmail accounts concurrently.** First expose the existing
  durable account registry at startup, retain profile references and opt-in
  reconnect settings, and test restart/offline/unavailable grants before rich
  composition. Saved Google metadata/grants already exist; do not introduce a
  parallel credential store or access secrets just to populate the account list.
  C1a first covers saved-account listing, restart and selected-account restoration;
  C1b retains the full concurrent-session acceptance after rich composition.
  C1a is locally complete (2026-12-14): schema 8 registry preferences/selection,
  bounded worker listing without credential access, validated profile references,
  native restart/offline/reconnect/unavailable-grant workflows, and full regression
  **76/76**, exit 0. Physical-desktop and live-grant acceptance are not claimed.
  C1b implementation (2026-12-15) now connects sessions.c/h to startup and the
  native expandable sidebar. Up to eight independent account views retain their
  own transport, credentials, workers, cache, HTML view and sending identity.
  Schema9 persists LIST folder names without inventing downloaded messages.
  Targeted sessions/folder-directory/multi-ui/multi-network checks passed4/4
  in normal and strict ASan/UBSan builds. Five network scenarios cover two Google
  and one generic TLS account, partial failures, cold retry, and original-account
  reply/SMTP send while another account is selected. Final combined C1/C2
  regression passes100/100, exit0; targeted strict ASan/UBSan passes10/10.
  Shared calendar and hidden-account attachment actions are also covered.
  Physical desktop/live accounts remain unverified. See docs/sessions.md and docs/accounts.md.
  Then deliver separate folder trees,
  sessions, credentials, caches and sending identities. Display per-account
  unread counts with explicit stale/incomplete states and Gmail deduplication.
  Acceptance: synthetic independent accounts, one-account failure, simultaneous
  IDLE and correct identity when replying; authorize live accounts separately.
  Final startup UX must restore all configured accounts in the left sidebar,
  each expandable into its folders, as in Thunderbird. Automatically reconnect
  enabled accounts without address re-entry or a saved-account Connect dialog.
  Test restart, unavailable secrets, revoked grants and partial account failure;
  preserve cached trees/mail and request reauthorization only where needed.
- [ ] **C2 Support the remaining IMAP provider.** Determine its actual auth and
  identity requirements before extending generic IMAP/SMTP. Acceptance: provider-
  appropriate fixtures and a separate live checklist; no guessed credentials or
  assumption that Gmail behavior applies to other providers.
  Thunderbird metadata confirms the observed provider uses matching full-address
  usernames/identity and verified implicit TLS with password authentication;
  real usernames/hostnames are not copied into fixtures. The native wizard now
  accepts address/password, discovers metadata from Thunderbird then HTTPS
  ISPDB/provider endpoints, and saves an owner-only app profile. Existing-account
  password correction preserves its ID/path; Google retains browser OAuth.
  Targeted config/autoconfig/autoconfig-network/account-wizard-ui pass4/4,
  including add/retry/restart/cancel and partial registry failure with credential
  recovery. Final combined regression100/100 and strict ASan/UBSan10/10 pass,
  exit0. See docs/account-setup.md for supported limits and live checklist.
- [ ] **C3 Add notifications.** Identify account, sender and subject. Suppress
  historical/imported messages and restart/reconnect duplicates. Acceptance:
  synthetic new-arrival events and actual Enlightenment notification display.
  Default proposal: no sound; notification click opens its message. Record the
  final choice before implementing these optional interaction details.
- [ ] **C4 Add background lifecycle and tray icon.** Closing the main window
  keeps reception active; explicit Quit stops it. Relaunch activates the existing
  instance. Left-clicking the persistent Enlightenment tray icon opens a menu
  with Show/Hide and Quit. Acceptance: real desktop integration, hidden reception,
  reopen, absent-tray fallback, no duplicate instance and safe draft/pending-send
  handling. Automatic session startup is deferred unless requested.

### Delivery D — Migration and replacement readiness

- [ ] **D1 Import local Thunderbird mail.** Determine supported storage formats
  from disposable fixtures, implement non-destructive resumable import and
  duplicate detection. Acceptance: structure/content/flags preserved, errors
  reported, sources unchanged; actual profile data requires separate permission.
  Local-only imported messages use A5 durable import storage, not cache pins or LRU.
- [ ] **D2 Validate usability, performance and migration (D2a/D2b).** Inspect the final UI
  on Enlightenment; verify agreed workflows, keyboard basics and visible errors.
  Record startup, idle CPU, process-tree RSS/PSS, disk footprint and new-mail
  latency on fixed synthetic mailboxes, both visible and hidden, before/after
  HTML use and with one/two accounts. Run the same scenarios in Thunderbird on
  the same machine as the comparison baseline; the client must be substantially
  lighter in everyday use, not merely different. Agree numerical budgets from
  measurements; include renderer subprocesses, not only the main process.
  Verify that every visible control is Elementary/EFL except the isolated HTML
  surface, and that notifications, tray behavior and relaunch activation work on
  the actual Enlightenment desktop. Re-run the full test suite and relevant
  memory checks. Keep calendar regressions covered without expanding calendar
  scope. Acceptance: documented comparative performance evidence and an
  explicitly executed live-provider/migration checklist; Thunderbird remains
  available until data preservation and daily use are validated.
  D2a is the first daily-use acceptance gate in the execution order above and
  does not depend on D1. D2b adds migration acceptance after D1; keep both results
  distinct and do not claim migration preservation from daily-use tests alone.

### Requested usability fixes — 2026-12-16

- [x] Decode IMAP folder names for display without changing protocol/cache keys.
  Accented/escaped labels and restart covered by native tests.
- [x] Make the Google setup primary action open browser consent, including a
  second or existing account, with visible status/errors and independent grants.
  Simplify the native dialog; seven private setup scenarios covered. Combined
  automated regression105/105 and targeted ASan/UBSan7/7 passed. Real-provider
  consent remains separate acceptance, as in docs/account-setup.md.
- [x] Native message table: attachment, subject, read/unread, correspondent, date.
  Theme icons for principal actions, accounts/folders, composition, contacts and
  calendar; readable resizable table above reader. Native pointer/keyboard,
  narrow-window, virtualization and 10k history checks pass. Final full106/106
  and targeted strict ASan/UBSan8/8 pass; synthetic screenshots inspected.
- [ ] Complete table metadata for unopened messages and Sent recipients in cached
  views. Until then, attachment presence becomes known when its body is decoded;
  unknown is distinct from absent. Backend ownership is coordinated with OpenCode;
  a bounded standalone BODYSTRUCTURE parser is prepared separately. Actual
  Enlightenment usability review remains part of D2a, not automated acceptance.

- [x] Configurable three-column or stacked-right layout, saved across restarts;
  account status in the left tree with green/red indicator and explicit tooltip.
  Full108/108, targeted normal6/6 and strict ASan/UBSan8/8 pass, exit0. Native
  restart/retained-content/HTML-switch checks and both synthetic layouts reviewed.
  See docs/layout.md; physical desktop review remains part of D2a.

- [x] Group main-window configuration in a native top-right settings menu;
  clickable per-account connection indicators, online startup default for new
  accounts while retaining explicit offline preferences. Full108/108 and strict
  ASan/UBSan7/7 pass, exit0. Menu geometry/screenshot, cancellation/reconnect,
  preserved opt-out and failed-registration recovery are checked. Delivery to
  the original working copy is complete and its eflmail target recompiles;
  physical desktop review remains part of D2a.

- [x] Remove the duplicate per-account folder pane in concurrent views and finish
  the SNI/dbusmenu implementation taken over from OpenCode. Final combined
  full108/108 and strict ASan/UBSan6/6 pass, exit0. Workspace geometry/screenshot,
  ten standard D-Bus wire checks, independent fallback, lifecycle and actual
  callback destruction are verified. User confirmed "ça fonctionne" after delivery
  on 2026-12-16; the broader D2a desktop checklist remains open.

- [x] Correct startup node_get focus-manager errors from embedded account
  indicators; preserve native row focus, pointer connection actions and explicit
  keyboard-accessible saved-account actions. Baseline12 errors becomes0 without
  suppressing logs. Final full108/108 and strict ASan/UBSan2/2 pass, exit0;
  startup/restart/reconnect reject focus errors and native row focus is checked.

- [x] Use Beacon for the visible product name while preserving existing accounts,
  cached data, credential grants and compatible executable/desktop identifiers.
  Add a native remote-image privacy banner with Load images directly above the
  protected HTML view, including offline and already-authorized states.
