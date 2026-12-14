# A8 live reading acceptance — selected Gmail account validated

This checklist separates synthetic tests from subsequent user-assisted Gmail
observations. The user explicitly authorized live reading checks for one selected
account, without sending or server mutations. No other account is authorized.

Observed live so far: login, folder listing, plain-text rendering, saved OAuth
reuse after restart, navigation retry and completed header synchronization (3131
shown by the app, not independently compared). The user also validated HTML
layout/default remote-image block/helper closure for one selected real message.
Older/Newest page navigation also passed manually; reaching the oldest message
was subsequently checked: the user reached the last page, read the oldest
message and returned with Newest successfully. Cached message text/HTML was readable in explicit offline
mode; Reconnect and explicit remote-image loading passed for the same message.
Cached-account opening and cached-message reading after an explicit offline
restart also passed. A desktop network interruption triggered Connecting, then
on restoration Connected, header reload and IDLE without renewed browser consent;
this user-observed recovery passed, with no exact latency measurement.
A user-selected real attachment was listed with name/size and saved successfully;
no external opening or independent byte comparison was performed in this check.
The corrected built application
no longer shows the observed namespace-parent or storage-input errors in this
retry. The checked scope and limitations are recorded in PROGRESS.md. Compound
items below stay unchecked until all their constituent checks have passed.

The user subsequently confirmed automatic appearance of a naturally arriving
message without Reload or reconnection. No precise arrival latency was measured.
This completes A8's core delivery acceptance for the selected account/environment;
it does not mark every extended scenario below as executed or passed.

Core A8 observations:

- [x] OAuth sign-in, folder listing and saved-grant reuse after restart.
- [x] Header synchronization, folder navigation, oldest/newest browsing and reading.
- [x] Selected real plain-text/HTML reading, remote-image block and explicit consent.
- [x] Actual attachment listing and save to a new destination.
- [x] Cached-message reading after an explicitly offline restart.
- [x] Automatic reconnect/header reload/IDLE after desktop network interruption.
- [x] New-message appearance without manual refresh (user report; unmeasured latency).

A7's synthetic manual Enlightenment check is complete: activation, link offer,
explicit remote-image loading and closure passed. This does not authorize or
validate Gmail access. Before A8, prepare the Google Desktop OAuth client and
consent/test-user configuration described in [Google setup](google-oauth.md), an
unlocked Secret Service keyring and a working browser. Obtain explicit user
approval for the selected account and the live reading checks before signing in.
The requested full-mail scope is broader than the intended read-only test actions;
no sending, server mutation or bulk offline download is authorized by this checklist.

For any additional user-assisted session with separately authorized live testing,
record application revision, build command, EFL version, provider, date, each
result and the exact error/latency observed. Do not copy passwords, tokens,
message content or private calendar URLs into Git, logs or screenshots.

## Extended checks — constituent checks not all executed

- [ ] Build from a fresh directory, run the complete Meson suite and record
  counts/exit codes. Check the normal empty welcome and Add-account action.
  Launch explicit `--demo` fixtures; select folders/messages, resize,
  open/close dialogs, and close the main window cleanly.
- [ ] For Gmail, complete the desktop OAuth registration/scopes described in
  [Google setup](google-oauth.md). Authorize the selected identity explicitly,
  verify TLS, PKCE and Secret Service storage; test reconnect/refresh and visible
  denial/revocation. Never use a password fallback for Google. Generic implicit
  TLS IMAP/password profiles remain supported separately; STARTTLS is not added.
- [ ] Confirm authentication and folder listing, including quoted names and an
  empty folder. Verify the newest mail, an older page and the oldest known mail
  in an archive. Compare UID/page boundaries, explicit synchronization completion
  and account identity; 50 is a bounded page size, not a history limit.
- [ ] Open two messages and revisit the first. Compare accented text, multipart
  alternative/related HTML, table/inline CSS layout and an embedded CID image.
  Save a harmless attachment to a new file, verify bytes/private permissions and
  overwrite refusal. Open externally only if the user explicitly chooses it.
  Body retrieval must not mark mail read or mutate server contents.
- [ ] Check 4 MiB automatic raw retrieval and the explicit larger-message action
  up to 64 MiB with controlled fixtures. Limits/malformed parts must be visible,
  with no silently truncated or falsely available offline copy. Observe UI
  responsiveness and bounded memory after visiting more than eight messages.
- [ ] In the separate HTML reader, verify remote images stay blocked initially;
  use per-message loading, revisit another unapproved sender and another account,
  and check trusted-sender preference/revocation. From is not an authenticated
  sender identity. Links must require user activation and external-open choice.
  Script, file, frame, font, stylesheet and download attempts must stay blocked.
- [ ] Select a deliberately bounded folder for offline retention, interrupt a
  download, restart/resume, then explicitly work offline and read cached bodies.
  Missing bodies stay unavailable; offline HTML must not load remote content,
  even for a trusted sender. Compare cache space and protected space separately.
- [ ] Confirm the configurable default is exactly 1,000,000,000 evictable bytes
  per account, not a total storage limit. Inspect the separate cache, protected
  offline, draft and local-only import counters. The current storage foundation
  protects drafts/imports; draft editing/autosave and import workflows are B3/D1.
  Protect at least one local body, clear unprotected cache and confirm that the
  protected body survives. Reconnect and verify server messages remain present.
  Never test disk-full by filling the actual filesystem; injection is local-only.
- [ ] Cause a new message to arrive through an independently controlled test
  mechanism, without the client manually refreshing. Record IDLE latency.
  On a non-IDLE test service, confirm the documented 30-second fallback.
- [ ] Interrupt and restore the connection while idle and during retrieval.
  Confirm visible status, retry policy, reauthentication and restored mailbox.
  Authentication/certificate failures must stay explicit; never bypass them.
- [ ] Only if actual sending has separately been authorized: submit one plain
  text message to a controlled test recipient, compare SMTP acceptance with
  receipt, and check subject/Unicode/newlines. Do not infer receipt from a 250
  reply alone. Sent-folder append is unsupported. Never automatically repeat
  a submission whose acceptance is uncertain.
- [ ] Use a disposable copy of a calendar to create/edit/delete/reload UTC and
  all-day events. Compare ICS content; check exclusive all-day end dates.
  A calendar containing recurrence or unsupported properties must stay read-only
  and must not be rewritten. Confirm persistence after a clean restart.
- [ ] View a controlled HTTPS ICS feed, refresh it, then cause a retrieval or
  parsing error. Confirm prior data remains visible, editing stays disabled and
  the local file is unchanged. Check closing during retrieval and returning to
  the local calendar. No remote writes should occur.
- [ ] Record all failures/unsupported provider requirements and leave affected
  acceptance items unchecked. Passing mocks never overrides live failures.
