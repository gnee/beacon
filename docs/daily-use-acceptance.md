# First daily-use delivery acceptance (D2a)

This checklist is the acceptance gate for the approved execution order in
PLAN.md. It does not depend on Thunderbird import. Passing the synthetic suite
alone does not complete it: record each observed workflow, environment and
remaining limit below. Keep Thunderbird available during evaluation.

The user's three priority constraints apply to every row: all visible controls
use Elementary/EFL (only the HTML surface embeds WebKitGTK); everyday CPU, RAM
and disk use must be substantially lower than Thunderbird, measured on the same
machine and workloads; and notifications, tray, relaunch and desktop workflows
must be verified on the actual Enlightenment desktop.

Use disposable messages/stores and loopback services for automated checks.
Provider-specific checks use only explicitly authorized accounts/actions. Actual
sending, server mutations, private contact/mail import and acquisition of the
professional signature assets require their corresponding user authorization;
do not infer it from approval to develop the implementation.

| Required workflow | Acceptance | Current evidence / remaining work |
| --- | --- | --- |
| Read and navigate | Read oldest/newest history, HTML/plain text and attachments; resize, scroll, activate links/image controls and switch accounts without permission leakage. | Core A8 reading was observed on one Gmail account. Integrated B0 desktop interactions and the historical post-idle failure remain open. New attachment-after-idle regression passes under private Xvfb. |
| Organize mail | Archive, remove a custom label, move to Trash and change read state with correct counts. Refusal/cancellation/disconnect preserves data and never triggers blind retry or permanent deletion. | Read/Unread, Archive/custom-label actions, Gmail Trash and external Seen/cached-count reconciliation are implemented with deterministic transport/storage/native tests. Counts explicitly remain partial across all stored folders. Final provider/manual action acceptance remains B2 work. |
| Reply and send | Receive a controlled message, Reply/Reply all/Forward from its account, review To/Cc/Bcc, send explicitly and find one correct Sent copy. Distinguish acceptance, rejection and uncertain delivery, including restart. | B3 and B6a local/sink acceptance passes, including original-account token refresh, durable attempts and explicit special-use Sent viewing without duplicate APPEND. Full regression passed 73/73 at the B6a step and 76/76 after C1a; targeted Google/editor ASan/UBSan passed 5/5, including the 14-case synthetic Gmail route. A real controlled send remains a separate acceptance step. |
| Compose complete messages | Save/reopen formatted drafts with links, attachments and professional signature; send MIME/plain-text alternatives without lost content, Bcc headers, local paths or remote signature-image dependencies. | Plain-text drafts and ordinary-file attachments now round-trip and send as multipart/mixed through generic and Gmail paths; full regression 78/78. Rich text/links (B4), professional signature/CID assets (B5) and rich HTML/signature payload integration (B6b) remain. |
| Start and recover accounts | Restart without address re-entry; restore enabled accounts/folder trees and reconnect each independently. Unavailable secrets/revoked grants affect the relevant account only. Reply/send identity stays correct. | C1a is locally accepted: schema 8 registry preferences, saved-account listing without credential access, selected-account offline restart and opt-in reconnect, validated profiles, and ten native restart/offline/unavailable-grant workflows; full regression 76/76. C1b concurrent sessions/expandable trees and C2 remain. Physical-desktop/restart acceptance is still pending. |
| Select contacts | Create/edit/delete local contacts; restart; match Unicode names/addresses in To/Cc/Bcc and explicitly choose among ambiguous matches. | Matching/storage foundation is recovered. Async controller, widgets and account-sharing choice remain B7. No actual contacts imported. |
| Receive in background | Hide/close main window and receive notifications for genuinely new mail; Show/Hide and Quit work from the tray, relaunch activates one instance and fallback remains usable without tray support. | C3/C4 required. Validate on Enlightenment; historical mail/reconnect must not generate duplicate notifications. |
| Preserve drafts and pending sends | Normal close/Quit saves edits; save failure keeps the text available. Restore never sends. Uncertain delivery cannot become an automatic resend after restart. | B3 save barriers and B6a durable attempt locks pass synthetic storage/native checks, including a new process after interruption. C4 must reuse these lifecycle safeguards. No periodic autosave claim. |
| Recover after interruption | Restart offline, read cached mail, show unavailable bodies honestly, reconnect after a network interruption and reconcile changed mail without duplicate actions. | A8 observed selected reading/reconnect paths; repeat with the final multi-account/action/send implementation. |
| Stay usable over time | Perform prolonged daily workflows, record visible/hidden idle CPU, whole-process RSS/PSS, disk footprint and new-mail latency before/after HTML and with one/two accounts. Compare the same workloads in Thunderbird and demonstrate substantially lower resource use. Agree numerical budgets from measurements; include the renderer subtree. | Existing HTML resource samples are fixture-specific. Final prolonged-use/comparative-resource acceptance remains D2a. |
| Integrate with Enlightenment | Show that every visible control is Elementary/EFL except the HTML surface; notifications identify account/sender/subject; tray Show/Hide/Quit and single-instance relaunch work using the desktop's actual services. | C3/C4 own notifications and tray lifecycle. A7 helper and B0 embedding were inspected only in part; actual Enlightenment notification/tray acceptance and duplicate suppression remain pending. |
| Preserve calendar behavior | Existing local ICS editing and read-only feed refresh/error handling still pass, without expanding calendar scope. | Keep these registered regressions in the final suite. |

For every manual/provider session, record the build/revision, date, desktop,
authorized accounts/actions, observed results and failures in PROGRESS.md.
Keep private mail, credentials and contact contents out of logs/screenshots.
Leave unexecuted checks pending; a feature's presence is not acceptance evidence.

Advanced search (B1), file drag/drop and image clipboard convenience (B8), and
Thunderbird migration (D1/D2b) remain planned after this first delivery. Migration
readiness requires separate non-destructive import/data-preservation evidence;
daily-use acceptance does not authorize or validate migration.
