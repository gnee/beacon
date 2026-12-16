# Local development, review and integration

The user authorized local feature commits and merges on 2026-12-14. No push or
publication was requested. Keep actual account credentials, mail, grants, private
configuration, agent settings, build output and local test logs out of commits.

## Working copies and ownership

- `/home/gnee/sources/eflmail`: OpenCode's existing working copy and its own build.
- `/home/gnee/sources/eflmail-codex`: Codex clone; integration and independent review.
- OpenCode owns its existing rich-composition B4 increment. Finish it and report
  before starting signatures/B5 or B6b. Preserve draft v1-v3 compatibility.
- Codex owns the asynchronous attachment-file intake correction and regression
  coverage, plus the initial Git baseline and independent review. Coordinate the
  shared composer files explicitly; changes live on separate branches.
- While composition validation is pending, the user authorized another Codex
  task: `feature/codex-contact-worker` adds only the explicit-book B7 async
  controller and its tests. It does not activate contacts, choose sharing rules
  or touch recipient/composer widgets. The frozen attachment branch stays
  available separately for the original integration rendezvous.
- The user subsequently requested the native contacts interface and To/Cc/Bcc
  completion, choosing both account and shared books. Codex owns
  `feature/codex-contact-ui` from `14bf105`: new contact UI/helper modules and
  minimal compose/draft-resolution/app hooks. OpenCode was notified of these
  shared-file changes; merge them explicitly with its rich-text/HTML work.

Codex subsequently owns `feature/codex-signatures` (B5) from merged checkpoint
`5d9e3f8`: signature model/import/profiles/workers, composer settings, draft v5
and CID MIME hooks. OpenCode was notified of draft/composer/SMTP ownership and
the OAuth HTML reconstruction fix. Actual signature import remains user-driven.

Each working copy has its own build directory. Never run two Meson/Ninja writers
in one build directory. Do not copy binaries, build trees or `.git` directories
between working copies. Do not edit the other developer's working tree.

Native tests use `src/tests/run_xvfb.py`. It asks supported xvfb-run backends for
atomic `--auto-display` allocation, avoiding the `.X*-lock` selection race in
`-a` across checkouts. Older backends share a private per-user lock for their
whole UI fixture. Keep the fixture WM's isolation checks; do not retry arbitrary
client failures or attach a test WM to the user's desktop.

## Recovering the existing uncommitted application

The repository initially contained only the Elementary skeleton commit. Most
of the already implemented application was outside Git. Recover the exact stable
C1a checkpoint (`d359ff2ecc9fa32877111fd1b655ae1e93f100f4`, OpenCode source
snapshot), rebuild and run all 76 registered tests, then import that historical
application as a coherent baseline. It is an import of existing work, not a
claim that those older functions were developed in one task. Recover the
attachment checkpoint (`b576ab098c8e8dd0aeab621e575b0907e0b5e878`) as its own
feature commit after all 78 tests pass. Exclude local `.qwen` settings/backups
from both imports. Preserve the active rich-composition work separately.

## Finishing a task

1. Start a feature branch from the agreed common baseline. Use one branch per
   coherent task and keep unrelated changes out of its commits.
2. Implement and review the diff. Compile, run relevant regression/sanitizer
   checks, then run the complete registered deterministic suite on the exact
   final source before committing the completed feature.
3. Record commands, test counts, failures/limits and the next step in PROGRESS.md.
   Update PLAN.md acceptance only with evidence. Commit source, tests and docs
   together using a concrete feature title and validation in the commit body.
4. Send the other developer the base hash, feature hash, file list, test result
   and remaining limits. Raise concrete review findings with file/line and a
   reproducible case; do not silently weaken failing tests.

## Integration rendezvous

The first integration point is the completed rich-composition increment and the
attachment-intake correction. Both developers stop further edits to those
features, exchange commits and review them. Codex fetches local feature branches
into `integration/daily-use`, checks the merge for overlapping composer/draft/
Meson changes, resolves those explicitly, and runs all tests plus targeted memory
checks on the merged source. Create the merge commit only after the combined
suite is green; use `--no-ff --no-commit` to make that check possible before the
commit. On a failure, keep the merge uncommitted, report it and fix/retest.

After integration, publish the local integration hash to the other developer.
Bring a working copy forward only after verifying it has no unpreserved edits;
never force checkout, reset or overwrite an active working tree. A blocked or
unfinished feature remains on its branch; do not claim a merge or green suite
until it has actually happened.

## Concurrent-session foundation handoff

Codex owns `feature/codex-account-sessions` from `37aa883`: sessions.c/h,
test_sessions.c/py, its Meson test and documentation. No connection.c, ui.c,
notify module or rich-text edits belong to this increment. OpenCode retains its
formatting fixes and C3 work in the original tree. Agree on the startup/sidebar
integration boundary before modifying shared callers. The session API and its
callback/worker lifetime requirements are documented in docs/sessions.md.

Concurrent-session integration is currently gated by the pre-existing contact
pointer fixture intermittently timing out in phase141 on the baseline source.
Do not treat a green isolated rerun as a green full suite. Attempts to remove
window decoration, send native X11 events, or use XTest did not reliably resolve
it and were reverted. No new test dependency or weakened assertion is retained.
See PROGRESS.md for the failed runs and the next diagnostic boundary.

## Navigation/tray takeover, 2026-12-16

The user asked Codex to take over the duplicate folder column and broken tray.
Codex owns these corrections in eflmail-ui-codex; OpenCode is limited to explicit
simple test or FF/build tasks, without independent source edits. Its unfinished
SNI patch is preserved and incorporated into the tested correction. One writer
per build remains mandatory. Interrupt a stalled helper before taking its build
slot, preserve its exact source changes as a stash/patch, and retain untracked
eflmail/ plus all actual application data. No live mail/GUI restart is authorized
by development validation. PROGRESS.md holds the current integration receipt.
