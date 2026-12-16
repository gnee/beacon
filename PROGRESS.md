# Progress and handoff

## Main executable rebuild after OAuth client change — 2026-12-16

`meson test` rebuilt only test targets, so a running `build/beacon` still used
the pre-change binary (16:51) and kept showing "registered Google desktop client
ID". `meson compile -C build -j4` was rerun: exit0, `build/beacon` relinked at
18:17 (/tmp/opencode/beacon-clientid-main-build.log). The user must close the
old process and relaunch `./build/beacon` to pick up the default client ID.

## Delivered — public Desktop OAuth client ID, 2026-12-16

Users no longer need to create a Google Cloud project or paste a client ID.
`BEACON_GOOGLE_CLIENT_ID_DEFAULT` in src/oauth.h holds the registered public
Desktop client ID; `BEACON_GOOGLE_CLIENT_ID` and the advanced account field
remain as overrides. The client secret is deliberately not stored: the native
PKCE flow works without it. The fallback is used only when no saved Google
registration supplies a client ID (ui.c single-account and ui_multi.inc
multi-account paths), so existing grants keep their own registration.

Google consent-screen assets live in gnee/gnee.github.io: homepage, privacy
page and `logo-120.png` (120x120 PNG). The user configured the authorized host
`gnee.github.io`, uploaded the logo and created the Desktop OAuth client; no
Google account or browser session was operated by the agent.

Gates on this tree: targeted OAuth/Google UI 6/6
(/tmp/opencode/beacon-clientid-targeted3.log), full `meson test -C build`
108/108 exit0 (/tmp/opencode/beacon-clientid-full.log), strict ASan/UBSan
Google/OAuth 6/6 exit0 (/tmp/opencode/beacon-clientid-asan.log). The user
deleted the old untracked eflmail/ directory; the source repository is intact
and the new untracked logo/ directory was left untouched.

## Delivered — full runtime rename, 2026-12-16

integration/daily-use fast-forwarded d9e4d99 -> 73f577a, later pushed to
gnee/beacon main. Codex's
branding commit is confirmed in the ancestry: 6a4e7cb -> e4fb02e -> d9e4d99 ->
73f577a. Original `meson compile -C build -j4` PASSED, exit0, in
/tmp/opencode/beacon-renamed-main-build.log after the fast-forward. Tracked tree
is clean; the pre-existing untracked eflmail/ directory is untouched. The
rename commit itself carries the full and strict sanitizer gates recorded below.
Build output is now `build/beacon`; no live GUI, account or draft data operated.

## Full runtime rename to Beacon — 2026-12-16

Codex's branding commit e4fb02e was merged first: integration/daily-use went
6a4e7cb -> e4fb02e, then delivery receipt d9e4d99. The rename below is based on
that merged tree, not on a stale branch. The user then chose to rename every
runtime identity with no backward compatibility (application not delivered), and
kept the source directory at /home/gnee/sources/eflmail.

On feature/beacon-full-rename all runtime literals changed from eflmail to
beacon: Meson project and `beacon` executable, `beacon-html-view`,
`libbeacon-html-filter.so`, `data/beacon.desktop` (Exec/StartupWMClass=beacon),
the default `$XDG_DATA_HOME/beacon` data dir in every subsystem and the calendar
path, `org.beacon.Google` keyring schema/label, Beacon notification app name and
desktop-entry hint, `beacon-notify` state header,
`org.kde.StatusNotifierItem.beacon-<pid>` SNI name, the `beacon` single-instance
socket prefix, the `beacon://` HTML scheme, `@beacon.local`/`@beacon.invalid`
generated IDs and all `BEACON_*` environment variables/compile defines.
Internal C API symbols (`eflmail_*` functions, `Eflmail_*` types), historical
PLAN.md/PROGRESS.md records and external clone paths were deliberately kept.
No legacy-identity migration was added, as requested.

One test hardcoded the old prefix length (`strncmp(...,"beacon-preview-",16)`);
it now uses `strlen()` and passes. Gates on the final tree:
`meson compile -C build -j4` exit0 (/tmp/opencode/beacon-rename-build.log);
full `meson test -C build --print-errorlogs` 108/108 exit0
(/tmp/opencode/beacon-rename-full-final.log); strict ASan/UBSan
`-Db_sanitize=address,undefined` 10/10 exit0
(/tmp/opencode/beacon-rename-asan-final.log), with
ASAN_OPTIONS=detect_leaks=0:halt_on_error=1:abort_on_error=1 and
UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1. Only README wording and one
inert meson.build comment changed after those gates; runtime source and tests
are exactly the verified tree. No live account, GUI or draft data was operated.

## Delivered — Beacon branding and privacy banner, 2026-12-16

Merged feature/beacon-brand-banner from /home/gnee/sources/beacon-brand-codex
into integration/daily-use by local fast-forward 6a4e7cb -> e4fb02e; no push.
That commit carries the completed gates recorded below: full108/108, targeted
html-embedded1/1 and strict ASan/UBSan html-embed-lifecycle1/1, all exit0 on
the byte-identical frozen source. Tracked tree is clean after the merge; only
the pre-existing untracked eflmail/ directory remains untouched.
Original `meson compile -C build eflmail -j4` PASSED, exit0,
/tmp/opencode/beacon-main-build.log: meson.build install_data regenerated,
ui.c/tray.c/ui_calendar.c/ui_compose.c recompiled and the executable relinked.
One pre-existing -Wmisleading-indentation warning at src/tray.c:335 remains;
it is not introduced by this branding change. No live GUI, account data or
draft data was operated. User should relaunch to load the renamed build.

## Final gates completed — Beacon branding and protected HTML banner, 2026-12-16

The interrupted full gate was re-run on the exact frozen source (314-path
manifest /tmp/opencode/beacon-brand-source-manifest.txt, byte-identical before
and after the run): `meson test -C build --print-errorlogs` 108/108, exit0, in
/tmp/opencode/beacon-brand-final-full.log. Targeted `html-embedded` 1/1 exit0
(/tmp/opencode/beacon-html-targeted-final.log) and strict ASan/UBSan
`html-embed-lifecycle` 1/1 exit0 (/tmp/opencode/beacon-asan-final.log), with
ASAN_OPTIONS=detect_leaks=0:halt_on_error=1:abort_on_error=1 and
UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1, retaining the known EFL leak
exclusion. No failure was hidden, retried away or excluded. Only PLAN.md and
this handoff text changed after the gates; runtime source is exactly the
verified tree. No live account, GUI or draft data was operated; no push.

## Stopped at user request — Beacon branding and protected HTML banner, 2026-12-16

Latest user request is implemented independently on feature/beacon-brand-banner
in /home/gnee/sources/beacon-brand-codex, based on 6a4e7cb. Visible main, compose,
calendar and search titles, welcome text, tray title, notifications and desktop
launcher now use Beacon. Keep the executable, window IDs, application bus IDs,
storage directories and credential grants under their existing eflmail names.
README explains this compatibility choice. No actual accounts or GUI operated.

The native privacy banner is last in HTML controls, immediately above the
protected HTML view, and contains the existing Load images action. Its text
reflects default blocking, offline blocking and per-message remote-image consent.
Engine policy and explicit consent behavior are unchanged. Embedded fixtures
check banner ordering, geometry, visibility, state text and existing safety cases.

Other requested reader/table/offline-read changes remain unfinished and preserved
in /home/gnee/sources/eflmail-ui-codex, feature/codex-reader-actions-table;
BODYSTRUCTURE prototype remains in /home/gnee/sources/eflmail-metadata-codex.
They are not part of this independently deliverable change. Read-intents store
foundation targeted read-intents + folder-directory2/2 passes after correcting
wire_name SQL; it is not wired into the application or delivered to original.
Do not overwrite these clones or mistake their partial source for release code.

Compilation passed (exit0), /tmp/beacon-brand-build.log. First full gate was
interrupted intentionally after46 passes to correct the embedded fixture viewport:
the new banner pushed its fixed CSS y=250 link below the old visible region.
Increase the synthetic window/display height, keep all pointer/security checks,
and use the native compact frame style. Visual capture initially passed once and
blocked-again, then exposed this optin fixture failure. No failure hidden/retried.
ASan/UBSan lifecycle1/1 passed before the compact-style adjustment. Re-run the
HTML cases, lifecycle sanitizer and complete suite on final source before delivery.

## Delivered — startup node_get focus errors, 2026-12-16

Investigating user-reported startup focus-manager errors in isolated UI clone
fix/codex-startup-focus, base77534a7. No live accounts or actual GUI operations.
Reproduced12 node_get errors on restored-account fixture; decoded stack enters
focus-manager update_parent while themed Genlist contents are realized. Making
the embedded dot button non-focusable removes all12 without suppressing logging.
Rows retain native focus; pointer connection actions and Saved accounts keyboard
controls are unchanged. Test now rejects focus-manager diagnostics on offline
startup/restart and network/reconnect scenarios. Native folder/account focus
checks pass after giving the private client X input focus (the minimal fixture
WM does not assign it; initial immediate focus assertions were invalid).

Targeted multi-ui1/1 and multi-network1/1 pass with no node_get diagnostics.
Logs: /tmp/eflmail-focus-baseline.log, /tmp/eflmail-focus-nonfocus-button.log,
/tmp/eflmail-focus-navigation2.log, /tmp/eflmail-focus-targeted.log (old fixture
focus assertion failed, network passed; current native-focus fixture passes).
Final full108/108 PASSED, exit0, /tmp/eflmail-focus-full.log; source manifest
/tmp/eflmail-focus-source.json (313 paths) verified unchanged throughout the gate.
Strict ASan/UBSan multi-ui+multi-network2/2 PASSED, exit0, at
/tmp/eflmail-focus-asan.log, retaining the known EFL leak exclusion. Both fixtures
reject node_get/not-registered diagnostics; native row focus, pointer connection
actions and independent sessions remain verified. Only handoff/plan text changes
after the complete source gate. No live accounts or actual GUI operated.
Delivered to original repo by FF77534a7 ->
9b1b73df0417f8fbfc3371ffd8817c0fab0a4de0. Original
meson compile -C build eflmail -j4 PASSED, exit0, at
/tmp/eflmail-focus-main-build.log (ui.c rebuilt, executable relinked).
Tracked original tree is clean; only pre-existing untracked eflmail/ remains.
This receipt changes documentation only; runtime code is exactly the validated
source. User should relaunch to load it; no actual GUI/drafts were operated. Keep
original untracked eflmail/ and all actual GUI/account data unchanged. No helper
is active; previous OpenCode sessions have explicit cancellation notices.

## User confirmation — 2026-12-16

After delivery and the request to relaunch/check the application, the user
reported "ça fonctionne". Record this as positive desktop feedback on the
menu/navigation/tray correction. This is not a detailed acceptance run of every
D2a scenario; that broader checklist remains open. Documentation-only update,
no runtime code or application data changed; no test rerun needed.

## Delivered — settings, navigation and native tray, 2026-12-16

Original /home/gnee/sources/eflmail fast-forwarded from bff27df to
da22892cb0ff3af781989672ccf038af5693d674 (includes settings7dc6ebd). Its tracked
source was byte-identical to the tested clone before building. Original
meson compile -C build eflmail -j4 PASSED, exit0, at
/tmp/eflmail-final-main-build.log. Binary symbols confirm settings_widgets,
multi_connection_clicked and menu_get_layout. Original tracked tree clean;
untracked eflmail/ preserved. Actual GUI/drafts were not restarted or operated.

The original8-file OpenCode WIP matched the captured fingerprints exactly and
was preserved before FF as stash7de66a4783d7c3ffbb442a77cf15da7cbe2958dd, plus
/tmp/eflmail-root-before-final-integration.patch. Do NOT reapply it: this tested
commit already incorporates and corrects that implementation. Keep the backup
for recovery. Both stale helper sessions were stopped with session.interrupt
(returned interrupted:true) and cancellation notices. They performed no merge
or source edits. Their CLI observers ended; no original build writer existed
when Codex took the integration slot. No helper may resume earlier FF/stash
requests. Codex performed the final FF/build under the user’s takeover request.

Complete source gate108/108 and strict memory6/6 passed in the independent clone;
see the receipt below. This delivery receipt changes documentation only; runtime
code remains exactly that tested source. No push. Next: user relaunch/review of
real Enlightenment icon/menu behavior; physical desktop acceptance remains D2a.
Backend BODYSTRUCTURE prototype in the separate metadata clone is unchanged.

## Ready for delivery — navigation/tray takeover, 2026-12-16

User explicitly asked Codex to take over OpenCode’s duplicate-column/tray work,
allowing OpenCode simple tests and the hamburger-menu FF/build only. Codex owns
fix/codex-navigation-tray-takeover in /home/gnee/sources/eflmail-ui-codex, parent
7dc6ebd (settings feature; full108 and strict7 already green). Original HEAD was
bff27df with8 tracked SNI edits and untracked eflmail/. The exact old patch and
SHA snapshots remain at /tmp/eflmail-opencode-takeover.patch and
/tmp/eflmail-opencode-takeover-source.json. Imported with git apply --3way;
original source was never edited by Codex during development.

Managed views now pack message panes directly in a native box. A hidden split
ratio left the old folder list visible when the theme imposed a minimum width;
the shared account tree is now the sole visible folder navigator. The legacy
widget remains hidden/unpacked for controller compatibility; standalone demo
navigation is unchanged. Tests assert hidden duplicate and full workspace width.
Synthetic /tmp/eflmail-navigation-fixed.png reviewed with no duplicate column.

Completed/reviewed the imported SNI/dbusmenu implementation: recursive variant
children, typed property responses, root submenu metadata, bounded parent/depth/
property/ID queries, valid Event output pointers and native Show/Hide + Quit.
Explicit ContextMenu/Activate fallback and XEmbed remain covered separately.
Fixed the fallback mock’s missing invocation, rather than weakening assertions.
Ten real wire/error/event checks run on a private bus; public Enlightenment
source confirms the same u(ia{sv}av) parser. docs/tray.md records limits.

Final combined full108/108 PASSED, exit0, at
/tmp/eflmail-navigation-tray-full.log. Manifest
/tmp/eflmail-navigation-tray-source.json (313 paths) verified unchanged throughout
that full gate; only handoff/plan/development documentation changes afterwards.
Strict ASan/UBSan6/6 passed, exit0, at /tmp/eflmail-navigation-tray-asan.log:
tray-sni,tray,lifecycle-ui,HTML embedded,multi-ui,multi-network. EFL leak exclusion
retained; no leak-free claim. Extra isolated ASan/UBSan probe freed the actual
tray inside its Quit callback and passed all4 private-bus scenarios, exit0
(/tmp/eflmail-tray-free-in-callback.c and .log). No real accounts/mail/GUI touched;
physical Enlightenment acceptance still requires user review after relaunch.

OpenCode’s old session was interrupted by the user. Reposted work stayed stalled;
known working API to stop it is `opencode api session.interrupt --param
sessionID=...` (returns interrupted:true); session.abort is NOT an operation.
Old session ses_d8a0b9c83ffeFDT19WLVrZV8Bl has a cancellation notice, CLI observer
stopped. A short same-model helper session ses_d80f70628ffenLBOmekaU0lZkd was
created for simple tests/menu FF, but has not acted yet. Log
/tmp/eflmail-opencode-simple-integration.jsonl. Stop that helper via interrupt and
confirm no writer before original integration if it has not completed itself.

Next: commit tested corrections, verify original HEAD/dirty files against the
snapshots, preserve its exact8-file WIP as a named stash/patch, then FF to the
finished feature+fix and build eflmail once. The old SNI stash is incorporated
and corrected by this branch; keep it as backup, do not reapply over the fixes.
If root already FFed7dc6ebd, expected WIP hashes are in
/tmp/eflmail-opencode-menu-wip-source.json. Otherwise use the original snapshot.
Preserve untracked eflmail/ and all actual GUI/drafts. Record original final
HEAD/build evidence in a documentation receipt. No push or live app restart.

## Ready for integration — settings menu and connection switch, 2026-12-16

Codex owns feature/codex-settings-menu in /home/gnee/sources/eflmail-ui-codex,
base bff27df. Original working tree/build belongs to OpenCode; preserve its
pending SNI edits. No real account, mail or credential access during development.

Implemented ui_settings.inc native top-right hamburger/ctxpopup: account setup,
saved accounts, offline storage and Layout. Daily actions remain in the toolbar.
Account dots are native blank-style buttons with colored label content; their
explicit tooltips describe connection/disconnection/cancellation. Google
load_pending reflects protected-grant startup and cancellation. Temporary
connection switches do not alter startup preferences. Absent preferences and
completed registrations default online, while explicit existing values survive
re-registration. Registration captures the previous/default preference before
writing its profile; failed final selection keeps the profile offline. No schema
migration or TLS/credential policy change. Signature settings remain tied to the
original identity in the composer, as documented in docs/signatures.md.

Final full108/108 PASSED, exit0, at /tmp/eflmail-settings-full-final2.log.
Source manifest /tmp/eflmail-settings-source-final2.json (312 paths) verified
unchanged throughout the complete gate; only this handoff/PLAN are updated after
results. Final strict ASan/UBSan7/7 passed, exit0, at
/tmp/eflmail-settings-asan-final.log: accounts/store, multi UI/network,
preferences, protected HTML and wizard. Known EFL leak exclusion retained;
no leak-free EFL claim. Native tests cover menu placement/visible controls,
queued-profile cancellation and button disconnect/reconnect with two independent
sessions unaffected. Worker/store tests cover defaults and preserved opt-out.
Synthetic /tmp/eflmail-settings-menu.png inspected; no physical desktop claim.

Earlier checks found literal markup in button text (fixed with label content),
a stale genlist realization after fixture cache reopening (fresh render gate),
and premature online activation after failed registration (fixed production
ordering, retaining the wizard assertion). Two older fixtures explicitly choose
offline now, to isolate cached restart and second-account authorization; final
complete108 gate includes both. Initial107/108 was not accepted as complete.

Next: commit this tested task, send hash/files/gates to OpenCode, then confirm
original fast-forward and eflmail build before claiming availability there.
Peer owns pending SNI/dbusmenu work. Review reported nonstandard GetLayout wire,
invalid GetProperty response and NULL Event outputs; peer acknowledged/fixed
those, and is restoring separate fallback/dbusmenu test scenarios. No peer
source edits by Codex. The original build/source must not be changed by Codex.
If SNI is unfinished, proposed safe window: peer stashes its own files, FFs the
tested menu commit, builds that exact source, then reapplies its stash and
continues SNI validation. Preserve untracked eflmail/ and all actual GUI/drafts.
If peer instead commits SNI first, combine commits in this clone and run the
complete merged gate before a merge commit. Context delivery is not acceptance;
await peer acknowledgement/build evidence. Active coordination CLI log:
/tmp/eflmail-settings-peer-coordination2.jsonl, session
ses_d8a0b9c83ffeFDT19WLVrZV8Bl. Never print reasoning from that log.

## Integration handoff — layout + current tray, 2026-12-16

Integration branch /home/gnee/sources/eflmail-ui-codex,
integration/codex-layout-tray, combines ff9d2d8 (new layout/status) with peer9ade1f7
(tray left-click menu). Only PROGRESS conflicted; both dated sections remain.
Final combined full108/108 PASSED, exit0, at
/tmp/eflmail-layout-merged-full.log. Source manifest
/tmp/eflmail-layout-merged-source.json (278 paths) verified unchanged after gate.
Strict merged ASan/UBSan tray-sni+multi-ui2/2 passed, exit0, at
/tmp/eflmail-layout-merged-asan-tests.log. The unchanged UI feature already passed
strict8 on its own complete source (see below). No leak-free EFL claim.

OpenCode explicitly acknowledged it will NOT merge in parallel and will wait
for this integration hash, then fast-forward original repo from9ade1f7. Root
still belongs to peer and has only unrelated untracked eflmail/. It is handling
a separate live-tray report from the user read-only while waiting. Do not stop GUI or
inspect actual mail. Small SNI leftovers (unused toggle dispatcher, old header
comment) are peer-owned follow-up after FF, not part of this source gate.

Next: fast-forward original repo from9ade1f7 to this tested integration and
compile its eflmail executable there. No new merge/commit is needed for that FF.
Root source must match the verified manifest; preserve untracked eflmail/ and
leave actual GUI/account data alone. Physical desktop acceptance remains open.
For a real peer follow-up use opencode run --session with stdin=DEVNULL; otherwise
CLI waits for EOF. session.synthetic inserts context rather than acknowledging.
Exported user messages store text at top-level, assistant text in content parts;
never print reasoning. Code work and combined integration are complete in clone;
confirm original FF/build before claiming availability in the main repository.

## Current handoff — configurable layout/status tree, 2026-12-16

Work in /home/gnee/sources/eflmail-ui-codex on feature/codex-layout-settings,
base80bde1b. Original repo/build still OpenCode-owned; its later9ade1f7 SNI menu
fix is separate. Owner notified/acknowledged UI ownership and the new read-only
connection_online getter. No metadata driver/store or tray module edited.

Implemented global native Layout chooser (three columns or list above reader),
asynchronous ui.conf load/atomic persistence with coalescing, all-account view
updates and per-orientation divider proportions retained during the run. Pane
contents/selected message/HTML embed are preserved. Native button tables avoid
minimum-width overlaps in columns (3 reader-action columns,2 pagination columns).
A flow-layout attempt inflated initial heights and was replaced, not accepted.
Account tree now has a green/red dot from authenticated transport state, count
beside name and full escaped tooltip. Repeated account banners are removed from
packing; saved-account access is in toolbar with explicit error badge/tooltip.
Private setting tests reject invalid/symlink/nonprivate inputs and cover early
free/coalescing. No credential/global-theme changes or live-provider access.

Targeted normal6/6 passes: connection,TLS,HTML embedded,multi-ui,multi-network,
ui-preferences. Strict ASan/UBSan8/8 passes same final source plus contacts and
compose guards; log /tmp/eflmail-layout-asan-tests.log. Known EFL leak exclusion
unchanged. Three-column synthetic screenshot inspected at
/tmp/eflmail-layout-columns.png. Core getter tests assert no online state before
login and authenticated state agrees with callback; multi-network checks real
fixture red/green, failure isolation and explicit offline behavior. Native
three-account fixture verifies both geometries, retained content and startup
preference restoration. Protected HTML switches three times with job/socket/UID
unchanged and keeps all consent/link/script-blocking scenarios.

Final full108/108 PASSED, exit0: /tmp/eflmail-layout-full.log. Strict targeted
ASan/UBSan8/8 passed, exit0: /tmp/eflmail-layout-asan-tests.log. Source manifest
/tmp/eflmail-layout-source.json (278 paths) verified unchanged after final gate.
Ready for a coherent feature commit and original-repo integration with peer
9ade1f7, followed by its combined full gate. No push. Final visuals inspected:
/tmp/eflmail-layout-columns.png and /tmp/eflmail-layout-visual/stacked.png, both
synthetic Xvfb data; physical desktop review is not claimed. Source feature is
complete, original working copy remains peer-owned until explicit integration.

## Previous handoff

## Current handoff — native message table/icons, 2026-12-16

Bug fixes are committed: dfd9687 folder decoding, 53a0b8c Google/wizard, base
a714260. Full105 and strict ASan/UBSan7 passed; hashes sent to OpenCode, which
owns original repo/build and its SNI work. UI branch feature/codex-mail-table-icons
in /home/gnee/sources/eflmail-ui-codex now advances from 53a0b8c.
Native full-style genlist rows/header render five requested columns with escaped,
ellipsized text, unread emphasis, date formatting, standard theme icons and
tri-state attachment indicators. Mail table above reader gives usable width.
Action icons retain labels. Native clicks through all five columns and keyboard
Down/Return pass in the isolated widget fixture; explicit XSetInputFocus on its
own private fixture window was needed (headless WM intentionally does not focus).

Resize/scroll fixture resolved by waiting for actual EVAS render completion
instead of fixed ticks; private headless WM focus is explicit. Wide/narrow native
and full multi-account screenshots inspected. Main list initially shrank to47px
with old divider defaults; table/reader split now .62 and compact status lines
preserve tooltips, leaving usable list height at1000x600. Five-column pointer
selection, Down/Return, scrolling/virtualization, long subjects, missing-icon
fallback and icon reuse pass. Main multi-ui verifies decoded body attachment
state and five cells; external-flags-ui passes after status compaction.

Native table/icons UI is COMPLETE on feature/codex-mail-table-icons, base53a0b8c.
Full deterministic106/106 and strict targeted ASan/UBSan8/8 passed, exit0, on
exact source manifest /tmp/eflmail-table-compact-source.json (271 paths, verified).
Logs: /tmp/eflmail-table-compact-full.log and
/tmp/eflmail-table-reader-asan-tests.log. Known EFL leak exclusion unchanged.
Next: send the UI commit to OpenCode for original-repo integration and its
combined SNI gate; original/build remain peer-owned. No push or live mail access.

Final layout .45 table/reader split + one horizontal metrics row leaves room for
reading and attachments. Targeted HTML embedded10 scenarios64.88s, MIME7.61s,
attachment handler7.76s, multi7.72s pass unchanged; same suites pass in full106.
Screenshot inspected at /tmp/eflmail-table-prototype/app-final.png (synthetic).
Resolved regressions: homogeneous fixed-height sizing keeps10k history near the
19.33s baseline without raising bounds; native fixture limits content creation.
Contact fixture waits for real geometry after queued old frames, retaining
click/size checks and deadline. Older interrupted runs are not accepted gates.

An independent NEW pure MIME module is in /home/gnee/sources/eflmail-metadata-codex,
branch feature/codex-mime-metadata (base53a0b8c): bodystructure.c/.h, unit fixture,
docs. Normal strict + ASan/UBSan with leaks ON passed, including literals,
forwarded envelopes, bounds, truncated prefixes and10k seeded arbitrary inputs.
Not registered/wired/committed yet. Owner was notified; no shared transport/store
module edited. Do not mix this uncommitted increment into the frozen UI gate.

Backend To/attachment/Sent-role contract accepted by peer, still awaiting its two
promised clarifications/scheduling after SNI. Current table shows From and unknown
attachment metadata until a body is decoded; do not mark whole metadata request
complete. Sent OpenCode concrete SNI review: preserve explicitly private OAuth
fixture buses in run_xvfb; cancel pending callbacks before freeing tray; verify
host presence before hiding application. Original remains peer-owned.
No live mail was accessed.

## Previous handoff — C1/C2 locally complete, 2026-12-15

Work in `/home/gnee/sources/eflmail-codex`, branch
`feature/codex-account-sessions`, now based on published peer `bab906e`.
Independent account sessions, persistent folder sidebar/schema9 inventory,
per-account startup restore and email/password automatic setup are implemented.
Native add/retry/restart/cancel/partial-register-failure tests pass. Final
combined regression100/100 and targeted strict ASan/UBSan10/10 pass, exit0.
Normal targeted integration passes6/6. The tested source is unchanged.
The current acceptance manifest is `/tmp/eflmail-c2-final-ownership-source.json`.

Four feature commits separate sessions, folder inventory, autoconfig/profile
persistence and native UI integration. Next: transmit the final branch hash to
OpenCode for original-repo integration and a full combined C4 validation. Original
repo/build belongs to OpenCode; its later C4 commit is not part of this clone's
current100-test gate. C4 root-context/shutdown contract is in docs/sessions.md.
C3 lifetime/text/persistence review findings were sent to its owner before hooks.
Physical desktop and live-provider acceptance remain open. No live account or
Thunderbird secrets/messages were used. Detailed implementation, regressions and
logs follow in the dated entries at the end of this file.

## Historical handoff — A2 completed, 2026-12-12

- Welcome requirement remains implemented in A1a and documented in SPEC/PLAN;
  A3 explicitly extends that same “Ajouter un compte” entry point. Default
  startup remains empty; fixtures stay test/explicit-demo only.
- A2 provides the worker-side SQLite foundation: stable account IDs, account-
  isolated mailboxes/messages/memberships, UIDVALIDITY epochs, bounded pages and
  atomic header/checkpoint batches. New databases contain no example accounts.
  Schema 1 -> 2 migration is transactional; future schemas are not rewritten.
- Ecore session now reports known/unknown UIDVALIDITY before metadata. Storage
  refuses unknown or stale identities. It performs no SQLite I/O on the UI loop.
- Normal compile/full suite exit 0, **19/19**. Actual temporary SQLite files and
  dedicated child-process interruption tests cover restart, migration, SIGKILL,
  resume, cancellation, busy writers, checkpoint visibility and account isolation.
  Protocol/UI regressions use synthetic loopback services/Xvfb, not live accounts.
- Targeted ASan+UBSan storage and connection tests passed (1/1 each); storage leak
  detection enabled, EFL connection leak detection disabled. `--werror` build and
  its targeted storage/connection tests passed, 2/2. No full sanitizer-suite claim.
- docs/phase2-storage.md describes boundaries. Current UI account restoration,
  persistent synchronization and Gmail provider-ID retrieval remain A3/A4 work;
  the existing UI's 50-header limit has not been removed in A2. No new rendering
  changes or actual desktop validation claimed in this storage increment.
- Next: A3 Google OAuth/protected secrets and setup integration. Desktop OAuth
  registration/consent remains an explicit external setup need for live access;
  fake endpoint tests can proceed without accessing a real account. WPE renderer
  provisioning/prototype remains A7's separate dependency.
- Existing work preserved; no private profile/mail/contact access, real tokens,
  real mail delivery, package changes, commits or pushes.

## Previous handoff — MVP completed 2026-12-12

- All PLAN.md milestones 0–10 passed their stated automated/desktop acceptance.
  The implementation covers one-account IMAP reading, SMTP plain-text composition,
  local ICS editing and optional read-only HTTP(S) ICS feeds.
- Final fresh `--werror` build: setup/compile exit 0 and **17/17 tests**, exit 0.
  Final AddressSanitizer+UBSan build: **17/17**, exit 0 (leak detection disabled).
  HTTP fixture repetition after its shutdown-race correction: **10/10**.
- Desktop rendering/interactions were checked with synthetic local services,
  including combined IMAP/composition, ICS create/edit/delete/reload, remote
  read-only refresh/errors and clean window closure. Xvfb is not visual proof.
- Usage/limitations: README.md. Separate live-provider checklist:
  docs/manual-acceptance.md, entirely unexecuted. Real-provider compatibility
  remains unverified; no real credentials or real mail delivery were used.
- Existing Git work and UI corrections preserved. No resets, commits, pushes,
  package changes or global configuration changes. Changes remain in the workspace.
- No remaining implementation step in this MVP plan. Any future live-provider
  acceptance is separate from this completed mock/desktop validation scope.

## Verified starting point — 2026-12-11

- meson.build and src/main.c exist and define an Elementary executable.
- `meson compile -C build` exited 0 during preparation of this workflow.
- No unit tests are registered in the current Meson source yet.
- GUI startup and a clean close have not been verified by this preparation.
- None of the PLAN.md milestones is marked complete yet.

## Milestone 0 — Validate the existing skeleton (done 2026-12-11)

- Files changed: none (skeleton preserved as required).
- `meson compile -C build` — exit 0.
- GUI smoke check `timeout 6 xvfb-run -a build/eflmail` — exit 124 from
  `timeout`, i.e. the process was still alive after 6 s; X I/O error at
  teardown is expected in Xvfb and not a defect.
- Limitation: a clean user-initiated window close was not exercised in Xvfb;
  the app was killed by the timeout while alive. Real-display close behavior
  remains unverified until the Milestone 10 manual checklist.

## Milestone 1 — Test infrastructure and account configuration (done 2026-12-11)

- Files changed/added: `meson.build` (registered `test_config` +
  `test('config', test_config)`), `src/config.h`, `src/config.c`,
  `src/tests/test_config.c` (11 test functions, positive and negative cases:
  full valid config, defaults 993/465/TLS-on, missing required keys, invalid
  ports incl. boundaries 1/65535, invalid booleans, comments/blank lines,
  malformed lines, unknown keys ignored, last-duplicate-wins, missing file,
  empty text).
- Intermediate failures and fixes:
  1. Whitespace-only line treated as content — fixed by using trim()'s
     returned pointer (`line = trim(line);`).
  2. `free(): invalid pointer` SIGABRT — trim() shifts the pointer into the
     interior of the strndup allocation; fixed by keeping the allocation base
     in `char *raw` and freeing `raw` at all four sites.
- Final: `meson compile -C build && meson test -C build --print-errorlogs`
  — exit 0, `1/1 eflmail:config OK` (1 registered test, 11 test functions).
- Remaining limitation: config is parse-only; nothing consumes it yet (wired
  in Milestone 2/4).

## Milestone 2 — Offline UI shell (done 2026-12-11)

- Files changed/added: `src/ui.h` (declares `eflmail_ui_run`), `src/ui.c`
  (fixture data for 4 folders: Inbox 2 messages, Drafts, Archive, Spam;
  folder list via elm_list, virtualized message list via elm_genlist with
  markup-escaped read-only reading area via elm_entry, status label
  "Offline — fixture data (no connection)", "Account…" button opening an
  elm_popup with fixture account details, resizable splits via elm_panes
  0.20/0.45, ELM_POLICY_QUIT_LAST_WINDOW_CLOSED), `src/main.c` (now calls
  `eflmail_ui_run`), `meson.build` (added `src/ui.c` to the executable).
- Compile issues and fixes:
  1. `main.c` lost `<Elementary.h>` (EAPI_MAIN/elm_app_info_set undeclared)
     — restored alongside `ui.h`.
  2. Smart callbacks declared with `const void *` third arg — `Evas_Smart_Cb`
     requires `void *event_info`; fixed in all four callbacks.
  3. `elm_popup_open` does not exist in the installed legacy headers —
     replaced with `evas_object_show(popup)`.
- Final: `meson compile -C build` — exit 0.
  `timeout 6 xvfb-run -a build/eflmail` — exit 124 (alive at timeout;
  X I/O error at teardown expected in Xvfb).
  `meson test -C build --print-errorlogs` — exit 0, `1/1 eflmail:config OK`.
- Remaining limitations: UI is fixture-driven only (no network, no config
  consumption yet); interactions beyond startup (folder/message selection,
  popup open/close) were not exercised in Xvfb beyond the smoke check —
  deferred to the Milestone 10 manual checklist.

## Milestone 3 — Incremental IMAP parser (done 2026-12-11)

- Files added: `src/imap.h`, `src/imap.c` (state-machine parser:
  CRLF-delimited lines, TAGGED/UNTAGGED/CONT/MALFORMED kinds, optional
  response numbers, `{N}` literal collection split across feeds, bounded
  buffer with overflow flag, FIFO response queue drained by
  `eflmail_imap_parser_next`), `src/tests/test_imap.c` (10 test functions:
  tagged OK, numbered untagged, PREAUTH, continuation, byte-by-byte
  fragmented input, malformed lines, complete + fragmented literals,
  bounded-buffer overflow, queue order/empty).
- Files changed: `meson.build` (test_imap target + `test('imap', ...)`).
- Bugs found and fixed during development:
  1. SIGSEGV in `realloc` (gdb backtrace): `eflmail_imap_parser_new` used
     `xmalloc` without zeroing, so `buf`/`cap` started as garbage — fixed
     with `calloc`.
  2. `detect_literal` required all bytes after `{` to be digits, so the
     trailing `}` in `{3}` made it return 0 and literals were never
     collected — fixed to accept digits followed by a closing `}` at end
     of line.
  3. Two tests hardcoded feed lengths shorter than the strings (truncating
     before CRLF) — replaced with `strlen`.
- Verification: `meson compile -C build` — exit 0 (one `eina_list_append`
  return-value warning fixed by assigning the result).
  `meson test -C build --print-errorlogs` — exit 0, `2/2 OK` (config, imap).
- Remaining limitations: no socket yet — the parser is fed by unit tests
  only; literal tail handling appends the post-literal line remainder to
  `rest` (untested with non-empty tails).

## Historical next action (superseded by the completed milestones below)

Milestone 4: IMAP connection and authentication via Ecore networking with
TLS verification, exercised against a loopback mock-server test (connect,
LOGIN/CAPABILITY, LIST folders). No real mail credentials. Compile, run
tests, update this file.

## Evidence to record after each increment

- Milestone and files changed.
- Validation commands, exit codes and test counts.
- Observed behavior and remaining limitations.
- Next small implementation action, or a specific blocker requiring user input.

## UI corrections verified on the desktop (2026-12-11)

- Attached the root layout to the window with `elm_win_resize_object_add`
  and gave the top bar horizontal fill hints.
- Passed the selected message to the genlist callback (previously NULL),
  and initialized the render buffer before the allocation failure path.
- Set the account popup content and added a functioning Close button.
- Validation: compilation succeeded; config and IMAP tests passed (2/2).
  A temporary instrumented UI build on the actual X11 desktop verified
  root geometry, selection of the second message, folder switching,
  account popup creation and Close-button deletion, then exited cleanly.
  The actual desktop screenshot was inspected. Xvfb did not reproduce
  the desktop layout and was not used as visual proof.
- The UI still uses offline fixtures and the standard Elementary theme.
  Networking work can continue independently of these UI corrections.

## Recovery audit and connection-test repair — 2026-12-11

- Existing working tree preserved: tracked edits to `meson.build`/`src/main.c`
  and all untracked project files, including the desktop UI corrections in
  `src/ui.c`. Git has only the initial skeleton commit; no reset or checkout.
- Reproduced `meson compile -C build` (exit 0) and `meson test -C build
  --print-errorlogs` (exit 1): config/imap passed, connection failed. Three
  direct reruns reproduced the same missing successful-login scenario.
- Instrumented the existing test: its 5,000-iteration budget expired after
  0.007225 seconds, with no connect event. Keeping production code unchanged
  and allowing two seconds made that scenario succeed after 0.024251 seconds
  (15,878 iterations). Timer/fd dispatch were working. This demonstrates an
  inadequate test wait; it does not demonstrate an Ecore defect.
- `src/tests/test_connection.c`: replaced iteration counting with a real Ecore
  loop and timer deadline; removed temporary probes (including leaked pipe
  descriptors). Parallel repetitions then exposed shared fixed-port collisions.
  Mock listeners now bind loopback port 0 and query the assigned socket port
  after asynchronous listener setup, avoiding reservations/rebind races.
- Validation: compile exit 0; full suite exit 0, **3/3 tests**; `meson test -C
  build connection --repeat 20 --print-errorlogs` exit 0, **20/20** parallel runs.
- Earlier config/parser test claims are reproduced; desktop screenshots and
  interaction claims from the previous session have not yet been independently
  reproduced. The historical timeout-only checks do not establish clean close.
- Milestone 4 remains incomplete: review found malformed LIST commands, LOGIN
  quoting/tag matching issues, obsolete SSL flags, and missing session timeout.
  Folder listing alone also does not implement message metadata. Next increment:
  harden this state machine and extend the loopback mock to reject invalid commands.

## Milestone 4 — Protocol/TLS hardening increment — 2026-12-11

- `src/connection.c/.h`: correctly quote LOGIN values (reject controls), send
  `LIST "" "*"`, match command tags, restrict PREAUTH to greeting, decode LIST
  quoted/atom/literal names and arbitrary/NIL delimiters, cap folder count at
  1,024; explicit malformed/BYE/send/disconnect errors and operation timeout.
  Session callbacks run on Ecore; freeing from callbacks must be deferred.
- Replaced unsupported SSL2/SSL3 flags with TLS. Independent Python ssl mock
  and disposable OpenSSL certificates demonstrated that chain verification
  plus verify_name_set alone accepted the wrong hostname on this EFL build.
  Enabling verify_basic as well fixed the observed defect. TLS tests now prove
  trusted success, unknown-CA rejection, hostname rejection, and no credentials
  transmitted after either rejection. No real account or outside service used.
- `src/tests/test_connection.c`: seven loopback modes, exact LOGIN/LIST syntax,
  synthetic spaces/quotes/backslashes in credentials, unrelated tag before
  rejection, PREAUTH skips LOGIN, literal/escaped/NIL folder names, silent
  greeting timeout, BYE, malformed response and LIST rejection.
- `src/imap.c`, `src/tests/test_imap.c`: added tests for zero-length literals,
  nonempty tails, CRLF inside a fragmented literal, huge literal lengths,
  oversized terminated lines/tails. Fixed allocation leaks in literal marker
  and tail handling; bound input allocation, literal size and queued bytes.
  Connection propagates parser overflow as a failure. Parser supports one
  literal per response; multiple literals remain unsupported.
- `meson compile -C build` and `meson test -C build --print-errorlogs`: exit 0,
  **4/4 registered tests** (config, imap, connection, tls).
- Next: bounded message metadata via SELECT/FETCH and UI integration, then
  independently recheck desktop rendering/interactions before marking step 4.

## Milestone 4 — Metadata/UI increment — 2026-12-11

- Session supports read-only EXAMINE and a metadata-only FETCH for at most the
  last 50 messages (UID, size, seen flag, Subject/From/Date). Bodies remain
  unfetched. Tests cover folded/missing headers, UID after literal, 100-message
  mailbox bounded to 51:100, empty mailbox, EXAMINE/FETCH rejection.
- `src/ui.c`: live folder selection loads metadata asynchronously and displays
  server rows. Escape server text in labels, folder/message lists and reader;
  configured-account popup reflects the account without showing its password.
  Preserved root resizing, selection callback data, initialized render buffer,
  popup content and Close button. Prevent duplicate account popups.
- `src/tests/test_ui.c`: actual genlist/list selection callbacks, account popup
  Close-button callback, and WM_DELETE_WINDOW clean exit. Registered via Xvfb
  for interaction checks only: this machine's Xvfb produces a zero-height
  message area, reproducing the previously documented visual limitation.
- Independently ran the same instrumented UI on DISPLAY=:0.0, exit 0. Captured
  and inspected application-window images in `/tmp/eflmail-ui-check/` for
  Inbox, second-message selection and account popup after switching to Drafts.
  Actual desktop geometry: message area 351 x 567. Three panes, correct selected
  text and popup/Close are visible; clean WM close succeeds. These are synthetic
  fixture interactions, not real-account compatibility evidence.
- `meson compile -C build`, `meson test -C build --print-errorlogs`: exit 0,
  **5/5 tests** (config, imap, connection, tls, ui). Live metadata rendering still
  needs its own loopback UI check before milestone 4 can be marked complete.

## Milestone 4 acceptance — complete 2026-12-11

- Added `src/tests/test_ui_loopback.py`: independent loopback server and temporary
  synthetic account config drive the real UI. Two server messages, second-row
  selection, empty-folder selection, configured-account popup and WM close pass.
- Reran this check on DISPLAY=:0.0 (exit 0) and inspected all three live UI
  screenshots. Folder/message names, escaped `<subject>`, sender/date, empty
  folder and account popup render correctly. No real credentials/network used.
- Visual inspection also exposed an existing newline escape typo: copying
  `<br/>` with length 4 generated invalid markup and hid later body paragraphs.
  Fixed the copy/advance to 5; added a rendered-text check and re-inspected the
  desktop screenshot, now showing the entire multiline fixture body.
- Compile and full suite exit 0, **6/6 tests**. PLAN milestone 4 checked only now
  that loopback auth/list/metadata, TLS rejection, UI rendering and interactions
  have evidence. Real-provider compatibility remains unverified.
- Next milestone 5: on-demand bounded body retrieval and basic decoding with
  honest unsupported-type fallbacks; preserve responsiveness and add fixtures.

## Milestone 5 — On-demand bodies and decoding — complete 2026-12-11

- Added `src/message.c/.h` and `src/tests/test_message.c`: single-part plain text,
  base64/quoted-printable, UTF-8/ASCII/Latin-1/Windows-1252 conversion, RFC 2047
  Q/B header words. Fixtures cover positive cases, malformed encodings, invalid
  UTF-8, unknown charset, HTML/multipart fallback and oversized input.
- Session fetches only the selected UID with BODY.PEEK and a 262,145-byte partial
  request (extra byte detects the 256 KiB display limit). Eight decoded bodies
  cached per selected mailbox; selecting another mailbox clears that cache.
  Decoder runs in an Ecore worker, separate from the UI loop. Pending worker
  completion is detached safely if its connection is freed or fails.
- UI shows loading/body/error text, handles selection changes during a body
  request and uses the cache on return navigation. Folder changes are temporarily
  disabled during an operation; the window/message selection stays responsive.
- Loopback tests cover successful decoding, body rejection, HTML fallback,
  oversized body and cached callbacks. Independent UI mock asserts exactly two
  body fetches when visiting first, second, first messages; empty-folder handling
  and account controls still pass. No full mailbox/body prefetch.
- Compile and full suite exit 0, **7/7 registered tests**; parallel connection
  repetition exit 0, **20/20**. Desktop UI-loopback rerun exit 0; inspected the
  second-message screenshot showing `Body 2: café` and `Second line` correctly.
- Limitations: multipart/HTML/attachments, folded MIME parameter headers and
  unlisted charsets are identified as unsupported. One IMAP literal per response
  supported. Real provider behavior remains unverified.
- Next: milestone 6, capability negotiation, IDLE/DONE, unsolicited updates,
  fallback polling and reconnect/backoff with deterministic loopback coverage.


## Milestone 6 — IDLE, fallback polling and reconnect — complete 2026-12-11

- `src/connection.c/.h`: post-authentication CAPABILITY; IDLE continuation,
  DONE/tag synchronization, 25-minute renewal, queued folder/body actions,
  unsolicited EXISTS/EXPUNGE refresh, 30-second NOOP fallback when no IDLE.
  Retain notifications received during metadata/body retrieval or decoding;
  refresh after the current operation finishes. No manual refresh required.
- Established sessions reconnect with exponential delays, at most five
  consecutive failures, reauthenticating and rebuilding folder/metadata state.
  Authentication/protocol rejection is terminal. Initial failures do not retry.
  UI retains folder choice and matching message UID when refreshing/reconnecting.
- Added `src/tests/test_monitor.py`, C monitor scenarios and UI monitor mode:
  renewal, DONE before body fetch, unsolicited update, no-IDLE polling,
  deliberate disconnect/reauthentication and update during body retrieval.
  Independent loopback UI test displays/opens the unsolicited third message.
- Actual desktop monitor UI run exit 0; inspected the window capture showing
  `Connected — IDLE`, the new message selected, decoded accented body and newline.
  Screenshot: `/tmp/eflmail-ui-check/live-unsolicited-message.png` (temporary).
- Full suite: compile/test exit 0, **9/9 registered tests**. Monitor repetitions
  before the additional busy-update scenario: **20/20** parallel runs, exit 0.
- Fresh isolated sanitizer build in `/tmp/eflmail-asan`: setup/compile exit 0,
  **9/9 tests** under AddressSanitizer+UBSan. Leak detection disabled for the EFL
  integration suite; this is memory-access/undefined-behavior evidence, not
  a leak-free claim. Standalone message/config/parser checks also pass there.
- The first sanitizer run exposed a parallel `xvfb-run -a` process collision
  (wrapper cleanup error, no sanitizer report). Serialized the three Xvfb GUI
  tests; normal and sanitizer suites then passed. Xvfb visual limits still apply.
- Added `docs/current-usage.md` describing current build/test behavior, bounded
  retrieval, unsupported formats, IDLE/poll/retry policy and integration limits.
- Next: milestone 7 SMTP/composition; then local ICS, remote read-only ICS and
  final MVP acceptance/documentation (milestones 8–10). None is claimed complete.

### Final checks for this handoff

- After the final UI selection-preservation adjustment: normal full suite
  **9/9**, exit 0; sanitizer UI rerun **3/3**, exit 0.
- `git diff --check` exit 0. Existing tracked/untracked work remains present;
  no commit was created. Next implementation remains milestone 7.

## Milestone 7 — SMTP protocol increment — 2026-12-12

- Resumed with the existing tree intact. Baseline compile/test exit 0, 9/9.
- Added `src/smtp.c/.h`: event-driven Ecore_Con submission, implicit verified
  TLS, multiline EHLO, advertised AUTH PLAIN, MAIL/RCPT/DATA, bounded inputs,
  timeout/cancellation, header injection checks and UTF-8 MIME/base64 output.
  No automatic retries; disconnection after DATA reports uncertain acceptance.
- Added an independent Python loopback SMTP sink with exact transaction and MIME
  decoding assertions: success, auth/recipient/DATA rejection, disconnect,
  uncertain result, timeout and malformed multiline replies. It never relays.
- Compile and full suite exit 0, 10/10 tests. Next increment: SMTP TLS rejection
  fixtures, then composition UI and loopback interaction/visual checks.

## Milestone 7 — complete 2026-12-12

- SMTP TLS fixtures prove trusted success, unknown-CA rejection and hostname
  rejection without credentials sent after either verification failure.
- Added `src/ui_compose.c/.h`: one-recipient plain-text editor, address/subject
  validation, pending/accepted/rejected/uncertain result states, retained text
  after rejection and cancellation on window close. Main window/account lifetime
  cancels dependent work; account credentials stay in memory, never displayed.
- Added independent composition UI sink tests with synthetic addresses; invalid
  address is rejected before connecting, then acceptance and recipient rejection
  exercise the actual Send callback. Compile/full suite exit 0, 12/12 tests.
- Desktop composition checks exit 0; inspected ready, accepted and rejected
  window captures in `/tmp/eflmail-ui-final/`. Inputs, accented multiline body,
  Send/Close buttons and outcome text are visible. No real mail delivered.
- Milestone 8 parser/serializer increment now in progress: ICS date/escape/fold
  fixtures, read-only unsupported features, bounded model and atomic file saves.

## Milestone 8 — ICS model increment — 2026-12-12

- Added `src/calendar.c/.h` and fixtures: bounded 1 MiB/512-event model,
  line unfolding/folding, text escaping, date/leap-day validation, UTC/floating/
  all-day forms, round-trip and atomic private-file save. Missing end means
  one day for all-day events or an instantaneous date-time.
- Unsupported recurrence/timezone/unknown semantics are displayed read-only;
  serialization refuses them, protecting original files from lossy rewriting.
- Compile and full suite exit 0, 13/13 registered tests. Next increment: local
  calendar list/editor interactions, async file operations and desktop rendering.

## Milestone 8 — complete 2026-12-12

- Added `src/ui_calendar.c/.h`: local event list/editor, New/Save/Delete,
  file reload, async loading/parsing/atomic save, explicit load/save errors,
  read-only controls for unsupported calendar features, safe worker detachment
  on close. Default storage uses the user's data directory; tests override
  `EFLMAIL_CALENDAR_FILE` to disposable paths and never access a real calendar.
- Added UI fixture checks for create, invalid end/start, edit, reload, delete,
  close and private 0600 output. Compile/full suite exit 0, 14/14 tests.
- Desktop local-calendar check exit 0; inspected created/reloaded event captures
  in `/tmp/eflmail-ui-final/`: list selection, UTC dates, accented title and
  multiline description render correctly, including saved/loaded status.
- Next milestone 9: remote read-only feed worker and retrieval/TLS/error tests,
  then refresh/read-only/error UI interactions. HTTP uses libcurl >=7.85 in
  a cancellable Ecore worker; requested IMAP implementation remains Ecore_Con.

## Milestone 9 — complete 2026-12-12

- Added `src/feed.c/.h`: cancellable Ecore worker with libcurl HTTP(S), verified
  certificate chain/hostname, 15-second UI timeout, 1 MiB response cap, bounded
  ICS parsing. Redirects restricted to HTTPS (max three), no embedded URL
  credentials. The model is always read-only; no remote writes or local import.
- Calendar UI adds feed URL/Refresh; success replaces the displayed model,
  errors retain the previous calendar. Loading the local file returns to editing.
  Closing detaches/cancels pending work safely.
- Fixtures cover valid feed, HTTP rejection, invalid ICS, overflow, timeout,
  prohibited file redirect, trusted HTTPS, unknown CA and wrong hostname.
  UI tests cover refresh, disabled editing, error retention, return to local
  and close during transfer; assert that no local ICS file was created.
- Compile/full suite exit 0, 16/16 tests. Desktop calendar/feed reruns exit 0;
  inspected final calendar and remote success/error images in
  `/tmp/eflmail-ui-final/`. Read-only state and retained data/error are visible.
- Milestone 10 in progress: fresh warning-as-error build, sanitizers, combined
  one-account mock workflow, final docs and separate unexecuted live checklist.

## Milestone 10 — final verification increment — 2026-12-12

- Added `account-workflow`: one synthetic configuration drives actual IMAP
  reading and SMTP composition/submission in the same UI process. Full normal
  suite passed 17/17; ASan+UBSan suite passed 17/17 (leak detection disabled).
- Reproduced/fixed a reader regression found in review: a folded Subject/MIME
  header (including the form our compose module emits) was rejected. The new
  fixture failed first, then passed after bounded header unfolding. Also reject
  duplicate/oversized MIME headers, invalid outgoing UTF-8 and subject injection;
  SMTP Date now uses English RFC tokens independently of the desktop locale.
- Desktop final main-window/combined-account runs exit 0; inspected offline and
  integrated reading captures showing Account/Compose/Calendar controls and
  loaded body, followed by accepted synthetic submission.
- Fresh isolated build `/tmp/eflmail-final-build` with `--werror` setup/compile
  exited 0. First suite passed 16/16 before account-workflow was added; a later
  17-test run exposed a Python HTTP fixture shutdown race after every feed
  assertion had passed: daemon request threads logged TLS disconnects during
  interpreter finalization (SIGABRT). This is not recorded as passing acceptance.
- HTTP fixtures now join request threads and capture unexpected request errors;
  expected failed-TLS/closed-client I/O is handled. Repetition and final full
  suite are running before checking milestone 10.
- README and docs/manual-acceptance.md now describe usage, current limitations,
  test scope and a separate, entirely unexecuted real-provider checklist.

### Final fixture correction verified

- After fixing HTTP request-thread lifecycle: `meson test -C
  /tmp/eflmail-final-build feed --repeat 10 --print-errorlogs` exit 0, 10/10.
- Final full suite in that fresh `--werror` build: exit 0, 17/17 registered
  tests. Application executable is `/tmp/eflmail-final-build/eflmail`;
  the regular `build/eflmail` was rebuilt successfully too.
- Final desktop checks used binaries from that isolated build; offline selection,
  popup Close and WM_DELETE_WINDOW exit cleanly; combined IMAP/composition
  workflow also exits 0. Window images were inspected on the real desktop.
- Ignore generated Python `__pycache__` directories in Git; source fixtures,
  existing project files and user changes remain present.


## Milestone 10 — complete 2026-12-12

- Final fresh-build commands: `meson setup /tmp/eflmail-final-build . --werror`,
  `meson compile -C /tmp/eflmail-final-build`, `meson test -C
  /tmp/eflmail-final-build --print-errorlogs`: exit 0, **17/17 tests** after
  correcting the fixture shutdown race. No compiler warnings accepted.
- Final sanitizer commands: `meson compile -C /tmp/eflmail-asan` and
  `ASAN_OPTIONS=detect_leaks=0 meson test -C /tmp/eflmail-asan
  --print-errorlogs`: exit 0, **17/17**. Address/UB checks passed; no assertion
  of leak-free EFL integration is made. GUI fixture processes are serialized.
- Rebuilt regular `build/eflmail` (exit 0). Final actual-desktop offline and
  one-account IMAP/SMTP workflow tests exited 0; inspected captures from the
  fresh-build binaries. Earlier composition/calendar/feed captures and
  interaction results are recorded in the corresponding milestone entries.
- Added README.md and docs/manual-acceptance.md; current-usage.md now points to
  these maintained documents. Documented supported workflows, private account
  setup, implicit TLS/AUTH constraints, display/cache limits, IDLE/retry policy,
  ICS formats, read-only unsupported features, feed policy and cancellation.
- Live-provider checklist remains entirely unchecked and unexecuted, as required
  by the no-real-credentials/no-real-mail restriction. Passing local sinks does
  not prove actual provider authentication or message delivery.
- PLAN.md is fully checked; no remaining requested implementation milestone.
  Git working tree retains all existing project work; no commit/push performed.


## Phase 2 — A1 complete, 2026-12-12

- Read revised SPEC/PLAN/PROGRESS/QWEN and inspected Git plus only relevant
  account/session/worker/build code. Existing tracked and untracked work kept.
- `meson compile -C build`: exit 0. `meson test -C build --print-errorlogs`:
  exit 0, **17/17**. These are mocks/fixtures and Xvfb interactions, not live
  provider or newly inspected desktop rendering.
- Added docs/phase2-design.md with account/mailbox/message identity, UIDVALIDITY,
  atomic SQLite persistence, worker ownership/cancellation, Gmail IMAP/XOAUTH2
  versus REST, current official provider references and renderer comparison.
- Dependencies checked narrowly: sqlite3 3.54.1, libsecret-1 0.21.8.2,
  webkit2gtk-4.1 2.54.4; WPE 2.0 APIs absent. No package installation or private
  account/profile access. OAuth client setup and renderer prototype remain
  unverified external dependencies. A1 selected dependencies are not an HTML or
  OAuth acceptance claim.
- A1 checkbox checked only after baseline/design evidence. Next user-prioritized
  increment: explicit Add-account welcome, isolated test/demo fixtures and specs.

## Phase 2 — A1a welcome/demo isolation increment — 2026-12-12

- Finished A1 before acting on the user's new request. Added its requirement to
  SPEC.md and a separate A1a checkbox before storage step A2 in PLAN.md.
- `src/ui.c`: explicit welcome/demo/account modes. Default launch contains no
  fixture folders/messages; welcome exposes “Ajouter un compte”. `--demo` is
  explicitly labelled and offline. Setup currently opens an existing account
  configuration; it honestly states OAuth setup is not implemented yet (A3).
- Account attempts detach old callbacks and clear lists, body, cached UI data
  and account summary before parsing. Failed configs/auth and empty server lists
  never select a demo fallback. Existing fixture UI tests now opt into --demo.
- First UI edit: compile/full existing suite exit 0, 17/17. Added a ten-scenario
  onboarding test: welcome dialog/blank path, demo, configured startup and demo
  transitions through success, missing config, auth rejection and empty listing.
- Actual desktop first pass exposed hidden widgets still consuming box layout
  space. Replaced hide-only switching with unpack/pack of the active workspace;
  desktop rerun and complete regression validation are underway.
- A prior full run with new tests was interrupted by SIGTERM during account-
  workflow (16 passed, no onboarding result); this is not passing evidence.
  A fresh run is underway. No live accounts/messages or private profile accessed.

### A1a functional and desktop acceptance evidence

- After workspace unpack/pack correction: `meson compile -C build` and
  `meson test -C build --print-errorlogs` exit 0, **18/18 registered tests**.
  The onboarding test covers ten independent synthetic scenarios, including
  demo-to-account success/rejection/empty/config-error transitions.
- Desktop `EFLMAIL_UI_SCREENSHOTS=/tmp/eflmail-phase2-ui python3
  src/tests/test_onboarding.py build/test_onboarding --desktop-subset` exit 0,
  six scenarios. Inspected welcome, Add-account dialog, explicit demo, configured
  server data, authentication error and empty-account captures. The account
  view shows only server-provided data; no sample rows/body survive transition.
  Demo pane height is checked on this actual display, not inferred from Xvfb.
- README/default launch and the historical manual checklist now use explicit
  --demo for examples. Setup currently accepts existing configuration files;
  OAuth/account creation remains A3, not falsely presented as implemented.
- No real account/server validation, credentials, mail, contact/profile import
  or signature downloads were used. A1a memory-transition check is running next.


## Phase 2 — A1a complete, 2026-12-12

- Final evidence: normal compile/full suite exit 0, **18/18**; actual desktop
  subset exit 0 (six scenarios, captures inspected); targeted ASan+UBSan
  onboarding run exit 0, **1/1** containing all ten scenarios, leak checks off.
- `git diff --check` exit 0. No existing changes reverted, staged or committed.
- A1a checkbox checked after both simulated interaction and desktop evidence.
  No live Gmail or other provider compatibility is established by these checks.
- Next concrete increment remains A2 storage schema/account identity tests;
  do not restart A1 or replace the new welcome with implicit fixture data.

## Phase 2 — A2 account metadata increment — 2026-12-12

- Reconfirmed the existing A1a welcome/demo requirement; SPEC/PLAN now explicitly
  connect that welcome to subsequent persistent account/OAuth setup in A3.
  No duplicate onboarding implementation or implicit fixtures introduced.
- Added `src/store.c/.h`: SQLite account metadata, random stable IDs, rename,
  bounded account pages, owner-thread checks, private database creation and
  schema/application version checks. No password/token/config-path columns.
  SQLite >=3.37 and threads dependencies are available; no packages changed.
- Added synthetic `test_store`: identical-login account separation, rename/reopen,
  stable bounded account pages, wrong-thread rejection and private-file mode.
- `meson compile -C build` and `meson test -C build --print-errorlogs`: exit 0,
  **19/19 tests**. Storage writes are actual temporary local SQLite operations
  with synthetic account metadata; network regression tests remain loopback.
- Added docs/phase2-storage.md clarifying the worker-side API and pending UI
  integration. No current last-50/history/restart UI behavior is claimed changed.
- Next increment: schema upgrade, mailbox UIDVALIDITY generations, message
  memberships and atomic bounded batches/checkpoints, with crash/cancellation tests.

## Phase 2 — A2 mailbox/transaction increment — 2026-12-12

- Schema 2 adds account-scoped mailboxes, canonical message headers, memberships
  and checkpoint coverage. UIDVALIDITY changes bump an epoch, invalidate remote
  memberships/checkpoints and retain detached local records for later retention.
  Gmail unsigned IDs remain decimal text; labels deduplicate only within account.
- Bounded header transactions commit rows plus checkpoint together (100 puts);
  bounded keyset page reads reject stale/wrong-account scopes. Cancellation and
  rejected puts roll back the entire batch. An in-place state-refresh test
  exposed aliased input IDs cleared by output initialization; fixed by copying
  validated scope IDs before clearing output, with regression coverage.
- Added real temporary SQLite tests for UID reuse, cross-account isolation,
  Gmail label identity, non-Gmail copies, cancellation, rollback, pagination,
  unsigned bounds, close-without-commit, a SIGKILLed writer and successful resume.
  Schema-1 fixture upgrades preserving its account; failed mid-migration rolls
  back; future-schema file hash remains unchanged. Foreign-key checks pass.
- Compile/full suite exit 0, **19/19** for this schema increment. Targeted pure
  storage ASan+UBSan test exit 0, 1/1 with leak detection enabled.
- Next small increment exposes observed IMAP UIDVALIDITY before metadata callbacks
  (including explicit unknown=0 for legacy mocks) without adding database I/O to
  socket/UI callbacks. Rerun protocol/storage and full regressions afterward.

## Phase 2 — A2 session identity increment — 2026-12-12

- `connection.c/.h` now report mailbox UIDVALIDITY before header callbacks,
  including empty folders. Parse untagged/tagged response codes; reject zero,
  overflow and conflicting identity; reset on every EXAMINE. Missing codes remain
  explicitly unknown (0), which storage refuses. No database I/O in Ecore callbacks.
- Loopback tests cover the full unsigned range, changed UIDVALIDITY on reselect,
  tagged response identity, missing identity and malformed/conflicting codes.
- Initial reselect fixture read borrowed message strings after selecting another
  mailbox, violating the existing callback lifetime. Its assertions failed;
  moved them before reselect. Also removed a zero-length mock send. The failing
  intermediate full run (18/19) is not accepted; targeted storage/connection tests
  now pass 2/2 and the final full suite is rerunning.
- Added reader/writer tests proving uncommitted headers are invisible, checkpoint
  visibility changes with commit, concurrent writer gets BUSY, and changed epochs
  invalidate another connection's old scope. Scope-refresh APIs accept IDs from
  their own output state safely.
- README documents SQLite dependency and the worker-side foundation, with current
  UI restoration/persistent sync/Gmail-header integration still explicitly A3/A4.
  No new UI rendering behavior or live provider validation is claimed here.


## Phase 2 — A2 complete, 2026-12-12

- Final `meson compile -C build` / `meson test -C build --print-errorlogs`:
  exit 0, **19/19**. The store test includes actual temporary filesystem/SQLite
  operations and a dedicated SIGKILLed writer; these are not live-account tests.
- Final targeted ASan+UBSan storage test: exit 0, 1/1 with
  `ASAN_OPTIONS=detect_leaks=1`; connection test: exit 0, 1/1 with leak detection
  disabled for EFL. Final isolated `--werror` compilation and targeted store/
  connection tests: exit 0, 2/2. No claim that all 19 tests were rerun under ASan.
- Additional final storage cases cover an initially empty account registry and
  unsigned provider IDs including zero/UINT64_MAX without signed conversion.
- No UI code was changed by A2. Existing onboarding/demo/account/calendar/mail
  regression checks pass; no new visual/provider validation is inferred from them.
- PLAN A2 checked after its stated storage acceptance passed. Next concrete
  increment is A3's cancellable fake OAuth flow and Secret Service integration;
  preserve the welcome and do not request live credentials to run fixtures.

## Phase 2 — A3 OAuth and protected-secret foundations — 2026-12-12

- Preserved baseline; initial full regression suite exit 0, 19/19.
- Added cancellable worker-side OAuth authorization-code/PKCE S256 with random
  state, a bounded loopback callback, system-browser launch, verified TLS,
  bounded JSON, refresh/rotation, revocation and sanitized actionable errors.
  Identity is obtained from verified provider userinfo and checked against the
  requested email. Tokens are never printed or written to ordinary config.
- Added libsecret adapter with per-local-account attributes, protected bundles,
  no file fallback, and cancellation. The new dependencies were already present;
  no packages or global configuration changed.
- Targeted `meson test -C build oauth secrets --print-errorlogs` modules pass
  separately (1/1 each). OAuth covers 18 synthetic loopback scenarios; libsecret
  uses a real disposable gnome-keyring on a private D-Bus and temporary HOME.
  The initial OAuth test incorrectly required a timer tick even for immediate
  failures; fixed the assertion to check responsiveness during pending work.
- A3 remains in progress: next connect onboarding, persistence and IMAP XOAUTH2,
  then UI interactions/rendering, TLS-negative tests and complete regressions.
  No Google registration, real browser approval or live account was tested.

## Phase 2 — A3 account lifecycle and IMAP increment — 2026-12-12

- Full foundation regression suite exit 0, 21/21. Added account worker service
  linking verified OAuth identity, opaque SQLite IDs and protected credentials.
  Explicit saved-account connection reloads credentials and refreshes; revocation
  removes the protected bundle only after provider success. Local metadata/mail
  are retained. SQLite metadata and Secret Service are separate transactions:
  a failed/cancelled first secret write may leave metadata, but never activates
  a connection; subsequent saved connection requires a valid secret and refresh.
- The first lifecycle test exposed an empty-string versus NULL keyset cursor
  error. Fixed the caller; actual temporary SQLite/private Secret Service plus
  fake OAuth lifecycle now passes (google 1/1). Ordinary database bytes contain
  neither synthetic refresh nor access token.
- Added IMAP XOAUTH2 with a new-token request on every greeting/reconnect,
  explicit rejection/no password fallback, SASL failure-continuation handling,
  and sanitized auth errors. Loopback xoauth test passes 1/1 (five scenarios,
  including reconnect). Legacy connection regression passes.
- Welcome now exposes browser sign-in, explicit saved-account connection and
  revocation with email/client registration fields. No implicit fixtures or
  automatic network startup. Pending work cancels when setup/window closes.
  Gmail SMTP remains explicitly blocked until B6; legacy sending preserved.
- Compiles; complete regressions and new UI lifecycle/rendering checks pending.

## Phase 2 — A3 onboarding and immutable identity increment — 2026-12-12

- Intermediate full suite after UI integration: exit 0, 23/23. Added google-ui
  interactions (private keyring/SQLite, fake HTTP+IMAP): initial welcome, missing
  client error, browser-flow callback, empty account, compose guard, revocation,
  missing saved grant and Close cancellation. Passes under Xvfb (1/1); direct
  desktop interaction runner also exited 0 using only local synthetic endpoints.
  Its first cancel test forgot to re-enter the client ID after reopening setup;
  fixed the fixture. The production missing-client rejection was correct.
- Visual evidence is NOT accepted: desktop X capture was occluded by another
  window; Xvfb XGetImage returned NULL; a canvas-snapshot attempt produced
  inconsistent/overlapping captures. Stopped those approaches and retained the
  existing optional capture helper. A3 actual desktop visual rendering remains
  explicitly unverified; interaction success does not prove its appearance.
- Added OAuth TLS fixture with disposable certificates: trusted endpoint,
  untrusted certificate and wrong host all pass (oauth-tls 1/1). No verification
  bypass. Expanded token parsing to reject malformed present scope/refresh fields.
- Review exposed email reassignment risk if identity existed only in a missing
  keyring item. Schema 3 now binds an opaque account to an immutable unique Google
  subject, atomically with initial metadata creation. Reauthorization with another
  subject fails even after revocation. Ambiguous/unbound old Google metadata and
  changed subject/address associations fail closed rather than merge cached mail.
- Store identity/restart/collision/rollback tests and actual v2->v3 migration pass;
  original v1 upgrade/rollback/future-schema protections remain. Targeted store/
  google tests exit 0, 2/2; store/google/google-ui prior targeted run exit 0, 3/3.
- SPEC.md, PLAN.md, README.md, docs/google-oauth.md and storage design updated.
  Provider registration/scopes reviewed against current primary Google docs;
  registration, real browser consent and live Google acceptance remain untested.
- Next: final --werror build, full suite, targeted memory checks; A3 checkbox
  remains pending until these results are collected. No A4 work in this increment.

## Phase 2 — A3 local acceptance complete — 2026-12-12

- Final `meson compile -C build` and `meson test -C build --print-errorlogs`:
  exit 0, **25/25 registered tests**. This includes all 19 existing regressions
  plus oauth (23 scenarios), secrets, google, xoauth, google-ui and oauth-tls.
  Additional cases cover forged callback Host, invalid fields/client, request
  timeout/responsiveness, forbidden non-loopback HTTP, and actual protected
  persistence of a rotated refresh token before revocation.
- Final `meson compile -C /tmp/eflmail-final-build` (--werror): exit 0.
  Targeted ASan+UBSan oauth/oauth-tls/google/xoauth/store/google-ui: exit 0,
  **6/6**, `ASAN_OPTIONS=detect_leaks=0` for EFL/GLib. Separate pure storage
  test with `detect_leaks=1`: exit 0, **1/1**. The first sanitizer UI run's
  assertions passed but fixture cleanup failed on a private GVFS FUSE mount.
  Restricted fixture GIO to local VFS/memory settings/no FUSE and reran all six
  successfully. Initial unavailable-service test now uses an explicitly absent
  bus socket, proving the sanitized unavailable-service error without activation.
- `git diff --check`: exit 0. Existing tracked and untracked work preserved;
  no commit, reset, package/global configuration change or push. No real account,
  credentials, actual mail or real mail delivery used. Service validation is
  actual temporary SQLite/libsecret/private D-Bus; provider/mail peers are fake.
- PLAN A3 checked for local implementation/acceptance. The browser-launch adapter
  is implemented; real default-browser consent, Google client registration,
  Workspace policy acceptance and live Gmail remain untested. External setup and
  the exact scope are documented, not bypassed. Google SMTP remains B6.
- UI interaction tests passed on Xvfb and direct desktop; **actual desktop visual
  rendering remains unverified**, as detailed above. No usable A3 screenshot is
  claimed. This limitation must remain visible in handoffs and user reporting.
- Next authorized roadmap step is A4: wire bounded persistent header batches and
  page reads into the session/UI, retain active account IDs and mailbox epochs,
  test >=10,000 synthetic messages, and revisit visual validation. A4 is not
  started or represented as complete by this A3 increment.

## Phase 2 — A4 storage and transport increments — 2026-12-12

- Preserved A3 and existing uncommitted work. Added schema 4 scan revisions,
  adjacent newer/older UID keyset reads, atomic per-batch scan marking and final
  reconciliation. Interrupted scans retain prior records; only confirmed current
  scan rows are presented as fresh. Starting another scan rejects old page/batch
  requests independently of UIDVALIDITY. Final reconciliation removes obsolete
  memberships without deleting canonical records (retention remains A5).
- Storage test now traverses 10,000 synthetic sparse UIDs with 50-row pages,
  checks every boundary, reverse navigation, restart, stale scan rejection and
  final deletion reconciliation. Targeted store test exit 0, 1/1; original
  connection+store regressions exit 0, 2/2. Initial artificial v2 downgrade fixture
  left v4 columns behind; corrected it to recreate the actual older schema.
- Added opt-in IMAP history batches of <=50, explicit post-commit acknowledgement,
  scoped on-demand bodies outside the current wire batch, and scan restart after
  EXPUNGE. Legacy callbacks/wire behavior remain available for existing fixtures.
  Fixed a misplaced text substitution caught by the compiler before testing.
- Added a cancellable worker adapter (history.c/.h), stable private IMAP profile
  hash mappings that reject principal changes, and loopback pipeline tests.
  Pipeline tests are running; UI integration and A4 acceptance remain pending.

## Phase 2 — A4 pipeline and UI integration — 2026-12-12

- Actual temporary SQLite + loopback history pipeline passed (1/1): full sparse
  10,000-header traversal and an EXPUNGE/rescan leaving 9,999 survivors; bodies
  retrieved only on demand with the exact selected-session serial.
- Added production UI page controls (Newest/Newer/Older/Reload), one 50-row visible
  page, asynchronous storage reads and background 50-header synchronization.
  Google retains its A3 local ID; generic configurations get distinct stable
  profile hashes derived from canonical config paths (never raw paths/passwords).
  Changing a profile's IMAP principal fails closed; different files stay separate.
- An intermediate full run was 25/26: its manually downgraded v2 fixture also
  retained the new imap_profiles table. Corrected the synthetic downgrade;
  targeted store/history/google-ui then passed 3/3 after UI integration.
- Added full-history UI fixture with per-row UID checks, archive switching,
  UIDVALIDITY reuse and close during a worker operation. Its first runs expired
  after about 800 displayed headers, with a pending Older request and idle socket.
  Inspection identified cached-body completion leaving a queued header request
  undrained. Changed cache hits to drain queued work and discard superseded body
  requests; rerun underway. This UI milestone is not yet accepted.
- Added strict batch sequence/count/UID ordering checks. A follow-up exposed that
  already-invalidated responses after EXPUNGE must be discarded before checking
  old UID boundaries; fixed, pipeline again passes (1/1).

### A4 UI stall isolation

Three UI runs expired (first without diagnostics, second with page state, third
with queue state); the cached-body drain fix alone did not resolve the stall.
Latest evidence: Older waiting, no worker, no acknowledgement, 200 wire headers
seen but only 150 available for navigation. A network batch can arrive during an
SQLite page read; the single-request adapter rejected that write and UI stopped
synchronization. Added exactly one pending 50-row write slot behind a page read,
with cancellation/ownership cleanup. This is a bounded queue correction, not a
larger cache. No user decision is required; the full UI reproduction is rerunning.

## Phase 2 — A4 verified history browsing increment — 2026-12-12

- The bounded pending-write slot resolves the reproduced read/write race:
  history-ui passes, visiting all 10,000 sparse UIDs exactly once with <=50 items,
  Newer/Newest navigation, on-demand bodies outside the latest wire batch,
  archive isolation, UIDVALIDITY reuse and close during a worker operation.
  Added switching folders while a worker/fetch is active; sanitizer UI pass
  includes this scenario. Cached-body completion also drains pending work.
- Strict wire tests reject missing/duplicate metadata before any SQLite writes.
  EXPUNGE discards invalidated replies before checking stale UID boundaries.
  New arrivals complete the current snapshot then rescan to include 10,001 rows.
- Requested X-GM-MSGID only when X-GM-EXT-1 is advertised, preserving unsigned
  64-bit text. Registered Google identities deduplicate through existing account
  scoping. A generic server advertising that extension retains generic identity.
  Reviewed current official Google IMAP extensions documentation.
- A complete intermediate regression run exits 0, **27/27**. Targeted history/
  history-ui passes 2/2; targeted ASan+UBSan store/connection/history/history-ui
  exits 0, **4/4**, leak detection disabled for EFL. Added final v3->v4 migration
  preservation/rollback coverage and reset scan high UID to avoid keeping an
  expunged highest UID as the UI's newest boundary; final verification follows.
- Direct desktop `EFLMAIL_UI_SCREENSHOTS=/tmp/eflmail-a4-ui python3
  src/tests/test_history_ui.py build/test_history_ui`: exit 0. Raised the test
  window and waited for rendering (unlike the occluded A3 attempt). Inspected
  history-inbox.png: folders, list, selected body and paging bar render correctly.
  Actual desktop fixture peak RSS: first page **50,872 KiB**, after 10,000 rows
  **57,140 KiB** (+6,268 KiB). Ordinary fixture enforces <=32 MiB growth and
  <=50 genlist items; sanitizer allocator overhead is excluded from RSS assertion.
- Updated SPEC.md, README.md, docs/history.md and storage design with current
  implementation, scan/profile identity, cancellation, errors and limits. No live
  provider, real credentials or actual mail used. A3 account-popup visual
  validation is not inferred from the A4 mail-view capture.

### A4 concurrent initialization repair

- Final full run was 26/27: browse/cancel passed, but the new switch scenario
  intermittently showed an empty archive after its first batch. Eight-repeat
  isolation failed after three successes with `Storage database error`.
- Added a storage-only simultaneous-first-open reproduction: five of six workers
  failed with EFLMAIL_STORE_ERROR. The schema version was read before acquiring
  the migration lock, and each version committed separately; another opener
  could act on a stale empty/versioned schema while initialization progressed.
- Initialization now validates a consistent read snapshot, takes a SQLite writer
  lock when an upgrade is needed, re-reads version under that lock and performs
  all required upgrades in one transaction. Future/foreign files are still
  checked before changing settings. No Ecore or GUI workaround is involved.
- Storage/migration regression and repeated live-switch fixture are rerunning;
  A4 remains unchecked until final acceptance after this correction.

### A4 final checks after initialization repair

- Storage test now passes all six simultaneous first opens and original migration
  rollback/future-file protections (1/1). Eight isolated switch repetitions pass.
- Final --werror build exits 0. Final targeted ASan+UBSan store/connection/history/
  history-ui exits 0, **4/4** (`detect_leaks=0`); separate storage test with
  `detect_leaks=1` exits 0, **1/1**. The UI test includes browse/cancel/switch.
- Source is frozen for the final complete regression run; it is still running.
  No complete-A4 checkbox or final 27/27 result is claimed until it finishes.

## Phase 2 — A4 complete, 2026-12-12

- After the concurrent schema-initialization correction, final
  `meson test -C build --print-errorlogs` exits 0: **27/27 registered tests**.
  `history` covers seven loopback cases; `history-ui` covers full 10,000-row
  browsing, worker cancellation and live folder switching. All prior regression
  modules remain passing. The earlier 26/27 run is superseded, not accepted.
- Final --werror compilation exits 0. Final targeted ASan+UBSan storage,
  connection, history and history-ui exits 0 (**4/4**, detect_leaks=0 for EFL).
  Separate storage leak-detection run exits 0 (**1/1**, detect_leaks=1).
  Eight additional isolated switch repetitions pass after the reproduced schema
  race was fixed; the storage test includes simultaneous first initialization.
- Actual desktop mail-view capture/interactions and measured RSS are recorded
  above and in docs/history.md. At most 50 genlist items, 50 wire headers and
  one waiting 50-row write are enforced. No claim that all 27 tests ran under
  sanitizers or that live Gmail/provider access was validated.
- SPEC.md, PLAN.md, README.md, docs/history.md and storage contract reflect A4;
  A4 checkbox checked only now. Existing uncommitted changes preserved. No
  packages, global settings, commits, pushes, real credentials or real mail used.
- Next is A5: persistent body cache/offline retention, explicit defaults and disk
  budget, pinned versus evictable data, progress/unavailable states, restart,
  cancellation/resume, disk-full and eviction checks. It is not implemented by
  A4's persistent headers. A3 account-popup visual verification remains pending;
  the verified A4 mail view does not resolve that separate limitation.

## Phase 2 — A5 body-storage foundation — 2026-12-12

- User selected a **1 GB evictable cache per account (1,000,000,000 bytes)**.
  Explicit offline/pinned content is protected from eviction and counted
  separately. Default retention remains on-demand; account/folder policies add
  latest-N UIDs or all messages, with folder inheritance and manual pins.
- Added schema 5: raw complete body BLOBs, per-account budgets, LRU ordering,
  offline policy/pin references and failed-download records. Cache writes,
  eviction and policy changes are transactional; incomplete/raw-size-mismatched
  bytes cannot be marked downloaded. Pins are separate from membership lifetimes.
- Added cache.h and worker-only storage APIs. Pending-body queries skip committed
  bodies and recorded failures, supporting message-granularity resume. Changed
  policy protection is refreshed in the header transaction; manual pins survive.
- First targeted cache/store tests pass **2/2**: LRU, account/folder isolation,
  pins beyond evictable quota, latest-N/all/inherited policies, restart, resume,
  cancellation, retry, UIDVALIDITY reuse and deterministic real SQLITE_FULL.
  Fault injection stays inside a test including store.c; no production setting.
- Existing artificial old-schema downgrade fixtures now remove schema-5 tables
  before upgrading, preserving their actual version-specific migration tests.
- A5 remains in progress: next raw-body callback, asynchronous cache/offline
  worker, cached folder/page restoration, UI policy/progress and download queue;
  then offline restart/no-network, interruption/disk-full/UI/rendering checks.
  Current body retrieval limit stays explicit (256 KiB) until A6; never call a
  failed/oversized body available offline. No real account/messages used.

### Updated authorization during A5

The user requests continuing automatically through A6, A7 and A8 after A5.
Keep working in verified increments; do not end at A5. The standing prohibition
on real identifiers/accounts/mail remains. A8's separately authorized live-account
acceptance is not inferred from this instruction: complete local regressions and
prepare the concrete user-assisted checklist, keeping unperformed live checks
explicit. User additionally requires separate cache/protected-offline space in UI,
explicit text that 1 Go is not a total limit, and cache-clear preserving protected
content and server messages. Those requirements are now in SPEC.md and PLAN.md.

### A5 async/cache UI work in progress

- Foundation full regression run passed 28/28. Added offline.c/.h worker adapter
  for cached folders/pages, decoding, policy/budget/pins/retry/cache-clear and
  progress. New offline worker test passes with a pending raw write behind a
  read; targeted cache/offline/connection/store passes 4/4.
- Added raw-body callback and scoped raw fetch bypassing the decoded memory cache;
  persistent bodies remain full raw RFC822 BLOBs. No partial bytes on failure.
- Added explicit `--offline configuration-file`, cached Google account entry,
  online cached-body lookup before network retrieval, page availability badges,
  separate storage-settings window, local-only clear-cache command, pause/retry,
  folder/account retention and sequential account download controller. These UI
  changes compile; their integration/regression tests are not yet accepted.
- Current targeted cache/offline/history-ui run is running. Next: dedicated
  online/offline restart/UI fixture with all/recent policies, pause/resume,
  one-go payload accounting, cache-clear server-command monitor and rendering.

## Phase 2 — A5 offline UI/local-clear acceptance increment — 2026-12-12

- Dedicated offline-ui fixture passes (1/1): pause, interruption after committed
  bodies, restart/resume without re-fetching completed bodies, folder latest-N
  plus manual pin, cache-clear retaining protected bodies, account policy walking
  remaining folders, offline CLI restart and cached Google access without D-Bus,
  keyring or network. A follow-up also exercises the Work offline button.
- The loopback peer rejects all unknown/mutating commands. No STORE, APPEND,
  EXPUNGE, DELETE, MOVE or COPY is issued by cache-clear. Separate cache unit
  verifies clearing one account leaves another account's body intact.
- Direct desktop fixture/capture passed: /tmp/eflmail-a5-ui/offline-storage-spaces.png
  inspected, showing cache use/budget, protected offline use and body-data total
  separately, with explicit text that default 1 GB is not a total limit and
  protected/server mail is preserved. Added persistent count/MB captions so units
  remain visible when entry placeholders disappear.
- New v4->v5 preservation and deliberately conflicting intermediate-table rollback
  test passes. Cache/store/offline targeted tests pass; LRU eviction now computes
  the initial size once and deletes bounded oldest entries rather than repeatedly
  summing the account for every victim. No pinned row is an eviction candidate.
- Updated the old history UI fixture's placeholder RFC822.SIZE to the actual
  synthetic body byte count, allowing legitimate full-body cache validation.
- A5 is still unchecked pending final full suite/sanitizers/docs. User explicitly
  asks continuing through A8 afterward, preserving the no-real-account constraint.

### A5 unavailable-body regression

The new refusal fixture initially had a Python indentation mistake (fixed).
Repeated runs then showed zero unavailable bodies after an A005 NO, followed by
the mock's idle timeout/reconnect. Command tracing confirmed the session reached
FETCH normally. Tagged NO called the decoded-body callback but skipped the new
raw-body error callback, so the persistent download queue never recorded failure.
Added exactly-once raw terminal error reporting (zero partial bytes), reset raw
state on each request, and avoid re-requesting an already displayed unavailable
selection after unrelated background completions. The fixture asserts one failed
request, continued downloads of the remaining bodies, and explicit unavailable
counts; rerun underway. No Ecore defect or successful A5 acceptance is presumed.

### A5 final local acceptance

Full Meson suite: 30/30, exit 0. Warning-as-error build succeeds. ASan/UBSan
cache/offline/store/connection passed (4/4); pure cache/store leak checks passed
(2/2). Sanitized history-ui/offline-ui passed 2/2, including refusal and explicit
offline restarts. Current desktop fixture passed all five scenarios and refreshed
the storage screenshot, now with persistent N/MB captions. A5 marked complete
for local acceptance. No real identifiers, provider connections or mail delivery.

### A6 first parser increment

No libetpan or GMime installed; no packages changed. Extend the existing bounded
worker-side decoder with binary-safe multipart/alternative/related, strict transfer
decoding, iconv text, attachment/CID metadata and safe exclusive private save.
Bounds: 64 MiB raw/decoded, 128 parts, 16 nested levels, 64 KiB headers per part,
8 MiB text. Raise ordinary on-demand retrieval to 4 MiB; explicit larger retrieval
will be wired separately, hard capped at 64 MiB. Parser compiles; tests and UI
integration are in progress and A6 remains unchecked.

A6 parser/message/connection targeted checks passed 3/3 before UI wiring. New
MIME fixtures cover nested mixed/alternative/related, Windows-1252, RFC2231
continued UTF-8 filenames, binary/CID attachments, traversal-safe names, exclusive
save/symlink refusal, >256 KiB text, malformed boundaries/encodings, depth limits
and 2,000 deterministic malformed binary inputs. Existing protocol fixtures now
assert the new 4 MiB request length. Added explicit 64 MiB request API, one decoded
content model, offline-worker content handoff, attachment chooser and worker-side
save; external open is a separate explicit save-and-open action. Targeted UI and
larger-retrieval checks are running; no production HTML renderer claimed yet.

A6 UI fixture passed and actual desktop attachment window was inspected. The
larger-retrieval test initially asserted decoded body length exceeded 4 MiB even
though headers are included in the raw limit; corrected it to assert exact full
payload length. Four targeted parser/protocol checks now pass, and ASan/UBSan
message/MIME/connection/offline passes 4/4. Full regression exposed an extra
legacy body request when revisiting a small message: only its text was cached,
so attachment metadata needed redecoding. Retain small content models with the
eight text entries (each <=1 MiB); large models remain on demand. Retest pending.

A7 implementation choice prepared (after A6 acceptance): installed WebKitGTK
4.1 engine in an optional separate helper window, opened by the EFL reader.
WPE/Evas embedding is unavailable locally. Keep C/EFL main UI and Ecore IMAP;
prototype the maintained engine's layout, process lifecycle, CSP default-denial,
CID resolution, explicit remote images and account-scoped sender preference.
No claim of an embedded Evas renderer or numerical performance target yet.

A6 small-model caching fix passes targeted connection/ui-loopback/MIME/mime-ui
4/4. The complete 32-test run is proceeding with the original failing loopback
now passing. Warning-as-error build passed. Pure MIME/message leak checks 2/2;
ASan/UBSan MIME/message/connection/offline 4/4. Attachment launching was moved
wholly to the worker because EFL's main loop does not run a GLib default context;
this avoids relying on an undriven async completion. Filename UTF-8 is validated.

A7 independent request-filter module compiles against installed WebKitGTK. It
accepts only the message/CID/data schemes by default; HTTP(S) requires an explicit
per-page trusted IPC policy and rejects URL userinfo, strips credential/referrer
headers and rechecks redirect targets. HTML display will wait for filter handshake
and attach a strict response-header CSP. No untested safety claim is accepted.

### A6 local acceptance

Full regression suite passed 32/32 (exit 0), including the corrected legacy
revisit/cache behavior, explicit >4 MiB retrieval and MIME UI save/overwrite
checks. Desktop attachment rendering was inspected; external desktop handler
interoperability remains unverified (chooser/open intent is tested without
launching any real handler). Warning-as-error build and targeted sanitizers
passed as recorded above. A6 marked complete locally; no real messages used.

### A7 protected-reader prototype

Added separate optional WebKitGTK helper and WebProcess request filter. Display
waits for the filter handshake; response CSP allows inline CSS/CID images with
network denied initially. Per-message remote-image opt-in is IPC-acknowledged
before reload. Ephemeral storage, cookies/scripts/media/local-file access and
automatic navigation are disabled. Private account/sender preference and
explicit external-link confirmation are implemented, still awaiting tests.

A7 first engine run crashed before acceptance. The core stack starts in
soup_message_headers_iter_next; the installed GIR explicitly marks
webkit_uri_scheme_response_set_http_headers(headers) transfer-ownership=full.
Removed the erroneous post-transfer unref (demonstrated use-after-free). This
is our response ownership error, not evidence against Ecore or the renderer.
Removed deprecated no-op hyperlink/DNS setters; request/CSP gates remain under
network-monitored verification. Rerunning the fixture before UI integration.

A7 response ownership fix removes the crash. The next test failed because the
production JS-off setting correctly rejects even trusted API JavaScript probes.
Keep scripts disabled; assert that rejection, use real captures for layout/CID
and independent request-gate checks for forbidden schemes. No renderer safety
setting is weakened for the test. Parent-side helper bundle transfer and
message-switch cancellation now compile; interaction/lifecycle checks pending.

A7 CID investigation: desktop capture proves table/inline CSS layout, but the
embedded image handler was not called. Diagnostics show neither CID nor message
scheme is local/display-isolated; no evidence supports changing engine scheme
security. The hostile fixture's own meta CSP added another policy whose wildcard
excludes custom CID schemes. CSP policies intersect; add cid: to that deliberately
permissive test meta rather than weakening the production response policy.

A7 five engine scenarios pass after correcting the fixture's intersecting CSP:
zero default HTTP requests; image/background/redirect resources only after opt-in;
trusted sender persists privately; other sender/account and explicit offline
remain blocked. Filter scheme unit test passes. Parent MIME UI launches the
actual optional helper and cancels/waits its worker on content change (passed).
Expanded acceptance adds nonpersistent opt-in, revocation, absent-filter failure,
process-tree sampling and a real link click. GDK synthetic clicks have not yet
activated the link (two coordinate variants); inspect actual hit testing/use X11
input next, without weakening the user-gesture requirement. A7 remains unchecked.

A7 link-input gate remains unaccepted after three approaches: GDK view-local
coordinates, translated top-level coordinates, and XTest desktop input did not
produce a pending link. No HTTP navigation occurred, so the deny gate held.
Remaining question is event delivery/hit target versus navigation policy; add
fixture-only input/policy traces before any further behavioral change. Do not
weaken the user-gesture check or declare A7 complete. No user decision is needed
to inspect our own synthetic window; live account access remains prohibited.

A7 diagnostic found a concrete rendering defect behind the link-input symptom:
WebKit's internal snapshot rendered correctly, but an actual GDK desktop-window
capture was blank below the controls. The desktop reports failed GBM allocation
(900x516). Thus the internal snapshot alone was not valid desktop evidence.
Select WebKit's supported software-painting policy before loading content; keep
sandbox/scripts/network controls unchanged. Retest real window painting and
native X11 link input together. Earlier layout capture acceptance is superseded
until the actual window is visible.

A7 software painting fixes the blank actual window; desktop window capture now
shows table, text and green CID image. Native coordinate/key injection still
does not offer the link. ATK link lookup also has no populated tree locally.
Keep this interaction gate unchecked rather than repeating input guesses.
Implement a narrow native GTK button-release -> trusted WebProcess DOM hit-test
IPC bridge (no script evaluation) to offer HTTP(S) anchors for the existing
external-open confirmation. The selected WebKitGTK 4.1 DOM accessors are deprecated
but available; confine that compatibility surface and document it. CSP, JS-off
and default request denial are preserved. Also permit main-document navigation
only for internally initiated load/reload, blocking hostile same-URI refresh.

A7 hit-test evidence now resolves the input investigation: trusted DOM lookup
reports TD at the fixture's hardcoded (130,245), not an anchor. Thus no evidence
shows that WebKit navigation/user-gesture policy is broken. Inspect the actual
anchor bounds once, correct the fixture's native click target, then remove the
experimental deprecated DOM bridge rather than retaining a workaround for an
unproven engine bug. Software painting remains required for actual display.

A7 exact bounds show why the link fixture failed: its Xvfb font places the
anchor at y=251.8..273.8; hardcoded y=245 hits TD. Desktop font metrics differ.
Use an explicit CSS-positioned, 40-pixel-tall fixture anchor and native XTest
input inside its stable box. Removed the experimental DOM bridge and all
production inspection hooks; no deprecated DOM API or user-gesture workaround
is retained. Native navigation policy remains the sole link activation gate.

A7 expanded Xvfb acceptance passes all ten scenarios (57.67s): native link
activation offers an external-open button without navigating, one-message opt-in
does not persist, sender approval/revocation persists, sender/account/offline
isolation, absent-filter fail-closed and zero surviving fixture children.
Actual-desktop native input remains unverified: XTest does not activate the
expected window there, though the isolated display passes. Do not equate that
with a provider/renderer pass. Use a separate capture-only desktop fixture with
benign layout and process sampling, and retain full input/network checks in the
default Xvfb fixture. A3's optional desktop captures also remain unaccepted:
two XGetImage calls returned no image; the other two captured flat backgrounds.
No actual account was involved; retain the explicit visual limitation.

### A7 local acceptance and resource measurement

Ten-scenario native Xvfb fixture passed (57.67s), plus request-filter unit. Actual
desktop capture-only fixture passed with zero HTTP requests and a visibly correct
software-painted table/CID window; inspected html-default.png.window.png. Whole
helper-tree peak RSS sum 394088 KiB; readable PSS 216955 KiB, one process unreadable;
eight processes; idle 0.35% of one core over 2.83s after warm-up; zero survivors.
This significant engine cost is not proof of being lighter than Thunderbird, and
no numerical budget is agreed. See docs/html-reader.md for limits. A7 marked
locally complete with physical-desktop native input/browser-handler validation
explicitly pending. No legacy DOM bridge or weakened JS/user-gesture gate remains.

### A8 local delivery verification in progress

The full 34-test suite is running. Updated user-assisted checklist reflects
Google OAuth, full-history paging, offline/cache semantics, 4/64 MiB limits and
protected HTML; all live-provider items remain unchecked. Actual Google popup
captures remain unaccepted (null/flat captures); no visual acceptance is invented.
Seven targeted ASan/UBSan cache/store/offline/message/MIME/connection/filter tests
passed; warning-as-error and leak checks are being refreshed. No real identifiers,
mail reads, Google consent, message delivery or provider compatibility claim.

Final A7 desktop input check: the final stable-target fixture had dropped its
pre-click focus/raise while removing diagnostic hit-test code. The actual desktop
has a window manager; Xvfb does not. Re-present/raise/focus, wait half a second,
then obtain coordinates and click. Run only the synthetic one-message scenario
on the physical desktop; no real URI/handler is opened. If that still cannot
be established, keep the desktop interaction gate explicitly pending.

### A8 local regression results and retained gates

Full normal suite passed **34/34**, exit 0. Updated warning-as-error build passed.
ASan/UBSan history-ui/offline-ui/mime-ui passed **3/3** (22.37s/18.03s/5.80s),
including the real helper lifecycle and no actual network outside fixtures.
Pure message/MIME/cache/store/filter leak checks passed **5/5**. The seven
non-UI sanitizer checks previously passed **7/7**. A new clean --werror build
is being compiled; full HTML helper sanitizer fixture is now running.

Combined EFL + actual HTML helper process-tree benchmark passed, exit 0: RSS sum
438908 KiB, sampled PSS 240751 KiB with zero unreadable processes, nine processes,
0.35% of one CPU core over 2.86s after warm-up, zero live children after teardown.
The fixture keeps the same synthetic cached MIME window open for sampling; no
provider account or real message is involved. No lighter-than-Thunderbird claim.

Corrected PLAN.md's A7 completion checkbox: implementation/local checks and
desktop rendering pass, but the explicit actual-desktop input gate remains
unvalidated after the focused native-input attempt also failed. Keep A7 and the
overall A8 delivery unchecked; do not override acceptance with mock successes.
A8 local regression/checklist preparation is done. All user-assisted live Gmail
items remain pending under the user's no-real-identifiers/mail instruction.
A3 Google-popup captures remain flat/null and therefore visually unaccepted.
External desktop browser/attachment-handler interoperability was not exercised.

A8 clean build result: `meson setup /tmp/eflmail-a8-clean --werror`, compile all
28 targets (208 steps) and targeted message/MIME/filter tests passed **3/3**,
exit 0. No system package changes, commits, resets or pushes. Existing tracked
and untracked project work is retained; UI changes remain incremental additions.
The full 34/34 normal run and 3/3 UI sanitizer run above are complete. Only the
full HTML sanitizer run is still pending.

## Final A5–A8 local handoff — 2026-12-12

- A5 and A6 complete locally: safe protected/offline cache, separate counters and
  default 1 Go evictable budget; complete bounded MIME/attachment reading and
  explicit larger retrieval. Cache-clear preserves protected data and server mail.
- A7 implementation and local acceptance checks pass, with actual desktop HTML
  layout captured/inspected. Final gate stays unchecked: physical-desktop native
  link input remains unvalidated after the focused attempt; Xvfb native link/input
  and all ten network/policy scenarios pass. Google account-popup captures also
  remain unaccepted (flat/null). No external desktop handler was launched.
- A8 local work complete: full **34/34**, clean **--werror** build of all 28
  targets plus fresh targeted **3/3**; ASan/UBSan non-UI **7/7**, GUI **3/3**;
  pure leak checks **5/5**. Final full HTML sanitizer fixture passed **1/1**,
  60.91 seconds, all ten scenarios and no surviving fixture children.
- Renderer-only and combined EFL/helper process-tree measurements are in
  docs/html-reader.md. Combined normal desktop fixture: RSS sum 438908 KiB,
  complete sampled PSS 240751 KiB, nine processes, idle 0.35% over 2.86 seconds,
  zero survivors. A short fixture is not a performance budget or provider result.
- A8 user-assisted live checklist updated in docs/manual-acceptance.md, all live
  items unchecked. No real identifiers, Google consent, actual mail read/send,
  package changes, commits, resets or pushes. Existing project changes preserved.

Next concrete gate is actual desktop input/capture verification on synthetic
content (A7 and the older Google-popup visual gap), then separately authorized
user-assisted Gmail acceptance. Do not equate any loopback/isolated-keyring pass
with Gmail compatibility; do not use real accounts under the current instruction.
Delivery B has not been started. PLAN.md deliberately leaves final A7/A8 gates
unchecked, even though their implementation/local regression work is complete.

## A5 reopened — durable local data clarification (2026-12-12)

The user confirms exactly 1,000,000,000 configurable evictable bytes/account and
requires unsent drafts/local-only imports never be cache, with separate UI space
counters. Previous A5 acceptance did not test these not-yet-built producers.
A5 is unchecked again until this expanded storage boundary and acceptance are
verified. Preserve all A6/A7 work; no real messages, imports or credentials.

Implement a separate typed durable payload table/API for future B3/import flows,
not optional cache pins. Cache-clear/LRU/policy code will have no access to this
store. Add counters to the existing worker result/UI and explicit feature status
(no claim of draft autosave/import UI). Check migration, account isolation,
restart, rollback/cancellation/FULL and all existing A5 criteria using synthetic
data. The existing actual default constant already equals 1,000,000,000.

A5 first expanded storage increment compiles and existing cache/store/offline/
connection targeted regression passes **4/4**. Schema 6 adds durable typed local
payloads and mandatory retention for cached IMAP Draft bodies, with separate
counters; the unified protection view excludes them from LRU/clear even after
manual unpin or policy changes. Draft retention does not eagerly download every
uncached server draft. New acceptance fixtures/UI checks are still in progress.
User again requests continuing through A8 after A5 acceptance; real-account
prohibition remains in force. Do not mark the expanded A5 done prematurely.

A5 expanded acceptance storage tests pass **4/4** (storage-classes/cache/store/
offline). New storage-classes fixture verifies disjoint counters, mandatory
Draft retention even after unpin/policy release, typed durable draft/import
records with zero quota, cache-clear/account isolation, restart, cancelled and
interrupted replacements, deterministic SQLITE_FULL rollback and v5->v6 upgrade
with a deliberately conflicting final view (complete migration rollback).

Case-insensitive exact IMAP Draft parsing and worker handoff checks now pass
(connection/offline plus previous offline-ui/storage-classes **4/4**). Added
end-to-end Draft flag persistence to the 10,000-header history fixture, and
nonzero durable draft/import counters to the offline UI interruption/restart/
clear fixture; their latest checks are running. Local producers remain storage
fixtures only: no claim that B3 autosave or user import workflow is available.
A one-line UI edit syntax error was corrected before the successful UI test;
current code compiles. A5 remains open until final acceptance/rendering checks.

A5 expanded history/offline UI checks pass **2/2** (20.03s/17.06s). The complete
five-scenario desktop offline fixture also passed and captured the four storage
categories plus scrolled controls; inspection follows. The full **35-test**
suite is running. Warning-as-error build succeeded.

The sanitizer command enabled leak checks on EFL-based connection/offline tests
as well as pure storage. Storage-classes/cache/store passed; EFL tests reported
retained allocations at shutdown. Inspect the allocation stacks before assigning
a cause; use the established split (ASan/UBSan for EFL, leak checks for pure
storage) without claiming that an excluded leak check passed.

A5 actual desktop inspection shows four separate counters, nonzero synthetic
draft/import bytes and reachable scrolled controls; however the newly wrapped
explanation label reserves space without painting its text. Remove that new
wrapping/min-height combination and use explicit line breaks as in the previous
working UI. Show the exact default byte count and exact draft/import bytes; name
retained draft copies explicitly. Re-capture before accepting the UI increment.

Leak run details: connection allocations include the Eina thread queue (4096
bytes) and pending Ecore_Con/Ecore events; offline allocations include unloaded
modules reached through eina_module_load, with unresolved symbols. This is not
a cache-correctness failure and not sufficient to assign a framework bug.
Pure storage leak checks passed; EFL ASan/UBSan rerun uses detect_leaks=0, with
those shutdown leak checks explicitly unaccepted.

A5 final storage UI capture now passes: removing only the newly added wrap/min
combination restores the explanatory label. Inspected both top/bottom captures
in /tmp/eflmail-a5-expanded: exact default byte count, non-total limit, all four
disk categories, exact synthetic draft/import bytes (12000/18000), retention
text and the reachable Clear unprotected cache button. Five desktop fixture
scenarios pass, including restart and no server mutation. Physical rendering
validation is real; accounts/messages are synthetic.

ASan/UBSan cache/store/storage-classes/offline/connection rerun passed **5/5**
with EFL shutdown leak detection excluded; pure storage leak checks are being
rerun separately. Earlier EFL leak-only failures stay explicitly recorded.

A5 expanded acceptance matrix (local/synthetic only):

| Criterion | Evidence |
| --- | --- |
| Exactly 1,000,000,000 default bytes/account; editable, persistent | cache/storage-classes, both account defaults and a 17-byte override after restart |
| Eviction only of recoverable copies; protected copies beyond quota | cache/storage-classes, zero quota with retained offline/Draft data |
| Durable local draft/import isolation and separate counters | storage-classes + offline worker + nonzero UI counters |
| Retention after unpin/policy/clear/restart/UID retirement | storage-classes, cache, five-scenario offline-ui |
| Complete resume and explicit unavailable data | offline-ui interruption, restart without duplicate fetch, tagged refusal and offline missing-body checks |
| Cancel/interrupted write/FULL preservation | atomic replacement and deterministic SQLite page-limit injection, no disk filling |
| Schema migration preserves data and rolls back on failure | v5->v6 conflict in final view, existing v1/v2/v3/v4 migration tests |
| Clear does not change server mail | loopback peer rejects any unknown/mutating command |
| Four disk usages and retained controls actually render | top/bottom desktop captures /tmp/eflmail-a5-expanded inspected; synthetic data only |

Full regression passed **35/35**, exit 0. Latest label-only correction has its
separate passing desktop fixture. Warning-as-error build passed; pure storage
leak checks **3/3** passed; five targeted ASan/UBSan tests passed. Final sanitized
history/offline-ui verification is still running; A5 remains unchecked until
those results are collected. A6-A8 follow as explicitly requested, without
real-account or sending authorization.

### A5 expanded acceptance complete; resuming A6-A8

Final sanitized history/offline-ui checks passed **2/2** (30.92s/18.18s).
Together with full **35/35**, warning-as-error build, storage leak checks **3/3**,
targeted ASan/UBSan **5/5** and inspected current desktop captures, all expanded
A5 criteria in the matrix above pass. A5 is checked again. Local unsent drafts
and imports remain durable independent classes; actual B3/D1 producers are still
future work. No real data or delivery was used. EFL shutdown leak-only reports
remain unaccepted as documented, not relabelled as successful leak tests.

A6 MIME/attachment behavior revalidated by the full suite. Next independently
resume A7's actual-desktop interaction gate using direct GDK widget-targeted
input with the now-proven stable CSS link bounds, then A8 final regression and
checklist evidence. This differs from the failed desktop root-pointer route;
keep the production gesture/JS/network gates intact and stop repeating input
variants if the controlled widget-targeted route also cannot be verified.

A6 revalidated by full regression. A7 direct-GDK widget input with proven CSS
anchor bounds also fails only on the physical desktop; Xvfb native input passes.
The alternate physical delivery experiment did not satisfy the gate, so retain
that explicit limitation and do not repeat more pointer variants. No production
gesture, script, CSP or renderer protection was weakened.

A3/A8 actual Google setup fixture succeeds with the explicitly selected
software_x11 EFL backend, isolated temporary HOME/Secret Service and fake OAuth/
IMAP endpoints. All four captures now exist; inspection follows. The previous
blank/null captures were insufficient evidence against the UI itself; this
controlled backend selection changes test environment only, not global config.

A8 Meson default synthetic setup now unsets inherited EFLMAIL_PASSWORD,
EFLMAIL_GOOGLE_CLIENT_ID and EFLMAIL_CALENDAR_FILE. Direct Google/offline fixture
wrappers also remove credential environment overrides before constructing UI.
No actual values are printed/read/imported for test purposes. Tests still set
their own explicit synthetic configuration where needed.

A7 new concrete evidence after the failed direct-input gate: the actual desktop
renders the fixture's CSS 64x64 CID image as exactly 60x60 pixels, while GDK's
widget allocation remains 900 pixels. Thus CSS coordinates cannot be used as
native coordinates without conversion; earlier stable CSS bounds were still
clicked with unconverted native pixels. Measure that ratio from the known CID
colour in a trusted snapshot (without executing JavaScript), then transform the
fixture anchor's CSS midpoint before native input. This is a geometry correction
backed by actual pixels, not another guessed coordinate. Production gates remain
unchanged. Google setup/account images under software_x11 have now been inspected
and show usable controls; connected/revoked captures get an extra paint interval
before final verification. Meson >=1.4 is declared for environment.unset support.

A7 actual-desktop native input now passes after measuring CSS->widget scale
from the known CID raster: one-message fixture records the expected four image
HTTP requests, and native link activation offers the correct URI without opening
a browser. The previous pointer failures were test geometry, not evidence that
WebKit input was broken. Removed the unverified direct-input branch.

A6/A7 external-open acceptance uses an isolated private GIO registry with a
synthetic recorder app, excluding all real desktop apps and credential/proxy
overrides. The first HTML attempt dispatched the recorder successfully but had
zero image requests: its isolated XDG_DATA_DIRS also hid public GSettings schemas;
the log explicitly reports no schemas and a NetworkProcess crash. Restore only
public schemas in the private search tree, with memory settings/dummy proxy,
without exposing actual desktop apps or weakening mail resource policy.

A6 external-opener fixture initially expected a file URI in the recorder's
argument, but captured evidence shows GIO supplies the equivalent native local
path for this desktop Exec %u handler. Normalize using GFile equality and assert
one invocation of the exact selected synthetic file, rather than misclassifying
a permitted GIO argument representation as an application failure. No attachment
bytes are executed and no installed user handler can be selected in this registry.

A6 explicit attachment-open test now passes **1/1**: a real GIO launch reaches
only the private recorder once, with the exact selected synthetic file and
private complete save. The single HTML opener/network scenario also passes
after restoring public schemas; native click -> URI offer -> explicit button ->
recorder happens once, while actual HTTP is limited to the four allowed image
endpoints. No installed desktop application or real browser/profile is used.

A7 tightens declarative-active-content denial with a response CSP sandbox (no
allow-scripts; preserve same-origin CID and user-activated top navigation).
The hostile fixture contains zero-delay meta refresh; denying its navigation
alone still permits an attempted automatic action. HTML's sandbox automatic
features flag prevents refresh before navigation (HTML Standard semantics).
Count and assert zero unsolicited navigation callbacks after display, while
preserving native link activation and image consent. Verify this increment
before final A7 acceptance; no claim that all pathological HTML has bounded CPU.

A8 pre-boundary regression passes **36/36**. Renderer launch review found an
actual credential boundary gap: GSubprocess inherited EFLMAIL_PASSWORD and other
app overrides. Production now uses GSubprocessLauncher, unsetting every EFLMAIL_
key by name while retaining necessary desktop environment. The new renderer-env
test sets only synthetic sentinel values and exercises the real worker launch
against an immediate-exit helper: **1/1** passed, no app overrides inherited and
desktop DISPLAY preserved. Full **37-test** regression is running.

Actual-desktop capture under the private handler registry could not use its PNG
saver; serialize raw window RGB to PPM (as the EFL capture helper already does),
keeping internal Cairo PNG and no installed-user-app fallback. For physical
input/capture, keep the desktop's actual theme context and never launch a browser;
for OS dispatcher acceptance, use the strictly private recorder registry under
Xvfb. Those are distinct checks, not a claim that the user's real browser is tested.

A7 response-sandbox/native-input/default-deny checks pass across all ten
Xvfb scenarios (**1/1**, 58.95s), including no unsolicited navigation callbacks
from the hostile meta-refresh fixture. A6 isolated attachment dispatcher passes
**1/1**. The production renderer environment boundary test passes **1/1**;
pure ASan/UBSan leak checks including that launch path pass **6/6**.

Current full A8 run is **37 tests**. Known EFL shutdown leak-only reports remain
separate and not called successful. Latest physical desktop one-message check
uses the desktop's real theme context, no browser launch and transformed native
coordinates; it is running. Native one-message versus full ten-scenario output
now identifies the exact scope. Image-consent checks emit the connected GtkButton
signal rather than bypassing it by directly calling the handler. No mail policy
or safety setting changes with this test refinement.

A8 full current normal regression passed **37/37**, exit 0. Warning-as-error
build passed; pure storage/decoder/renderer-launch leak checks passed **6/6**.
Sanitized HTML/attachment-handler/MIME-UI/Google-UI verification is running.

The latest physical-desktop run with strict response sandbox still cannot offer
the link, despite a correct painted hit point: snapshot link ink lies at
(45..182,230..241), actual window ink at (45..182,334..345), and the injected
window point is (93,338). All ten Xvfb scenarios pass, including the same strict
sandbox and native input. Record the actual top-level focus state to distinguish
window-manager event delivery from renderer policy; do not change production
permissions to accommodate a failed desktop injection. The physical gate remains
pending until demonstrated, superseding the earlier pre-sandbox positive run.

The latest desktop trace confirms ACTIVE=0 and TOP_FOCUS=0 both before and
following the click. Try one scoped presentation correction: use GTK's
present-with-time with a fresh X11 server timestamp for the user-opened helper,
rather than timestamp zero. Renderer permissions and gesture checks are unchanged.
The preceding sanitizer run finished successfully: HTML/MIME-UI/Google-UI/
attachment-handler **4/4**, exit 0 (ASan/UBSan; EFL leak-only checks excluded).

### Final A5–A8 local handoff (2026-12-13)

The fresh-timestamp presentation attempt compiled but did not change desktop
behavior: native point (93,338), ACTIVE=0, TOP_FOCUS=0, VIEW_FOCUS=0 before/after
click; link not offered. Removed this unsuccessful production change. Following
multiple distinct failed input/presentation attempts, stop guessing at the same
blocker. A7 remains unchecked: layout inspected and all ten strict-sandbox Xvfb
scenarios pass, but desktop window activation/input needs a separately observable
manual/window-manager investigation. Do not loosen sandbox or user-gesture gates.

A5 expanded acceptance and A6 remain complete. Private GIO recorder dispatch for
HTML links and saved attachments passes, without launching installed user apps.
Google setup/account/connected-empty/revoked desktop captures are accepted only
for software_x11. Updated PLAN.md and HTML/MIME/OAuth documentation to replace
stale limitations/counts while preserving this desktop blocker. Draft autosave
and imports remain B3/D1, with durable storage already required by A5.

A8 local full regression: 37/37, exit 0 before the reverted presentation experiment;
final equivalent-source regression also passed **37/37**, exit 0
(`meson test -C build --print-errorlogs`; HTML 58.38s). Final
`meson compile -C /tmp/eflmail-final-build` with warnings as errors passed,
and `git diff --check` exited 0. Warning-as-error build passed;
pure ASan/UBSan leak checks 6/6; sanitized HTML/attachment-handler/MIME-UI/Google-UI
4/4. Known EFL shutdown leak-only reports are not accepted as passing. No real
identifiers/accounts/messages or real sends were used. A8 live Gmail remains
unchecked and not attempted; docs/manual-acceptance.md records the concrete
user-assisted checks. Work has advanced through all authorized local A8 checks;
remaining A7 desktop and A8 provider gates are explicitly incomplete.

### A7 manual Enlightenment acceptance — passed (2026-12-13)

User requested manual testing before any code changes. Launched the existing
build/eflmail-html-view directly on the desktop with a transient synthetic JSON
bundle, private temporary preferences and loopback-only HTTP service. No injected
input, no real account, no existing preferences, no browser launch or mail send.
Production code and engine protections were unchanged.

User reported each step successful:
1. Clicking the title activates the window; all layout/content visible.
2. Embedded green CID image visible; remote blue image absent initially.
3. Manual link click offers http://127.0.0.1:33727/link and enables the explicit
   external-open button without automatically launching a browser.
4. Clicking Load remote images for this message displays the blue image.
5. Window closed normally.

Process/session 4568 collected: LOCAL_HTTP /remote.png;
MANUAL_CLOSED exit=0 HTTP_paths=["/remote.png"]. No link-page fetch occurred;
the only monitored HTTP request was the explicitly permitted image. Server and
helper ended, temporary preferences removed. The user observation establishes
initial image denial and successful manual interactions; the final HTTP list
alone is not a timestamped proof of when the button was clicked.

A7 is now checked in PLAN.md: this manual result completes the outstanding
physical-desktop interaction gate, alongside prior inspected captures, ten
Xvfb policy/isolation scenarios and private GIO dispatch. Earlier failed desktop
injection is not reproduced by manual input; its exact cause is unresolved, not
claimed fixed. Installed browser interoperability was not tested. No source
changes and no repeated regression necessary for documentation-only acceptance;
previous equivalent-source 37/37 and sanitizer evidence remain the local baseline.

Next: A8 remains unchecked. Explain Google Desktop OAuth registration, requested
full-mail permission, unlocked Secret Service, browser callback and live-reading
checklist. No login, account inspection, token access or actual mail access until
the user explicitly authorizes a selected account. Public Google Desktop OAuth
and Gmail XOAUTH2 reference pages rechecked; no authenticated provider interaction.

### A8 first user-authorized OAuth attempt — directory permission blocker

User explicitly authorized live reading validation for one selected Gmail account,
without sending or server mutations. Browser reported callback receipt; this is
not evidence of IMAP success. User-supplied desktop screenshot shows: Account
directory must be private, owned by you and not a symlink. Do not copy screenshot
identity/client ID or callback URL/code into repository documentation.

Metadata-only inspection confirmed default ~/.local/share/eflmail is an ordinary
user-owned directory with mode 0755, rejected by google.c worker before account
store/token persistence. Restricted only this directory to 0700 via O_NOFOLLOW
open/fstat/fchmod; verified 0700. No contents/tokens/mail read, no code changes or
protection relaxation. Directory creation by calendar currently uses ecore_file_mkpath;
this is a possible creation route, not proven historical origin of this directory.
Next user action: repeat browser sign-in, report status without callback URL.
A8 remains unchecked; successful IMAP login/reading still unverified.

### A8 Gmail TLS blocker isolated and corrected

A new user screenshot shows Failed to verify peer's certificate after OAuth.
No identifying screenshot fields are copied here. OpenSSL TLS-only probe of
imap.gmail.com:993 with SNI + host/chain verification succeeds; without SNI it
receives CN=invalid2.invalid and self-signed-certificate rejection. Isolated
Ecore legacy probe fails both with default configuration and explicit system CA.
Local raw ClientHello capture confirms SNI extension absent. Upstream EFL source
review also shows legacy context default_paths_load=false and the OpenSSL
hostname setter does not transmit SNI. Public sources:
https://github.com/Enlightenment/efl/blob/master/src/lib/ecore_con/ecore_con_legacy.c
https://github.com/Enlightenment/efl/blob/master/src/lib/ecore_con/efl_net_ssl_conn-openssl.c
These observations, not an assumption about Ecore, motivated the transport fix.

Added src/imap_tls.inc: verified OpenSSL memory-BIO TLS over existing Ecore TCP,
explicit DNS SNI, chain/expiry and host/IP checks, TLS1.2 minimum, default trust or
exclusive custom CA. src/connection.c retains Ecore networking/state/parser/
reconnect, now processes encrypted input before handing plaintext to IMAP. TLS
objects reset on reconnect and free on destruction. Meson links OpenSSL >=1.1.1
only for targets compiling connection.c. SMTP and HTML permissions unchanged.

Expanded TLS fixture to six scenarios: SNI-required trusted peer, wrong CA
(even when default store trusts it), wrong host, default store, expired cert,
numeric-IP SAN (no DNS SNI). Negative cases receive no auth command. Test helper
uses '-' only as a synthetic command-line indication of no custom CA.
Initial expired-fixture generation via negative -days was rejected by installed
OpenSSL; replaced with openssl ca explicit historical validity dates. No system
clock changes. Targeted normal tests tls/connection/xoauth/monitor pass 4/4.
Warning-as-error build passed. Public Gmail TLS-only production-adapter probe
passes: GMAIL_TLS_VERIFIED_WITH_SYSTEM_TRUST_AND_SNI; NO_AUTHENTICATION_SENT.
No account tokens, messages or credentials accessed by probes.

An initially misconfigured sanitizer run enabled known EFL shutdown leak checks:
4/4 failed leak-only (including unchanged plain XOAUTH/monitor paths and the
previous 4196-byte Eina/Ecore report). Not claimed passing. Running the intended
ASan/UBSan checks with detect_leaks=0 separately; full normal regression running.
Next: collect results, then user closes/relaunches the rebuilt application and
chooses Connect saved account. OAuth grant need not be recreated merely to pick
up the new executable. A8 remains open until actual IMAP/reading acceptance.

TLS increment sanitizer result collected: tls/connection/xoauth/monitor **4/4**,
exit 0 with ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 and UBSan halt-on-error.
This is memory/undefined-behavior coverage, not a leak-clean EFL claim. The first
incorrectly configured leak-only run remains explicitly failed above. Both
currently open eflmail processes point to the previous (replaced) build executable;
the user must close/relaunch before testing the fixed adapter. No process killed
and no saved-account connection initiated by the assistant during verification.

TLS correction final regression: `meson test -C build --print-errorlogs` passed
**37/37**, exit 0 (TLS fixture six cases; HTML 58.32s). Strict warning-as-error
build and targeted ASan/UBSan 4/4 passed as recorded. README/build dependency and
docs/google-oauth.md reflect the adapter. `git diff --check` passed. A8 remains
unchecked: real public TLS handshake is verified, but successful live account
login/folder listing/message reading must now be observed by the user after
relaunch. No actual mail read/send or account/token inspection by the assistant.

### A8 current desktop result and persistence correction

Latest user-supplied desktop capture shows Connected — IDLE, folders, message
list and a rendered plain-text message. No private identity, subject, body or
screenshot content is copied here. This is evidence of a current live Gmail
connection and rendering; it is not evidence of restart grant persistence or
measured new-message IDLE latency. Screenshot also shows Invalid storage input
in the lower status area; local-storage origin remains under investigation.

User explicitly corrects the earlier expectation: authorization was NOT saved.
Do not treat the current successful connection as proof that Connect saved
account worked. Assistant's earlier guidance about an already saved grant was
unverified. Clarify whether the user had to repeat browser sign-in and what the
saved-account attempt displayed, before attributing the persistence failure to
Secret Service, configuration or UI. No token-store inspection performed.
A8 remains unchecked; persistence and the separate local-storage error are open.

### A8 saved-account restart now observed; folder-selection regression

User clarifies the two latest screenshots: previous one is folder navigation,
latest is the result after the requested close/relaunch and Connect saved account.
Latest shows Connected — IDLE, folders and a rendered message. Saved authorization
restart/reuse is now validated for this account; the earlier browser re-sign-in
was a different attempt. No private message/screenshot contents copied here.
This does not validate measured new-mail IDLE latency or all A8 checks.

Navigation capture reports NONEXISTENT Unknown Mailbox for a namespace parent;
UI selection highlight can be newer than that failed request. Source review
shows LIST attribute flags are discarded. Synthetic LIST now includes mixed-case
Noselect and NonExistent parents plus NoSelectExtra lookalike on a selectable
folder. Before correction, connection test fails: 7 folders instead of 5 (two
assertions). Filter exact nonselectable flags in extract_folder_name; retain
selectable children and lookalikes. Live LIST flags were not captured, so this
reproduces the protocol defect without claiming the server's unseen attributes.
Invalid storage input is separate and still unresolved; keep A8 unchecked.

A separate synthetic header regression reproduces a storage-input incompatibility:
header decoder preserves literal HTAB and decoded CR/LF/HTAB/DEL, while the
metadata store rejects C0/DEL. Legitimate tabbed Date/Subject headers therefore
can abort persistent history batches. Three new header cases fail before fix.
Normalize controls to spaces only in decoded single-line header metadata; retain
strict store validation and body-text newlines/tabs. History's 10,000-row fixture
now includes tabbed Subject/Date in every message, proving persistence across
all scenarios rather than merely testing a string helper. This is a demonstrated
synthetic failure; the current live Invalid storage input has not been traced
to an exact field, so do not claim its cause proven or live resolution accepted.
No live store/mail inspection or server modifications performed.

Header normalization/history check: connection and all 10,000-row history
scenarios pass; one new unit expected two spaces for decoded CRLF, but the
existing text conversion normalizes CRLF to LF before header flattening. Corrected
that test expectation to one space. No change to body conversion semantics.

Folder/header increment targeted results collected: normal connection/TLS 2/2;
normal header-history stress passes (19.35s) and corrected message unit passes
in the final regression. ASan/UBSan connection and tabbed-header history passed
(30.10s, EFL detect_leaks=0). Old expected-CRLF-space unit failure was the only
failure in that three-target run; rerun of corrected pure message test passed
1/1 with detect_leaks=1. Warning-as-error build passed after the test correction.
No live account connection/read initiated by the assistant in this increment;
all code validation used synthetic fixtures. Full 37-test regression running.

Folder/header increment final acceptance: complete normal regression **37/37**,
exit 0 (`meson test -C build --print-errorlogs`, history 20.40s, HTML 58.49s).
Strict warning-as-error compilation passed. Targeted sanitizer results above
collected; no sanitizer diagnostic remains after correcting the test expectation.
Live validation of folder navigation and the original storage error is still
pending. Next user action: close/relaunch rebuilt eflmail, Connect saved account,
select INBOX then a real selectable child folder; report status/capture. Do not
repeat browser consent unless a specific saved-account error requires it. No
extra account access or server changes authorized beyond the agreed A8 reading.

### A8 deployment-to-build-tree correction before retry

Newest user screenshot still shows selectable namespace parent and its failed
EXAMINE. Metadata checks found a concrete handoff mistake: normal build/eflmail
was timestamped 01:06:15, older than connection.c (01:23:25) and message.c
(01:24:26). meson test rebuilt test targets, not the normal application. The
warning-as-error application was rebuilt in /tmp, not the user-launched build.
Running user application matched the stale normal binary inode. Therefore this
capture does not test the folder/header corrections, and is not evidence that
they failed live. Assistant acknowledged the erroneous relaunch guidance.

Ran `meson compile -C build eflmail`: compiled src/message.c and src/connection.c,
linked the actual application, exit 0. Verified normal binary newer than both
sources and contains the NonExistent filter literal. No source modification,
server access, token reads or automatic user process termination. Prior 37/37
regression applies to these unchanged sources. Next user retry must close the
old windows and launch this now-rebuilt executable, then Connect saved account.
Always build the actual user-launched target before requesting a future retry;
passing test-target compilation alone is insufficient deployment evidence.

### A8 rebuilt-application live retry — navigation/history passed

User reports the requested retry works; latest desktop capture inspected.
Confirmed: Connected — IDLE, selectable child folders present, namespace parent
no longer offered, message rendering and cached/online availability labels,
3131 headers synchronized — complete. Invalid storage input is absent. User
report validates navigation after the requested INBOX/Brouillons retry; capture
itself shows INBOX, not every visited folder. No private identity, message
subject/body or screenshot reproduced here. No server count independently
compared; the total is the application's displayed synchronization result.

Folder filtering and persistent header-history acceptance now pass this live
retry. The precise offending original header was never inspected, so no claim
that a particular live field contained tabs. Earlier screenshot still ran the
old binary; new result uses the rebuilt target and supersedes that failure for
this path. Saved OAuth restart reuse already observed in preceding retry.

A8 remains open: actual HTML/MIME/attachment behavior, history paging/oldest mail,
new-mail IDLE latency, reconnect and explicit offline/restart body checks still
need their user-assisted observations. Next guide the user to View HTML for an
already selected message and inspect layout/default image block/closure. No
automatic remote-image consent, sending, server mutation or additional account
access. This increment updates evidence/docs only; production source remains
that of the successful 37/37 regression and explicit main-target compilation.

### A8 real-message HTML manual check — passed for selected message

Following the request to open View HTML, inspect layout with remote images left
blocked and close the helper, the user reports everything works. Record this as
manual acceptance for the selected real message, not every MIME layout/provider
or the entire A8 checklist. No real message content or identity copied into the
repository; no remote-image consent, attachment-handler invocation or send was
requested. Source unchanged, no additional tests needed for evidence-only update.

Next guide a bounded live paging check (Older then Newest); oldest-message reach,
attachments/other MIME, explicit offline/restart and network reconnect/new-mail
arrival latency remain unverified. Keep A8 unchecked.

### A8 paging passed; final embedded HTML requirement recorded

User confirms Older and Newest both work. Record bounded manual paging and
return-to-newest acceptance, not oldest-message reach or independent history
completeness. Added the user's final integrated-HTML requirement to SPEC.md and
future B0 in PLAN.md: embed in the main EFL reading pane, preserve current safety
boundaries and verify actual desktop interactions/resource cost. A7 helper is
explicitly interim and remains operational; this does not reopen validated A7
or expand current authorized implementation beyond A8.

Next user-assisted A8 check: select an already cached message, Offline -> Work
offline, then reopen that cached message; confirm Offline state and complete
body, with network still available to other applications. No bulk download,
cache clear, policy/budget changes, browser authorization or server mutation.
No code changed; these are evidence and scope documentation updates only.

### A8 offline cached body/HTML observed; image-origin check pending

User reports image absence only in HTML while offline. Latest user-supplied
capture confirms Offline footer, cached header history, a cached selected message
rendered as plain text and HTML, and disabled Load remote images button. The
main top status still says Opening cached account — offline despite usable
content; record as a misleading/stale status label for a later UI increment.

This validates basic offline cached-body/HTML reading for this selected message.
Empty image placeholders are consistent with default offline remote-resource
denial, but screenshot alone cannot classify their src as remote versus CID.
No message source inspected or remote hosts contacted by assistant. Do not claim
all embedded-image handling accepted or remote-image caching implemented.
Next: close helper, Offline -> Reconnect, wait Connected, reopen same HTML and
let user explicitly choose image loading; compare. Offline mode is application
state, independent of the desktop's network availability. Offline restart,
oldest history, attachment and measured IDLE/reconnect checks remain pending.

### A8 manual reconnect and explicit remote-image loading — passed

User confirms images return after closing offline helper, Offline -> Reconnect,
waiting Connected, reopening the same message HTML and choosing Load remote
images. This validates explicit application reconnect and image-consent behavior
for this message, alongside offline denial and readable cached body/HTML. No
remote resources were fetched directly by assistant; the user chose loading.
No claim that every absent offline image is necessarily remote or that CID
coverage across real messages is complete; independent synthetic CID tests pass.
Images fetched from remote sites are not currently cached for offline reuse.
Do not treat their offline absence as cache corruption or weaken offline policy.

Next user-assisted check: close/relaunch, enter same Google address, choose Open
cached Google account (offline), and read a cached message. This establishes
explicit offline restart persistence without provider login or new consent.
A8 remains unchecked; oldest-history reach, real attachment cases, new-mail IDLE
latency and transient network-interruption recovery still unverified. Documents
only; code and previous passing test/build baseline unchanged.

### A8 explicit offline restart persistence — passed

User confirms the requested sequence succeeds: close/relaunch, same Google
address, Open cached Google account (offline), read a cached message. Record
live local-data persistence and offline text readability without provider login
or new OAuth consent. Previous same-session offline HTML/image-block checks and
explicit Reconnect/remote-image consent remain separately accepted. No private
message/identity/file contents recorded; no assistant account access or send.

A8 remaining user-assisted items: representative real attachments/MIME save,
reach oldest message, observe new arrival/IDLE latency without client refresh,
transient network-interruption recovery. Saved authorization reuse and explicit
application offline/reconnect are already passed and must not be needlessly
repeated. Next guide attachment listing on a user-chosen message after Reconnect;
no external opening/execution or server mutation. Source unchanged, evidence-only.

### A8 current user report: only 27 messages after reconnect — clarify before fix

User initially typed 227, then immediately corrected to 27. Use 27; do not infer
a server deletion or overwrite prior 3131-header acceptance. Latest available
capture (02:02:10) still shows 3131 synchronized — complete and cannot demonstrate
the new report. Clarification pending: same INBOX versus another folder, counter
versus traversable list/page, current loading/complete/error state. Pause the
attachment check until this discrepancy is understood. No cache clear, database
mutation, provider queries or code changes made for this report. Source review
confirms 50-row paging, but does not explain 27 without the current UI evidence;
do not assume paging alone is the cause.

### A8 count discrepancy explained by current capture

New capture inspected after user's correction to 27 and confirmation of INBOX.
It displays 3131 headers synchronized — complete, and 27/3131 downloaded;
0 pending, 0 unavailable. Therefore 27 refers to cached/downloaded bodies, not
mailbox header total. Current UI evidence does not show a reduction to 27
messages. Message lists remain bounded pages accessed with Older/Newer/Newest;
online uncached bodies are retrieved on demand. No cache clear, reload or
storage correction needed for this report, and no server count independently
queried. Do not copy private screenshot subjects/identities/contents here.

Usability finding: bare downloaded wording can be mistaken for total message
availability. A future focused UI increment should explicitly distinguish header
total, current page and locally cached bodies (English application strings),
without implying that all bodies should be downloaded or changing retention.
Resume user-assisted attachment listing; A8 remains incomplete as recorded.

### Final reader UX: attachments integrated alongside HTML

User requests the same integrated direction for reading attachments. Recorded in
SPEC.md and future B0 in PLAN.md: attachment filename/size/local availability
and explicit Save/Open within the main message pane; separate A6 list window is
interim. Native destination file chooser remains appropriate. Preserve exclusive
private saves, overwrite/path protection, offline states and explicit external
opening; no automatic execution. No composer scope change and no implementation
started beyond the currently authorized A8 validation. Source unchanged.
A8 real-attachment listing/save check remains pending; future integrated UX is
not a claim that today's attachment window is complete final design.

### A8 real attachment listing and save — passed

User confirms the requested actual-message attachment list displays name/size
and saving to a new available destination succeeds. No external file open was
requested, and no filename/content copied here. Treat this as manual real-MIME
attachment listing/save acceptance, not independent byte comparison, overwrite
refusal or installed-handler interoperability (synthetic tests cover those paths).

Next user-assisted check: leave the client open, interrupt desktop networking
briefly, restore and observe status/automatic recovery without browser re-sign-in
or sending mail. Actual transport interruption is separate from previously
validated explicit Work offline/Reconnect. If recovery is not visible, collect
status/capture rather than claiming success or immediately recreating the grant.
A8 remains open for this, oldest-message reach and new-mail IDLE arrival latency.
Documentation only; no source changes or assistant provider access in this step.

### A8 live network interruption/recovery — passed

User reports the requested desktop network interruption transitions eflmail to
Connecting; after network restoration it returns Connected, reloads headers,
then Connected — IDLE, without browser reauthorization/manual Reconnect. This
validates observed automatic recovery on this environment/account. No exact
latency measured; no claim about every failure timing or interruption during
retrieval. Prior explicit Work offline/Reconnect remains a separate check.
No mail sent and no assistant-driven account/network mutation.

Remaining A8 delivery gates: reach oldest INBOX message through bounded paging,
and observe a naturally arriving new message/IDLE update without manual reload.
Do not send real test mail under the standing instruction. Next guide Older to
the final page and then Newest; UI currently has no direct Oldest shortcut.
For 3131 headers and 50-row pages this may take 62 Older actions from newest;
this is a usability limitation, not permission to load all widgets or infer
oldest-message acceptance from earlier one-page navigation. Source unchanged.

### A8 oldest message and return-to-newest — passed

User confirms the requested complete Older traversal, opening the last/oldest
message and returning with Newest work. This completes the live oldest-history
reach/read gate for the selected INBOX. User observation, not an independent
server-content/count comparison; no private message details copied here.
Saved OAuth reuse, real MIME/plain/HTML, selected attachment listing/save,
offline/restart body persistence and automatic network recovery remain accepted
in their previously recorded scope. Whole normal regression baseline 37/37,
strict build and targeted sanitizer evidence unchanged; no source changes.

Last outstanding A8 delivery gate: observe an actual new incoming message
appearing automatically without Reload/reconnect and note approximate latency.
The Connected — IDLE label alone is insufficient proof of arrival handling.
Standing no-real-send instruction remains active: await a naturally arriving
message, do not send or ask for a real test email. A8 stays unchecked while this
user-assisted observation is pending. Other optional/manual compound scenarios
retain their recorded limits; no unperformed check is silently marked passed.

### A8 complete — first Gmail reading delivery accepted

Following the explicit request to observe the next natural incoming message
appearing automatically without Reload/reconnect, the user confirms it works.
Treat this as a user-reported real arrival/detection pass. No numerical latency
was supplied, so none is invented; Connected — IDLE alone was not used as proof.
No test email was sent or requested. No private message/identity/content recorded.

All core A8 gates now have local and/or separately authorized user-assisted
live evidence: OAuth and saved-grant reuse; folders/history/oldest/newest;
plain/HTML/MIME and selected attachment save; offline restart persistence;
network-interruption recovery; actual new-message detection. Earlier failures
(directory permissions, TLS SNI/default trust, namespace filtering, header
controls and stale user-launched binary) and the successful retries remain
recorded above. User's 27-versus-3131 report was a body-cache counter distinction,
not demonstrated missing message headers. Main target actually rebuilt before
successful final live retries; normal 37/37, strict build and targeted sanitizer
baseline unchanged. Known EFL shutdown leak-only reports are still not passing.

Marked A8 complete in PLAN.md. Updated README and OAuth/HTML/MIME/history/manual
acceptance docs to distinguish first-account live results from simulated tests
and extended unperformed checks. Core A8 is complete for this selected account
and environment, not every provider/MIME, independent count/byte comparison,
installed app interoperability, exact latency or prolonged stability. No server
mutation or mail send. No code change in this evidence-only closing increment.

Authorized A5-through-A8 work is finished. Do not autonomously start Delivery B
or access another account. Next product milestone is planned B0: embed HTML and
attachment controls in the main reading pane, preserving working helper/list
and all current protections until replacement is verified. Await the user's
next implementation instruction. Usability backlog also includes direct Oldest,
explicit header/page/cached-body counts, decoded folder display and stale
Opening cached account status; these are not silently claimed implemented.

### Delivery B authorized; B0 first attachment integration increment

User now explicitly requests progressing through Delivery B. This supersedes
prior instruction to stop after A8, but does not authorize real sends, account
mutations, other accounts, existing contact import or actual signature assets.
Start B0 in small verified increments. Existing Git changes (including ui.c)
are preserved, no reset/commit. Read QWEN/SPEC/PLAN/current handoff and EFL legacy
reference/example before UI edits. No subagents requested or used.

First B0 increment: virtualized attachment rows in the main reading pane,
filename/type/size/loaded-local state and explicit existing Save/Save and open
actions. Toolbar toggles visibility; no attachments consume no pane space.
Existing separate-list implementation retained as fallback when no inline host.
Saving, private exclusive writes and explicit external opening retain their
existing worker behavior. Model changes clear rows and pending selectors. Test
MIME UI now exercises inline rows, visibility toggle and actual row Save signal;
no installed handler or real mail used. Compiling and targeted checks next;
B0 remains unchecked, HTML still uses the verified protected helper.

First inline attachment test failed: rows/actions not realized. Actual desktop
capture showed no panel despite two model rows/visible state. The genlist's
initial minimum-height hint was overridden by widget sizing. Replace box sizing
with an adjustable vertical elm_panes allocation (reader/attachments), collapsed
when no model; this targets the demonstrated geometry failure rather than
changing row actions without evidence. Compile and retest before more UI work.

Vertical panes fix succeeds on the actual desktop fixture: inline attachment
rows, name/type/size and Save/Save and open buttons visible; save/overwrite/
helper lifecycle pass. Capture inspected at /tmp/eflmail-b0-inline/
mime-attachments-inline.png. Xvfb default backend still gives genlist geometry
0,0,0,0 with zero realized rows despite visible state; software_x11 desktop has
real geometry. Pin this UI fixture (not app/global config) to software_x11, as
already required for Google desktop captures. No claim that every accelerated
backend passes; verify targeted and full regression after this scoped change.

Pinning software_x11 alone did NOT fix headless realization: same 0x0 list and
zero rows. Do not retain the earlier backend hypothesis as established cause.
Three scoped layout/fixture approaches have not resolved the headless gate;
stop blind changes and collect ancestor geometry plus withdrawn/iconified state
before selecting any further correction. Desktop fixture passes current inline
rows/save; Xvfb failure remains explicit and B0 unchecked. No global setting,
renderer permission or user account changed.

### B0 headless blocker isolated before code changes (resume)

Recovered interrupted diagnostics: whole main layout, not just genlist, has
zero/stale geometry; WITHDRAWN=1, ICONIFIED=0. Reader root is not allocated to the
1000x600 client area. No further production changes during investigation.
Controlled comparison used the SAME binary under Xvfb with a temporary minimal
X11 manager publishing WM_STATE=NormalState and handling Map/Configure. Exit 0:
WITHDRAWN=0, root 1000x600, attachment list 463x147, two realized rows. This
isolates missing headless WM state/layout lifecycle, not action-widget failure
or an established engine-specific failure.

Added fixture-only headless_wm.c and test_x11_ui.py; Meson uses them for mime-ui
and isolated attachment-handler. Manager startup refuses a display already owned
by a WM; wrapper owns/kills only its test process group and manager. No focus
injection, app changes, renderer relaxation, global configuration or live account
access. Existing inline pane/model/save changes preserved. Add managed-window
and nonzero geometry assertions. Initial targeted result mime-ui passes 1/1;
handler wrapper edit assertion failed before completion, so its first invocation
still omitted the manager and failed as expected. Corrected its actual command
construction; both targets must pass before the complete regression.
B0 remains unchecked: inline attachment increment in validation; HTML separate.

B0 headless fix targeted **2/2** and full normal **37/37** pass, exit 0; strict
build passes. User then reports EFL node_get Genlist.Item not registered in
manager at connection. Same error reproduced on actual desktop with synthetic
account before attachment actions; not attributed to the proven withdrawn
headless blocker. Added an Eina logging observer in MIME UI test that preserves
stderr output and fails on this exact error. Baseline actual-desktop run now
fails with one node_get error, demonstrating a meaningful regression check.

The initial message list programmatically selects the first newly appended item
before focus registration. Temporarily disable only focus-on-selection around
that automatic selection, restoring the original setting immediately. Preserve
message loading/selection and normal user keyboard/pointer policy. This is a
scoped hypothesis tied to the reproduced initial-connection path; verify against
the same desktop fixture before claiming the user's logs resolved. No suppression
of logs, global focus policy or renderer safety changes. User reports connection
as trigger; no real-account repro or token inspection used by assistant.

Scoped focus-on-selection=false attempt did NOT fix node_get; removed it.
Instrumented log observer identifies the exact failing object as the FIRST
MESSAGE row at phase 1; attachment row is NULL, so inline attachments are not
the trigger. Upstream elm_genlist.c selection path has an unconditional final
manager focus request when content-focus policy is disabled; the item-focus
path otherwise defers unrealized item focus correctly. Installed 1.29 tagged
source URL unavailable; upstream master is supporting context, with runtime
before/after tests required for the installed library.

Use content-focus policy=true only around the automatic initial selection,
then restore the prior widget setting; don't change normal keyboard/pointer
selections. Compile and compare the identical desktop repro, failing on any
not-registered log rather than suppressing it. Only one unsuccessful production
focus approach so far; subsequent change is based on object identity and code.

Second content-focus-policy=true attempt also retains the same one-message-row
error; removed. Do not retain either policy tweak as a fix. Third approach
follows demonstrated focus registration lifecycle: load the initial content
without selecting the unrealized row; defer actual Genlist selection to its
realized event. That event is emitted after the block focus nodes register in
upstream code. Suppress duplicate content reload only for this programmatic
highlight; ordinary user selection retains its callback/focus behavior. Pending
selection is cleared before row deletion or user changes. No timers, delayed
polling, log suppression or private EFL structures. Verify before acceptance;
if this fails, record the remaining focus blocker and stop speculative variants.

Realization-based selection correction passes the IDENTICAL actual-desktop
synthetic repro: exit 0, zero not-registered errors (baseline exit 1, one error).
No actual attachment row existed at original failure; main message first-row
selection timing is the demonstrated path. Add assertions that the initial row
really is selected after layout and selected content UID matches, preventing a
false pass from simply disabling selection. Preserve original pointer/keyboard
callbacks. Existing log observer reports/fails future matching errors rather
than suppressing diagnostics. Final full suite, strict build, targeted sanitizers
and user-launched target compilation next. Live-user reproduction still needs
relaunch after this concrete rebuilt binary; no claim all EFL errors are fixed.

B0 post-focus actual desktop fixture rechecked with strict assertions: exit 0,
zero node_get errors, first message really selected and content UID matches,
inline list 463x147 with two realized rows. Inspected new synthetic capture:
/tmp/eflmail-b0-verified/mime-attachments-inline.png. Save, overwrite refusal and
explicit fake-handler dispatch run through real row action widgets. WM helper's
refusal of a second manager independently verified in a private Xvfb display.
Strict warning-as-error build passes; ASan targets compiled after reconfigure
(the first compile invocation could not find newly added target until metadata
regenerated). Full final suite and sanitizer execution still to collect.
Docs reflect inline attachments and fixture cause; B0 remains unchecked.

### B0 resume handoff — headless blocker resolved, connection focus repro fixed

Final current-source normal suite: **37/37**, exit 0 (HTML 58.42s, inline MIME UI
5.84s, isolated attachment handler 5.91s). Full warning-as-error build passed.
Targeted ASan/UBSan inline MIME UI/attachment-handler **2/2**, exit 0 (5.97s/6.16s),
with detect_leaks=0 for known separately unresolved EFL shutdown leak reports.
These are not claimed leak-clean results. Actual desktop synthetic fixture
passed with zero not-registered focus logs and selected-row/content assertions;
its rendered inline pane capture was inspected. Test button actions use actual
widget signals; this is not a new manual live-account acceptance claim.

Explicit `meson compile -C build eflmail` passed and binary timestamp checked
newer than ui.c; user-launched target contains the fix. User should close/relaunch
old windows to confirm their connection-time log no longer appears. Existing
user Git changes preserved, no reset/commit/push, packages or global desktop
configuration changes; no real account access, messages or sends in this increment.

Completed verified increment: inline attachment rows/save actions with retained
legacy fallback; missing WM lifecycle corrected in headless fixtures; automatic
message selection now waits for realization while content loads immediately.
Normal pointer/keyboard selection callbacks unchanged. Matching focus errors
remain visible and fail the regression observer. No HTML protection changed.

B0 itself stays unchecked. Continue with larger attachment-set/resize/account-
switch coverage and safe embedded HTML integration; current maintained WebKitGTK
reader still opens separately. Earlier source/API review found GtkPlug/XEmbed
possible on X11 (GTK3 official docs); no embedding prototype or production bridge
has yet been implemented/accepted. No WPE installation or guessed EFL widget.
Use preserved helper until any replacement passes actual rendering/focus/links/
scrolling/lifecycle/network-policy and whole-process measurement gates. Delivery
B remains authorized; no new real-account/server mutation permission inferred.

### B0 attachment virtualization/lifecycle increment

Expanded synthetic inline fixture to 64 MIME attachments, bounded realized-row
count, scrolling to last row, 1200x720 -> 800x480 resize, selector cancellation
on model switch, and stale save completion with equal numeric UID after a new
model/account selection. Baseline completion overwrites the new reader status:
regression fails before fix (reproduced with valid old model ref after correcting
an initial test ordering). Save completion now requires both UID and the same
retained content model; an old operation can finish its explicit save without
clobbering another selected message's UI. No operation silently retargeted to a
new model. Existing exclusive save/explicit open behavior unchanged. Validate
stress/resize rendering before moving to HTML host integration.

Attachment stress/lifecycle increment accepted locally: targeted 2/2; full
37/37, exit 0 (HTML 58.17s; extended MIME UI 7.05s, attachment handler 7.22s).
Strict build passes; ASan/UBSan MIME UI/handler 2/2 (7.30s/7.49s), detect_leaks=0
for previously recorded EFL leak-only limitations. Actual desktop synthetic
stress passes with zero focus errors; 64-row list reaches last item after
resizing, screenshot /tmp/eflmail-b0-many/mime-attachments-many.png inspected.
An initial test scrolled and resized simultaneously; that invalidated its scroll
target before layout. Separate resize settling from item_show to test actual
last-row reach, retaining virtualization assertions and action widgets.

### B0 X11 embedding feasibility prototype — native input and sizing pass

Before production changes, compiled temporary prototypes using installed GTK3
GtkPlug and EFL/Ecore_X. Maintained toolkit XEmbed interop, not a fake HTML
renderer. Helpers/probe only synthetic label/button/entry; no WebKit/mail/account
access or application renderer-policy change. Native XTest input under isolated
Xvfb + fixture WM verifies button click and entry text 'test'. Both pass, host
exit 0; child fills actual 800x531 slot after configure negotiation. No pointer
injection into user's desktop. Wrapper strips EFLMAIL_ environment names.

Temporary files: /tmp/eflmail-host-probe.c, /tmp/eflmail-plug-probe.c,
/tmp/eflmail-embed-probe.py and compiled counterparts. Run:
xvfb-run -a python3 /tmp/eflmail-embed-probe.py
Build each C with -std=gnu11 -Wall -Wextra -Werror and pkg-config elementary
ecore-x (host), gtk+-3.0 (plug). These are feasibility artifacts, not installed
production UI or accepted HTML rendering.

Concrete protocol findings: ignore socket's own MapNotify (it is not its child);
on child create, parent sends EMBEDDED_NOTIFY/activation and maps child. Handle
child map/configure requests with parent's SubstructureRedirect selection,
forcing slot dimensions and returning ConfigureNotify; otherwise GtkPlug remains
1x1/unmapped or self-resizes to its requested minimum 300x103. Native input and
full sizing then pass. Focus request uses XEmbed op3 -> native child focus plus
activation/FOCUS_IN. EFL canvas click restores main native focus. Current
prototype lacks production lifecycle/security/API boundary checks and is X11
only; do not mark B0 complete. Production main app still uses separate HTML.

Next production increment: adapt protected html_view to optional validated socket
ID, retain separate fallback; host native slot in main EFL reader with owned
handlers/cleanup and unchanged worker/environment isolation. GTK controls must
wrap/stack within a narrow reader; preserve all WebKit CSP/filter/JS/offline/
consent boundaries and account/message lifecycle. Tests must exercise real
WebKit in this host, not infer engine safety from the GTK-only feasibility probe.

Visual acceptance correction: inspected 800x480 stress capture shows toolbar
minimum width centers/clips reader children, truncating filenames and Save/Open
buttons despite logical row existence. Do not equate the earlier stress test
pass with complete visual acceptance. Added actual action bounds assertions
against main window width; baseline fails. Stack the reader toolbar actions
vertically so summed horizontal button widths no longer impose a too-wide
minimum on the whole reader. Retest bounds and inspect resized desktop capture.

XEmbed feasibility now additionally handles child configure/map requests via
WINDOW_CHILD_CONFIGURE (SubstructureRedirect), overrides child size to slot and
sends ConfigureNotify. Isolated native test passes with GtkPlug allocated exactly
800x531, button click true and keyboard text 'test' true. Initial 1x1/minimum-size
failures were protocol negotiation errors in temporary prototype, not a WebKit
failure. Prototype still GTK-only; no production HTML host or security acceptance.

### B0 first protected WebKit embedding increment — compiles, validation pending

Narrow toolbar correction passes targeted 2/2 and inspected resized desktop
capture: names and both Save/Open buttons remain fully inside 800px window.
Added ui_html_embed.inc using optional installed ecore-x, a native reader slot,
owned XEmbed map/configure/focus/traversal handlers and slot cleanup. GtkPlug
mode in the existing protected helper is requested via validated --embed XID;
old helpers reject extra CLI args rather than silently opening another window.
Non-X11/no-ecore-x retains explicit separate-window fallback. No WPE/packages.

View HTML toggles an embedded view/Plain text on X11. Model/account change and
account popup stop the host/worker before overlay or permissions can outlive
selection. Geometry follows its Evas placeholder inside the reading pane; native
children cannot cover the separate attachment region. GTK controls stack/wrap in
narrow view; fixed standalone default size applies only to standalone mode.
All existing WebKit settings, CSP, default-deny request filter, consent, sender
binding, offline override and EFLMAIL_ environment stripping are unchanged.
CLI XID is an unsigned nonzero 32-bit decimal; helper rejects non-X11 embedding.

Attachment save feedback moved to a separate reader notice so saving the current
attachment no longer replaces the message body (nor disappears behind native
HTML). Stale completion test now checks both preserved body and new-context
notice. Tests inspect real native parent/child geometry and capture embedded
WebKit; no inference that GTK-only probe validated HTML policy. First full
compile passed; targeted runtime and actual rendering/network acceptance next.
Do not mark B0 complete yet or claim Wayland embedding.

Initial protected embedding target checks pass 4/4 (standalone ten-case HTML,
inline MIME, handler, environment boundary). Actual desktop main-window capture
/tmp/eflmail-b0-embedded/mime-html-embedded.png inspected: protected controls and
real WebKit-rendered Synthetic HTML inside EFL reader; attachments/notice outside
native surface. No new top-level HTML window, no focus errors.

Added separate html-embedded regression using the production EFL host and a
compile-time instrumented WebKit helper (test_html stdin/--embed mode). It reuses
all ten hostile HTML/network scenarios and private URI recorder, with account/
sender/offline binding preserved through real worker serialization. No runtime
production test endpoint or policy override. First case failed with generic
helper-unavailable notice; test host must inherit synthetic helper diagnostics
instead of production silence to isolate it. Its initial 1000x600 viewport also
cannot contain fixture's fixed-position link at CSS y=240; give this hostile
fixture a controlled 1600x1000 window and Xvfb screen, keeping narrow-layout
coverage separately in MIME stress. Corrected two test indentation warnings.
B0 remains unchecked pending embedded matrix, native interactions, rendering,
resource measurement and final regression. Production HTML policy unchanged.

Embedded policy matrix passes 1/1 across all ten real-WebKit/production-EFL-host
scenarios (61.68s): default block, opt-in, sender approval/revocation, other sender/
account, offline override, missing-filter fail-closed, native link activation and
private GIO recorder dispatch. Loopback requests limited to allowed image paths;
no installed browser launched. Child diagnostics inherited only by compiled
synthetic host target, not production. Full application/CSP/filter settings remain
unchanged. Actual WebKit embedding captured inside main EFL pane with attachment
and feedback regions outside native slot; inspected, zero focus errors.

Add native PageDown/PageUp checks to embedded once scenario: a fixture-only tall
spacer makes scroll measurable; trusted Cairo snapshots check known CID/remote
green pixels disappear/reappear. Keyboard uses XTest through actual GtkPlug/XEmbed
focus, never script evaluation (JS remains off). Renderer controls already use
real button signals and native link input. Run this meaningful keyboard check
before resource measurement/final 38-test regression and B0 acceptance.

Keyboard test first failed a too-broad visual assertion. Diagnostics confirm
native focus is the plug and GTK view/top-level focus are both true; PageDown
leaves only 168 green pixels, not the >400-pixel CID marker. Remote images and
CSS background reuse the same green raster, so zero green across the entire
viewport is invalid. No production focus change made. Record initial CID-only
horizontal bounds, then count only that image's columns on PageDown/PageUp.
This isolates target visibility rather than weakening a failed focus check.

### B0 native EFL controls requirement

User requires Elementary/EFL buttons, image permissions, link confirmations and
status messages; only the HTML surface may use embedded WebKitGTK. SPEC.md and
PLAN.md updated. Current embedded GTK controls are an intermediate implementation
and do not meet that criterion. Preserve all policy enforcement in the isolated
renderer; add bounded bidirectional IPC so EFL can present consent and status.
Measure the EFL host and engine tree separately. Existing edits preserved; B0
remains open. Latest embedded keyboard/policy matrix passed 1/1 (63.72 s), ten
synthetic scenarios; not a new real-account or manual acceptance.

Native controls increment compiles: new `--surface` mode creates WebKit only,
and `ui_html_controls.inc` presents Elementary image load/approval, explicit link
confirmation and escaped status text. Commands/states travel over private bounded
newline JSON streams (32 KiB commands, 64 KiB events, bounded queues). Helper
still enforces offline/filter/policy rules; link confirmation must match its
current selected URI. Legacy standalone helper retained for reference tests;
unsupported embedding in the app falls back to plain text, not GTK chrome.
New display-free protocol test passes, including fragments, coalesced commands,
oversized lines, invalid/NUL values, offline refusal and stale-link refusal.

Initial targeted regression: standalone HTML, MIME UI, environment stripping
3/3 pass; embedded test intermittent child-exit failure (offline, then blocked-
again). A later full embedded matrix passed but did not resolve the race.
Isolated `/tmp/eflmail-child-probe-elm.c`: 100 synthetic short-lived children,
2 ECORE_EXE_EVENT_DEL events for unowned children, same PIDs subsequently fail
GLib waitid(ECHILD). Ecore-only variant: 100/100 pass. This demonstrates competing
child reapers, without WebKit/mail/network. No global signal handler changes.
Replace GSubprocess ownership with posix_spawn registered on the Ecore loop;
all serialization/stream I/O stays on workers, Ecore alone receives exit status,
pidfd cancellation avoids recycled PIDs. New module `ui_html_process.inc`.
Revalidate before claiming the increment complete; B0 still unchecked.

After single-owner child-status change, targeted **4/4** pass (html-surface,
html-embedded 64.53 s/ten scenarios, mime-ui, renderer-env). No competing GLib
child watcher remains in this renderer launch path. Closing the main window now
drains cancelled renderer workers while Ecore still dispatches child exits.
Next visual increment keeps the selected URI visible in its own escaped EFL
label even when image-policy status changes, and compacts primary reader actions.
Run desktop capture, full regression, strict build and resource sampling before
B0 acceptance. No real account opened or mail sent.

Desktop synthetic capture `/tmp/eflmail-b0-native-controls/mime-html-embedded.png`
inspected: Elementary chrome uses Enlightenment's theme; only message pixels use
WebKit. First simultaneous sample: host PSS 24,233 KiB, engine PSS 174,195 KiB.
CPU values invalid as production-idle evidence: fixture still polled at 100 Hz.
Suspend that timer for seven seconds before measuring. Second desktop run then
failed the later attachment-row realization check after the idle pause; its cause
is not established (desktop WM/layout timing remains a hypothesis). Do not report
that run as passed or use its missing output.
Separate the resource-only path: sample, stop renderer and check teardown; keep
attachment stress in the existing normal regression. Strict -Werror build passes
(exit 0); ASan/UBSan build compiles, runtime checks pending. Full 39-test run in
progress; one additional parent-driven lifecycle test prepared (not yet run).

Parent-driven lifecycle test passes (5.63 s): Account popup stops/unmaps HTML
before drawing; immediate equal-UID account/model replacement cancels an unstarted
worker; closing with an active engine drains workers without surviving children.
Environment test also passes after adding closefrom(3) to posix_spawn file actions
and a non-CLOEXEC descriptor sentinel. Existing credential-variable stripping
remains enforced. This avoids leaking unrelated sockets/DB/keyring handles.

Resource-only run on Enlightenment passes after suspending fixture polling.
`EFLMAIL_UI_SCREENSHOTS=/tmp/eflmail-b0-native-controls python3
src/tests/measure_html_ui.py build/test_mime_ui
/tmp/eflmail-b0-native-controls/resources-idle.json` exits 0. Simultaneous sample
5.92 s after readiness: EFL host (1 process) RSS 53,332 KiB / PSS 22,055 KiB;
WebKit tree (8 processes) RSS sum 371,148 KiB / PSS 186,997 KiB. PSS readable for
both groups in that sample (one unreadable process occurred earlier in peak
tracking). No CPU tick increase in either group over 2.81 s; not a claim of zero
production CPU. RSS sums double-count shared pages. Small static synthetic HTML,
one offline account fixture, no real mail/network; no general memory budget or
comparison claim. Zero surviving non-zombie children after teardown. Earlier
100 Hz CPU sample is explicitly superseded, not a production-idle measurement.

Final memory checks: ASan/UBSan targeted **5/5** pass (html-surface,
html-embed-lifecycle, mime-ui, attachment-handler, renderer-env), exit 0 with
`ASAN_OPTIONS=detect_leaks=0:halt_on_error=1`. This checks memory/UB failures,
not leak cleanliness; previously observed EFL shutdown leak reports remain
outside acceptance. Final strict build exits 0 with -Werror. Latest full normal
run (before adding parent lifecycle to the suite) **39/39** passes; final 40-test
run is in progress with extra assertions on actual EFL control enabled state
and the displayed URI matching the explicit link confirmation.

B0 remains unchecked: integrated actual-desktop focus/link/image/keyboard
acceptance is still distinct from native-input tests in private Xvfb. Recheck
the post-idle actual-desktop attachment-row realization failure independently;
the resource-only run does not resolve it. Earlier desktop attachment/rendering
checks passed, while automated stress/resize still pass in normal/headless and
sanitized runs. No new real-account, OAuth or server-side validation performed.

Independent normal desktop recheck now passes:
`EFLMAIL_UI_SCREENSHOTS=/tmp/eflmail-b0-desktop-recheck python3
src/tests/test_handlers.py build/test_mime_ui` exits 0. Inspected both HTML-in-pane
capture (1000x600) and the 64-attachment last-row capture (800x480): native EFL
controls, reading surface and explicit Save/Open remain visible. Private URI
recorder dispatched once; no real desktop handler launched. This supports the
normal workflow; it does not explain the separate post-idle failure above.
Actual `build/eflmail` and protected helper rebuilt, exit 0. No user Git changes
discarded, no commit/push or system configuration change.

### B0 handoff — Elementary controls verified; milestone still open

Final `meson test -C build --print-errorlogs`: **40/40**, exit 0. Embedded ten-case
matrix passes 63.69 s with actual EFL control enabled-state/URI assertions; parent
lifecycle 5.67 s. Final strict build, ASan/UBSan 5/5, desktop synthetic rendering,
normal desktop attachment workflow, separate host/engine resource sampling and
`git diff --check` all pass as detailed above. Production binary and helper built.
SPEC.md, PLAN.md, README.md, HTML/EFL reference docs updated.

Next B0 work: actual Enlightenment integrated focus/link/image/scroll interactions
with synthetic content (Xvfb native-input acceptance does not substitute for
that), and isolate the single post-idle last-attachment realization failure.
Normal desktop/headless stress rechecks pass; resource-only path deliberately
does not exercise the failing post-idle transition. Do not silently attribute it
to the WM or mark B0 complete. Existing work, protections and real-account data
preserved. No real account connection, credential use or mail send in this turn.

### B0 compact reading controls / empty lower pane

User finds reader buttons too large and asks about the empty resizable lower
area. It is the attachment pane: existing code collapsed its ratio to 1 without
fixing the splitter, allowing an empty right/bottom area to be reopened. Fix
the divider while hidden/empty; restore resizing only for visible attachments.
Keep the useful attachment toggle. Compact primary actions onto one row, put
large-message retrieval in an expandable More row, and place image load/sender
approval on one native EFL row. External-open action stays hidden until a link
is actually selected; its URI remains separately visible for confirmation.
No renderer/policy/protocol changes. Compilation of app/helper/MIME/embedded UI
targets exits 0. Existing synthetic UI tests extended for collapsed/fixed pane,
normal resizing and More expand/collapse; targeted regression in progress.

Compact increment validated: targeted **4/4** passes (html-embedded ten scenarios
63.98 s, lifecycle 5.64 s, MIME UI 7.42 s, handler 7.54 s), exit 0. Strict -Werror
app build exits 0; actual app and helper built. Desktop synthetic private-handler
recheck passes, including added More toggle and fixed/collapsed-pane assertions.
Inspected `/tmp/eflmail-b0-compact/mime-html-embedded.png`: HTML starts at y118
instead of y212 in the previous 1000x600 capture; only two compact action rows,
no unused external-open row or large-message row. Also captured empty-attachment
state at 800x480; body occupies the collapsed pane, with no open lower blank area.
No real account/network/mail used; renderer protections unchanged. SPEC updated.
B0's remaining interaction/post-idle checks from the preceding handoff remain
open; this increment does not claim their completion.

### B1 authorized — limited local header search increment

User explicitly requests B1 despite remaining B0 checks; preserve B0 work and
record its open acceptance separately. First B1 scope: current folder, all stored
sender/subject headers beyond displayed pages, literal normalized Unicode search,
bounded 50-result pages, cancellation and explicit local/offline coverage. Bodies,
server-side search, account-wide scope and opening a result are later increments;
do not mark full B1 complete. No real account/server access authorized for tests.
Store API added without schema change: one read snapshot per page, generation
checks, stale-scan continuation rejection, coverage counts including unconfirmed
stored rows and current-scan completeness. SQLite progress cancellation; result
rows bounded, no MIME reads/cache touches. Tests cover old uncached UID 1 outside
newest 50/200 headers, account/folder isolation, Unicode/literal metacharacters,
pagination, partial scan, stale UIDVALIDITY/revision and cancellation.

Store/search UI targeted **3/3** passed (search, store, search-ui). New worker
service `search.c/h` copies scope/query, atomically cancels, detaches callbacks on
window/model close and drains active jobs before Ecore shutdown. Search UI is a
separate native Elementary window from compact Search… action, disabled until a
stored folder is open. Displays scope, 50-result pages, stored/confirmed headers,
last scan completeness, stored-but-unsearched bodies and explicit local-only,
read-only limits. Search never replaces the normal 50 visible history rows.
UI synthetic test finds uncached UID 1 while main list remains UID 200..151,
paginates matches into UID 150..101, cancels and closes on history/account reset.
Actual Enlightenment synthetic run exits 0; inspected native 620x460 capture
`/tmp/eflmail-b1-search/search-old-uncached.png`, including visible Offline/partial
coverage and body-unavailable labels. No real account connection or mail send.
Full 42-test regression, strict build and sanitizer checks in progress. Added
test that an otherwise matching cached-body-only word is deliberately excluded,
with stored body count/protection flags retained; B1 still unchecked.

Cached-body boundary test initially failed fixture setup: declared RFC822 size
100 differed from supplied raw bytes. Existing body storage correctly rejected
the mismatch. Correct the fixture's UID 2 size to the actual payload length;
do not loosen body validation. Search itself does not read raw bytes or mutate
cache/protection state. Retest the enhanced boundary case before acceptance.

Enhanced cached-body/protection boundary test passes after fixing the fixture,
exit 0. Full normal regression `meson test -C build --print-errorlogs` **42/42**,
exit 0, including existing history/offline/HTML/MIME protections and new search
UI. The additional latest cached-body assertion passes independently (1/1).
Store search ASan/UBSan with leak detection enabled also **1/1** passes:
`ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 meson test -C /tmp/eflmail-asan search
--print-errorlogs`. Native UI sanitizer test and final actual app build pending.

### B1 first-increment handoff — verified, full B1 still open

Actual app/helper build exits 0. Final strict -Werror app/search/UI targets build
exits 0. Search UI ASan/UBSan **1/1** passes (3.96 s) with
`ASAN_OPTIONS=detect_leaks=0:halt_on_error=1`; do not infer EFL leak cleanliness.
Store search test separately passes with leak detection enabled. Full normal
suite **42/42**, latest enhanced cached/protected-body boundary test **1/1**,
desktop synthetic render/interaction run and `git diff --check` all pass.

Delivered limited behavior: Search… -> current-folder sender/subject search over
all stored header history, independent of the displayed 50 messages; explicit
Offline/local-only/last-scan coverage, bounded pages, cancellation and scoped
read-only results. No body text index, remote search, cross-folder account search
or opening result bodies yet. Implementation uses a linear local scan on a
worker; no schema migration, persistent index or performance-budget claim.
Next limited B1 increment should add safe opening of a result in its account/
folder context, then stored-body coverage and remote/account-wide search with
explicit partial-result semantics. Test these synthetically before considering
any real-account validation. B0 checks recorded earlier remain open separately.
Existing Git/UI work preserved; no real identifiers, account connections, mail
sends, commits/pushes or system configuration changes in this increment.


### User priority update — defer remaining B1 search

The user rarely uses search and requests faster progress toward a daily-use
mail client. SPEC.md and PLAN.md now explicitly defer the rest of B1: preserve
its delivered local sender/subject search and limitations, but skip remaining
search increments when selecting the next task. Next implementation is B2, then
small B3–B6 writing/sending increments and C1 account restoration/multi-account.
Do not require full search for that delivery. Existing B0 acceptance limits and
other requirements remain explicit. This update changes documents only; no
source, cache, real account or tests were changed/executed.

### B2 authorized — start with explicit read/unread

Read user-updated documents: remaining B1 work deferred, no search prerequisite
for B2–B6/C1. Preserve existing sources/Git work. Examined current IMAP session:
normal browsing uses EXAMINE and BODY.PEEK, so adding UID STORE directly would
be invalid on its read-only mailbox. Public Google/IETF sources consulted;
semantics recorded in docs/mailbox-actions.md before mutation code. First
increment is explicit per-message read/unread, with selected identity validation,
IDLE handling, no offline queue/replay and authoritative header reconciliation.
No real-account mutation or send is authorized by this implementation request.

First protocol increment passes **2/2** (connection + actions), eleven independent
loopback scenarios: read/unread, already desired flag (no write), read-only or
missing permission, changed/missing UIDVALIDITY, vanished UID, rejected STORE,
vanished post-write target, folder switch before write, and dropped acknowledgement
after server application. The last case reconnects/reconciles flags without
replaying STORE. Normal browsing stays EXAMINE/PEEK; writable selection requires
fresh UIDVALIDITY, explicit READ-WRITE and permanent Seen permission. Verify UID
before/after changing only Seen; restore explicitly acknowledged READ-ONLY before
success. No deletion/expunge/close/copy/move command occurs in transcripts.
Fixture switch initially omitted the expected next-folder EXAMINE; fixed fixture.
An added exact-flag test then reproduced old metadata parsing treating SeenFake
as Seen. Replaced substring detection with exact FLAGS token matching; test passes.
Next increment: persist confirmed Seen values with account/folder guards, then
native compact UI action; do not mark B2 complete yet.

Persistence/native increment targeted checks pass: seen-store/offline/actions
**3/3**, actions-ui **1/1** (15.92 s, four loopback UI scenarios). Compact EFL
Read/Unread action and per-message unread marker use stored flags. Disable while
offline, unsynchronized, loading/busy or awaiting acknowledgement/local commit.
Only confirmed server Seen values enter the existing bounded SQLite worker;
no optimistic flags, no offline server-action queue. Local update changes only
Seen for the canonical account-local message, propagating across Gmail labels;
Draft/other flags and protected bodies retained. Tests verify cross-label
propagation, account isolation, stale/cancelled updates and draft survival after
cache clear. UI verifies read->unread, no optimistic change/body replacement,
restart disk mirror, refusals and dropped-ack reconnect without replay. Broader
unread-account count/archive/trash/label actions still not implemented.

Extended protocol matrix now passes **18 synthetic scenarios** (3.05 s), adding
timeout/reconnect, conflicting verification, changed identity or writable response
on read-only restoration, other UID, and UID/FLAGS-like tokens inside nested or
quoted response values. Only top-level UID/FLAGS attributes can confirm a write;
exact Seen token matching prevents prefix confusion. A restore-identity test
initially still emitted the default success fixture response; corrected the mock
to actually send the intended changed/writable response, then cases pass.

Actual Enlightenment success scenario exits 0: two explicit Seen writes, one
read->unread round trip, same body/selection, disk mirror reopened and checked.
Inspected `/tmp/eflmail-b2-seen/seen-read-compact.png` at 800x480: native Read/
Unread button fits the single action row, body and confirmation remain visible.
All network traffic in this validation is loopback, all credentials/mail synthetic.
Full normal regression **45/45** passes, exit 0. Latest stricter attribute parser
also passes its enhanced actions test independently; final sanitized/targeted
checks and actual production rebuild in progress. No full B2 completion claim.

### B2 first daily-use increment handoff — explicit Read/Unread verified

Final targeted normal checks **4/4** pass (seen-store, connection, actions with
18 scenarios, actions-ui with four scenarios), exit 0. ASan/UBSan targeted
**3/3** pass (seen-store/actions/actions-ui; UI 16.32 s) with
`ASAN_OPTIONS=detect_leaks=0:halt_on_error=1`; not EFL leak-clean acceptance.
Strict -Werror app/action/UI/storage targets compile, exit 0. Actual production
app/helper rebuilt, exit 0. Full normal regression **45/45** passed before the
last defensive FETCH-attribute hardening; final targeted 4/4 and sanitized 3/3
include that hardening. `git diff --check` passes. SPEC/PLAN/README and mailbox
semantics docs updated; existing Git and UI changes preserved.

Delivered: one explicit native Read/Unread button, visible per-message unread
state, identity/permission checks, Seen-only writes, readonly restoration,
confirmed local persistence without losing selection/body, refusal/uncertain
feedback, offline disable and no automatic write replay. Gmail canonical flags
propagate in the local mirror; protected Draft bodies survive cache clearing.
No account-wide unread count is claimed from visible pages or partial history.

Next B2 increments: discover/preserve special-use folder/label metadata, implement
separate safe Gmail archive and Trash operations with mock tests, then external
flag refresh and honest deduplicated unread counts. Keep generic provider
capabilities explicit; no Deleted/Expunge fallback and no real server mutation
without separate user authorization. B1 complements stay deferred, not a gate
for daily-use B2–B6/C1. B0 open acceptance remains recorded. No real identifier,
credential, account mutation or mail send used in tests; no commit/push/system
configuration change.

### B2 continuation — failure and counter increment verified

User requests ordered increments: verify Seen failures/reconciliation first,
then Archive, then Trash; distinguish Inbox removal, custom-label removal and
Trash; no permanent deletion and no real-message mutations. B1 stays deferred.
First increment targeted **3/3** passes (Seen store, protocol, UI 19.84 s).
Adds pre-write disconnect as well as post-application lost acknowledgement:
UI checks unchanged flags/count after refusal, no optimistic count, reconnection
flags and reopened disk mirror. Counter now reads all stored account headers,
deduplicates canonical Gmail messages and separates conflicting label flags.
UI explicitly says local/partial, offline stale or reconciling; never a page-only
or complete-server total. Confirmed Seen saves refresh the count immediately.
Fresh Gmail header observations reconcile Seen across cached canonical aliases
without changing Draft/other flags. No new schema or server write for counting.
Next: verified Gmail archive/custom-label removal, then Trash, using discovered
special-use destinations and UID/Gmail identity checks. All tests remain synthetic.


### B3 limited increment started — B2 frozen pending separate Qwen review

Latest user instruction changes priority to a limited B3 durable save/restore
increment; B1 remains deferred. Do not edit B2 tests or protocol while Qwen
investigates actions-ui instability; review any Qwen changes before integration.
Existing unfinished Archive source/UI/fixtures are preserved, not accepted as a
completed B2 increment. Prior isolated checks passed labels protocol (12 synthetic
scenarios), labels-store, actions and seen-store (4/4); labels-ui first compile
hit a fixture_folders name collision, renamed its local helper before the user
redirected work. Its later outcome has not been reviewed, and no UI acceptance
or Trash completion is claimed. No B2 test/protocol changes in this B3 increment.

B3 first slice deliberately covers worker-only local draft persistence, versioned
plain-text fields (From/To/Cc/Bcc/Subject/body), account-local stable identities,
bounded id listing and restart recovery through A5 local_payloads. No composer UI,
quit/discard policy, recipient validation/sending or server Drafts integration in
this slice. Those remain later B3/B6 increments. Synthetic tests in progress.


### B3 first limited increment verified — durable local draft model

Added src/draft.h/c and src/store_drafts.inc, one additive worker-only listing
API in store.h/c, synthetic test_drafts target, and docs/drafts.md. Existing A5
schema unchanged. Version 1 round-trips UTF-8 From/To/Cc/Bcc/Subject/plain body;
unfinished addresses can be saved. Stable caller-owned account/draft identities,
atomic update, bounded metadata-only listing (32 ids/page), imports excluded.
Unknown versions/fields, malformed data, embedded NUL, invalid UTF-8/types and
oversize input are rejected without rewriting saved bytes or output on error.
Cancellation/busy writes preserve the previous committed payload. No credentials
serialized, network API or automatic account choice.

`meson test -C build drafts store cache --print-errorlogs`: **3/3 passed**, exit
0 (drafts 0.13 s, cache 0.03 s, store 1.25 s). Tests use only temporary SQLite
stores and synthetic .invalid addresses; check reopen recovery, account isolation,
empty/unfinished drafts, replacement without duplicates, two-page listing,
wrong-kind imports, cross-thread handle refusal and cache-budget/clear survival.
Strict ASan/UBSan build `/tmp/eflmail-b3-drafts-check` with `-Dwerror=true`:
`meson test ... drafts --print-errorlogs`: **1/1 passed**, exit 0, 0.17 s, default
leak detection enabled. Actual `meson compile -C build eflmail` passed, exit 0.
No GUI changed, so no visual acceptance is claimed. No B2 test/protocol edits,
Qwen patch integration, real account, mail send/mutation, private import,
commit/push or system change. B1 deferred. B3 remains unchecked: next increment
is asynchronous composer Save/Restore and a recoverable close/quit policy;
recipient handling and threading are still open. B2 Archive/Trash remain open.

Coordination: read /home/gnee/.local/state/qwen-dev/OVERNIGHT.md after supervisor
relay of autonomous continuation authorization. Main tree stays single-writer;
Qwen's isolated B2 result must be reviewed before any integration, B7 lane stays
separate. Continue later B3 slices in small verified increments, keeping live
acceptance and private asset/import steps pending.


### B3 asynchronous storage controller verified

Added draft_work.h/c and test_draft_work; existing B2 files/tests/protocol untouched.
One Save/Load/List worker per explicit account context, snapshots input, refuses
concurrent requests, returns main-loop callbacks and detaches safely when owner
closes. SQLite stays on the owning worker. Existing private directory required;
no credentials, default account guessing, network or UI access. Normal
`meson test -C build drafts draft-work --print-errorlogs`: **2/2 passed**, exit
0 (0.13 s / 0.02 s). Checks snapshot lifetime, controller reopen recovery, list,
missing record, unsafe directory and closing during an outstanding request.

Strict ASan/UBSan with default leak checks: pure drafts passes; draft-work fails
LeakSanitizer (3924 bytes/34 allocations, stacks under eina_module_load during
Ecore initialization). Independent `/tmp/eflmail-b3-ecore-baseline.c`, only
`ecore_init(); ecore_shutdown();`, reproduces the leak report (3989 bytes/34
allocations, exit 1). Do not attribute this to draft storage or claim EFL leak
cleanliness. Worker test with `ASAN_OPTIONS=detect_leaks=0:halt_on_error=1` passes
**1/1**, exit 0; pure draft/storage leak acceptance remains the separate 1/1
with leak detection enabled. No application safeguards disabled.
Broader normal regression outside frozen B2: 44 selected tests running; excludes
actions/actions-ui/labels/labels-ui/labels-store/seen-store so Qwen's B2 review
remains separate. No full-suite or visual acceptance claim yet. Composer unchanged.

Worker lifecycle test additionally verifies submitting the next request from a
completion callback and destroying the controller in that next callback: normal
drafts/draft-work **2/2** pass (exit 0); strict sanitized worker **1/1** passes
with only leak detection disabled for the isolated Ecore initialization finding.
README distinguishes tested storage APIs from the still-transient composer.

B3 storage boundary final regression: **44/44 normal tests passed**, exit 0,
using all registered tests except the six explicitly frozen B2 targets listed
above. Includes existing composition/SMTP sink, accounts/OAuth fixtures,
history/offline/cache/storage classes, protected HTML embedding/lifecycle,
attachment handling and both new draft tests. This is not a full B2 acceptance
or a live-account validation. Full log: build/meson-logs/testlog.txt. Actual app
rebuild, git diff --check and whitespace checks for all new B3 source/test files
pass, exit 0. No UI source, B2 test or B2 protocol changed in this B3 slice.

Next safe boundary: wire the tested asynchronous draft context to the native
composer, preserving account identity and unfinished data on close/quit; define
and test the close policy before enabling it. Recipient/threading and rich
text/attachments follow in later tested increments. Keep Qwen's B2 lane isolated
and review any candidate patch against main-tree hashes before integration.


### B3 native composer integration in progress

Supervisor requests next bounded increment: native Save/Restore/New, explicit
account context, recoverable close/restart, failure retention, edit-during-save
snapshot correctness and detached callbacks. Added native draft controls/picker
and bounded subject previews on the existing worker. Composer keeps original
account if main selection changes. Close saves changed text before deleting;
main WM close waits for the composer save. Save errors keep editor/text available.
No discard or durable-record deletion, no server Drafts writes. Google/offline
composing allowed but Send remains disabled pending B6. Legacy one-recipient
sending refuses nonempty Cc/Bcc rather than dropping them. Shared Meson compose
source list gains draft model/worker dependencies; B2 test source/assertions,
protocol and test_actions.py unchanged. New fixture UI test in progress; no UI
acceptance or B3 completion claim until it passes. Actual app compiles, exit 0.


B3 native increment targeted normal **4/4** passes (compose-ui, drafts,
draft-work, drafts-ui 4.44 s), exit 0. Strict ASan/UBSan worker/UI **2/2** passes
(4.64 s UI), EFL leak detection disabled only as previously isolated; pure storage
leak acceptance separate. Initial UI fixture typed before realization, then
exposed a real false-dirty bug: delayed generic Entry changed signals from default
From initialization blocked restore of an untouched editor. Generic signal with
content-baseline comparison fixes initialization and queued programmatic updates;
post-save content comparison prevents newer edits being announced as saved.
Also deferred native list deletion from its own selection callback until worker
completion; removes Evas clipper safety errors, without changing EFL settings.

Visual capture initially failed because default Xvfb screen was only 640x480,
smaller than the mapped 760x680 composer (root 0,0; mapped state 2): XGetImage
cannot capture the off-screen rectangle. New B3 UI fixture now explicitly uses
1280x1024x24; no shared fixture/B2 geometry change. Capture fixture **1/1** passes
4.47 s. Inspected /tmp/eflmail-b3-ui/draft-restored.png: native account identity,
From/To/Cc/Bcc/Subject/body, restored Unicode text and compact save/restore/new/
close row visible; Send disabled for offline Google fixture. This is Xvfb visual
inspection, not physical Enlightenment/manual/live acceptance. Extra picker capture
and main-close failure cancellation check are being finalized.

Supervisor caught uncertain-send lifecycle edge. Local saving is now allowed
without clearing ambiguous delivery state; editing, Send, Restore and New remain
blocked for that state. Synthetic UI state injection verifies direct disabled-
button callbacks cannot bypass it, local retention and close still work, no SMTP
contact/replay occurs. No B6 delivery/state-persistence completion claim.

At this safe boundary, supervisor explicitly lifted the freeze for ONLY
src/tests/test_actions.py. Independently reviewed its supplied 12-line teardown
patch; exact main/baseline SHA256 matched 195d7b44b161792d8f63197a5038e01e65bf368de860525e72243ea3bd8c0c8c.
`git apply --check` then apply succeeded; resulting SHA256 matches reviewed
candidate bc3b0ab7b612328387e652a9e7f125970db5137ae6ce0b7518a5a09c59ca1f6d.
Only ConnectionResetError after the last IDLE command gets separately recorded;
client exit 0 and all original mutation/command-count assertions remain required.
Other resets still fail. No other Qwen file copied, no B2 protocol changes or
Archive/Trash development. Supervisor's reviewed stress/guard evidence stays
separate from main-tree verification, which is next. B7 remains Qwen's isolated
lane; don't duplicate contact_book implementation.


B3 full regression first pass **47/51**, exit 1. Reviewed fixture actions-ui passes
19.53 s on main; all B2 labels targets pass, without further protocol edits.
Four failures: account-workflow, google-ui, history-ui and offline-ui. Diagnose
before claiming final regression. Account-workflow independent reproduction proved
composer NULL (fixture exit 139) because new UI incorrectly gated local drafts
on header synchronization's storage_id. Added explicit configured-IMAP profile
binding to draft worker (secret-free metadata, same A5 principal guard), resolved
before persistence, no SQL/UI or IMAP changes. Existing account-workflow fixture
now isolates XDG_DATA_HOME under its temp directory; no assertions weakened.
Google/offline tests asserted the old intentional Compose block; update them to
assert new local draft context + Send disabled + no SMTP even direct callback,
and unchanged clean-close behavior. Investigating history-ui independently.

Preserved legacy explicit Send flow: valid one-recipient submission first saves
its immutable snapshot locally, then starts the prepared SMTP object only if
save succeeded and text still matches. Actual Send click is required; restore,
startup and reopening never submit. Pending intent is memory-only, cancelled on
close/save error/changed text, and never an ambiguous-send retry. Sender validation
still runs before preparing persistence, preserving invalid-address feedback.
Targeted compose/account-workflow/worker/UI **4/4** passes before newest additional
profile/picker tests. Supervisor additionally found an already-open picker race:
selection/More/New guards and pending LOAD completion now cannot clear pending or
uncertain SMTP state. New deterministic synthetic state cases cover both 1/-2
before selection and while LOAD is in flight, plus initial account creation
without headers, profile-copy lifetime and changed-principal refusal. Tests
running. No real mail/account transport; only loopback SMTP sink where applicable.


B3 guard/bootstrap latest checks: compose/account-workflow/draft-work/drafts-ui
**4/4 passed**, exit 0; Google/offline updated native draft acceptance **2/2**
passed in the next targeted run. New compose-guards fixture plus drafts-ui/worker
**3/3 passed**, exit 0 (3.35 s/4.89 s/0.02 s). Prepared submission cancellation
uses a real nonblocking loopback listener: open composer online, explicit Send
prepares but does not start SMTP, production Work offline cancels the unsent
intent before Save completion; committed draft remains and listener accepts no
connection. Callback/final-start permission checks prevent later submission.
An already uncertain SMTP state is preserved when sending authorization changes;
no automatic transport cancellation/retry for a started operation. Account switch
also disables an old editor's Send without rebinding its draft identity.

History-ui failure independently isolated without editing its Python fixture:
client exit 0, browse assertions and bounded RSS passed, but normal-close reset
occurred during final `A005 UID FETCH 420` in Archive after second selection.
UI browse finished on reused-generation headers before its automatically selected
body returned. Strengthened browse acceptance to wait for final displayed body
and quiescent body/cache requests before normal close; cancel/switch tests still
exercise interrupted reads. No server error is swallowed and all existing
identity/header/RSS assertions stay. Targeted history check next; full suite
still not accepted until rerun. B2 Archive transaction issue supplied by supervisor
is pending AFTER this B3 UI increment; see state/qwen-dev/B2_ARCHIVE_REVIEW.md.
No Archive/Trash completion claim, no real account/transport, B1 remains deferred.

B3 open regression issues targeted verification now passes: history-ui **1/1**,
exit 0, 19.45 s (all browse/cancel/switch scenarios; final body accepted before
normal close). Latest strict ASan/UBSan draft-work/drafts-ui/compose-guards
**3/3**, exit 0 (0.08/4.97/3.47 s), leak detection disabled for the isolated Ecore
initialization finding only. Pure model leak check remains separate. Updated
SPEC/PLAN/README/docs/drafts.md to reflect implemented native Save/Restore/New,
account binding before headers, save/close barrier, failed-save retention,
explicit Save->Send snapshot barrier and pending/uncertain-state guards. C1 Quit/
background behavior, periodic autosave, recipient/threading support, rich text
and durable delivery-state recovery are still open. B3 checkbox remains open.
Actual production app rebuild then full **52 registered tests** launched after
fixes (new compose-guards adds one); no final full-regression success claim yet.


LATEST USER STOP BOUNDARY (supervisor relay): finish ONLY this B3 composer/
regression increment, record exact results/limits, then STOP. No Archive rollback,
further B3 replies, B4/C1 or continuation goal/agent. B7 stays the isolated Qwen
candidate under review. Existing files are preserved, no commit/push/live access.

New compose-guards extension **1/1 passed**, exit 0, 3.31 s: separately tests
callback authorization recheck when permission changes without the eager setter,
and programmatic edits racing Save->Send. Both preserve local drafts, cancel the
unsent submission and leave a nonblocking loopback listener without a connection.
Explicit later Save retains the latest edited text. No real SMTP service used.

Full 52-test rerun fixed all four prior B3-related cases so far, but oauth-tls
hit an independent Python fixture shutdown abort: all tls-ok, tls-untrusted and
tls-wrong-host checks printed OK; daemon SSL request threads were still writing
BrokenPipe tracebacks while Python finalized stderr (`_enter_buffered_busy`).
TLS fixture now uses non-daemon bounded request threads plus server_close/join;
no client/protocol/trust/hostname verification changed, no errors hidden and
all scenario assertions kept. Repeat targeted checks and finish full regression
before stopping; don't call the earlier partial run clean.

TLS fixture shutdown correction targeted repeat **3/3 passed**, exit 0 (0.28,
0.28, 0.32 s). No trust/hostname assertion or TLS client source altered. Latest
expanded compose-guards fixture also passes normal **1/1**, exit 0, 3.31 s:
three independent no-submit paths (production Work offline, callback permission
recheck without eager setter, editing during pre-submit Save) plus explicit
local retention and uncertain-state preservation. Main B2 fixture hash still
matches the supervisor-approved candidate; no further B2 file/protocol edits.
Pure storage ASan/UBSan leak-enabled **1/1** passed 0.20 s. Stop-boundary task is
only to finish the current final regression and record the result; do not begin
the known B2 atomicity correction or any later milestone.
Expanded compose-guards latest strict ASan/UBSan **1/1 passed**, exit 0, 3.59 s
(EFL leak detection disabled as isolated above). The current 52-test process was
already past oauth-tls when its Python fixture was fixed, so its recorded OAuth
failure is not erased by the separate targeted 3/3 success. If it is otherwise
clean, one final clean full run is needed before claiming 52/52 single-pass.
No subsequent implementation task is authorized at this stop boundary.

Previous full rerun completed **51/52**, exit 1: ONLY oauth-tls fixture Python
shutdown failed; all four initial B3-related cases and all new draft/guard cases
passed. Includes actions-ui 19.82 s, drafts-ui 4.94 s and compose-guards 3.33 s.
Saved that truthful log to /tmp/eflmail-b3-regression-51of52.txt before the final
run. oauth-tls fixture corrected separately with 3/3 positive/negative repeated
TLS checks passed. Final full 52-test run now started on the final source state;
only completion/documentation/stop remain, no new implementation task.

LATEST USER SCOPE CORRECTION (supervisor relay): prior limit to only the current
B3 draft increment is CANCELLED. Finish ALL B3 in PLAN/SPEC, including remaining
multiple-recipient handling, Reply/Reply all/Forward and Reply-To/threading/account
semantics, in verified increments; then STOP before B4 or ANY other milestone.
No B2 Archive/rollback work now (known defect stays documented); B7 remains Qwen's
separate candidate, do not duplicate it. No continuation goal/agent, real account,
real send/secret import, commit/push. Main remains single-writer. Finish the current
52-test final draft regression first, then proceed only with B3 modules/tests/UI.

Draft increment final full run **51/52**, exit 1. All B3 and the repaired TLS/
history cases pass together; ONLY B2 labels-ui archive fixture reports loopback
ConnectionResetError (test_labels.py checks server errors before client status,
so do not presume a clean client without separate evidence). Prior runs passed
labels-ui 14.66/14.93 s; this is not Archive acceptance, particularly with the
separate known rollback defect. Don't modify that B2 test/protocol under this B3
scope. Record/follow supervisor review separately, don't claim 52/52 success.
Latest full log build/meson-logs/testlog.txt (preserve before next broad run).
All B3 UI/control cases passed (drafts-ui 4.94 s; compose-guards 3.39 s), actual app
built, Xvfb composer/picker inspected, pure storage leak and EFL memory checks
recorded above. Continue authorized remaining B3 recipients/reply/threading only;
then stop before B4 or another milestone. No new B2 or B7 implementation.

### B3 recipients increment — parser and loopback submission verified

Added recipients.h/c + synthetic test_recipients: **1/1 normal**, exit 0, 0.01 s;
strict ASan/UBSan with leak detection **1/1**, exit 0, 0.03 s. Supports bounded
comma/semicolon mailbox lists, quoted/UTF-8 display names, comments, IDN domains,
To->Cc->Bcc deduplication (domain normalized; local-part case preserved, no alias
or plus/dot guessing), exactly one sender, whole-field errors without partial
output. Rejects controls/injection, invalid dot-atom/DNS syntax, unsupported groups,
address literals and SMTPUTF8 local parts. No network/keyring/store API in parser.

Structured `eflmail_smtp_new_message` adds multi-recipient envelopes and safe
folded display-name headers; legacy constructor still works. Bcc is envelope-only,
never a transmitted header. All recipients must accept before DATA; rejection
aborts without submitting to a subset. Constructor snapshots values. Native To/
Cc/Bcc now feed this API, replacing the earlier intentional Cc/Bcc sending block.
Gmail OAuth SMTP still disabled/pending B6; no live submission authorized.
Normal recipients/smtp/smtp-tls **3/3** passed, exit 0. New smtp-multi loopback sink
**1/1**, exit 0, 0.54 s: success, Bcc-only, second-recipient refusal, disconnect,
timeout and ambiguous post-DATA result; all assertions retain no-repeat behavior,
private Bcc absence, decoded names/body and no DATA on partial acceptance.
ASan/UBSan smtp-multi result pending collection; targeted native regressions running.
RFC references consulted: RFC5322 3.6.3/3.6.4, RFC5321 mailbox-case/RCPT semantics.
Remaining B3: Reply/Reply all/Forward, source metadata, durable threading and UI
acceptance; then STOP before B4/other milestones. Do not work on B2/B7.


### B3 source headers and durable threading increment

Added pure bounded threading.h/c, synthetic validator/chain test, root-only MIME
address/thread metadata (child MIME fields cannot replace parent), ambiguity flag
for duplicate routing fields while keeping the message viewable. Draft version 2
persists In-Reply-To/References; version 1 loads with empty thread fields, unknown
future formats remain rejected/intact. Normal message/mime/threading/reply-headers/
draft-work/drafts **6/6 passed**, exit 0. Native snapshot/load/new/prefill now carries
thread fields, and structured SMTP validates/folds those headers before transport;
loopback multi-recipient tests now assert their wire values as well as Bcc privacy.
Current targeted checks next. B3 remains open until Reply/All/Forward and UI tests.
No B4, B2 rollback/protocol, live account, real send or B7 code changes.

B3 quoted reply model/worker: normal reply + reply-work **2/2 passed**, exit 0;
strict ASan/UBSan leak-enabled threading/reply-headers/reply/drafts **4/4 passed**,
exit 0. First reply fixture omitted UTF-8 MIME charset for its non-ASCII body;
corrected the fixture's Content-Type, without weakening MIME decoding. Text
preparation honors explicit Reply-To, Reply All excludes own identity and all
Bcc information, Sent-self reply targets original To, empty undisclosed group is
handled, malformed routing refuses guessing, malformed thread ids are omitted,
Forward starts a new conversation and explicitly warns attachments aren't copied
until B4. Loaded HTML text conversion uses already installed libxml2 2.15.4 with
NONET, skips head/scripts/style/embedded active objects and only quotes text/alt/
safe link URLs; loopback image-listener receives no connection. Reader engine,
CSP, isolation and image permissions unchanged; no rendering/network in worker.

Native Reply primary / Reply all+Forward under More are now wired to this worker.
Account/profile scope is captured; account changes/main close detach pending jobs,
content is pinned and cleanup drains on the main loop. A configured login that's
not an address opens an explicit native From-identity dialog instead of guessing.
An already-open editor is never overwritten by a completed preparation. Actual
app compile running; new native interaction/restore/race tests next. Do not mark
B3 finished before their acceptance. Remaining work remains within B3 only.

B3 native replies acceptance: reply-ui normal **1/1 passed** (latest 4.70 s),
strict ASan/UBSan EFL memory check **1/1 passed** (4.86 s, leak detection disabled
for the independently isolated Ecore initialization finding). Earlier combined
reply-work/drafts-ui/compose-guards/reply-ui strict **4/4 passed**. Exercises native
button callbacks for Reply/All/Forward, source/account switch during worker,
From prompt cancellation on account change, invalid/explicit From identity,
existing-editor race, main close with pending work, save-before-close and native
Restore carrying exact parent/reference ids; reopened SQLite verifies per-account
draft counts, isolation and no Bcc disclosure. All data synthetic and Send
stays disabled in these offline/Google fixtures. No SMTP connection is started
by reply/restore/preparation.

Inspected Xvfb captures /tmp/eflmail-b3-reply-ui/reply-reader.png (800x480; compact
primary Reply fits), reply-all-composer.png (760x680; identity/To/Cc/Bcc/quoted
Unicode body), reply-from-identity.png (520x222). Inspection found initial From
label/entry invisible due missing width hints/non-scrollable blank Entry; fixed
native fill/wrap/entry guide and tested visible geometry + invalid input. Current
capture shows selected account, visible From field and native controls. Physical
Enlightenment/manual/live-provider acceptance remains unperformed. Final model
bounds now reject >100 automatic recipients or quotes that couldn't fit the
8-MiB aggregate durable draft limit, preserving source and avoiding unsavable
prefill; targeted checks next. No work outside B3; stop after B3 acceptance.
### 2026-12-14 resumption — B3 accepted locally; Qwen B7 recovery

Current user requests: update PLAN.md and continue; then review/recover acceptable
B7 work from the neighboring Qwen workspace, and keep PLAN.md aligned with work
actually delivered. This extends the prior B3-only stop boundary only for B7
candidate recovery. Do not start B4 or build the remaining B7 UI/async feature.

B3 source was already implemented at resumption. `meson compile -C build`
passed (exit 0). `meson test -C build --print-errorlogs` passed **59/59**, exit
0, including final recipient/quote bounds, SMTP privacy/threading, reply-work,
reply-ui, drafts-ui, compose-guards and the previously intermittent labels-ui.
Saved full log: `/tmp/eflmail-b3-resume-59of59.txt`. Added the previously missing
`docs/composition.md`, referenced by README and docs/drafts.md. PLAN B3 is now
checked for local deterministic acceptance; physical desktop/live sending remains
unperformed, and B0/B2/daily-use acceptance is not implied.

Strict ASan/UBSan build `/tmp/eflmail-b3-drafts-check` uses werror=true.
Leak-enabled recipients/threading/reply-headers/reply/drafts **5/5 passed** in a
six-suite run; smtp-multi alone failed that run with a 4,096-byte Eina queue
allocation at Ecore connection shutdown (overall exit 1). Saved exact failure
log `/tmp/eflmail-b3-resume-leak-check.txt`. Do not describe that run as clean.
A separate program with only ecore_con_init, loopback TCP connect, an Ecore timer,
server_del and shutdown (no eflmail/SMTP source) reproduces the Eina queue leak:
4,148 bytes/5 allocations, exit 1. Source/log:
`/tmp/eflmail-b3-con-shutdown-baseline.c` and `.log`. Init/shutdown alone passed;
the connection lifecycle is required in this reproducer. smtp-multi/reply-work
ASan/UBSan **2/2 passed**, exit 0 with detect_leaks=0; reply-ui **1/1 passed**,
exit 0, 4.94 s with detect_leaks=0. No claim of EFL leak cleanliness.

B7 provenance: copied completed `contacts.c/h`, `contact_book.c/h`,
`test_contacts.c` and `test_contact_book.c` from
`/home/gnee/sources/eflmail-qwen-b7-queued`, adapting test include paths and adding
two isolated Meson targets with -Werror/-Wextra/-Wpedantic. Independently reran
its original **22 Unicode + 17 storage cases**, normal and ASan/UBSan
leak-enabled: both original suites passed, exit 0. The async successor
`eflmail-qwen-b7-async-20261214-082441` has no delivered controller; its log says
the user stopped Qwen, and its recorded process is no longer live. No model or
server was restarted. No writes were made to the neighboring source.

Independent review found and fixed these issues in the recovered main-tree copy:

- Failed SQLite COMMIT left a transaction open. New deterministic reader-lock
  regression failed original code (exit 134, loaded "Uncommitted" after BUSY).
  Added commit_or_rollback for save/delete/schema init and propagate missing-row
  commit failures. Tests cover save/delete, same-handle recovery and restart.
- Cancelled/failed pages freed the array without freeing retained strings.
  Cancellation after one retained row reproduced a 56-byte/4-allocation leak,
  exit 1 under LeakSanitizer. Added per-row cleanup on every page error.
- Existing-schema validation checked column names alone. Added contact type/
  NOT NULL/composite-key checks, metadata shape and known-object validation;
  extra tables, triggers and missing key constraints are refused. Added fixtures
  proving SCHEMA errors and byte-for-byte preservation of each rejected DB.

Original test cases remain intact. Added three registered storage cases;
`meson test -C build contacts contact-book --print-errorlogs` **2/2 passed**,
exit 0 (**22 + 20 individual cases**). Rebuilt the same targets under strict
ASan/UBSan; leak-enabled contacts/contact-book **2/2 passed**, exit 0. Source is
not wired into the main UI: these blocking APIs require a future worker adapter.
No account-sharing default, real contact import or autocomplete is activated.
Added `docs/contacts.md` with provenance, fixes, API bounds and integration limits.

Final full regression with both recovered B7 suites:
`meson test -C build --print-errorlogs` — **61/61 passed**, exit 0. This single
run includes all B3 and recovered B7 suites, HTML protection/lifecycle checks,
and labels-ui. Actual application build also passed (exit 0); the strict
ASan/UBSan build of all targets passed (exit 0). An initial named-target compile
immediately after editing Meson returned exit 1 because its target metadata had
not regenerated; default `meson compile -C build` regenerated it successfully.
`git diff --check` and local README/draft/composition/contact link checks passed,
exit 0. Final normal log: `build/meson-logs/testlog.txt`.

Files changed this turn: PLAN.md, PROGRESS.md, README.md, SPEC.md, meson.build;
added docs/composition.md, docs/contacts.md, src/contacts.c/h,
src/contact_book.c/h and src/tests/test_contacts.c, test_contact_book.c.
Existing B3 source was verified, not rewritten. Existing neighboring Qwen source
and all preexisting main-tree work were preserved.

Recovery complete; stop here before B4 or further B7 implementation. B7 stays
open for async controller, widgets, selection/account-sharing/import decisions.
B0/B2 limits and deferred B1 stay explicit; daily-use readiness is not claimed.
No live accounts, sends, secrets, commits/pushes or system configuration changes.

### 2026-12-14 — approved daily-use order; B2 Archive transaction correction

Latest user instruction: apply the proposed order and start development. This
supersedes the preceding B3/B7 stop boundary. PLAN.md now has an authoritative
six-stage execution checklist: B0/B2, B6a plain-text Gmail, B4/B5/B6b MIME/signature,
C1/C2 startup/providers, B7/C3/C4 contacts/desktop, D2a daily-use acceptance.
B1/B8/D1/D2b remain later work, not deleted. SPEC.md matches that order; C4 owns
background/explicit Quit, and docs/drafts.md no longer misattributes it to C1.
No additional live sending/mutation/import or system changes authorized.

First development increment: fix the known Archive/custom-label local-mirror
atomicity defect. Added registered src/tests/test_labels_atomic.c (includes
private store internals only for deterministic SQLite fault hooks, following
existing storage fixture practice). Original source failed the new whole-database
rollback assertion, exit 134: a cancelled operation had already changed the
destination epoch/headers. No original tests weakened.

Changed src/store.c: factor transaction-neutral mailbox observation out of the
public observe API. The public API still owns its transaction, validates input,
rejects an active batch and clears failed output. src/store_labels.inc now starts
the outer transaction before scope/provider validation and destination writes;
destination epoch reset, source removal, destination membership, canonical Seen
propagation and draft retention all commit or roll back together. No nested
BEGIN and no protocol/network/credential changes. src/store.h documents the
boundary, including source-membership-absent reconciliation idempotence.

New fixture covers ten failure/cancellation scenarios: pre-cancel existing/new
destination, stale source (including destination alias), missing provider record,
late cancellation after destination epoch update, injected insert failure,
COMMIT blocked by another reader, occupied destination UID and NULL provider.
Serializes the entire SQLite database before/after each refused operation;
requires identical bytes and an ended transaction. Separately reads protected
bodies and durable drafts/imports for both accounts. Success tests cover epoch
increment, idempotence, other labels/accounts, restart and zero-budget/cache-clear
retention of both server Draft bodies and optional pins. An initial extra counter
assertion incorrectly counted server Draft bodies as pins; fixture now contains
both kinds and asserts their separate exact totals. No production change was
needed for that test expectation.

Validation so far: actual normal app build exit 0. Targeted pure storage **7/7**
passed (labels-atomic/labels-store/store/cache/storage-classes/seen-store/drafts),
exit 0; final expanded labels-atomic/labels-store **2/2** passed, exit 0.
Transport/UI/history regressions **6/6** passed, exit 0 (labels, labels-ui,
actions, actions-ui, history, history-ui). Strict -Werror ASan/UBSan build passed,
exit 0; final expanded leak-enabled labels-atomic/labels-store/store/
storage-classes/seen-store **5/5** passed, exit 0.

Next independent B0 verification increment started: add a registered synthetic
attachment-after-idle path. Pause the MIME fixture's polling timer for seven
seconds while embedded HTML remains active, then switch to 64 attachments,
resize/scroll, exercise the last row's native Save control and confirm teardown.
The existing resource-only path deliberately skips this transition; preserve it
and do not substitute it for stress acceptance. No physical desktop result or
explanation of the historical desktop failure claimed. Targeted new test next;
full regression remains required on the final source state.

B0 post-idle targeted result: normal mime-ui/attachment-handler/
attachment-after-idle **3/3 passed**, exit 0; new seven-second idle path takes
16.36 s. Strict ASan/UBSan attachment-after-idle **1/1 passed**, exit 0, 16.71 s
with detect_leaks=0 for the independently recorded EFL leak limits. An optional
screenshot-enabled sanitized attempt failed before idle at XGetImage returning
NULL (exit 1, plus the required idle-path guard correctly failed because that
path was not reached). This is not a successful visual capture and no screenshot
or physical-desktop acceptance is claimed. The ordinary no-capture run passed
without changing assertions. Historical desktop-only last-row failure remains
unexplained; this adds missing deterministic coverage rather than declaring it
resolved. New fixture asserts that the idle transition was actually exercised.

Final full **63-test** normal regression launched on the current source, including
labels-atomic and attachment-after-idle. Record result before finalizing. Next
implementation remains B2 Trash/external-state/unread acceptance; B6a follows
that work under the approved order, with independent development allowed while
manual B0 checks await an appropriate desktop session.

That full regression completed **62/63**, exit 1: ONLY labels-ui failed in its
archive loopback scenario with ConnectionResetError; the new atomic/idle cases
and every other suite passed. Saved exact log to
`/tmp/eflmail-daily-order-62of63-label-reset.txt`. Do not claim a clean full suite.
labels-ui had passed in the targeted 6-suite run. This intermittent was already
recorded before the transaction correction; investigation now adds client return
code/output and final commands to the fixture's failure diagnostics without
changing any assertion. Reproduce the final protocol state before choosing a fix;
do not swallow arbitrary resets or infer client success from the server traceback.

Original labels-ui diagnostic repeat **5/5 passed**, exit 0; the intermittent
was not reproduced in those five runs. Code inspection found that the fixture's
finish condition uses seen_ready, which intentionally includes IDLE_START, so
normal close can race an unread continuation. Strengthened only the fixture:
wrap its status callback to observe acknowledged IDLE, require that state and
quiescent history/body requests before successful closure. Server resets still
fail; all existing command/write/result/disk assertions remain. This removes
that premature-close path without asserting that the historical failing run's
exact command has been recovered. Expanded failure diagnostics retain client
exit/stdout/stderr and the last eight commands for any remaining failure.
Modified src/tests/test_labels_ui.c and src/tests/test_labels.py; no production
network/shutdown behavior changed. Strict build passed. Strengthened labels-ui
targeted repeat **5/5 passed**, exit 0, including all four UI scenarios per run;
strict ASan/UBSan labels-ui **1/1 passed**, exit 0, 16.22 s with detect_leaks=0.
Actual normal app build passes, exit 0. Final full 63-test regression restarted
on this final source state; record its result rather than overwriting the earlier
62/63 outcome. Added docs/daily-use-acceptance.md and linked it from README and
PLAN as the explicit D2a workflow gate. Documentation link/diff checks pass.

Final result for this increment: `meson test -C build --print-errorlogs`
**63/63 passed**, exit 0, on the final source state. Includes labels-ui 15.13 s,
labels-atomic 0.16 s and attachment-after-idle 16.23 s. Actual app compile exit 0;
strict ASan/UBSan target builds and targeted checks are recorded above. Preserve
the earlier 62/63 failure and screenshot failure as separate results, not erased
by this clean final pass. Latest normal log: build/meson-logs/testlog.txt.

Files changed: PLAN.md, SPEC.md, README.md, PROGRESS.md, docs/drafts.md,
docs/mailbox-actions.md; new docs/daily-use-acceptance.md; meson.build,
src/store.c, src/store.h, src/store_labels.inc; new src/tests/test_labels_atomic.c;
src/tests/test_mime_ui.c, src/tests/test_labels_ui.c, src/tests/test_labels.py.
No preexisting user work discarded; no commit/push, private asset/import,
live-provider operation or system change.

Next concrete increment: continue B2 with verified Gmail Trash semantics and
special-use destination handling, plus refusal/disconnect/reconnect tests; then
finish external-state/unread-count acceptance. Resolve current provider semantics
from primary documentation before coding that mutation. Do not equate removing
one label, Archive, Trash and permanent deletion. B0 physical Enlightenment
interaction/post-idle checks stay explicitly pending; independent synthetic B2
work can proceed. B6a plain-text Gmail sending follows B2, ahead of B4/B5, under
the user's approved daily-use order. The old B3/B7-only stop boundaries remain
superseded; this is a verified increment, not a daily-use readiness claim.

### B2 next increment — explicit Gmail Trash transport (2026-12-14)

User requested continuation. Re-read store/transport/native label paths and
checked primary Gmail IMAP extensions, Gmail labels and IMAP settings, plus
RFC6154. Design and links are in docs/mailbox-actions.md: combine documented
additive label STORE with the manually applicable system Trash label, then
verify canonical identity in the unique discovered special-use Trash folder.
That composition is an implementation inference; no live provider validation.
Do not use Gmail API as a replacement, guessed paths, delete flags, EXPUNGE,
CLOSE, permanent deletion or write replay. Gmail server retention still applies.

Added EFLMAIL_LABEL_TRASH to connection.h; imap_actions.inc issues one explicit
UID-scoped additive Trash label write, imap_labels.inc discovers/refuses missing,
ambiguous or contradictory destinations and verifies a single Trash UID/id/label
before read-only restoration. Source Trash/Drafts/Junk and Draft flags are
refused. Existing uncertain reconnect only verifies, never rewrites. Status text
now distinguishes location/read updates. No native button exposed yet.

Extended test_labels.c without weakening existing cases; new registered
test_trash.py loopback matrix has 22 cases, covering success, refusal, dropped
ack, timeout/reconnect, wrong source/destination identity/UID/labels, Draft,
read-only access, missing/multiple destinations, unsupported generic provider,
source Trash/Drafts and cancellation on folder switch. Exact write counts,
forbidden destructive commands and no replay after reconnect are asserted.
Normal actions/labels/trash **3/3 passed**, exit 0. Actual app build passed,
exit 0; corrected one new test-only misleading-indentation compiler warning
before strict validation. Next: atomic local Trash mirror, worker/native controls,
storage and native fixtures; then strict memory/full regression acceptance.

B2 local Trash mirror increment: store_labels.inc now accepts only a boolean
Trash request for a Gmail account, rejects verified Draft flags/self-destination,
checks a surviving source UID against the canonical id, retains cached Draft
bodies before retiring old memberships, invalidates the affected mailbox coverage
and inserts the verified Trash UID. No messages/bodies/pins/local payloads are
deleted. One transaction retains the previous Archive rollback boundary and
permits idempotent reconciliation after the old source membership has vanished.
store.h documents the Trash mirror flag.

New registered test_trash_store.c: 13 whole-database rollback/refusal cases,
including late cancel/insert/COMMIT failure, stale/mismatched identity, wrong
provider, occupied destination UID and invalid flags; successful canonical view
retirement, unrelated message/account retention, stale coverage, zero-budget/
cache-clear retention, restart and repeat reconciliation. Existing labels-store
and labels-atomic remain intact. Initial generic-provider fixture incorrectly
seeded a Gmail provider id; the existing store correctly refused it. Fixed only
that fixture to use no provider id for generic IMAP, preserving the guard.
Final trash-store/labels-store/labels-atomic **3/3 passed**, exit 0. Next native
integration uses the existing async offline worker; no SQLite on the UI loop.

B2 native Trash integrated: More contains a distinct Move to Trash button with
Gmail retention explained in its tooltip. Shared controls reject offline, Draft,
busy, missing canonical identity and unsupported/ambiguous folder states. The
existing async cache worker receives an owned snapshot with the Trash flag;
native status distinguishes confirmed Trash and required folder resync. No
additional database/network work on the UI thread, no optimistic removal.

Native fixtures now exercise success, refusal and dropped-ack reconciliation,
actual enabled/visible button geometry, direct callbacks while offline or Draft
(must do nothing), and reopened disk Trash UID. Added reconnect role/capability
revalidation: missing/renamed destination or lost Gmail extension yields uncertain
without even probing the old destination, and never rewrites. Source/destination
Draft labels as well as Draft flags are refused. Final matrix is 27 transport
cases; stale serial/UIDVALIDITY/zero UID/unknown action requests are also refused.
No original label-action assertions weakened. One initial UI assertion checked
disabled state before refreshing controls; moved it after the same production
refresh used by existing Archive assertions, preserving every check.

Normal final targeted labels/trash/trash-store/labels-ui/trash-ui **5/5 passed**,
exit 0; native Trash took 11.28 s. Actual app rebuild exit 0. Strict -Werror
ASan/UBSan build of all targets passed; final updated transport/native targets
also rebuilt successfully. Leak-enabled trash-store/labels-atomic/storage-classes
**3/3 passed**, exit 0. Updated trash/trash-ui ASan/UBSan **2/2 passed**, exit 0,
with detect_leaks=0 for the independently recorded EFL global leak limit.

Optional normal Xvfb screenshot attempts failed in ui_capture.h when XGetImage
returned NULL, including a trace with a valid mapped 800x600 window. No capture
exists and no visual/physical-desktop acceptance is claimed. First attempt also
reset the mock connection after that failed capture; diagnostics show client
exit 1 and capture failure, not a successful ordinary workflow. Exact first log:
/tmp/eflmail-trash-native-capture-failure.txt. Normal non-capture native acceptance
passes; no screenshot assertion was removed and no arbitrary reset is swallowed.
Keep this existing capture limitation separate from the Trash implementation.

Updated PLAN/SPEC/README/docs/mailbox-actions.md and daily-use checklist to reflect
the implemented slice while keeping B2 open for external-state/unread and manual/
provider acceptance. Full **66-test** regression started on final source. Record
its result before finalizing. No live mailbox/account/credential access, real
message sending/mutation, permanent-delete command, import, package/system change,
commit or push. Next B2 increment is external flags/count coverage, not B6 yet.

Final full result: `meson test -C build --print-errorlogs` **66/66 passed**,
exit 0. Includes trash 1.91 s (27 scenarios), trash-store 0.14 s (13 failure
cases plus retention/restart), trash-ui 11.27 s (three native workflows),
labels-ui 14.94 s and all previous MIME/HTML/calendar/draft/contact regressions.
Actual app and strict ASan/UBSan builds passed; targeted memory results above.
`git diff --check` and local README/documentation link checks passed, exit 0.
Latest full log: build/meson-logs/testlog.txt. PLAN and implementation/usage docs
now reflect local Trash delivery without checking off broader B2 acceptance.

Files changed this increment: src/connection.h, src/imap_actions.inc,
src/imap_labels.inc, src/store.h, src/store_labels.inc, src/ui.c,
src/ui_labels.inc; src/tests/test_labels.c, src/tests/test_labels_ui.c;
new src/tests/test_trash.py and src/tests/test_trash_store.c; meson.build,
PLAN.md, SPEC.md, README.md, docs/mailbox-actions.md,
docs/daily-use-acceptance.md, PROGRESS.md. Existing user/Qwen work preserved.

User asked which capture tool is missing: no missing package/tool has been
identified. Capture already uses X11/XGetImage under Xvfb; it returns NULL in
the optional image path despite a valid mapped window. No installation requested
or performed and no successful capture/visual acceptance asserted. Native checks
and final full regression pass without optional capture. Exact cause remains open.

Next concrete B2 work: reconcile external server flag updates (including changed
Seen without message-count change), test canonical per-account unread totals
and incomplete/stale states across folders/offline/restart. Preserve explicit
read-only browsing and no automatic write replay; keep B0 desktop checks and
provider mutation acceptance separate. Then proceed to B6a under PLAN's approved
order. No live-mail operation or permanent deletion was executed in this increment.

### B2 external Seen/count coverage increment (2026-12-14)

User approved implementing the next described step: external read/unread updates,
canonical per-account counts and explicit partial/offline states, before B6a.
Baseline was 66/66. Checked RFC9051 sections on unsolicited FETCH/FLAGS and UID
versus sequence identity (https://www.rfc-editor.org/rfc/rfc9051.html).
Updated docs/mailbox-actions.md with the implementation contract. No live account
or server mutation authorized/used; all validation is disposable/loopback.

Transport: connection.h adds an optional on_flags callback with session serial,
UID and Seen; acceptance queues only local work, refusal requests read-only
resynchronization. connection.c now routes standalone FLAGS notifications before
body/header handling, including IDLE, NOOP, body retrieval and decode. UID-less,
ambiguous or declined events coalesce into an EXAMINE/header refresh, never a
sequence-to-UID guess or STORE. Strict flat FLAGS validation rejects quoted/nested
tokens and Seen-prefix spoofing. Header-scan events restart the bounded scan.
During writable actions, external flags defer to a read-only refresh after
restoration; destination-folder notifications are never mirrored as source UIDs.
Touched imap_actions.inc/imap_labels.inc for this deferral. Refresh occurs on the
next monitor turn so a completed result callback may close the session first.

New registered external-flags test initially reproduced the missing behavior
(timeout with zero callbacks, exit 1). Fixed the fixture's expired-timer cleanup
while preserving the failing completion assertion. Latest transport matrix has
10 scenarios: UID read/unread, NOOP, interleaved body flags, sequence-only, scan
restart, duplicate UID, declined callback, quoted/nested flags, and a distinct
external message update during an explicit local sink Seen action. It asserts no
automatic write, exact rescan/body counts and read-only restoration. Explicit
Seen action writes exactly once; no write belongs to notification handling.

Storage/counts: cache.h adds stored-folder/incomplete-scan/unconfirmed-header
coverage. store.c computes these in the same read snapshot as canonical totals;
existing schema is unchanged. Totals cover all stored folders, including Trash/
Junk, not an inferred full provider inventory. Mixed Seen copies are uncertain,
excluded from confirmed unread. New seen_observe validates scan_revision inside
the transaction so an old async observation cannot overwrite a newer scan with
unchanged UIDVALIDITY. offline.c uses this guard for both observed and explicit
Seen mirrors; store.h/offline.h document/request the revision.

New unread-counts fixture: 160 headers beyond the 50-row visible page, duplicate
label memberships, another account with the same provider ids, injected conflicts,
interrupted scans, restart and epoch reset. Tests validate stale/cancelled local
observations and exact coverage; old seen-store/label/trash checks remain intact.
Initial storage targeted 4/4 passed; later updated unread-counts passes as well.

Native UI: separate bounded 50-entry queue coalesces latest Seen per UID, one
worker observation at a time; overflow/unknown UID requires a scoped rescan.
Buttons disable while pending, bodies/selection stay intact for valid UID events,
queue state resets on folder/account/offline changes. cache_done now drives
pending work after a stale completion rather than stranding it. Status explicitly
shows partial account coverage, stored folders needing sync, unconfirmed headers
and offline/updating/stale states. No SQLite or blocking network added to UI code.

New external-flags-ui fixture uses a private Unix control socket to signal actual
body/history/IDLE readiness, not a timing-only notification. Five native cases:
read/unread without body/selection/serial changes; old off-page UID across 160
messages; sequence-only and unknown-UID rescan; offline/stale-session refusal,
queue coalescing/bounds/overflow. Reopened DB verifies cross-label propagation
and account isolation. No extra body wire retrieval is allowed.

Latest normal targeted external-flags/unread-counts/external-flags-ui **3/3 passed**
(10 protocol cases, native 18.08 s), exit 0. Previous updated action/native matrix
**4/4 passed**, including actions-ui 20.91 s and external-flags-ui 17.89 s. One
intermediate actions wrong-UID run reset because the new deferred rescan started
before its completion callback could exit; corrected monitor-turn scheduling,
then unchanged actions/labels/trash/external/count checks **5/5 passed**, exit 0.
No assertion weakened or arbitrary socket error swallowed. Actual app build and
strict ASan/UBSan build passed before the latest strict FLAGS validation; rebuild,
targeted memory checks and final full **69-test** regression still required.

Final source guard refinements: flat external FLAGS reject quoted/nested values
(two new protocol negatives, now included in the 10-case matrix). Counter status
also remains stale while the connection is not ready or storage/history refresh
fails; tooltip states the all-stored-folders population, including Trash/Junk.
No additional network or schema feature was added. Both actual normal app and
strict -Werror ASan/UBSan builds pass on final source (exit 0).

Final targeted memory evidence: leak-enabled unread-counts/seen-store/
storage-classes **3/3 passed**, exit 0. ASan/UBSan external-flags/external-flags-ui
**2/2 passed**, exit 0 (1.73 s / 19.57 s), detect_leaks=0 for the independently
recorded EFL global leaks. No claim of EFL leak cleanliness. Normal updated
protocol/count/native **3/3 passed**, exit 0, before the final presentation-only
stale/tooltip refinements, which are covered by the final native sanitizer run.
No screenshots attempted or claimed in this increment.

PLAN/SPEC/README/mailbox-actions/daily-use docs reflect delivered external Seen
and honest cached counts. B2 remains open for separately authorized provider/
manual acceptance; local completion may advance independent B6a once regressions
pass, with B0 manual checks still explicit. Final full **69-test** regression is
running on this source; record its result before finalizing. Preserve old 66/66
baseline and intermediate failure evidence rather than claiming them as current.

Final full result collected: `meson test -C build --print-errorlogs` **69/69
passed**, zero failures, exit 0. Log: `build/meson-logs/testlog.txt`. This includes
the new external-flags (1.43 s), external-flags-ui (17.84 s) and unread-counts
tests alongside the existing HTML, actions, labels, Trash, attachments, drafts,
reply and SMTP regression coverage. PLAN and mailbox-actions now record this as
the current complete regression result. Local B2 external-state/count increment
is complete; B0/B2 manual/provider gates stay open. Next independent development:
B6a plain-text Gmail OAuth submission and dependable Sent/uncertainty/restart
behavior, using fixtures without live sending. No real account/mail access,
provider mutation, screenshot acceptance, system change, commit or push occurred.

### B6a started — explicit SMTP XOAUTH2 transport (2026-12-14)

User requested the next step after local B2 acceptance. First bounded increment:
an explicit token-based SMTP constructor, mandatory verified TLS, advertised
XOAUTH2 only (no password fallback), and the empty-response/final-failure exchange
for Google's 334 error challenge. Preserve generic AUTH PLAIN and the existing
recipient/threading serializer. Consulted Google's official XOAUTH2 SMTP protocol
documentation. Exercise synthetic TLS success, auth/capability failures and
post-DATA uncertainty before UI activation. Gmail Send remains disabled until
fresh-token acquisition, durable submission state and Sent behavior are wired;
this transport increment alone does not complete B6a. No live mail access/send.

Transport implemented in smtp.c/h: explicit OAuth constructor snapshots a bounded
ASCII access token, refuses cleartext TLS settings and a mismatched From identity,
requires the advertised XOAUTH2 mechanism, emits the bearer SASL response, and
completes Google's 334 failure exchange with exactly one empty response. Repeated
challenges and even an invalid success after the error challenge cannot submit.
No password fallback or credential logging; application-owned authentication
buffers are wiped on release. Existing generic AUTH PLAIN remains available.

Added typed SMTP outcomes and explicit cancellation, preserving done's accepted
boolean for compatibility. Every transport/parser/timeout/cancel failure after
DATA might have been queued is uncertain; an explicit final 4xx/5xx is rejected.
The editor uses this typed outcome rather than searching translated/status text
to block uncertain retries. Reviewed the required local EFL reference first.
Free detaches; cancel completes once; finished instances cannot restart.

Registered smtp-oauth: 21 synthetic TLS scenarios, including fragmented EHLO,
exact bearer bytes, To/Cc dedup/Bcc privacy/threading/body, constructor validation,
wrong-host/untrusted certificates before credentials, no/fake capability,
authentication failure/challenge/repeat/timeout, recipient/final rejection,
post-DATA loss/malformed/unexpected/timeout, readiness-signalled pre/post-DATA
cancellation, detach and cancel before start. Test identity/token are synthetic;
the TLS fixture never relays. Added malformed/unexpected final response checks
to the existing generic SMTP fixture too. Initial normal SMTP matrix **4/4
passed**, exit 0; final rebuild, full suite and memory checks follow.

Final actual application rebuild `meson compile -C build` passes, exit 0.
Existing strict `-Werror` ASan/UBSan build at
`/tmp/eflmail-b3-drafts-check` also compiles, exit 0. Targeted memory run:
`ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 meson test -C
/tmp/eflmail-b3-drafts-check --no-rebuild smtp smtp-tls smtp-multi smtp-oauth
compose-guards reply-ui --print-errorlogs` **6/6 passed**, exit 0, including
the new TLS matrix (4.66 s) and native editor guards/reply. Leak detection remains
disabled for these EFL-linked tests because of the independently recorded EFL
global leaks; no leak-cleanliness claim. Final normal **70-test** regression is
running; its result must be collected before this increment is accepted.

Added docs/smtp-submission.md with API/outcome/cancellation semantics, protocol
source, fixture coverage and the explicit remaining B6a boundary. PLAN, SPEC,
README and google-oauth docs now distinguish transport delivery from enabling
Gmail Send. Next increment after regression: durable submission/restart guards
before fresh-token editor integration and provider Sent behavior.

Final full result collected: `meson test -C build --print-errorlogs` **70/70
passed**, zero failures, exit 0. Log: `build/meson-logs/testlog.txt`. New
smtp-oauth matrix passes in 3.87 s; existing generic SMTP, native composition,
reply, drafts, B2 and HTML regressions all pass. `git diff --check`, whitespace
checks on changed source/test files and new documentation-link resolution pass.
PLAN and SMTP documentation record the current result. The transport increment
is locally accepted; B6a itself stays unchecked and Gmail Send stays disabled.

Changed code: src/smtp.c/h, src/ui_compose.c, src/tests/test_smtp.py,
src/tests/test_smtp_oauth.c/.py, meson.build. Updated PLAN.md, SPEC.md, README.md,
docs/google-oauth.md and added docs/smtp-submission.md. No live credentials,
mailbox access, real send, provider mutation, package/system change, private
import, commit or push. Next concrete B6a increment: durable per-account/draft
submission journal, commit the attempt before opening SMTP, and block pending/
accepted/uncertain replay across editor reopen and application restart; test
storage failures and cancellation before enabling fresh-token Gmail sending.

### B6a durable submission/restart guards started (2026-12-14)

User authorized the next increment. Implement a durable per-account/draft attempt
journal, commit a snapshot-bound pending attempt before SMTP starts, preserve
accepted/uncertain/pending locks across restart, and permit retry only after a
durably rejected attempt. Storage work stays on the draft worker. Closing during
network activity may leave a conservative pending lock; it must never replay.
Test transaction rollback, stale snapshot/completion, process interruption,
cache clearing and native editor reopen. Gmail Send/fresh-token/Sent integration
remains subsequent B6a work; no live account/mail or system changes authorized.

Implemented schema 7 submissions journal in src/store_submissions.inc and
src/store.c/h: exact raw draft comparison under BEGIN IMMEDIATE, SHA-256 snapshot
digest, immutable random attempt identity, append-only attempt creation, guarded
pending-to-terminal completion, account isolation and a unique unresolved-attempt
index. Pending/accepted/uncertain locks survive restart/cache clearing and reject
changed local draft bytes; identical saves remain harmless. Only durable
rejection permits a new explicit attempt. Schema-6 migration is transactional.
Historical v2/v3/v4/v5 migration fixtures now drop the new table before rebuilding
their old schemas; their rollback/preservation assertions were not weakened.

draft.c/h shares the existing version-2 serializer with a snapshot-bound claim.
draft_work.c/h adds bounded SEND_BEGIN/SEND_FINISH operations and persisted
delivery state on LOAD, all on the existing worker. UI generic Send now requires
durable storage, saves on each explicit click, commits the claim before SMTP,
then persists the typed outcome before allowing retry. A final permission/text/
close check after the journal commit cancels unsent intent. Normal close cancels
the transport and waits for the outcome write. Forced exit or failed outcome
write leaves a conservative pending lock. Reopened pending/accepted/uncertain
drafts remain blocked without initiating SMTP. No restart recovery ever sends.
smtp.c/h accepts a validated stable Message-ID; the editor binds it to the
attempt identity so later Sent reconciliation can match the exact submission.

Added submission-store tests: stale snapshot/result, wrong account, disk-full and
trigger-injected write failure, cancellation after INSERT/UPDATE before commit,
rejection retry, immutable locks, zero budget/cache clear, restart/process death,
simultaneous two-process claim (one winner), migration preservation/rollback.
Extended draft-work tests through claim/finish/reopen and refusal of replay.
Added submission-ui C/Python fixtures: eight native workflows with actual wire
transactions, record readable before SMTP greeting, matching Message-ID, Bcc
privacy, rejection then explicit retry, begin/result write failures, close before/
after DATA and process death followed by a fresh native process. The socket sink
never relays. Unix control signals follow actual wire readiness, no sleep-only
cancellation. Restored locked editors reject even programmatic Send callbacks;
no duplicate connections are allowed.

An intermediate historical compose-ui run timed out because that fixture parsed
an account manually without attaching durable storage. Updated only its fixture
setup to create a private synthetic account database (no production bypass or
weakened assertion); compose-ui then passed. Fixed one misleading-indentation
warning in the new native test before strict compilation. Latest normal targeted
submission-store/submission-ui/drafts-ui/compose-guards/reply-ui/smtp/smtp-tls/
smtp-multi/smtp-oauth **9/9 passed**, exit 0 (native matrix 32.46 s).

Actual application and strict -Werror ASan/UBSan builds pass, exit 0. Final
leak-enabled submission-store/drafts/storage-classes/store **4/4 passed**, exit 0.
ASan/UBSan submission-ui/draft-work/compose-ui/compose-guards **4/4 passed**,
exit 0 (native matrix 33.79 s), detect_leaks=0 for the independently recorded EFL
global leaks. Full normal **72-test** regression is running on final source;
collect its result before finalizing. No capture or live-provider acceptance is
claimed. PLAN/SPEC/README/submission/draft/composition/storage/Google/daily-use
docs reflect implemented journal guards and remaining Gmail fresh-token/Sent
integration. B6a stays open. No real account/mail access or send, private import,
package/system change, commit or push.

Final full result collected: `meson test -C build --print-errorlogs` **72/72
passed**, zero failures, exit 0. Log: `build/meson-logs/testlog.txt`. New
submission-store passes in 0.05 s and the eight-workflow native submission-ui
matrix in 31.68 s; existing drafts/native guards/reply/SMTP and all reading,
HTML, actions, labels and Trash regressions pass on the same final source.
`git diff --check`, whitespace checks on changed source/test files and updated
local documentation-link resolution pass. PLAN and SMTP docs now record 72/72
as the current result. The durable attempt/restart increment is complete locally;
B6a remains open for fresh-token editor integration and Sent behavior, followed
by separately authorized live-provider acceptance. Gmail Send remains disabled.

Changed code: src/store.c/h and new store_submissions.inc; src/draft.c/h,
draft_work.c/h, ui_compose.c/h, ui_compose_drafts.inc and smtp.c/h. Added
test_submission_store.c and test_submission_ui.c/.py, extended test_draft_work.c,
updated synthetic storage migration/compose fixtures and registered both new
suites in meson.build. Updated PLAN/SPEC/README and SMTP/draft/composition/storage/
Google/daily-use docs. Next concrete B6a work: acquire/refresh the original
composition account's OAuth token asynchronously without replacing its identity,
wire the validated XOAUTH2 transport through the journal gates, and implement
the Gmail Sent-copy/reconciliation policy without duplicate appends or resends.

### B6a Gmail editor OAuth/Sent integration started (2026-12-14)

User requested continuation. Bind each Google composer to its original account
and private storage, refresh through the protected saved grant asynchronously,
validate identity/expiry and the saved snapshot again before the journal claim,
then use verified-TLS XOAUTH2. No password fallback or automatic retry. Google
documents that Gmail SMTP already stores Sent copies; use this provider policy
instead of issuing a duplicate APPEND. Test the complete synthetic path and
cancel/account/offline/refresh failures. No live grant access or real send.

Implemented per-editor Google options/controller in ui_compose_google.inc and
ui_compose.c/h: copied endpoints/private directory, original account username/id,
fresh saved-grant refresh per explicit Send, identity/expiry/snapshot checks,
XOAUTH2 preparation and the existing pre-SMTP journal gate. Failed/cancelled or
short-lived refresh never opens SMTP; a late permission/expiry check after the
journal commit prevents stale authorization. Going offline/switching account or
closing detaches/cancels pending refresh; accepted/uncertain state still persists.
Completed credential holders are released on a deferred job after borrowed token
callbacks return. Google editor mode refuses a different From before keyring
access. Generic SMTP keeps its existing behavior and durable guards.

Main UI now enables Google Send only after binding the saved account/draft store.
Check Sent is available for accepted/uncertain Google drafts, validates the main
account still matches, discovers a unique selectable special-use Sent folder and
refreshes it read-only on explicit request. Missing/ambiguous roles fail closed;
no hard-coded localized mailbox name, APPEND, local fabricated Sent copy or
resubmission. Source: https://support.google.com/mail/answer/78892?hl=en and
https://developers.google.com/workspace/gmail/imap/imap-extensions . Acceptance
still means SMTP acceptance, never confirmed recipient delivery/Sent presence.

Google account operations now reserve account+directory until work has actually
finished, including detached cancellation. Concurrent refresh/rotation/revoke
cannot overwrite the protected bundle; conflicting attempts fail without SMTP.
The main IMAP refresh path reports immediate setup failures to its connection
instead of stranding its token request. Added active-work accounting/drain at
application shutdown; workers retain no freed editor callbacks.

Added google-submission-ui fixture with a private D-Bus/keyring, synthetic grant,
OAuth loopback peer, verified-TLS SMTP sink and read-only IMAP peer. It follows
actual receive/Reply preparation and preserves threading/Bcc privacy. The sink
reads the committed claim, then the native Check Sent route fetches the provider's
one synthetic automatic copy and verifies its exact Message-ID. Cases cover
missing/ambiguous Sent, SMTP rejection/uncertainty, refresh refusal/short expiry,
sender/binding mismatch, missing grant, offline/account/close/edit during refresh.
Signals follow actual OAuth requests rather than timing-only cancellation.

An initial link failed for the standalone generic submission UI after adding the
Google dependency; updated that target's sources/libraries. Initial new test
compile needed secrets.h and the content.headers member. End-to-end receive then
reproduced a real Reply-button bug: on_content ran before on_body cleared the
requested UID, and no later control update enabled Reply. Added reply_controls
after body completion; the real wire-driven workflow now proceeds. A first
wrong-binding test mutated a field correctly restored by SAVE; corrected fixture
to bind a complete controller/store to the other synthetic account instead of
weakening identity checks. The first eight new workflows already passed; final
14-case run is in progress. Original google/google-ui/submission-ui/compose-guards
matrix **4/4 passed**, exit 0, before the final body/control corrections. Actual
application compiles; strict sanitizer build and final regression still required.

New 14-case google-submission-ui matrix **1/1 passed**, exit 0, 82.77 s. The
fixture now uses a complete second-account controller for the mismatched local
binding; its claim remains absent, rather than relying on a transient field
mutation. Original-account refresh, missing/ambiguous Sent, SMTP rejection/
uncertainty, failed/short refresh, missing grant, wrong From/binding and all four
refresh cancellation/edit cases pass. Check Sent now updates the actual folder
selection as well as refreshing its contents. Sanitized the fixture's inherited
keyring-control variables in addition to its private D-Bus/XDG environment.

Actual application and strict -Werror ASan/UBSan builds pass, exit 0. Final
ASan/UBSan google/google-ui/google-submission-ui/compose-guards/reply-ui run is
in progress, detect_leaks=0 for the independently recorded EFL global leaks.
The final normal full suite has **73 registered tests**, running on this source;
record the result before acceptance. README/SPEC/Google/composition/drafts/SMTP/
daily-use/PLAN docs now describe implemented Gmail sending rather than a disabled
button, while distinguishing SMTP acceptance, provider Sent viewing and actual
recipient delivery. No live mail, grant access, real submission or provider write
has been performed; no manual-desktop or EFL leak-cleanliness claim.

Final targeted memory result collected: ASan/UBSan google/google-ui/
google-submission-ui/compose-guards/reply-ui **5/5 passed**, exit 0. The complete
14-case native Gmail matrix passes in 86.55 s; no sanitizer diagnostic. This uses
the documented EFL global-leak exclusion, not a leak-cleanliness claim. Final
normal full **73-test** regression is still running; no source changes since its
start, only documentation updates.

Documented the operation reservation's scope explicitly: it serializes Google
controllers within one application process, not separate processes' keyring
updates. C4 still owns single-instance lifecycle. The submission journal itself
continues to guard simultaneous SMTP claims across processes. Local documentation
links and changed-source whitespace checks pass; no code changed during the
final suite.

Final full result collected: `meson test -C build --print-errorlogs` **73/73
passed**, zero failures, exit 0. Log: `build/meson-logs/testlog.txt`. New complete
14-case google-submission-ui matrix passes in 82.61 s, alongside generic durable
submission (31.17 s), all existing drafts/recipient/threading/reply/SMTP and
reading/HTML/offline/labels/Trash regressions. Final targeted ASan/UBSan **5/5**
passes as recorded above (Gmail matrix 86.55 s), both actual/strict builds compile,
and `git diff --check`, new-source whitespace and local doc-link checks pass.

B6a plain-text Gmail local acceptance is complete; the execution checklist marks
only that local delivery, while the combined B6 milestone remains open for rich
MIME payloads (B6b). B0/B2/D2a manual/real-provider gates remain open. No real
message sent, actual saved grant accessed, provider mutation, private import,
package/system change, commit or push occurred. No screenshot/physical-desktop
acceptance was claimed; the known XGetImage capture limitation is unchanged.

Changed code: ui_compose.c/h, new ui_compose_google.inc, ui_compose_drafts.inc,
ui.c, google.c/h; extended google/google-ui tests, new
test_google_submission_ui.c/.py and Meson registrations/link dependencies.
Updated PLAN/SPEC/README/SMTP/Google/composition/drafts/daily-use docs. Next
concrete implementation under the approved order: B4 attachments and durable
MIME draft round-trips, then basic rich composition and B5 signature integration
through the established B6b send path. Actual signature asset acquisition/import
and real-provider sending still require separately explicit user instructions.

### SMTP default-trust TLS failure reported (2026-12-14)

User encountered an Ecore/OpenSSL certificate verification failure while sending
a draft. Investigating SMTP trust loading versus the already-corrected IMAP TLS
path. Existing SMTP fixtures supplied an explicit CA and did not exercise the
default system store; extend the local TLS regression before choosing the fix.
Keep certificate/name verification enabled. No actual draft retry, provider
authentication, real send, private grant access or system CA/package changes.

User asked whether persistent accounts should precede remaining composition
work. Confirmed and reprioritized PLAN/SPEC: finish this concrete TLS defect,
then C1 saved-account registry/restart/offline/startup choices before B4/B5/B6b;
C2 additional-provider support remains later. Existing Google metadata and grants
are already durable; C1 must reuse them, retain configured profile references,
show accounts without credential access and reconnect only explicitly enabled
accounts. No duplicate registry or new plaintext secret store. Concurrent C1
sessions/trees/isolation remain acceptance work after the first registry slice.

Reproduced the SMTP transport defect locally before changing production code:
smtp-tls fails when the trusted localhost peer requires SNI, with Ecore's same
TLS backend stack and alert 112 (unrecognized name). Earlier SMTP fixtures used
explicit CAs and did not require SNI/default roots; IMAP already had this fix.
SMTP now uses OpenSSL memory BIOs over event-driven Ecore TCP, matching IMAP:
TLS 1.2 minimum, DNS SNI, chain/expiry plus DNS/IP verification, default roots
when no explicit CA is supplied, exclusive explicit trust otherwise. No plaintext
SMTP command/auth before verified TLS. Certificate errors reach the status text;
delivery uncertainty/cancellation/journal behavior is unchanged.

Extended both protocol TLS fixtures to six trust/identity/expiry scenarios and
made SNI/default-root coverage mandatory for SMTP. Expanded XOAUTH2 from 21 to
22 cases with default trust and exact SNI checks; a trusted default must not
override an explicit wrong CA. Initial corrected SMTP/multi/TLS/OAuth matrix
**4/4 passed**, exit 0. Final expanded matrix/build/memory/full-suite validation
follows. No real peer connection, saved-grant access or draft replay performed.

Expanded normal tls/smtp/smtp-tls/smtp-multi/smtp-oauth matrix **5/5 passed**,
exit 0; smtp-tls runs all six trust/SNI/expiry/IP cases, XOAUTH2 all 22 scenarios.
Actual application and strict -Werror ASan/UBSan builds pass, exit 0. Final
targeted sanitizer matrix (TLS/SMTP/OAuth plus generic and Gmail native durable
submission) and full **73-test** regression are running on final source. C1 is
now the documented next independent development, before rich composition.

First expanded sanitizer run: TLS/SMTP/generic submission **6/7 passed**, but
the native Gmail success case reported a peer-side IMAP reset on normal close
with the client assertions successful. Identified the same fixture readiness
gap previously corrected in labels-ui: seen_ready permits IDLE_START before the
continuation is consumed. Gmail fixture now waits for the actual Connected-IDLE
status and no pending body request at initial readiness and Sent close; resets
are still failures, with final-command diagnostics added. No production IMAP
protocol change or swallowed exception. Interrupted the early full run (after
28 passes) so final acceptance can run on one rebuilt fixture/source version.
Rebuild and rerun the corrected sanitizer/full matrices before claiming success.

Corrected final targeted ASan/UBSan matrix **7/7 passed**, exit 0: IMAP TLS,
SMTP, six-case SMTP TLS, multi-recipient SMTP, 22-case XOAUTH2, native generic
durable submission and all 14 native Gmail workflows (87.06 s). Uses the
documented EFL global-leak exclusion. The fixture correction waits for actual
IDLE acknowledgement and keeps reset errors fatal. The earlier interrupted
normal full job kept scheduling after SIGINT; stopped only that owned Meson
process/test descendants, with no user application touched. A fresh complete
73-test run now starts on the rebuilt final source. Collect before finalizing.

Refined the account-persistence priority into C1a (saved-account registry,
selection and selected-account restart/offline behavior) before composition.
The original full C1 concurrency/expandable-tree/independent-session acceptance
is retained as C1b after rich composition with C2. This keeps the user's requested
persistence increment bounded rather than making it depend on the whole
multi-session refactor. The combined C1 checkbox remains open until both slices
pass. No account registry code or actual credential data changed in this TLS fix.

Final full result collected after the fixture rebuild: `meson test -C build
--print-errorlogs` **73/73 passed**, zero failures, exit 0. Log:
`build/meson-logs/testlog.txt`. Six-case SMTP TLS passes in 0.85 s, 22-case
XOAUTH2 in 4.09 s, native generic durable submission in 31.16 s and all 14 native
Gmail workflows in 83.07 s. All existing reading/HTML/offline/labels/Trash/draft/
reply/contact regressions pass on the same final source. Targeted ASan/UBSan
**7/7 passed** as recorded above; normal and strict application builds pass.
`git diff --check`, changed-source whitespace and updated local doc links pass.

SMTP TLS correction is complete locally: new src/smtp_tls.inc, SMTP event/send
integration in src/smtp.c, expanded TLS/OAuth tests and OpenSSL link dependencies
in Meson. Gmail native fixture now waits for acknowledged IDLE rather than a
readiness state that still admits an unread continuation; no error/assertion was
weakened. Documented the SNI/default-root defect and fix in SMTP/Google docs.
Existing running user application was not restarted or terminated; user must
close/relaunch the rebuilt binary to load the fix before an explicit retry.
No live SMTP peer/account/grant access, actual message send, journal unlock,
private import, system CA/package change, commit or push occurred.

Per the user's account-persistence follow-up, next independent work is C1a:
reuse the existing durable metadata registry to list/select saved accounts at
startup, retain profile references and selected-account startup choices, show
offline/unavailable-grant states and restore the selected enabled account. Do
not read secrets just to list accounts. C1b concurrent sessions/trees and C2
remain later; attachments/rich composition follow C1a. PLAN/SPEC reflect this
bounded split; no C1a implementation is claimed by this TLS increment.

### C1a saved-account restoration started (2026-12-14)

User explicitly requested development. Reuse durable accounts and protected
Google grants. Add worker-side paged registry/startup preferences/profile
references, show saved accounts without credential access, and restore the
selected account offline or reconnect only if explicitly enabled. Preserve
original editor identity on account changes; report missing/revoked grants and
changed/unavailable generic profiles without losing cached data. Synthetic
restart/native tests only; no actual registry/grant/mail read or live connect.

Implemented schema 8 account_preferences/startup_selection in store_accounts.inc,
transactional profile-reference binding to the existing IMAP profile hash and
per-account opt-in startup settings. Added accounts.c/h, a bounded queued Ecore
worker for metadata listing/selection/profile registration and secure profile
loading. LIST never opens configuration files/keyring/network. PROFILE rejects
symlinks/nonprivate/nonregular/oversize files and changed principal/server/TLS
settings; credentials remain memory-only and result buffers are wiped on release.
Controller callbacks may enqueue work or destroy their owner; workers detach on
free and are drained before shutdown.

Added saved-account controls and automatic selected-account restoration in
ui_accounts.inc/ui.c, existing offline worker cache reuse, guarded generic
Reconnect, startup preference persistence, profile registration from explicit
configuration and selection remembering on Google/legacy cached account opens.
Missing grants/profile errors retain cached mail and the other account entries.
Add/configure remains accessible from the saved list even with a cached generic
account active. Account changes preserve open editors' original identity.
EFLMAIL_RESTORE_ACCOUNTS=0 provides a clean-start/legacy-fixture opt-out; default
production startup enables restoration. Legacy tests set this recovery override
so their old fixtures never enumerate real saved user accounts; the new native
suite explicitly enables the feature in private stores/keyrings.

New accounts-store and accounts worker suites pass **2/2**, including atomic
selection rollback, v7 migration rollback, profile identity/permissions checks,
FIFO-reference LIST (proves no profile read), restart, paging and queue/callback
cancellation. Existing migration fixtures drop the new schema-8 tables before
recreating older schemas; original assertions remain intact. Fixed empty paging
cursor normalization after the first worker LIST test reported INVALID.

Native private-D-Bus/XDG restart workflows initially passed in 61.57 s. Corrected
the seed fixture's raw-body size and one misleading-indentation warning. After
adding remember-on-cache-open/guarded Reconnect, one generic-auto case could not
connect to its loopback peer; retained strict failure and added endpoint/status
diagnostics. An isolated rerun passes; full matrix rerun is in progress to resolve
that concern rather than treating an isolated success as complete acceptance.
No live account/grant/profile accessed; no actual send or system/commit changes.

### C1a final validation passed (2026-12-14)

Rebuilt after the last `src/ui_accounts.inc` correction: `meson compile -C build`
recompiled 36 targets and linked `eflmail` plus all test binaries, exit 0. Ran the
complete registered suite on that final source:
`meson test -C build --print-errorlogs` **76/76 passed**, zero failures, exit 0.
Log: `build/meson-logs/testlog.txt`. The ten native saved-account workflows pass
in `accounts-ui` (61.58 s), including the `generic-auto` loopback case that had
failed once in isolation: listing, offline restore, Google enable, missing grant,
opt-out, Google auto-reconnect, generic auto-reconnect, changed profile, missing
profile and account switch. `accounts-store` and the accounts worker suite pass
in 0.02 s and 0.04 s. All pre-existing regressions pass on the same source:
73 previous tests plus the three new suites, including the 82.73 s synthetic
Gmail receive/Reply/send/Sent matrix, 31.03 s generic durable submission, and
every reading/HTML/offline/label/Trash/draft/reply/SMTP/contact/calendar test.
No source changed after the rebuild. `git diff --check` and changed-file
whitespace checks pass.

Strict `-Werror` ASan/UBSan build in a disposable `/tmp/eflmail-asan` directory
compiles all targets, exit 0. Targeted C1a memory checks: `accounts-store`
passes leak-enabled; `accounts` and `accounts-ui` pass (0.07 s, 63.38 s) with
`detect_leaks=0`, because the worker test initializes Ecore and LSan reports the
documented EFL global leaks from `eina_module_load`/Ecore loop internals, not
project allocations. No project-code sanitizer diagnostic occurred.

C1a is locally complete: saved accounts are listed without credential access,
the selected account restores offline or reconnects only when explicitly enabled,
profile references are validated, and missing/revoked grants or changed profiles
leave cached mail and the other accounts intact. C1 remains unchecked for C1b
(concurrent sessions, separate folder trees, per-account isolation and sending
identity). Next independent development under the approved order is B4/B5/B6b
rich composition, attachments and signature through the established send path.
No live account/grant/profile was accessed; no actual send, provider mutation,
private import, package/system change, commit or push occurred. Physical-desktop
acceptance remains unperformed; automated checks use private Xvfb stores/keyrings.

User priority restated this turn and now recorded in SPEC/PLAN/QWEN: EFL/Elementary
is the first choice for every visible control, the client must consume substantially
less CPU/RAM than Thunderbird under comparable workloads, and it must be fully
integrated into the actual Enlightenment desktop. D2a must measure the whole process
tree (EFL host plus renderer) and compare it with Thunderbird; visual consistency
or synthetic fixtures alone do not establish the resource target.


### B4 attachment slice implemented (2026-12-14)

Completed the first B4 increment: ordinary local files can be attached to a
composition, retained in durable drafts and sent through both generic SMTP and
the Gmail/XOAUTH2 editor route. Files are read only after an explicit native file
selector action; drag/drop and clipboard creation remain B8.

New shared modules `src/encoding.c/h` (strict canonical base64 encode/decode) and
`src/attachment.c/h` (regular-file reading, UTF-8 name/type validation, MIME type
by extension, RFC 2231 parameter encoding, bounded list copy/equality/clear).
Limits are 10 files, 8 MiB per file and 10 MiB total; names are at most 180 UTF-8
bytes, media types 120 bytes, symbolic links/directories/FIFOs and changing files
are refused without blocking the main loop. Draft JSON is now version 3 with an
attachments array (`name`, `type`, `size`, base64 `data`); versions 1/2 remain
readable and malformed/future payloads stay untouched. The draft worker copies
attachment bytes into every snapshot, so later caller mutations cannot alter a
saved or committed payload. Generic and OAuth SMTP serialize nonempty lists as
`multipart/mixed` with base64 text and attachment parts, RFC 2231 UTF-8 filenames,
no local paths and the existing terminator; empty messages keep the text/plain
format. The composer adds a native file selector, removable name/size rows,
dirty/baseline handling, and the same busy/loading/result guards for add/remove.
Gmail Send now uses the saved baseline attachment list.

Tests added or extended: `attachment` (base64 edge cases, rejected payloads,
file/limits/name/type/equality/copy), `drafts` (v3 binary/UTF-8/empty round trip,
restart, malformed v3, future version 4, v1 compatibility, oversized lists),
`draft-work` (defensive snapshot copy), `smtp-attachment` plus its Python sink
(reconstructed multipart/mixed, exact bytes, empty and 256-byte binary files,
UTF-8 names, Bcc/threading, invalid-attachment refusal), `drafts-ui` (add/remove,
dirty state, save/restore), `compose-guards` (file,chosen callback, invalid path,
busy rejection, final saved bytes), `submission-ui` and
`google-submission-ui` (real outbound multipart payloads and stored draft JSON).
A test-only stack over-read for maximum-length names/types and an editor error
string ownership/double-free were found by ASan and corrected.

Commands/evidence: `meson compile -C build` exit 0. Targeted
`meson test -C build --print-errorlogs attachment drafts draft-work smtp
smtp-attachment smtp-multi reply` passed **7/7**; UI/guard target passed after
corrections. Full `meson test -C build --print-errorlogs` passed **78/78**, zero
failures, exit 0 (`build/meson-logs/testlog.txt`); this includes the 61.66 s
saved-account, 31.02 s generic submission and 82.70 s Gmail matrices. Strict
`-Werror` ASan/UBSan in `/tmp/eflmail-asan` compiled all targets, exit 0.
Leak-enabled sanitizer runs passed `attachment` and `drafts`; `draft-work`,
`smtp`, `smtp-attachment`, `smtp-multi`, `drafts-ui`, `compose-guards`,
`submission-ui` and `google-submission-ui` passed with `detect_leaks=0` for the
documented EFL/Ecore global leaks. `git diff --check` passes.

Limits: no drag/drop or clipboard attachment creation yet, no rich text/links or
HTML+plain alternatives (remaining B4), no signatures/CID assets (B5), and no
physical-desktop or live-provider attachment send was performed. No real account,
grant, profile or mail was accessed; no actual send, provider mutation, private
import, package/system change, commit or push occurred.


### Git baseline recovery in isolated Codex clone (2026-12-14)

User explicitly authorized local commits, feature branches, review and merges.
Recovered the exact historical C1a source checkpoint
d359ff2ecc9fa32877111fd1b655ae1e93f100f4 from the local OpenCode source snapshot
into /home/gnee/sources/eflmail-codex, preserving its active rich-composition work
in the original repository. Excluded local .qwen settings/backups and all build
output. The initial Git history contained only the Elementary skeleton, so this
first recovery commit imports the already integrated historical application
through C1a as one coherent baseline; later feature checkpoints remain separate.
Fresh Meson setup, application build and complete suite pass **76/76**, exit 0
on this frozen clone source. Evidence copied to /tmp/eflmail-codex-baseline-76-
testlog.txt and matching JSON. Next recover the independent attachment checkpoint
and run all 78 tests before its own feature commit. No live mail/provider access
or push is involved.


### Attachment checkpoint recovered and revalidated (2026-12-14)

Recovered only the 33-file attachment feature delta from source checkpoint
b576ab098c8e8dd0aeab621e575b0907e0b5e878 onto the committed C1a baseline,
preserving baseline recovery evidence. The exact frozen source passes the
complete **78/78** deterministic suite, exit 0, in the Codex clone; includes
private account restart and synthetic generic/Gmail multipart submission.
Evidence: /tmp/eflmail-codex-attachments-78-testlog.txt and matching JSON.
The original OpenCode working tree remains untouched and retains its separate
in-progress rich-composition increment. This recovered feature is committed
separately from both the historical baseline and later review fixes.


### Shared-workspace C1a follow-up (2026-12-14)

The user confirmed that OpenCode/DeepSeek works directly in this repository and
completed the account-restoration work as well as the attachment slice recorded
above. Preserve that implementation; do not duplicate C1a or restart B4 attachment
development. Final C1a follow-up changes only status text and documentation:
background CHOOSE completion no longer overwrites a profile/grant failure, and
profile loading says Connecting rather than claiming an established session.
Added docs/accounts.md; aligned README, Google setup and schema documentation,
and linked the user-facing restoration/recovery controls from PLAN.md.

On the shared source, normal accounts-store/accounts/accounts-ui passes **3/3**
(native matrix 61.57 s). Strict ASan/UBSan accounts-store passes **1/1** with leak
detection enabled in /tmp/eflmail-asan. Worker/native ASan/UBSan checks in
/tmp/eflmail-b3-drafts-check pass **2/2** (native matrix 62.72 s), with leak
detection disabled for the documented EFL global leaks. Normal compilation and
git diff --check pass. A fresh complete 78-test regression is running; append
its final outcome below. No further feature changes while OpenCode owns the
ongoing implementation. All checks use synthetic files/private stores/loopback;
no real accounts, grants, mail or provider delivery were accessed.

User requested direct coordination with OpenCode. Sent a coordination message
to the existing eflmail session ses_d8a0b9c83ffeFDT19WLVrZV8Bl using its local
CLI. Requested status/ownership confirmation only, no source changes or duplicate
Meson run, and proposed OpenCode retain composition development while Codex
finishes validation/review. The provider returned provider.free-limit / HTTP429
(Free usage limit reached), so no agent reply or agreed division is claimed.
No provider/model/billing settings were changed.

### Coordination handoff: current full regression is not green

The full follow-up run encountered composition code that changed after its
binaries were built (src/draft.c mtime 23:08:34, build/test_drafts 23:08:10).
New rich-composition body_markup/version-4 serialization is present, while
existing fixtures still expect version 3. Observed real failures:
- drafts: src/tests/test_drafts.c:57, initial eflmail_draft_save assertion.
- submission-ui: src/tests/test_submission_ui.py:109 expects version 3.
Accounts-ui still passes on this run (61.56 s); accounts/accounts-store pass.
Stopped only our verified Meson process PID 1037333 and its remaining child
processes to avoid continuing a mixed-source/binary validation. Final Meson
summary: 61 OK, two actual failures, one intentionally interrupted Gmail UI
test, remaining tests not executed. Log: build/meson-logs/testlog.txt. This
does not supersede the earlier 78/78 attachment-baseline evidence, but the
CURRENT shared source must not be described as fully validated. OpenCode should
finish its rich-composition increment, diagnose the initial draft-save refusal
and reconcile versioned fixtures while preserving v1-v3 compatibility, then
rebuild and rerun. Codex did not change rich composition/attachment sources.
Message was confirmed persisted in the existing OpenCode session by checking
its exported coordination marker; sanitized exports remove transcript text.

OpenCode subsequently replied in its existing session: rich-text B4 was already
in progress, including rich_text.c/h, test_rich_text.c, draft.c/h v4/body_markup,
draft_work.c, ui_compose.c/ui_compose_drafts.inc and meson.build. It confirms
its concurrent rebuilds contaminated the regression and its composition tests
are still in progress. Agreed file separation: OpenCode owns composition; Codex
owns account-restoration follow-up/docs/review. Only one compile/test job in
build at a time. BUILD IS NOW FREE: Codex test PID 1037333 has exited and no
Codex Meson job remains. OpenCode may resume its existing increment, then
report completion and touched files before a fresh full regression/review.
Earlier provider-limit refusal was real; a later session reply was received.


### Parallel development and local Git agreement (2026-12-14)

User requested isolated clones, local feature commits after green tests, review
and a coordinated merge point. Codex clone: /home/gnee/sources/eflmail-codex;
OpenCode retains /home/gnee/sources/eflmail. Initial verified commits: ef4f571
(historical application/C1a, fresh 76/76) and f5491da (attachments, fresh 78/78),
with pinned baseline/attachments for safe local fetch. No source or index in
OpenCode's tree was changed by Codex. Sent index-only adoption instructions to
OpenCode, requiring an empty existing staged diff and preserving its entire
working tree and old master reference. No force checkout/reset or push.

OpenCode confirmed it owns rich-text B4; Codex owns async attachment intake.
First joint rendezvous: stop after rich-text + async intake, before B5; exchange
feature commits, review overlapping composer/Meson changes and test the combined
tree before a merge commit. Protocol is in docs/development.md; QWEN.md links it.
Restored the account documentation follow-up captured before this task; local
agent settings and all build directories are ignored. Documentation changes do
not change the validated 78-test application source.

Independent review reproduced three rich-text compatibility failures in a frozen
copy: bare CR body save returns -1; valid legacy v3 5 MiB plain draft loads but
resave returns -1; valid legacy v3 2 MiB ampersand body fails to load (-2).
Probe: /tmp/eflmail-rich-compat-review/probe.c; synthetic store only. OpenCode
acknowledged the CR/markup/ownership issue and the need to preserve legacy size
limits. These are review blockers for that feature, not grounds to weaken tests.

Async intake passed focused native/loopback suites and 4/4 targeted ASan/UBSan
checks (known EFL globals require detect_leaks=0). Its initial complete run was
79 OK / 1 failure in the test WM before the client started: xvfb-run -a allocation
raced another clone. No product assertion was removed. Prepared an atomic Xvfb
launcher using the backend's --auto-display/-displayfd, with a locked fallback
for old backends. Two real concurrent private WMs acquired distinct displays.
A complete frozen 80-test run with that launcher is in progress separately;
no async/launcher completion or merge is claimed yet.


### Concurrent native-test display allocation fixed (2026-12-14)

Added src/tests/run_xvfb.py and routed the Meson Xvfb handle through it. Uses
backend --auto-display/-displayfd when supported; older backends hold a private
per-user file lock through the complete fixture. This removes the xvfb-run -a
check-then-start display race between independent clones without weakening WM
isolation, swallowing failures or modifying the desktop/system installation.
Two real concurrent private WMs acquired distinct displays (:1 and :2).
The full combined async working tree passes **80/80** both in the frozen review
copy and the actual Codex clone; the latter also passes **4/4** strict targeted
ASan/UBSan checks with known EFL global leaks excluded. Source hashes matched
the final test launch manifest and the application rebuilt, exit 0. Evidence:
/tmp/eflmail-codex-async-full-80-testlog.txt and asan-4-testlog.txt (plus JSON).
The harness change is committed separately from the attachment feature; its
index contains no attachment worker or API changes.


### Async attachment intake completed and committed separately (2026-12-14)

Review found that the previously green attachment feature read regular files
directly inside the file-selector callback. Added attachment_work.c/h, moving
all open/stat/read work to Ecore workers. Composer intake schedules one read,
keeps its text responsive, and blocks competing attachment/save/send/restore/
new-draft operations until completion. Successful results move bytes into the
editor without another copy. Normal close waits for the selected file and saves
the complete snapshot; a read failure leaves the editor/text available. Forced
destruction detaches callbacks, cancels and drains workers before Ecore shutdown.

Tests: attachment-work intercepts the real file read, asserts a worker thread,
blocks it while the main-loop heartbeat progresses, and verifies owner cancel.
attachment-load-ui exercises normal close with exact durable binary bytes,
forced destruction during blocked read and failed-read close retention. Updated
existing end-to-end fixtures to await actual intake before their original
save/send assertions; no product assertion or failure path was removed.
Files: worker module, composer/header/control guards, ui.c shutdown drain, four
existing UI fixtures, shared fixture wait helper, two new suites and Meson links.

Final exact source passes **80/80**, exit 0, in /home/gnee/sources/eflmail-codex
and also in the frozen review copy using the atomic display launcher. App build
passes. Strict -Werror ASan/UBSan targeted suites pass **4/4** in clone/build-asan
(detect_leaks=0 for documented EFL global leaks). Hash manifest matched final
tested source before commit; git diff --check passes. Evidence: preserved
/tmp/eflmail-codex-async-full-80-testlog.txt / asan-4-testlog.txt and matching JSON.

Review of OpenCode's corrected rich-text sources independently reran the three
legacy probes successfully (bare CR save, v3 5 MiB resave, v3 2 MiB ampersand
load/resave); frozen probe in /tmp/eflmail-rich-compat-recheck. OpenCode adopted
baseline/attachments f5491da on feature/opencode-rich-text via index-only Git
operations, preserving files and old master. Its full feature validation/commit
and cross-review of this branch remain required before the joint merge. Neither
feature is to proceed to B5 before that rendezvous. No live mail, provider send,
user profile/secret access, system changes or push occurred.


### Independent B7 contact worker started (2026-12-15)

User requested another task while OpenCode completes composition validation.
Created feature/codex-contact-worker from the frozen attachment branch38cede3;
that earlier branch remains unchanged for cross-review/integration. Notified
OpenCode: Codex owns contact_work.c/h, its tests and contacts documentation;
no composer/UI/header-recipient integration or implicit sharing policy.

Added a main-loop controller requiring an explicit absolute private directory
and book id. Constructor performs no I/O. CRUD and bounded browse/search run
with worker-owned open/use/close handles. One active worker plus eight queued
requests; immutable copied input; latest PAGE replaces/suppresses older pages
while accepted writes/loads retain FIFO order. Rejecting a full/invalid request
leaves accepted operations untouched. No automatic retry/default book, mail
database change or real-contact read. Free detaches owner callbacks and cancels
queued/active work cooperatively; committed writes are never described as undone.
Callbacks may enqueue and free their owner safely.

New private-store suite holds the real database open on a worker while the main
loop heartbeat progresses. Covers copied names/addresses/book/path, CRUD and
restart, two books with the same contact id, 50+5 paging, Unicode search, a
completed-but-not-delivered stale page, page replacement in a full queue, explicit
search cancel preserving writes, busy/error preservation, callback enqueue/free,
owner shutdown before a write, and foreign-schema byte preservation.

Initial strict build hit -Wpedantic diagnostics in installed EFL headers. Use
only the needed Ecore dependency with include_type=system, preserving -Werror,
-Wextra and -Wpedantic on project source; no system header or compiler-warning
policy was changed. Normal targeted suites pass **3/3**. Strict ASan/UBSan worker
suite passes **1/1**, detect_leaks=0 for already documented Ecore global leaks.
Complete frozen **81-test** regression is running in this clone (log:
/tmp/eflmail-contact-worker-full.log). Do not claim completion/commit until green.
B7 remains open for native widgets, recipient selection/autocomplete and the
account-sharing decision. No actual contacts, account secrets, provider send,
system changes or push.

Memory follow-up: leak-enabled contact-work reports 3,940 bytes / 34 allocations
from Eina module initialization and Ecore loop internals. A freshly compiled
Ecore init/iterate/shutdown-only program, with no contact/controller code,
reproduces exactly **3,940 bytes / 34 allocations** with the same library call
origins. No additional residual allocation is observed in the worker scenario.
Logs: /tmp/eflmail-contact-worker-lsan.log and
/tmp/eflmail-contact-worker-ecore-baseline-lsan.log; baseline source/binary in
/tmp/eflmail-contact-worker-ecore-baseline*. This substantiates the existing
EFL leak exclusion; it is not a claim that the underlying library is leak-free.


### B7 contact worker local acceptance passed (2026-12-15)

On the final frozen source, `meson test -C build --print-errorlogs` passes
**81/81**, zero failures, exit 0; new contact-work suite passes in 0.16 s.
`meson compile -C build` exits 0. Normal targeted contacts/contact-book/
contact-work suites passed **3/3**; strict -Werror/-Wextra/-Wpedantic worker
ASan/UBSan passes **1/1** with detect_leaks=0. Leak-enabled comparison reproduces
the same 3,940-byte/34-allocation Ecore residual in both the full worker fixture
and the no-project-code Ecore-only baseline. No project-code sanitizer fault
or extra residual was observed. Complete normal log preserved as
/tmp/eflmail-contact-worker-full-81-testlog.txt and matching JSON.

Eight-file coherent feature commit: contact_work.c/h, test_contact_work.c,
Meson registration and contacts/development/PLAN/PROGRESS documentation. Source
and tests are independent of OpenCode's composer work; the prior attachment
branch38cede3 stays frozen. This completes the explicit-book asynchronous data
controller only. B7's native manager, To/Cc/Bcc selection/autocomplete and
account-sharing decision remain unimplemented; no actual contacts were read.
Sent the completed branch/hash to OpenCode for review and later integration;
merge acceptance still requires tests on the final combined tree.


### Rich composition model, version-4 drafts and editor round-trip (2026-12-15)

Rich-text slice B4, delivered on `feature/opencode-rich-text` over the common
base `f5491da` (`baseline/attachments`). This is the model/storage part only:
no formatting buttons, no link insertion UI and no HTML/plain alternative
submission yet; B4 stays open. `src/rich_text.c` normalizes Elementary entry
markup to a canonical form (bold, italic, underline, http/https/mailto anchors,
`<br>`/`<ps>`/`<tab>`), decoding the HTML 4 named entities Elementary emits
(`&eacute;`, `<br/>`, `<tab/>`) and numeric references, dropping unknown tags
while keeping their text. `<ps>` and `<br>` both map to one plain newline; the
send path now derives the body from this canonical plain form instead of
`elm_entry_markup_to_utf8`, which encodes `<ps>` as U+2029.

Drafts version 4 stores `body_markup` beside the exact plain body. Versions 1-3
stay readable with markup derived from the plain body. Saving keeps the plain
body as provided; loading requires version-4 markup to be canonical and to
derive back to the body modulo line endings (lone CR, CRLF and LF normalized).
Plain fields keep their legacy 8 MiB aggregate budget and the markup is bounded
separately at 40 MiB, so escaping expansion (`&amp;`) never makes a previously
valid draft unloadable or unsavable. The worker snapshot copies and validates
`body_markup` with the same bound.

Validation on this exact source: `meson compile -C build` exit 0; complete suite
`meson test -C build` passes **79/79** (78 + `rich-text`), exit 0. Strict
ASan/UBSan in /tmp/eflmail-asan: `rich-text`, `drafts` and `submission-store`
pass with leak detection enabled; `draft-work`, `drafts-ui` and
`compose-guards` pass with leak detection disabled for the documented EFL
global-init leaks (no eflmail frame in any reported leak). `git diff --check`
passes. Review findings addressed during this increment: CRLF/lone-CR
comparison, legacy size budgets, the `&eacute;` entity corruption of
`drafts-ui`, and the `<ps>`/U+2029 mismatch. Tests cover bare CR, CRLF and LF,
a 5 MiB plain body and a 2 MiB `&` body resaved through version 4, malformed and
mismatched version-4 payloads, and the native `<ps>` mapping. Physical-desktop
formatting acceptance, real sends, attachments loading (owned by the separate
async-attachment branch) and real accounts remain unexercised.


### Rich composition integrated with async intake and contact worker (2026-12-15)

Merged `feature/opencode-rich-text` (79b9609, 869009e) into `integration/daily-use`
(14bf105) with `--no-ff` after cross review. Conflicts were resolved in
`meson.build` (compose sources and the attachment-load-ui target include both
`attachment_work.c` and `rich_text.c`), `PLAN.md` (B4 status), `PROGRESS.md`
(journal) and `ui_compose_drafts.inc` (the new-draft reset keeps the attachment
guards and uses `compose_body_text`). Review of the frozen branches found no
blocking defect: async intake moves the result out of the worker job, detaches
on destruction and drains after the main loop; the contact worker keeps FIFO for
writes and loads, bounds its queue and supports reentrant callbacks. Follow-ups:
the `ui.c` drain must include `eflmail_contact_work_active()` once a interface
activates the contact worker, and the attachment-load-ui target still invokes
`xvfb -a` directly instead of the atomic launcher.

Validation on the merged tree: `meson compile -C build` exit 0; complete suite
`meson test -C build` passes **82/82** (78 base, attachment-work,
attachment-load-ui, contact-work and rich-text), exit 0. Strict ASan/UBSan in
/tmp/eflmail-asan: rich-text, drafts and submission-store pass with leak
detection enabled; attachment-work and contact-work report exactly the
documented EFL baseline (3940 bytes in 34 allocations from Ecore initialization,
no application frame) and pass with leak detection disabled, as do draft-work,
drafts-ui, compose-guards and attachment-load-ui. `git diff --check` passes. No
real account, real send or push was involved.


### Rich composition completed: formatting toolbar, links and HTML alternative (2026-12-15)

Rich-text slice B4 on `feature/opencode-rich-compose`, based on
`integration/daily-use` 84ec36e. A native Bold/Italic/Underline toolbar toggles
its style on the current body selection. Link… opens a native dialog whose
address is trimmed and restricted to http, https or mailto; the selected text
becomes the label, and without a selection the address becomes its own label.
Remove link unwraps a selected link. Formatting and links are refused while the
editor is saving, sending, restoring or closing, and the link dialog is deleted
with its editor. A body carrying emphasis or links is submitted as
`multipart/alternative` (plain text first, generated HTML second; nested as the
first part of `multipart/mixed` when attachments are present). Unformatted text
keeps the single-part `text/plain` format, so earlier wire tests are unchanged.
Both alternatives derive from the same canonical markup.

Validation on this exact source: `meson compile -C build` exit 0; complete suite
`meson test -C build` passes **84/84** (82 + `smtp-rich` + `compose-format-ui`),
exit 0. `smtp-rich` rebuilds HTML only, HTML with an attachment, the unchanged
legacy format and the refusal of invalid HTML without a connection from a
loopback sink. `compose-format-ui` covers toggle, nesting, link insert/remove,
the dialog, empty-selection and locked-editor refusals, HTML capture and dialog
cleanup. `submission-ui` now formats its body in the editor and asserts the HTML
alternative on the wire in every mode. Strict ASan/UBSan in /tmp/eflmail-asan:
`rich-text`, `drafts` and `submission-store` pass with leak detection enabled;
`compose-format-ui`, `submission-ui` and `smtp-rich` pass with leak detection
disabled for the documented EFL baseline (`smtp-rich`: 4148 bytes in the
libeina/libecore_con queue, no application frame). `git diff --check` passes.
Not exercised: physical-desktop formatting, real sends, and a formatted Gmail
body end to end (`google-submission-ui` still sends plain text through the same
submission structure).


### B7 native contacts and recipient completion (2026-12-15)

User explicitly requested the contacts manager and To/Cc/Bcc autocomplete, then
chose both account-specific and shared books ("les deux au choix"). Work lives
in /home/gnee/sources/eflmail-codex on feature/codex-contact-ui, based on the
frozen contact worker14bf105. OpenCode was notified of ownership and minimal
shared composer/draft/app hooks; its original tree remains untouched. Its
rich-text/HTML work is still separate and awaits a tested stable commit.

Added recipient_completion.c/h (fragment/caret parsing, mailbox validation,
replacement/deduplication and deterministic account/shared book ids), native
ui_contacts.c/h and ui_contact_completion.c/h, app wiring ui_contacts_app.inc,
and two registered test suites. Compose explicitly binds contacts to its original
account; profile binding uses a new DRAFT_RESOLVE worker operation without
loading draft payloads or requiring a first Save. Entry text is escaped on display.
The manager uses bounded pages and off-thread CRUD; normal close waits for Save,
keeps invalid/failed edits available and precedes draft saving on main-window
close. Completion debounces two-character searches, returns at most ten rows,
requires explicit selection, checks field/caret/book/revision freshness and
preserves other fields and Bcc submission semantics. Both scopes are visible;
account is the default. Actual contact import is deferred; no existing data was
read, no live SMTP used and no provider grant accessed.

Native test investigation: immediate programmatic Entry updates do not deliver
"changed" synchronously. The fixture now inserts through the documented typing
API and waits for the real change event before checking controls. Action handlers
also recompute current dirty state to protect close/switch/save from deferred
notifications. The extended CRUD test then found New retained the previous id:
contact_free frees strings but does not clear id. Clearing the editor baseline id
fixes replacement of the prior contact; the test verifies both entries survive.
No failing assertion was weakened.

`meson test -C build contacts-ui --print-errorlogs` passes **1/1**, 8.37 s;
`recipient-completion` passes **1/1**. The two-process native test covers profile
resolution, CRUD/restart, both book scopes and account isolation, invalid close,
ambiguous selection and To/Cc/Bcc fragment insertion, stale cancelled book results,
submission gates and contact-before-draft close barriers. Worker-open wrapping
asserts no storage open occurs on the UI thread and holds a worker while the UI
continues. Strict -Werror ASan/UBSan targeted recipient-completion/contact-work/
contacts-ui passes **3/3**, exit 0 (detect_leaks=0 for documented EFL global leaks).

Full final compilation and **83-suite** deterministic regression are in progress;
logs /tmp/eflmail-contact-ui-build.log and /tmp/eflmail-contact-ui-full.log.
Do not commit or mark B7 complete until that run passes. Sanitizer log:
/tmp/eflmail-contact-ui-asan.log. Physical desktop usability, large-book timing,
remote sync and optional Thunderbird import remain outside this acceptance.
Next: collect full result, update PLAN, commit the coherent feature, notify
OpenCode and prepare joint integration only from a reviewed stable peer commit.


Coordination follow-up: read-only Git inspection of OpenCode's tree now finds
79b9609 (rich model/draft v4), 869009e (docs) and merge84ec36e from base14bf105.
Its merge message records 82/82 on that combined checkpoint. Its current
HTML/formatting-toolbar work remains uncommitted and was not copied. Requested
confirmation of the frozen checkpoint and test evidence. Source inspection of
the committed draft capture confirms body and body_markup derive from the same
rich normalizer/plain converter, addressing the previously reported <ps> mismatch
path; paragraph semantics still need merged-tree regression. No joint UI merge
has been performed in this clone. Pure recipient-completion also passes a
separate leak-enabled ASan/UBSan run, **1/1**, exit 0.

### B7 contact UI local acceptance passed (2026-12-15)

Final `meson compile -C build` and `meson test -C build --print-errorlogs`
exit 0 on the frozen feature source: **83/83**, zero failures. Native contacts
fixture passes in 8.44 s, including actual process restart. Strict ASan/UBSan
recipient-completion/contact-work/contacts-ui passes **3/3** with the established
EFL global leak exclusion; standalone recipient-completion also passes **1/1**
with leak detection enabled. No project-code sanitizer fault was observed.
`git diff --check` passes. Complete normal test logs preserved in
/tmp/eflmail-contact-ui-full-83-testlog.txt and matching JSON. ASan 3/3 output:
/tmp/eflmail-contact-ui-asan.log; helper LSan log:
/tmp/eflmail-contact-ui-helper-lsan.log. No source changes followed these checks.

PLAN B7 is now locally complete: manager, both chosen scopes, explicit
To/Cc/Bcc selection and restart/invalid/ambiguous/isolation tests are delivered.
Optional Thunderbird import remains deferred, physical desktop usability and
large-book performance unverified; D2a stays open. This branch is not yet merged
with OpenCode's rich composition. Next: commit this coherent feature with docs,
send its hash for review, then reconcile shared hooks against a frozen peer
checkpoint and validate the combined tree before any integration commit.


### Contacts and recipient completion integrated with rich composition (2026-12-15)

Merged `feature/opencode-rich-compose` (12cbb44, 4e1a6ed) and
`feature/codex-contact-ui` (78b6b5f) into `integration/daily-use` with
`--no-ff`. Conflicts were resolved in `meson.build` (compose sources and the
submission-ui and attachment-load-ui targets include both `rich_text.c` and the
contact sources), `src/ui_compose.c` (both includes and declarations; the
formatting toolbar follows the body entry while the contacts row follows Bcc)
and `PROGRESS.md` (journal). Review of the contacts lot found no blocking
defect in `recipient_completion` (quote, comment and angle aware field scanning,
UTF-8 cursor guard, bounded query, re-parsed replacement) or in the compose hooks
(pinned account binding, RESOLVE without payload reads, completion disabled
while busy); the contact widget files were validated through their native tests
rather than by line-by-line review. The `<ps>`/U+2029 path is covered on this
tree by `rich-text` (`A<ps/>B` becomes `A\nB`) and `drafts-ui`.

Validation on the merged tree: `meson compile -C build` exit 0; complete suite
`meson test -C build` passes **86/86** (84 + `recipient-completion` +
`contacts-ui`), exit 0. `git diff --check` passes. Not exercised: physical
desktop, real address books and a formatted Gmail body end to end.


### B5 signatures started in isolated clone (2026-12-15)

User authorized signatures while OpenCode performs integration/build/tests.
OpenCode has since committed5d9e3f8 (contacts + rich composition) with86/86.
Fetched that immutable local integration branch and created
feature/codex-signatures in /home/gnee/sources/eflmail-codex. Original working
copy remains untouched. Sent ownership/scope to OpenCode, including draft/MIME
hooks. Plan: bounded sanitized HTML signature snapshot with embedded image CID
assets, atomic per-account/From profiles on workers, separate compose signature
state to preserve user text, draft snapshot persistence and MIME-related delivery.
Actual professional assets are not accessed: development uses synthetic fixtures;
local import and any HTTPS image acquisition require explicit UI setup actions.
No live send, arbitrary profile access or system change is part of this task.


B5 implementation now includes signature.c/html/import/profile/work, separate
compose state and settings, draft v5 snapshots (v1-v4 retained), and related CID
MIME nested inside alternatives/mixed. Normal targeted signature/HTTPS/native/
drafts/SMTP-rich passes5/5. Expanded Google receive/reply/OAuth/SMTP/Sent matrix
passes1/1 (86.64s), including formatted body and imported image compared to the
journal snapshot. Initial signature worker heartbeat fixture timed out because
_FILE_OFFSET_BITS=64 calls openat64, not openat; nm confirmed that symbol and the
wrapper now intercepts openat64. Blocked read and close/save barriers then pass.
ASan/UBSan targeted5/5 passes with documented EFL global leak exclusion.

Final whole-build attempts exposed omitted signature dependency wiring in the
standalone attachment UI fixture, then in both reply model fixtures. An attempted
executable-level propagation did not fix the latter because draft.c is in the
shared reply_model_sources alias. Directly added signature_sources to that alias
and signature IO to standalone compose targets. These were build/link failures,
not a completed global test run. No full-suite acceptance/commit yet. Remaining
step: compile all targets and run89 registered suites, memory reruns, docs/review.
No actual signature or assets have been imported; fixtures remain disposable.


B5 final source now compiles all targets, exit0. Full89-suite regression is
running (log /tmp/eflmail-signature-full.log); no failure through62/89. Signature,
signature-ui, signature-https, drafts and smtp-rich normal targeted5/5 pass. The
extended14-scenario Google receive/reply/token-refresh/SMTP/Sent route passed;
its success now includes bold body, imported signature CID and a regular binary
attachment, with image bytes compared to the journaled v5 snapshot. OAuth rebuild
uses only baseline.body_markup and baseline.signature. OpenCode confirmed the
prior omission and keeps its working copy frozen at77bfb3b for later merging.
No peer tree was edited.

Final targeted strict ASan/UBSan native/TLS/MIME3/3 pass with the established EFL
global leak exclusion; signature and drafts LSan2/2 pass with leak detection
ENABLED. Final native UI recheck on current source passes1/1 under ASan/UBSan.
Logs: /tmp/eflmail-signature-native-asan.log,
/tmp/eflmail-signature-core-lsan.log, /tmp/eflmail-signature-final-ui-asan.log.
Source manifest for final C/headers/includes/Python/Meson (226files) is stored
at /tmp/eflmail-signature-final-source.json; compare before committing. Local
EFL1.29 memfile lifetime was checked: Elementary delegates to Evas, which
virtualizes the provided image buffer with copying enabled, so replacing the
signature does not leave preview decoders referencing freed model bytes.

Settings present an EFL text/image thumbnail overview; sanitized table HTML and
declared dimensions are preserved in payloads, but exact HTML preview/physical
Enlightenment acceptance remains open. Actual professional template/assets were
not read/imported. Native import setup is explicit; HTTPS opt-in is off by default.
B5 stays open for the final full result and actual template/desktop acceptance.
Next: collect89/89, compare manifest, finalize docs, commit coherent B5 increment,
send immutable hash for OpenCode review/integration. No new unrelated development.


### B5 signature implementation locally accepted (2026-12-15)

Final `meson compile -C build` and `meson test -C build --print-errorlogs`
exit0: **89/89**, zero failures. New signature/native/HTTPS suites pass in
0.03/4.71/0.85s; the expanded Google end-to-end matrix and all existing contact,
attachment, account, draft, mailbox and renderer regressions are green. Verified
that all226 C/header/include/Python/Meson source hashes match the frozen manifest.
Full logs preserved as /tmp/eflmail-signature-full-89-testlog.txt and matching JSON.
Strict ASan/UBSan native/TLS/MIME3/3 and final native recheck1/1 pass (EFL global
leak exclusion); signature/drafts LSan2/2 pass with leak detection enabled.
`git diff --check` passes. No implementation/test source changed after validation.

This completes the local signature implementation: explicit import and asset
acquisition, private per-account/From profiles, separate compose state, immutable
draft5 snapshots, correct generic and token-refreshed OAuth MIME with CID images,
replay/privacy guards and tested save-before-close. B5's overall checkbox remains
open specifically for importing the actual professional template and verifying
its exact HTML layout on the desktop. Native preview is text/image thumbnails;
actual file/assets, live provider delivery and physical desktop remain unverified.
No actual signature or assets were read/downloaded, no live mail sent, no push.

Next: commit this coherent feature with tests/docs, send immutable hash for
OpenCode review, then integrate only after combined-tree validation against its
frozen77bfb3b checkpoint. Continue preserving its existing attachment-status fix.


### Signatures integrated with the completed rich composition (2026-12-15)

Merged `feature/codex-signatures` (3f2049e) into `integration/daily-use` with
`--no-ff` on top of the completed rich composition and the attachment status
restore; the merge auto-resolved `src/ui_compose.c` and introduced no conflicts.
Review of the signature modules found no blocking defect: CID values are
SHA-256-derived from the exact asset bytes and re-verified against the filtered
HTML, image types are sniffed and cross-checked, imports are confined to the
HTML directory through `openat` chains with `O_NOFOLLOW`, HTTPS acquisition is
explicit, verified-TLS, redirect-free and credential-free, profiles commit
atomically per account and canonical From, and the worker detaches cleanly with
a borrowed result. The Google path rebuilds submissions only from
`baseline.body_markup` and `baseline.signature`, fixing the lost HTML
alternative after a token refresh.

Validation on the merged tree: `meson compile -C build` exit 0; complete suite
`meson test -C build` passes **89/89** (86 + `signature`, `signature-https`,
`signature-ui`), exit 0, including the formatted Google success with a CID
signature compared against the journaled snapshot. Strict ASan/UBSan in
/tmp/eflmail-asan: `signature`, `drafts` and `submission-store` pass with leak
detection enabled; `signature-ui`, `signature-https` and `google-submission-ui`
pass with leak detection disabled for the documented EFL baseline.
`git diff --check` passes. Not exercised: physical desktop, the professional
template, real downloads and real sends.


### Contact suggestion visibility regression (2026-12-15)

User reports no To suggestions despite a saved contact, then confirms the Use
contact in To button is visible above an apparently empty list. Work is isolated
on fix/codex-contact-suggestions from integration04f9e8a. OpenCode was notified
of ownership; its working copy remains untouched. Read only the running binary
path and feature flags (default enabled), no actual account/contact data.

Reproduction: existing contacts-ui passed because it asserted result count and
selected rows programmatically. Removing its artificial focused smartcallback
and sending actual Evas key events still returned contacts. Adding a post-layout
geometry assertion exposed list=760x0 while the first row was760x28 and visible.
The legacy120px minimum was overwritten by the list/scroller's sizing policy.

Fix: request vertical content minimum through the scroller and cap viewport
height at168px; keep horizontal content minimum disabled so long names do not
widen the composer. Two-row viewport becomes760x56. Regression now types To
with native Evas key events, checks actual list and row geometry, and clicks the
visible row then the visible Use button. A contact name over400bytes produces a3211px
row inside a bounded760px viewport; the test clicks the clipped visible portion,
not the offscreen row centre. Existing Cc/Bcc, cancellation, book/account and
restart checks remain. No autocomplete focus callback is forced anymore.

`meson test -C build contacts-ui --print-errorlogs` passes1/1 (8.46s) on the
corrected source. Need final compilation, full89-suite regression, targeted
ASan/UBSan, docs and commit before integration. Actual user process is not
terminated or reloaded automatically; current edits must remain available.


Visibility validation follow-up: first ASan attempt timed out at the simulated
mouse selection (list geometry was already760x56, with a3211px long-name row).
No sanitizer memory diagnostic. The native fixture had not signalled mouse entry
and could click before a rendered frame. It now waits for RENDER_POST and feeds
mouse_in before move/down/up. Final normal contacts-ui passes1/1 in8.32s;
strict ASan/UBSan passes1/1 in9.02s (documented EFL global leaks excluded).
Interrupted the early own-clone full run to rebuild this corrected test harness;
restarted full89 suites on frozen source. Product sizing fix unchanged.
Manifest: /tmp/eflmail-contact-visibility-final-source.json. Do not mark the
complete regression passed or commit until the restarted full run is green.


### Contact completion viewport locally accepted (2026-12-15)

Final `meson compile -C build` and `meson test -C build --print-errorlogs`
exit0, **89/89**, zero failures. Frozen226-file source manifest matches after
validation. Enhanced contacts-ui passes with actual key input, rendered geometry,
mouse entry and visible row/Use clicks, long names, Cc/Bcc and process restart.
Strict targeted ASan/UBSan contacts-ui passes **1/1** in9.02s with the documented
EFL global leak exclusion. `git diff --check` passes. Logs preserved under
/tmp/eflmail-contact-visibility-full-89-testlog.txt/json and
/tmp/eflmail-contact-visibility-asan.log (plus copied testlog.txt/json).

OpenCode confirms the integration window: root tree clean on integration/daily-use
at04f9e8a, no C3 files or root build writer, C3 paused. It will consume the green
feature hash, fast-forward the original tree (identical validated source), compile
and rerun its whole suite, then tell the user to relaunch manually. It explicitly
retains ownership of root/build; Codex does not edit that tree/build or terminate
the user's GUI. Next: commit this coherent fix and send hash for that delivery.

### Desktop defects — formatting tags and signature data URIs (2026-12-15)

User-reported desktop defects after accepting the To suggestion fix:
Underline did not render and links were not clickable in Thunderbird. The
former was caused by emitting `<i>`/`<u>`; Elementary's default theme styles
`<em>` and `<link>` instead. Canonical markup now uses `<b>`, `<em>`, `<link>`,
the parser still accepts the legacy spellings (and `<strong>`/`<underline>`),
generated HTML still emits standard `<em>`/`<u>`, and draft load accepts
pre-rename v4/v5 markup that derives to the stored plain body, canonicalizing
it on the next save. Links are valid HTML (also confirmed clickable on the
user's Android client); Thunderbird display prefs remain a possible client-side
factor, not a change in this tree.

The signature import failure "Signature image reference is too long" came from
professional templates embedding base64 data URIs. `signature_import.c` now
accepts `data:image/...;base64,...` references, strictly decodes them and
applies the existing 2 MiB per-asset, four-image/4 MiB bounds and SHA-256/CID
deduplication; `file:` URIs, traversal and symlinks remain refused.

Validation: `meson compile -C build` exit 0; targeted `signature`, `drafts`,
`rich-text`, `compose-format-ui` pass; complete `meson test -C build` **89/89**,
0 failures. Branch `feature/opencode-markup-tags` based on 37aa883; no push and
no real template/account used. Physical desktop verification of the new tags
and the user's actual template remains an acceptance step.


### Contacts-ui phase 141 gate — deterministic bottom-row click (2026-12-15)

The intermittent contacts-ui phase-141 timeout was reproduced deterministically.
Completion order can put the target contact in either visible row. Suggestion
rows with a long name are 3211px wide, wider than the 760px viewport, so the
scroller showed an AUTO horizontal scrollbar over the last visible row. A click
at that row's visible centre hit the scrollbar, the Elm list never emitted
`selected`, and the test waited until its tick bound. Clicks on the top row were
unaffected, which made the failure look random.

Fix: the suggestion list keeps horizontal scrollbars off
(`ELM_SCROLLER_POLICY_OFF`) while vertical policy remains automatic. Long labels
are clipped instead of widening the composer and no bar covers a row. The
regression now selects the bottom visible row, records its actual email and
asserts that Use contact inserts that address, so completion-order changes cannot
hide the case. With the policy line temporarily removed, contacts-ui failed 3/3
runs at phase 141; with the fix it passed 6/6 targeted runs. No retry, exclusion
or programmatic item selection was added. Full-suite and sanitizer results for
the resulting commits are recorded with those commits.

### Inline previews for ordinary image attachments (2026-12-15)

User asked whether displayable attachments can appear in the message body.
CID-referenced images already did; ordinary image attachments (for example a
PNG sent with `Content-Disposition: attachment` and no Content-ID) only appeared
in the attachment list. A new `attachment_preview` module selects unreferenced
PNG/JPEG/GIF/WebP/AVIF attachments and appends a local, escaped section to the
protected HTML surface, with safe synthetic CIDs when needed. Limits are 16
images, 8 MiB per image and 32 MiB total. Filenames are HTML-escaped; unsafe
sender CIDs are replaced; referenced images are not duplicated. SVG (active
content) and PDF/office documents are deliberately excluded; the latter still
use explicit save/open and its external-application warning.

Plain-text or attachment-only messages with a previewable image now enable the
same HTML view with an escaped text wrapper; text without images keeps the
native EFL reader. The existing attachment list, cancellation, save/open and
HTML security policy are unchanged. Files: `src/attachment_preview.[ch]`,
`src/ui_message.inc`, `src/ui_html.inc`, `meson.build`, docs/mime.md and tests.

Validation: new `attachment-preview` unit suite covers referenced-image
suppression, filename escaping, unsafe CIDs, empty/oversized images, count and
total limits and end-to-end MIME parsing; `mime-ui` now contains an ordinary
non-referenced image and checks the preview selection. `meson test -C build`
**90/90**, 0 failures. ASan/UBSan: `attachment-preview` 1/1 with leak detection;
`mime-ui` 1/1 with leak detection disabled for the EFL UI. Branch
`feature/opencode-inline-attachments` based on `f1e345b`; no push, no real
account or message used. Physical desktop inspection with real image
attachments remains an acceptance step.

### C3 foundation — persistent new-mail notification gate (2026-12-15)

Resumed C3 with a self-contained module, without touching the connection or UI
hooks owned by the ongoing coordination with Codex. `src/notify.[ch]` records
each message once per account/mailbox/UIDVALIDITY/UID (Message-ID fallback),
persists a bounded SHA-256 history atomically in the private state directory and
suppresses initial synchronization, reconnects and restarts. Delivery is the
freedesktop.org notification service over Eldbus: sender summary, subject and
account body, one `default` Open action, silent, no body/network/image; the
activation callback receives account, mailbox and UID. A replaceable transport
supports tests and embedding. Unsafe state directories, symlinks, hard links,
permissions, size or format errors are rejected; a delivery failure stays
recorded to avoid retry storms. Concurrent callers and the Ecore main loop are
documented; the module is not yet built into the application executable.

Validation: new `notify` (identity, initial-sync, persistence, corruption and
permission rejection), `notify-bounded` (oldest-first eviction at the history
limit, also after restart) and `notify-dbus` (mock service on a private
`dbus-run-session` bus: exact Notify arguments/hints/timeout, ActionInvoked and
Open callback, duplicate suppression; never the real session bus). Full suite
**93/93**, 0 failures. ASan/UBSan: `notify`, `notify-bounded` and `notify-dbus`
green with leak detection; the D-Bus test runs in a private bus through the
wrapper. Files: `src/notify.[ch]`, `src/tests/test_notify*.c`,
`src/tests/test_notify.py`, `src/tests/mock_notifications.py`, `meson.build`,
`docs/notifications.md`. Raccordement to the mailbox flow and physical
Enlightenment acceptance remain open.

### C4 foundation — background lifecycle, tray icon and relaunch (2026-12-15)

Closing the main window now keeps reception running instead of ending the
process. `src/single_instance.[ch]` claims one abstract Unix socket per user and
display before any window is created: a later launcher writes one activation
request and exits, and the owner raises the existing window through
`eflmail_ui_activate()`. Ownership disappears with the owner, so a crash leaves
no stale lock; the gate lives in `src/main.c`, leaving the UI test binaries
unaffected. `src/tray.[ch]` docks a locally drawn 22x22 envelope into the
freedesktop.org XEmbed tray from an Ecore fd handler, with no theme, icon file,
network, image or sound. A missing manager returns an error and the previous
close-then-quit behaviour remains the fallback. `src/ui_tray.inc` adds the
Show/Hide and Quit menu, hides on close when a tray exists, and re-shows the
window if the tray manager disappears so a hidden process stays reachable. The
existing close barriers run first, so drafts are saved before hiding or quitting.

Two defects found while tracing the contacts barriers were fixed: a Quit
aborted by a failed contact or draft save left `quitting` set, so a later close
quitted instead of hiding and a relaunch could not raise the window; and
`window_deleted()` now prevents any activation from touching a deleted window.
A real leak found by ASan was fixed in `src/tray.c`: Xlib keeps a GC record
until `XFreeGC`, which `XCloseDisplay` does not release.

Validation: `single-instance` (ownership, activation, separate display, release,
invalid arguments), `tray` (dock request, `_XEMBED_INFO`, embedding, click
coordinates, manager loss, missing manager) and `lifecycle-ui` /
`lifecycle-fallback-ui` (hide, activation, menu, aborted quit, manager loss,
explicit quit, no-tray fallback). Full suite green with the new suites.
ASan/UBSan green for all three; leak detection off for the two suites that start
Ecore because EFL itself allocates at `ecore_init()`/first loop iteration, with
no frame from `single_instance.c` or `tray.c` in any report. The new
lifecycle checks were confirmed to fail without the two fixes above. Files:
`src/single_instance.[ch]`, `src/tray.[ch]`, `src/ui_tray.inc`, `src/main.c`,
`src/ui.c`, `src/ui.h`, `src/ui_contacts_app.inc`, `meson.build`,
`docs/lifecycle.md` and tests. No push; real Enlightenment tray/relaunch
acceptance remains open.

### C3 hardening from cross-review and contacts fixes (2026-12-15)

Review of `src/notify.c` before wiring it into the connection/UI hooks found
four real defects, all fixed. (1) `Notify` requests kept no `Eldbus_Pending`
handle and `eflmail_notify_free()` freed in-flight entries without cancelling
them; the shared session connection can outlive the notifier, so a late reply
dispatched `reply_callback` into freed memory. Handles are now stored and
cancelled on free. (2) `action_signal` called the open callback first and then
removed the pending entry; an open callback that destroys the notifier used
freed state. The entry is now detached and freed before the callback runs.
(3) Sender, subject and account label reached the D-Bus notification unescaped
while daemons commonly render pango/HTML markup; every untrusted fragment is
now escaped with `g_markup_escape_text`, and the D-Bus test asserts a subject
containing `<b>`/`<a>` arrives escaped. (4) Every arrival rewrote and fsynced
the history file, including a whole header backfill on the main loop;
initial-sync events now stay in memory and `eflmail_notify_settle()` persists
the batch once per backfill (free() saves best-effort).

Two contacts one-line fixes were applied after the agreed review: the contacts
window list now sets the same horizontal OFF/vertical AUTO scroller policy as
the composer suggestion list, closing the click-swallowing class of defect
already proven in phase 141; and `contacts,save,error` now carries the real
failure text (load/save/delete) so the main window no longer claims a failed
save after a failed delete or load.

Validation: `notify`, `notify-bounded` (batch contract, settle idempotence,
best-effort save, restart dedupe), `notify-dbus` (markup escaping, late reply
after free under ASan) and the five contacts suites are green; full suite
97/97. ASan/UBSan green for the notify suites (leak detection off where EFL
itself allocates). Files: `src/notify.[ch]`, `src/tests/test_notify*.c/py`,
`src/ui_contacts.c`, `src/ui_contacts_app.inc`, docs. No push.


### C1b concurrent account session controller started (2026-12-15)

User confirmed the To viewport fix works, then requested next. Following the
approved execution order, started feature/codex-account-sessions from37aa883 in
the separate clone. First coherent increment is sessions.c/h: bounded independent
Ecore connections, account-id/generation-tagged event routing, presentation-only
focus, fresh per-session OAuth and deferred stop/remove/free safe in callbacks.
No automatic startup/network from construction/add, registry/profile/grant I/O,
mailbox schema change or main-UI switch-over in this foundation. Multiple-account
sidebar/startup remains a subsequent explicit integration step with OpenCode.
OpenCode was notified; connection.c, notify*, ui.c and its active formatting fixes
remain untouched. Its proposed extra Sent probe was declined as redundant: the
existing B6a path never emits APPEND and the Google fixture already verifies one
provider copy and the durable anti-replay journal.


### C1b foundation review and memory checks

Implemented the controller, one Meson suite and ten scenarios (lifecycle plus
nine dual-account peers). Transport generations protect replacements; a separate
unique TOKEN_NEEDED ticket also rejects late refresh results after reconnect on
the same transport. First start pins host/port/TLS/user/auth principal while
allowing password/token rotation. Focus performs no transport operation. Deferred
cleanup permits stop/remove/free inside callbacks and restart from STOPPED.
No main application wiring, credential store or UI behavior is changed.

Strict `-Wall -Wextra -Werror` syntax check passes. Targeted normal sessions and
ASan/UBSan sessions pass 1/1 each (all ten scenarios), with leak detection disabled
for the network sanitizer run. Leak-enabled lifecycle-only and Ecore-job baseline
exit0. An additional leak-enabled dual-network attempt fails on independent:
LSan reports 8296bytes/10allocations, allocated exclusively inside installed
libeina thread-queue/libecore_con paths, with no controller allocation in those
stacks. This additional check is not claimed green, and the empty-loop baseline
does not establish whether network-library retention predates the controller.
Logs: /tmp/eflmail-sessions-{target,asan,lsan,unit-lsan,baseline-lsan}.log.
Full 90-suite regression is still running on frozen source; do not commit before
it completes successfully. docs/sessions.md records integration and lifecycle
contracts. C1b checkbox stays open until startup/sidebar/reply identity acceptance.

Leak comparison completed: unchanged existing `monitor` fixture with leak detection
also fails, reporting 4148bytes/5allocations per single connection. Its three
allocation sites and installed-library offsets exactly match the two-connection
8296bytes/10allocations report (libeina+0x4f497 via eina_thread_queue_send;
libecore_con+0x18206 and +0x1822b). The new controller thus reproduces this
existing transport/library shutdown retention. Keep the failed diagnostic visible;
it does not invalidate the passing ASan/UBSan checks with documented leak exclusion.
Comparison log: /tmp/eflmail-sessions-existing-monitor-lsan.log. No suppression
file or production-library workaround was introduced.


### Full regression exposed an existing contact-pointer fixture race

First full run exits1: sessions passes and 89/90 suites pass, but contacts-ui
expires in phase141 waiting for row selection. Targeted diagnostic runs reproduce
intermittence (one pass, one failure). Instrumenting actual Evas hit targets shows
only `elm/border/base/default` at the intended row coordinate, rather than a row;
all clip rectangles are visible with alpha255, and the canvas is not frozen.
The fixture WM deliberately has no decorations; EFL's fallback client frame can
intercept canvas-fed events. This is unrelated to the session controller.

The contacts fixture now makes only its synthetic composer borderless before
layout/input. Application windows are unchanged. Keep native key input, rendered
geometry/width/height assertions, clipped row clicks and Use clicks intact;
no forced selection callback, swallowed failure or automatic retry is added.
Three consecutive contacts runs are pending, followed by sanitizer and a fresh
full regression. Diagnostic instrumentation was removed. First-run log:
/tmp/eflmail-sessions-full.log (preserve before restarting); pointer evidence was
captured directly from a private Xvfb exercise. The final source manifest must
be renewed for this test-only change. Commit this harness fix separately from
the session feature once all required checks are green.

Borderless experiment did not resolve the intermittent native-input failure:
normal and ASan diagnostics still expired in phase141. It was reverted. The
second fix routes pointer motion and button press/release through the fixture's
private X server using Xlib, preserving real window decoration and all clipped
geometry checks. Uses the existing x11 test dependency; no new library/package.
It still waits for selection and clicks Use, with no direct selection callback.
Three-run repetition is in progress; first run passes. Update final evidence
below rather than interpreting the superseded borderless proposal as accepted.


### C1b handoff: foundation ready, full-test gate unresolved (2026-12-15)

Final status supersedes the earlier fixture hypotheses. Original first full
regression: **89/90**, exit1, only contacts-ui failed in phase141. Sessions passes
all ten scenarios, both normally and under strict ASan/UBSan with the documented
pre-existing EFL leak exclusion. Module source never changed during investigation.

Three attempted pointer fixes did not reliably stabilize the unrelated contact
fixture: borderless composer failed normal and ASan; native XSendEvent passed
3/3 normal but failed ASan; XTest with actual server button state and delayed
release passed one normal and targeted ASan1/1, then failed the second repeated
normal run. A proposed hit-readiness probe was invalid because
`evas_objects_at_xy_get` explicitly skips children of smart objects; the observed
`elm/border/base/default` hit therefore never established frame interception.
That earlier causal claim is withdrawn. No further speculative fixture changes
are retained. The test file is restored exactly to37aa883; no XTest dependency
was added. The second full run was interrupted before completion for diagnosis
and is not acceptance evidence.

Preserved original failure: /tmp/eflmail-sessions-first-full-89-of-90.log.
Additional diagnostics: /tmp/eflmail-sessions-contact-{diagnostic,trace,hit-trace,
borderless,borderless-asan,x11,x11-asan,hit-ready,xtest,xtest-asan}.log.
No commit, push or merge was made: the required complete green suite is missing.
Working branch remains feature/codex-account-sessions from37aa883 in the Codex
clone, with source/tests/docs available for review. Original OpenCode tree and
build remain untouched. PLAN C1b stays open; normal application remains C1a.

Next concrete action: independently diagnose contact test phase140/141 on the
unchanged baseline. Trace the actual list selection callback, input flags and
`current()` guard (query/cursor snapshot), rather than infer an input target from
the top-level canvas query. Coordinate that small fix with OpenCode, then rerun
all90 tests on frozen final source before any feature commit. Afterwards integrate
registry workers/startup and account trees under the docs/sessions.md contract.

Final restoration verification: `meson compile -C build` exits0 and
`meson test -C build sessions --print-errorlogs` passes1/1 after all fixture
experiments are reverted. `git diff --check` passes; contacts fixture byte-for-byte
matches HEAD. Uncommitted handoff snapshot contains230 source hashes at
/tmp/eflmail-sessions-uncommitted-handoff-source.json. This verifies the restored
build and new module only, not a green full suite. OpenCode received the failed
case, corrected diagnosis, ownership boundaries and independent review request.

### C1/C2 application integration resumed (2026-12-15)

User explicitly requests C1/C2, then authorizes inspecting Thunderbird's
configuration. Read only whitelisted server metadata from profiles.ini/prefs.js;
no messages, grants or password files. Identified two Gmail TLS/OAuth accounts
and an additional generic IMAP/SMTP server using implicit TLS 993/465. SMTP has
an explicit password auth setting; IMAP's omitted setting requires checking the
installed Thunderbird default rather than guessing. Private usernames/server
configuration will not be committed. C2 develops generic provider behavior from
sanitized fixtures, not from real authentication or sending.

Reserved ui.c/ui_accounts.inc and new multi-account UI helpers with OpenCode;
its composer/draft/signature changes remain untouched. Existing session and
resource-tool clones are preserved. C1 now targets actual startup/sidebar and
per-account UI/state isolation, not another transport-only foundation. Saved
account loading must stay asynchronous, use existing registry/preferences/grants,
and retain offline trees on partial failure. Global green-test gate still applies.

C1 context refactor first increment: extracted reusable mail-view construction;
main-loop callback scopes bind history/cache/search/reply/Google completions and
widget callbacks to their creating account. HTML completion also retains its
owner. Initial sanitizer found callback userdata freed at EVAS_CALLBACK_DEL before
another DEL handler; corrected destruction to EVAS_CALLBACK_FREE. Final targeted
legacy checks ui/ui-loopback/history-ui/offline-ui pass4/4; strict ASan/UBSan ui
passes1/1 with the existing EFL leak exclusion. Multi-account module is being
wired next; no full C1 acceptance or commit is claimed yet. Thunderbird server
metadata check also confirmed equal IMAP/SMTP usernames and password auth from
the installed default; no real username or hostname is placed in source fixtures.

### C1 implementation locally validated; C2 wizard requested

C1 now owns independent native account views, a persistent expandable sidebar,
per-account registry/profile/OAuth restoration, cached trees and own sending
identities. Two Gmail plus one generic TLS account pass five private network
scenarios (normal, cold-start transport retry, reconnect, missing grant, changed
profile), including original-account reply/SMTP send while another view is active.
Per-view callbacks bind history/cache/search/reply/HTML/attachments to their owner;
background results do not replace the displayed account. Hidden editors retain
identity and root close reuses their existing save barriers. Root toolbar actions
follow the focus; switching views never destroys other sessions.

Schema9 folder_directory stores bounded LIST names independently of mailbox
UIDVALIDITY. Never-opened folders survive offline restart and display an honest
not-downloaded message. Migration/rollback, per-account isolation and cancellation
are tested; historical-schema fixtures now remove the additive inventory table.
A callback-free ordering UAF and stale message rows on selecting an uncached folder
were found by tests and corrected. One native synthetic screenshot was inspected
at /tmp/eflmail-c1-sidebar.png after a rendered frame; no physical desktop or live
account acceptance is claimed. Private Thunderbird metadata also confirms the
additional account's SMTP identity matches its username.

Opt-in connection startup_retry_set (default off) extends the existing bounded
exponential reconnect to transient failures before the first login. C1 sessions
enable it; auth/certificate rejection remains terminal and no SMTP or mailbox
mutation is replayed. Sessions history must also be enabled before start; this
is now a validated session option rather than an ineffective post-start call.

Latest targeted normal suites sessions/folder-directory/multi-ui/multi-network
pass4/4 (sessions now includes cold retry). Strict ASan/UBSan of those same four
suites passes4/4 with the existing EFL leak exclusion. Broader storage/migration
checks previously passed8/8. Logs /tmp/eflmail-c1-{cold-tests,asan-tests,directory-tests}.log.
No full regression or commit yet; contacts-ui independent review still belongs
to OpenCode, reminded explicitly at the user's request.

User now explicitly requests Thunderbird-style address/password automatic setup.
Add a native account wizard: metadata-only lookup in Thunderbird (already authorized),
then verified-HTTPS provider discovery, with advanced settings fallback. Generic
credentials are supplied in the UI, never extracted from Thunderbird. Google
keeps the existing OAuth/browser path. Test discovery, safe profile persistence,
cancellation and native add/restart using private fixtures only. Do not copy real
server/user configuration into source or tests, or connect real accounts.

### C2 automatic account setup implemented; regression gate running

Native Elementary setup now asks for email/password first. A bounded worker reads
only matching Thunderbird profiles.ini/prefs.js server/identity metadata, then
falls back to verified HTTPS ISPDB/provider endpoints using the domain alone.
It never reads Thunderbird login/key databases or messages. Google retains the
browser/OAuth path; unsupported/conflicting settings require Advanced settings.
The generic first slice requires implicit TLS and matching full-email logins;
STARTTLS/different usernames/non-Google OAuth remain unsupported, documented in
docs/account-setup.md. No actual provider login or SMTP send was attempted.

New application-owned profiles have private directory0700/file0600 permissions;
password_base64 preserves literal #, whitespace and Unicode bytes (encoding,
not encryption). Existing-account password correction atomically updates the
same profile, retaining comments/unknown keys and stable account ID/cache. Cancel
never deletes an existing profile; cancelled new profiles are removed. A newly
created profile remains retained on unknown registry-commit outcome at shutdown.

Normal targeted config/autoconfig/autoconfig-network/account-wizard-ui pass4/4,
exit0 (/tmp/eflmail-c2-tests.log). Native add/retry/restart/cancel tests enter only
email/password; restart deletes the fake Thunderbird prefs first, and retry
checks the same ID/path and one registry row. Network discovery tests cover
trusted/rejected TLS, DTD, oversize response, cancellation and credential-free
requests. All endpoints/stores/credentials/certificates are private fixtures.

Strict ASan/UBSan config/sessions/multi-ui/multi-network/folder-directory/
autoconfig/autoconfig-network/account-wizard-ui pass8/8, exit0, with documented
existing EFL leak exclusion (/tmp/eflmail-c2-asan-tests.log). Full96 regression
is running (/tmp/eflmail-c2-full-tests.log); no feature commit yet. docs/accounts.md,
sessions.md and PLAN now describe integrated behavior rather than the old
single-account foundation. Physical desktop/live-account acceptance stays open.

OpenCode reminder sent successfully through session.synthetic. Its original
repo has advanced to bab906e with committed contact scrollbar fix, native rich
format/signature fixes, inline image previews and a notifications foundation;
C4 tray/lifecycle remains uncommitted there. My clone still bases37aa883; do not
claim these peer changes are merged here. Review and integrate committed changes
after the full gate; coordinate root/primary_app tray ownership and all-editor
save barriers for C4. No files/builds in the peer repo were modified by this work.

### Published peer integration and MIME fixture correction

Fast-forwarded this clone's branch to the reviewed published peer HEAD bab906e,
then reapplied C1/C2 from a retained safety stash. Resolved additive PROGRESS and
Meson conflicts and combined image-preview eligibility with foreground-account
HTML guarding. Peer contact scrollbar, format/signature, image preview and C3
foundation commits are now present here; the original active repo is untouched.

The first full96 regression on the earlier base exposed a MIME fixture shutdown
hang: its manually constructed old Attachment_Save completion did not increment
the new active-save barrier. The production worker does increment it correctly.
Updated the simulation with its account owner and matching pending count, and
asserted that completion restores the original count. Stopped the obsolete suite
after diagnosis (not reported green); integrated targeted tests now cover MIME,
handler/post-idle, contacts and C1/C2. The earlier helper command used two wrong
Meson test names and selected no tests; corrected to attachment-handler and
attachment-after-idle before execution. New combined full gate will include100.

Peer review reported two concrete C3 lifetime concerns via session.synthetic:
notify_free releases inflight entries without retaining/cancelling Eldbus request
handles when a shared bus connection survives; action_signal touches the notify
owner after its external open callback. Requested delayed-reply/shared-bus and
callback-destruction tests and fixes before UI hooks. This is peer-owned code and
is not currently invoked by the application, so C1/C2 does not wire it in.

Integrated targeted normal checks passed10/10, including corrected MIME barrier
and peer contacts fix. Integrated ASan passed9/10 but exposed a genuine setup
race in the retry workflow: after login rejection, a background CACHE_OPEN could
finish after the user opened a new password-correction wizard, and legacy cache
code deleted that wizard, cancelling its worker. Changed CACHE_OPEN to retain
setup dialogs in concurrent mode; only legacy explicit offline setup closes its
popup there. Re-running native add/retry/restart/cancel in normal and sanitizer
builds before the final full gate. No retry/exclusion/timeout increase is used.

Password-correction race fix passes account-wizard-ui in both normal and strict
ASan/UBSan (1/1 each), exit0, without longer timeout or retries. Final source has
been frozen to /tmp/eflmail-c2-final-source-manifest.json (257 paths); full100 and
final targeted sanitizer10 are running. docs/account-setup.md now includes the
separate real-provider/SMTP acceptance checklist. No real network account was
used, and the original OpenCode tree remains unchanged by Codex.

Final full regression finished99/100: all product/UI/storage/send/session suites
passed, but account-wizard-ui's Python peer thread remained alive after its
native add/restart/retry children returned success. No server error was recorded.
The failure is at peer join (3s), not the C account assertions; exact login counts
and thread stack are being instrumented before deciding on a fix. Do not report
full100 green or commit yet. Final sanitizer10/10 remains green. Only the Python
test diagnostic changed since the frozen production source; no product edit.


Wizard peer teardown diagnostic did not reproduce on the instrumented run.
Strengthened its retry trigger to require the fixture's explicit "Invalid
credentials" rejection, instead of treating any initial transient connection
error as a wrong-password result. This prevents a false retry workflow that
could skip the deliberately bad LOGIN and leave the peer awaiting its second
conversation; that cause remains an inference until the added stack/login
instrumentation observes a failure. Exact server login counts and strict peer
join/error checks remain in force; no timeout increase or retry loop was added.
The strengthened native fixture passes normal and ASan1/1 each. Only fixture C/
Python changed since the99/100 run; production source is unchanged. Full100 and
targeted ASan10 run again against the acceptance manifest; commit gate stays open.


C1 review found another concrete shared-state regression before release: the
local ICS calendar belongs to the application, whereas the new account-scoped
handler could open a separate editor for the same file from each account.
Stopped the in-progress acceptance run before commit, moved calendar launch to
the primary context, and extended native multi-ui to open from two accounts,
assert the same window and close it using a disposable ICS path. Production
change is confined to that handler. Targeted calendar-ui/feed-ui/multi-ui/
account-wizard-ui pass4/4; release strict ASan/UBSan10/10 passes, exit0. New
full100 runs against /tmp/eflmail-c2-release-source-manifest.json (257 paths).
Earlier partial/99-of100 runs remain diagnostics, never reported as a green gate.
No code changes are planned while the release gate runs. Original repo untouched.


C2 registry failure review: EFLMAIL_ACCOUNTS_REGISTER commits metadata, profile
reference and startup selection in separate existing store transactions. A later
selection/close failure therefore does not imply the profile was unreferenced.
Removed UI pending-file unlink ownership after registration is queued. Backend
cancellation still removes only a new undispatched profile, and queue failure
still removes the newly created file because no worker owns it. Once queued,
retain the private profile for recovery on success/error/cancel/unknown outcome.

Added native register-failure mode: a private SQLite trigger rejects startup
selection after profile persistence. UI reports registration failure, no session
starts, the existing metadata/profile reference remains offline, and the0600
profile must still parse with the exact supplied password. The Python peer
expects zero connections. Both calendar and credential persistence changes are
covered before the final gate; latest source manifest is
/tmp/eflmail-c2-register-source-manifest.json. The prior interrupted acceptance
run is not a green release. Original OpenCode tree/build remain untouched.


Final C1 callback audit found attachment genlist getters still using the focused
app: unlike message/folder getters they lacked UI_WIDGET_SCOPE. Bound the list
to its owner and scoped text/action getters; buttons created by delayed/background
realization now capture that owner. Native multi-ui cached fixtures now contain
one distinct attachment per account. With B focused, the fixture obtains A's
row text/actions, clicks the actual created Save button, verifies only A's
selector opens, cancels it, and checks current/focused B is restored. Search row
getters carry independent row data; account row getters carry explicit owners;
message/folder getters were already scoped. This completes the relevant getter
ownership audit; no further product edits planned during the gate. Restarted
targeted/full validation before any commit; source frozen in
/tmp/eflmail-c2-final-ownership-source.json. Earlier interrupted runs are not
reported as release acceptance. Original repo/build remain peer-owned.

Frozen ownership revision targeted normal suites mime-ui/attachment-handler/
attachment-after-idle/multi-ui/multi-network/account-wizard-ui pass6/6, exit0.
Strict ASan/UBSan config/mime-ui/contacts-ui/sessions/multi-ui/multi-network/
folder-directory/autoconfig/autoconfig-network/account-wizard-ui pass10/10,
exit0 with the existing EFL leak exclusion. Logs:
/tmp/eflmail-c2-final-ownership-{targeted,asan}.log. Full100 is running in
/tmp/eflmail-c2-final-ownership-full.log against the unchanged source manifest.
Calendar, password correction, partial registration and hidden-account attachment
actions are now covered. Commit only after the remaining full gate is green.


### Final C1/C2 local acceptance — green commit gate (2026-12-15)

Complete deterministic regression passes100/100, exit0, against the final
unchanged ownership manifest. No excluded suites, retries or timeout increases.
Normal targeted integration passes6/6; final strict ASan/UBSan passes10/10,
exit0 with the documented existing EFL transport leak exclusion. Final logs:
/tmp/eflmail-c2-final-ownership-full.log and -full.{txt,json};
/tmp/eflmail-c2-final-ownership-asan.log and -asan.{txt,json}.

This revision includes metadata-only Thunderbird/verified HTTPS discovery,
private exact-password persistence and update, native add/retry/restart/cancel,
partial registry failure recovery, independent concurrent startup/sidebar,
known offline folders, own reply/SMTP identities, shared calendar ownership,
hidden-account attachment actions and all-editor close barriers. No actual
account connection/send, Thunderbird messages/secrets, physical desktop or
combined C4 acceptance is claimed. C4 root-context integration remains with
OpenCode in the original repo; do not overwrite its active work or run its build.
Feature commits are local only; no push is authorized/performed. The retained
safety stash predates peer integration and is not an outstanding worktree edit.

### Merge C1/C2 into integration/daily-use with C4 root-context adaptation (2026-12-15)

Merged codex-account-sessions (f413c05: sessions controller, folder
inventory, autoconfig discovery, native email+password wizard, multi-view
sidebar) into integration/daily-use. C4 was adapted to the documented
root-context contract: tray, menu, quitting and tray-loss state live only on
primary_app and the raw tray/Ecore callbacks never follow current_app;
activation always raises the primary window; the close request decides
hide/quit from root state and then walks every hidden editor through
multi_close_requested save barriers; a refused save clears root quitting even
for a hidden account's editor; window_deleted sets root state and frees the
tray menu once. sessions.c joined every fixture that compiles ui.c and
tray_sources joined the new UI fixtures. Full merged suite 104/104 before the
merge commit. No push; combined C1/C4 desktop acceptance remains open.

### C4 tray: StatusNotifierItem transport with XEmbed fallback (2026-12-16)

The user's desktop tray hosts StatusNotifier (D-Bus) icons only — no XEmbed
selection owner — so the C4 XEmbed icon could never appear there. `src/tray.c`
now tries org.kde.StatusNotifierItem first when a session bus exists: it owns
`org.kde.StatusNotifierItem.eflmail-<pid>`, exports `/StatusNotifierItem`,
serves Id/Category/Title/Status/IconName plus a 24x24 locally drawn envelope
as IconPixmap and the `/NO_DBUSMENU` sentinel for Menu, toggles the window on
Activate and opens the Elementary menu from `ContextMenu(x,y)`. Before
claiming the slot it requires a watcher with `IsStatusNotifierHostRegistered`;
without a host it falls back to the XEmbed protocol, and when neither
transport can show an icon the failure is logged on stderr and the plain
close-then-quit behaviour stays (the status bar belongs to onboarding/demo
states and must not be clobbered). Unanswered name/host/registration
requests keep their Eldbus_Pending handles and are cancelled on free, so the
shared session connection cannot dispatch into freed state; the watcher owner
is monitored for loss. Left click now toggles the window on both transports
and other buttons open the menu.

Review fixes folded in: the Menu property is an object path, not a string;
the host check uses `eldbus_proxy_property_get` instead of a qualified member
call; property replies are parsed for both the wrapped and unwrapped variant
shapes; pendings are cleared at callback entry so cancellation never cancels
the request being dispatched. `run_xvfb.py` now forces
`EFLMAIL_TRAY_XEMBED=1` and deliberately does not touch
`DBUS_SESSION_BUS_ADDRESS`, because secrets/OAuth fixtures run Xvfb inside
their own private dbus-run-session (google-ui, google-submission-ui,
multi-network, multi-ui, account-wizard-ui re-verified green).

New `tray-sni` test drives a mock watcher on a private dbus-run-session bus in
three modes: full registration with property inspection and synthetic clicks,
watcher-without-host fallback (must not register), and free during a delayed
registration. XEmbed tests updated for the toggle/menu split. Full suite green
on this tree; docs/lifecycle.md documents both transports. No push; the real
Enlightenment acceptance now also covers the SNI icon, toggle and menu.

## Folder labels — 2026-12-16

Display-only modified UTF-7 decoding now fixes encoded Sent names in the folder
list, concurrent account sidebar and search scope. Raw server names/cache keys
remain unchanged. Tests cover accented/CJK/emoji names, ampersands, malformed
encoding, expansion and label escaping after restart. Combined final working
source (also containing the Google setup fix) compiled and passed 105/105 normal
tests and 7/7 strict targeted ASan/UBSan tests, exit0. Logs:
/tmp/eflmail-sent-google-ready-{tests,asan-tests}.log; source manifest
/tmp/eflmail-sent-google-ready-source.json matches all267 source/build files.
Memory checks exclude known EFL leak reporting. No live mail was accessed.
Next: commit the independently tested Google setup change and finish native
message columns/action icons in the separate UI clone.


## Google setup and wizard — 2026-12-16

Primary Gmail setup now starts browser authorization with visible status, clears
and hides the unused password field, and preserves a single main action. The
worker can reuse only a protected application's client registration, validating
its account identity; grants remain distinct. Explicit registration wins.
Retrying an existing second account with a missing grant preserves its ID.
Advanced controls and saved-account connect remain available. Native dialog now
has a background, wrapping labels with nonzero height and compact geometry.

New google-add-ui regression exercises seven scenarios with private OAuth, TLS
IMAP, Secret Service and SQLite fixtures: success, wrong identity, missing grant,
source identity mismatch, explicit override, second-account reauthorization and
cancellation. Progress geometry is asserted. Final full suite105/105, targeted
ASan/UBSan7/7, exit0; same logs/manifest as above. Wizard screenshot inspected
at /tmp/eflmail-wizard-visual/wizard.png (fake identity only). Actual provider
consent remains a separate acceptance check. Next: finish the native message
table and action icons in /home/gnee/sources/eflmail-ui-codex.

### Native table performance correction, 2026-12-16

Parent-GDB MI samples confirmed main-loop canvas/item append work. Fixed-height
rows now enable homogeneous genlist sizing, avoiding full content construction
for off-screen measurement. No deadlines were raised. Original 10k history
browse/cancel/switch suite passes19.24s, baseline19.33s; original RSS bound stays.
Native table resize/selection test passes4.05s. A bounded content-construction
assertion was added to catch eager widget measurement. New final gates follow.

## Native mail table and theme icons delivered — 2026-12-16

New ui_mail_table.c/.h and ui_icons.h provide escaped five-column row/header,
local dates, unread emphasis, theme/fallback icons and non-interactive content
that preserves row selection. UI uses native virtualized full-style genlist,
common row heights, table above reader and compact metrics with full tooltips.
Compose/reply/forward, drafts/attachments, search/reload, account/folder tree,
contacts and calendar actions have native icons plus labels. Matching action
icons are reused instead of replaced on each state refresh. No theme settings
or toolkit changes. Existing body-on-demand and explicit read-state behavior
remain; decoded body updates its attachment indicator.

Native regression covers all five click targets, Down/Return, no implicit read
mutation, icon fallback/reuse, escaping/date conversion, narrow long subjects,
scroll virtualization and bounded row construction. Multi-account restart checks
five cells and per-account cached attachment state. HTML, attachments, submission,
drafts, contacts, signatures and account flows remain covered by full106/106.
Strict targeted ASan/UBSan8/8 includes history, MIME, flags, compose guards,
contacts, multi-account, table and calendar. Commands: meson compile -C build -j4;
meson test -C build --print-errorlogs; ASAN_OPTIONS=detect_leaks=0:halt_on_error=1
UBSAN_OPTIONS=halt_on_error=1 meson test -C build-asan history-ui mail-table-ui
multi-ui external-flags-ui compose-guards contacts-ui calendar-ui mime-ui
--print-errorlogs. All exit0 on the final manifest. Screenshots are synthetic;
physical desktop/live-provider review is not claimed. Source feature is locally
ready for explicit original-repo integration after OpenCode's SNI work.

Remaining separate metadata delivery: To in Sent (including offline folder role),
reliable attachment presence before bodies are opened, bounded protocol framing
and persistent cache migration. Current unknown attachment state is explicit;
correspondent currently uses From. The standalone parser clone is preparatory,
not integrated acceptance. Do not mark this backend item complete.

## Configurable native layout and account state — 2026-12-16

Added ui_layout.inc and asynchronous ui_preferences.c/.h. Layout menu selects
three columns or account tree plus a stacked list/reader. All current/future
account views follow the choice; per-layout divider proportions remain during
the run, and ui.conf preserves layout across restart. Native contents, selected
UID and active HTML job/socket survive mode changes. Native action/pagination
tables keep ordinary widths usable. Account rows carry green/red dots from the
new authenticated-transport getter, plus cached unread count and full escaped
identity/server/status/error/cache tooltip. Duplicate account banners are no
longer packed; Saved accounts is in the toolbar with failure badge/tooltip.
No account-store schema, metadata fetch, TLS policy or theme setting changed.

Persistence runs entirely on a worker, validates private owned files/directories,
rejects symlinks, bounds parsing, coalesces rapid changes and commits via private
temporary file plus rename/fsync. Shutdown drains saves before freeing context.
Unit fixtures cover missing/invalid/future settings, bad modes/permissions,
symlinks, startup/change race and cancellation. Native multi-account tests check
both geometries, retained selection/body, persistence after process restart,
authenticated/failing/reconnecting transports and offline isolation. Protected
HTML switches three times with identical job/socket/UID and retains consent,
link dispatch and script-blocking coverage.

Final commands: meson compile -C build -j4; meson test -C build --print-errorlogs
(full108/108); strict targeted build-asan connection tls html-embedded
compose-guards contacts-ui multi-ui multi-network ui-preferences (8/8).
ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 and UBSAN_OPTIONS=halt_on_error=1;
known EFL leak exclusion retained. All final gates exit0 on the verified manifest.
Original OpenCode repo/build and its later9ade1f7 tray change are untouched.
Next: transmit commit, integrate with9ade1f7 and verify combined full suite.
### C4 tray follow-up: left click opens the menu on StatusNotifierItem (2026-12-16)

Real-desktop feedback: the SNI icon is visible on Enlightenment but a left
click did nothing visible (Activate was wired to the window toggle) and a
right click is consumed by the shelf gadget itself, so ContextMenu never
fires without a dbusmenu. Activate and SecondaryActivate now open the same
Elementary menu as ContextMenu, using the event coordinates the host
forwards, matching the old XEmbed behaviour where any click opened the menu.
tray-sni now asserts that both ContextMenu(640,401) and Activate(0,0) open
the menu and that no toggle event is emitted; XEmbed keeps toggle on left
click, menu on other buttons. Overriding the shelf's own right-click menu
would need a com.canonical.dbusmenu implementation, deliberately out of
scope for now.

## Layout/tray integration verified — 2026-12-16

Reviewed peer9ade1f7: Activate/SecondaryActivate now dispatch the existing menu
callback; ContextMenu keeps coordinates. Fixture asserts both menu deliveries
and absence of unintended toggle. Combined with layout feature ff9d2d8; source
code merged without conflict, both PROGRESS sections retained. Normal compile
and complete108-test suite pass, exit0. Targeted strict ASan/UBSan tray-sni and
multi-ui pass2/2 on the exact combined tree. All UI feature files are unchanged
from its prior strict8 gate. Frozen source manifest verified after tests. Logs
and original-repo fast-forward rendezvous are in the integration handoff above.

User requested "arrete toi là" on 2026-12-16. Work stopped immediately.
Modifications are retained uncommitted in /home/gnee/sources/beacon-brand-codex;
original /home/gnee/sources/eflmail has not been merged or rebuilt for this change.
Latest targeted results: /tmp/beacon-brand-html-targeted2.log and
/tmp/beacon-brand-asan2.log. Final complete suite remains required before commit.
No test process remains active. Resume only on user instruction.
