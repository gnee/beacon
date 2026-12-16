# Google account setup (phase A3)

Normal launch restores the selected saved account offline or lists existing
accounts. An empty installation shows **Ajouter un compte**. Demo rows require
`--demo`. Google connects after an explicit action or when the selected account
has **Reconnect selected account at startup** enabled; see [saved accounts](accounts.md).

## External setup

Beacon ships the public client ID of its registered OAuth **Desktop app** client
(`BEACON_GOOGLE_CLIENT_ID_DEFAULT` in `src/oauth.h`). Users do not need to create
a Google Cloud project or enter an ID: the account window is prefilled and
browser sign-in uses PKCE with a loopback redirect, so no client secret is
required. Self-hosted or private deployments can override the ID with
`BEACON_GOOGLE_CLIENT_ID` or the advanced account field. Never put tokens or
client secrets in a tracked file.

The consent screen uses the Beacon homepage and privacy page, with `gnee.github.io`
as the authorized domain and the 120×120 logo at
`https://gnee.github.io/logo-120.png`. Use Google's test users while the app is in Testing;
the requested restricted scope requires verification before general
availability. Workspace administrators may restrict access independently.

The app requests `openid email https://mail.google.com/`. IMAP needs the full
mail scope; Google applies its restricted-scope/verification requirements to
public applications. This is a broad permission used by both the reader and
explicit plain-text Gmail sending. Review the consent screen before accepting. A different
scope or Gmail API transport must be evaluated explicitly, not silently substituted.

Current provider references rechecked 2026-12-13:

