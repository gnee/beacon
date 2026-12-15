# Concurrent account sessions (C1b)

`src/sessions.c/h` provides a main-loop controller for up to eight independent
IMAP transports. Normal startup now integrates this controller with independent
account views, registry/profile workers and a persistent expandable sidebar.
See [accounts.md](accounts.md) for user-facing startup behavior.

## Ownership and routing

Initialize Ecore before constructing the controller. Construction and adding
an account do no network or credential I/O. Register a persistent 32-character
lowercase hexadecimal account ID and a UTF-8 display label (at most 512 bytes).
Duplicate IDs and capacity overflow fail explicitly. `get` returns copied metadata;
`running` means ownership of a started transport, including reconnection, rather
than successful authentication. Use LOGIN/STATUS events for connection state.

The caller resolves the registry ID to its validated configuration and chooses
whether to connect. Each start copies configuration through the existing Ecore
connection driver. The first start pins host, port, TLS mode, username and auth
method to the slot. Restart with another principal is rejected; password and
token rotation remain possible. Explicit removal and re-registration clear the
binding. This guard complements, rather than replaces, registry/profile checks.
TLS validation uses the existing driver; each session has its own optional CA.

Every event includes the account ID and transport generation. A fresh transport
has a fresh generation even when a slot is reused. Reconnection within the same
transport keeps its generation. Payloads are borrowed for the callback duration;
retain content only with the existing content reference API. FLAGS callbacks
return zero only when storage accepted the update; nonzero requests the driver's
read-only resynchronization. Other callback return values are ignored.

Focus only identifies the displayed account. It does not select a mailbox,
read credentials, reconnect or disconnect another account. Removing the focused
account clears focus without silently choosing another one. Explicit operations
use `eflmail_sessions_connection` with the account ID and generation. Its returned
pointer is non-owning: never free it or keep it across callbacks/owner changes.
Keep cache, mailbox UIDVALIDITY, request serials and send identities scoped to
the account as well; the controller does not implement storage or SMTP.

## OAuth and shutdown

TOKEN_NEEDED supplies a unique `serial` for each greeting, including reconnects.
An asynchronous refresh must return the account ID, generation and that ticket
to `eflmail_sessions_oauth_token`. Stale generations, stale tickets and duplicate
results are rejected. A NULL token aborts authentication without password fallback.
The caller owns grant resolution and refresh workers; neither account listing
nor controller construction opens Secret Service or starts authentication.

Offline and removal immediately suppress subsequent transport callbacks.
Transport destruction runs in an Ecore job after the current callback returns.
Offline retains metadata; removal hides the slot until cleanup permits reuse.
Restart after STOPPED, including from its callback. Removal does not emit STOPPED.
`free` can also be called inside a callback: it detaches the observer immediately
and defers destruction. Cancel external workers or detach their controller handles
before freeing it; generation checks do not make a freed owner pointer valid.
Drain `eflmail_sessions_pending()` while Ecore remains initialized before shutdown.
Stopping cannot undo an operation already accepted by a server; preserve existing
mutation/submission journals and reconcile uncertain outcomes separately.

## UI integration and validation

The `sessions` suite covers lifecycle/capacity plus ten dual-server scenarios:
independence, login failure, cold-start retry, reconnect, OAuth, OAuth transport replacement,
password rotation, independent TLS authorities, invalid TLS and unavailable grant.
Both accounts deliberately share INBOX/UID 901 with different UIDVALIDITY and
content. Tests check routing, independent IDLE, A-only FLAGS updates, focus without
connection replacement, B continuing after A stops/fails, stale refresh results,
and destruction from callbacks. TLS failure must occur before authentication.
Fixtures use only loopback peers and temporary private certificates.

The UI scopes callbacks and asynchronous history/cache/search/reply/HTML work to
the account that created them. Shared toolbar actions follow the focused view.
Background results update their own retained view and cannot replace the selected
account. The local ICS calendar remains one application-owned window across account
switches. Each account owns its composer, contacts and HTML embed state; closing
the root reuses the existing draft-save barriers for hidden editors as well.
Widget callback userdata lives until EVAS_CALLBACK_FREE, including DEL callbacks.

Set session `history` and `retry_initial` before starting a transport. The latter
opts into the existing bounded exponential reconnect even before the first login;
legacy connection callers keep their previous behavior. Certificate and credential
rejection remain terminal. `history` selects the established cache-aware IMAP
pipeline; it cannot be enabled by a later Connecting status callback.

The native multi-ui fixture covers three restored trees, stored unvisited folder
names, account selection and editor/HTML isolation. Multi-network exercises two
Google identities plus one generic TLS identity in five scenarios: online,
cold-start retry, reconnect, unavailable grant and changed profile. It checks an
original-account reply and SMTP send while another view is active, independent
IDLE and continued reception after another account stops. All peers, credentials,
certificates and stores are disposable. No live-account or physical desktop
acceptance is claimed. Latest targeted normal and strict ASan/UBSan checks of
sessions/folder-directory/multi-ui/multi-network passed4/4 before the wizard was
added; final regression results belong in PROGRESS.md.

Memory validation: strict ASan/UBSan passes all scenarios with leak detection
disabled, and leak-enabled lifecycle/capacity passes. Full leak detection reports
8296 bytes in Eina/Ecore_Con allocation sites for two connections. The unchanged
single-connection monitor test reproduces exactly half that count at the same
three library allocation sites. This existing transport/library shutdown retention
remains a limitation; the leak-enabled network diagnostic is not reported green.

## C4 integration contract

The published C4 lifecycle is developed separately from this branch's C1/C2
integration. When merging it, keep tray, tray menu, quitting and tray-loss state
on `primary_app`. The `app` macro follows `current_app`, which can be a hidden
account during a callback. Raw tray/Ecore callbacks must therefore explicitly
enter the primary context; the widget callback wrappers cannot scope callbacks
registered directly with another controller. Public activation also targets the
primary window and root quitting flag.

Use the root lifecycle decision for hide/quit, then preserve
`multi_close_requested()` for final shutdown: it walks all account-owned contact
and compose windows through their existing save barriers. A failed save must
cancel root quitting even when the editor belongs to another account. Root
window deletion invokes per-account cleanup for every view, so tray/menu cleanup
must happen once. Verify tray show/hide/loss, activation while another account is
selected, hidden reception, and quit with an unsaved editor on a hidden account
before claiming combined C1/C4 acceptance. C4's separate single-account tests
alone do not establish this combined behavior.
