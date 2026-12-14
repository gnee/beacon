# Phase 2 design record — A1, 2026-12-12

## Evidence and boundaries

Reproduced `meson compile -C build` and `meson test -C build --print-errorlogs`:
exit 0, 17/17 registered tests. Protocol/TLS/account scenarios use synthetic
loopback services. Xvfb tests exercise widget callbacks, not actual desktop
rendering. Historical desktop captures in PROGRESS.md were not revalidated by
this audit. No live account, private profile, contact store, token, signature
asset or actual message was accessed. Existing Git changes remain present.

Relevant MVP findings: `config.h` has a mutable display name/login, no durable
account ID; `ui.c` has a single global app/account; `connection.c` stores UIDs
inside the selected mailbox without UIDVALIDITY; its 50 headers/eight bodies
are memory-only. `message.c` provides bounded plain-text decoding. Ecore owns
socket/timer callbacks; body/feed/calendar workers already detach completion
when their owner closes. The UI and networking are not yet storage clients.
These are migration points, not phase 2 features already implemented.

## Identity and persistence decisions

- Generate opaque local account IDs from 128 random bits, independent of email,
  host and display name. Renaming or editing configuration must not change ID.
  Keep user-selected sending identities separate from login credentials later.
- Give each mailbox a local ID scoped to account. Preserve its wire name exactly,
  except IMAP INBOX's case-insensitive spelling. Do not infer mailbox renames or
  merge different folders by display name.
- A remote membership is `(account_id, mailbox_id, UIDVALIDITY, UID)`; sequence
  numbers and RFC Message-ID are never persistent primary keys. A UIDVALIDITY
  change invalidates memberships/checkpoints atomically and increments a mailbox
  generation. Reject batches captured before that generation, even if a UID is
  reused. Retain detached local message/body records for later reconciliation;
  A5 decides pinning and eviction, not A2.
- Local message IDs remain opaque. Gmail's account-scoped X-GM-MSGID may link
  memberships across labels; store the unsigned provider ID as decimal text,
  not a signed SQLite integer. Without a trusted provider ID, keep distinct
  remote copies distinct. Never deduplicate across accounts or by subject.
  [Gmail IMAP extensions](https://developers.google.com/workspace/gmail/imap/imap-extensions)
  and [IMAP identity rules](https://www.rfc-editor.org/rfc/rfc9051.html).
- Select SQLite for account metadata, mailbox epochs, header records and sync
  checkpoints, with foreign keys enabled on every connection and versioned,
  transactional migrations. Commit a bounded synchronization batch and its
  checkpoint in the same transaction. Reject newer unknown schemas without
  rewriting them. No password/access/refresh token columns; A3 uses Secret
  Service entries keyed by local account ID. Bodies/attachments arrive in A5.
  [Foreign keys](https://www.sqlite.org/foreignkeys.html),
  [atomic commits](https://www.sqlite.org/atomiccommit.html).

## Threading and cancellation

Ecore's main loop owns session state and widgets. A dedicated storage worker
owns its SQLite connection; never share a handle between UI/socket callbacks
and workers, or perform database I/O on the UI loop. Pass copied, bounded result
pages through completion callbacks; no API should require loading a whole
mailbox. UI page requests carry an account/mailbox/view generation.

Jobs hold cancellation state independent of widgets. Closing/switching accounts
invalidates that generation, detaches completion, and cancels queued work.
Cancellation before a batch commit rolls back; after commit the checkpoint
accurately describes committed rows. An expired completion must not populate a
new account's view. Authentication/token renewal is session-owned; no token in
page results, SQL, diagnostics or ordinary configuration.

## Gmail access decision

Retain generic Ecore IMAP/SMTP; extend authentication with SASL XOAUTH2. Google's
IMAP/SMTP OAuth mechanism requires the full `https://mail.google.com/` scope;
public use needs provider review rather than assumed distribution approval.
[Gmail OAuth protocol](https://developers.google.com/workspace/gmail/imap/xoauth2-protocol).

A Gmail REST adapter permits narrower read/modify/send scopes and provider IDs,
but requires a second synchronization/search/label transport. Reading scopes
are still restricted; it is not a way around consent/verification. Do not
replace the requested Ecore IMAP implementation. Any future adapter would be
an explicit additional proposal behind account-independent storage.
[Gmail scopes](https://developers.google.com/workspace/gmail/api/auth/scopes).

A3 targets system-browser desktop authorization with PKCE, unpredictable state,
loopback callback, offline refresh and explicit cancellation/revocation errors.
A desktop client cannot protect a bundled client secret. The application needs
its own registered desktop OAuth client and consent/test-user configuration;
Thunderbird's client registration must not be borrowed. Neither registration
nor Workspace policy approval has been inspected or obtained. Public release
review and any applicable assessment remain external setup blockers, not tests
that can be replaced by a mock.
[Google desktop OAuth](https://developers.google.com/identity/protocols/oauth2/native-app).

## HTML renderer decision and prototype gate

| Candidate | Integration and maintenance | Decision |
| --- | --- | --- |
| WPE WebKit / WPEPlatform | Maintained WebKit port without a GTK widget; buffer/input integration with Evas still needs a prototype. Separate renderer processes must be included in resource measurements. | Preferred A7 prototype dependency: WPE 2.54+ and WPEPlatform 2.0. Not installed locally. |
| WebKitGTK | Maintained engine and content-filter APIs; toolkit-specific widget is not an Evas widget. A helper/embedding bridge adds lifecycle/input work, especially across X11/Wayland. | Installed 4.1 API is useful for comparison, not an accepted production bridge. |
| Elementary text/handwritten HTML subset | Existing low-cost widgets cannot establish faithful table/CSS mail layout. | Keep plain-text fallback, never present it as accepted HTML support. |

WPE's current platform API exports rendered buffers and supports offscreen
integration; this does not demonstrate that our EFL integration works.
[WPE architecture](https://wpewebkit.org/about/architecture.html).
WebKitGTK exposes compiled content filters, but a renderer API alone is not
proof of a complete default network block.
[Content filters](https://webkitgtk.org/reference/webkit2gtk/stable/class.UserContentFilterStore.html).

A7 must prove layout, tables, links, input and embedded CID resources on the
actual desktop, then measure whole-process-tree RSS/PSS/idle CPU. No numerical
budget or renderer performance claim is assumed here. Before displaying mail:
separate ephemeral contexts, scripts/active content off, local-file access off,
default denial of network resources including CSS/fonts/redirects, controlled
CID resolution and explicit link activation. Remote consent belongs to the
current message/account/sender policy and must not survive unrelated navigation.
Network-monitored malicious fixtures must demonstrate those controls; disabling
JavaScript or filtering only `<img>` is insufficient.

## Selected dependencies and blockers

Locally checked through exact pkg-config names: SQLite 3.54.1, libsecret-1
0.21.8.2 and webkit2gtk-4.1 2.54.4 are available; wpe-webkit-2.0,
wpe-platform-2.0 and webkitgtk-6.0 are not. No packages were changed.

A2 can use SQLite now. A3 selects libsecret/Secret Service; availability of the
package does not establish an unlocked/working desktop keyring. Missing OAuth
registration blocks live Gmail setup, not fake endpoint tests. WPE provisioning
and the EFL bridge/control prototype are A7 blockers; no renderer has passed
faithful-rendering, network-isolation or performance acceptance yet. Keep the
current UI/calendar working while those independent foundations advance.