- [Desktop OAuth, PKCE, client registration and loopback redirect](https://developers.google.com/identity/protocols/oauth2/native-app).
- [Gmail SASL XOAUTH2 and mail scope](https://developers.google.com/workspace/gmail/imap/xoauth2-protocol).
- [Google OpenID Connect userinfo and identity fields](https://developers.google.com/identity/openid-connect/reference).

Client registration and consent were subsequently completed by the user for one
selected account. Live Gmail login and saved authorization reuse after restart
passed; broader Google/Workspace compatibility remains unverified. See the
partial A8 results in PROGRESS.md.

## Using the account window

Enter the expected account email and registered client settings, then choose
**Sign in in browser**. beacon launches the system browser and listens only on
`127.0.0.1` at an ephemeral port. The request uses random state and PKCE S256;
the callback validates the state and loopback Host. The expected email is checked
against verified HTTPS userinfo, including the provider's stable subject ID.
Grant the Gmail permission, return to beacon, and wait for protected storage.
Selecting a different Google address fails without connecting it.

The desktop must provide an unlocked **Secret Service** keyring (for example,
GNOME Keyring). No plaintext fallback exists. An unavailable or locked service
leaves a visible retry/unlock error. Close cancels pending setup; closing the
application detaches pending callbacks. Network operations run on workers;
SQLite and secret-service I/O never run on the GUI/socket callback thread.

On another launch, use **Saved accounts…** to select the account and **Connect**,
or enable automatic reconnection for the selected account. Email re-entry is
unnecessary. The client ID/secret are loaded from protected storage; no new
browser consent is needed while the refresh grant remains valid. Startup opens
cached mail offline by default. Expired/revoked grants require browser sign-in.
A fresh access token is requested for each IMAP reconnect; access tokens remain
in memory and are not written to SQLite. There is no password fallback for Google.

**Revoke saved authorization** disconnects the session and requests provider
revocation. Only a successful provider reply removes the local protected bundle.
A failed reply leaves it available for retry. Local account metadata and cached
mail remain; revocation is not deletion of local mail. Revocation may affect
other uses of the same provider grant. B6a now provides a tested XOAUTH2 SMTP
transport, durable submission/restart guards and editor token refresh. Gmail Send
uses the original draft account's saved grant per explicit click. Check Sent
uses special-use folder discovery; the app never adds a duplicate of Gmail's
automatic Sent copy. See [SMTP submission](smtp-submission.md) for cancellation,
identity/expiry checks and local versus real-provider acceptance.
Existing generic IMAP/SMTP configuration
support remains available in the same window.

## Persistence and cancellation boundaries

Nonsecret metadata is in `$XDG_DATA_HOME/beacon/accounts.sqlite` (default
`~/.local/share/beacon/accounts.sqlite`), with opaque local account IDs and immutable Google subject bindings. A changed
Google subject for an existing email is rejected even when its secret is absent.
A changed address for an existing subject currently fails closed; address changes
need a deliberate account migration rather than a silent merge. The app
requires its data directory to be private, owned by the user and not a symlink.
Secret Service items use an opaque account attribute and contain the refresh
grant, desktop client settings and verified provider identity; access tokens are
not persisted. Existing metadata never suffices to activate a session.

SQLite and Secret Service do not share a transaction. A failed/interrupted first
credential save can leave a metadata-only account. Connecting it then asks for
browser sign-in; there is no half-authenticated session or fixture fallback.
An operation already committed by Secret Service may survive a simultaneous
Close; cancellation prevents subsequent connection/callbacks, not an already
completed protected write. A refreshed/rotated token must be saved successfully
before it is handed to IMAP. Application shutdown does not undo committed writes.

## Evidence and limits

`oauth` uses synthetic loopback HTTP peers for authorization, PKCE, identity,
errors, refresh, cancellation and revoke (23 scenarios). `oauth-tls` verifies
a trusted local TLS peer and rejects an untrusted certificate and wrong hostname. `secrets` uses actual libsecret and a
disposable keyring on a private D-Bus. `google` combines that private service,
actual temporary SQLite and fake provider responses. The window interaction
checks pass on Xvfb and the desktop. Setup, account, connected-empty and revoked
captures were inspected successfully with the explicit software_x11 test backend;
previous capture failures are superseded for that backend. Accelerated rendering
and live Google consent remain unverified. `xoauth` exercises SASL and
reconnect against a local IMAP peer. `google-ui` injects only local endpoints in
a test executable and exercises the production UI callbacks; the application
binary has fixed Google TLS endpoints. No fake production endpoint setting is
provided. These automated tests are local integration tests. Subsequent user-assisted
live Gmail observations are recorded separately in PROGRESS.md.

## Live A8 TLS prerequisite correction

The first user-authorized Gmail attempt reached the application but failed TLS
verification. An isolated local ClientHello capture confirmed the installed EFL
legacy TLS path sends no SNI; an explicit CA file alone did not fix the Gmail
handshake. OpenSSL with SNI accepted the public peer certificate, while omitting
SNI received Gmail's deliberately invalid certificate. The legacy EFL context
also disables default trust paths.

IMAP now uses OpenSSL memory BIOs over Ecore_Con TCP: Ecore retains socket I/O,
queued writes, timers and reconnect scheduling. The TLS adapter explicitly sends
DNS SNI, validates chain/expiry and DNS or IP identity, loads default trust paths
(or only the supplied custom CA), and requires TLS >=1.2. No verification bypass
or trust-on-first-use is provided. Google OAuth HTTP remains unchanged. The
reading-only increment initially left SMTP on the legacy Ecore TLS backend.
After the reported B6a SMTP certificate failure, SMTP now uses the same explicit
SNI/default-trust/identity policy; see [SMTP submission](smtp-submission.md).
That SMTP correction is verified with local fixtures, without a new live send
or provider authentication.

Synthetic TLS fixtures require SNI and cover explicit/default trust, wrong CA,
wrong hostname, expired certificate and numeric-IP identity. A separate public
Gmail TLS-only probe with the production adapter succeeded, without credentials,
IMAP authentication or mailbox access. This establishes TLS compatibility only;
subsequent user-assisted A8 checks validated saved-account connection/restart,
reading, offline restart, reconnect and automatic new-message arrival on one
selected account. These live observations are separate from the TLS-only probe;
exact latency and broader provider compatibility remain unverified.
