# Working instructions for eflmail

Read the current scope in SPEC.md and handoff in PROGRESS.md. The MVP plan is
historically complete; phase 2 is now documented in PLAN.md as deliveries A–D.
Follow the phase authorized in the current session, not the old MVP-only goal.
Maintain PROGRESS.md as the durable handoff between turns and compactions.
The 2026-12-12 planning session prepared documents only; a subsequent request to
implement phase 2 should start at A1. Do not equate planning with live-account
access, importing real mail or permission to send actual messages.

For UI work, consult `docs/efl-reference.md` and the small, standalone
`examples/efl-ui-reference.c` first. They target the locally installed EFL 1.29
Elementary legacy API and map the APIs needed by the offline UI milestone.
Use only the relevant section; do not reload broad documentation inventories.

## Work in small, executable increments

- Start by reading PROGRESS.md, the next unfinished milestone in PLAN.md, and
  only the source files needed for that milestone.
- Implement one small feature or logical module, compile, run the relevant
  tests, update PROGRESS.md, then proceed to the next increment automatically.
- Do not stop a turn merely to announce that implementation will start next.
- The environment has already been checked. The Meson project exists, EFL is
  installed, and `meson compile -C build` has succeeded. Do not restart a broad
  library or API inventory.
- Limit consecutive exploratory tool calls to three before making an edit or
  compiling. Search a specific installed header only to resolve an API needed
  for the next edit or an actual compiler diagnostic.
- Use established Elementary APIs. When an imagined widget does not exist,
  compose the interface from basic widgets instead of repeatedly searching for it.
- Keep header searches narrow: locate a relevant filename first, then inspect
  at most 40 matching lines or one short declaration range. Do not dump recursive
  matches across all of /usr/include. Tool output is deliberately bounded;
  narrow the next query instead of repeating an oversized one.
- After compaction, recover the next task from PROGRESS.md and inspect only the
  source needed for it. Avoid restoring inventories, full headers or long
  reasoning transcripts. Summaries should record decisions, results and the
  next concrete action rather than reproduce the investigation.
- Fix concrete compilation and test failures before expanding the feature set.
- Before replacing an existing file, read its entire current content with
  `read_file`. After a context reset/compaction, a previous read may no longer
  count. If a write is rejected as not-read, reread the file and retry; prefer a
  small targeted edit when replacing the whole file is unnecessary.
- After three unsuccessful approaches to the same blocker, record the evidence,
  the remaining obstacle and any decision needed from the user. Do not repeat
  identical searches or claim that a failed milestone is complete.

## Validation and progress

- Configure with `meson setup build` only when no build directory exists;
  otherwise use `meson compile -C build`.
- Add unit tests for nontrivial parsing, state machines and configuration logic.
  Run `meson test -C build --print-errorlogs` after each such increment.
- Zero registered tests is not evidence that the unit-test milestone passed.
- Use local fixtures and a loopback mock server for deterministic protocol tests.
  Do not contact a real mail account or send a real message during automated tests.
- At each milestone, record changed files, commands, exit codes, test counts,
  remaining limitations, and the next concrete action in PROGRESS.md.
- Only mark a PLAN.md checkbox complete when its acceptance checks have passed.
  Keep unverified UI behavior and real-account integration explicitly unverified.

## Engineering constraints

- C and EFL/Elementary with Meson. Keep UI responsive: no blocking network I/O
  or message parsing on the UI event loop. Prefer event-driven Ecore code.
- EFL/Elementary is the first choice for every visible control, dialog and status
  message. Only the protected HTML surface may embed WebKitGTK; do not introduce
  another UI toolkit for application chrome.
- Keep resource use substantially lower than Thunderbird under comparable
  workloads: bounded caches/pages/workers, no busy polling, and measure the whole
  process tree (EFL host plus HTML renderer). D2a compares against Thunderbird on
  the same machine and records budgets.
- Validate Enlightenment desktop integration on the actual desktop (notifications,
  persistent tray icon/Show/Hide/Quit, single-instance relaunch) and document
  fallbacks; automated Xvfb checks alone are not acceptance evidence.
- Implement the requested IMAP client with Ecore networking; do not silently
  replace it with a different IMAP library.
- Bound caches and fetch message bodies on demand. New-mail detection must
  remain timely using IMAP IDLE and reconnect handling.
- Never disable TLS verification or store credentials in the repository.
- Preserve existing code and completed milestones. No system package changes,
  global configuration changes, publishing or pushes as part of this goal.
- New files, public identifiers, CLI text and error messages should use English.

When a Goal is active, continue through the remaining milestones while its
runtime budget allows. Summarize progress and blockers when the runtime stops.


## Parallel development and Git

The user authorized local feature commits and merges on 2026-12-14. Work in
separate clones/branches, keep one writer per build directory, and follow
`docs/development.md` for ownership, test gates and the integration rendezvous.
Commit a completed coherent task with its tests/docs after the full deterministic
suite is green. Review the other developer's changes before integration and run
the complete merged suite before committing a merge. No push is authorized.
