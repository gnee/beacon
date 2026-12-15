# SMTP submission — B6a transport and durable attempts

The transport supports explicit XOAUTH2 through
`eflmail_smtp_new_oauth_message`. It requires implicit TLS with certificate and
hostname verification, a bounded nonempty access token, and a From mailbox equal
to the authenticated account username. Aliases are not inferred. The caller must
acquire a fresh token before starting. Account passwords are ignored for this
constructor; generic `eflmail_smtp_new_message` retains AUTH PLAIN behavior.

The server must advertise XOAUTH2 in its EHLO AUTH mechanisms. The initial bearer
response follows [Google's official XOAUTH2 SMTP exchange](https://developers.google.com/workspace/gmail/imap/xoauth2-protocol#smtp_protocol_exchange).
A 334 error challenge receives exactly one empty response; the final failure
ends the attempt. No credential fallback, token refresh within the transaction,
automatic resend or response-body logging occurs. Application-owned token and
authentication buffers are wiped on release. The transport does not persist
tokens. It preserves the existing To/Cc/Bcc validation, envelope deduplication,
private Bcc, reply threading and UTF-8 plain-text serializer.

`eflmail_smtp_outcome` reports not-started, pending, accepted, rejected or
uncertain. Acceptance means the final SMTP 250, not delivery to the recipient.
An explicit final 4xx/5xx rejects submission. A lost connection, timeout, malformed
or unexpected response, cancellation or queue failure after DATA might have been
queued is uncertain. This conservative boundary prevents an unsafe retry when
the server could already have accepted the message. The editor uses the typed
outcome to block resubmission rather than interpreting status text.

`eflmail_smtp_cancel` completes at most once and closes the transaction;
`eflmail_smtp_free` detaches callbacks and releases resources. Finished instances
cannot restart. Neither API proves the absence of delivery after DATA. Callers
must defer freeing an instance until its callbacks have returned.

SMTP uses OpenSSL memory BIOs over event-driven Ecore TCP, matching IMAP's
verified TLS policy. It sets DNS SNI, validates chain/expiry and DNS or IP
identity, requires TLS 1.2 or newer and loads the default OpenSSL trust paths
when no explicit CA is configured. An explicit CA is exclusive; no trust bypass
or certificate acceptance prompt is offered. An initial-handshake certificate
failure happens before authentication and DATA, so that attempt remains rejected
rather than automatically retried. Restart the rebuilt application before
explicitly retrying a draft whose earlier TLS attempt was recorded as rejected.

The `smtp-tls` matrix now requires SNI and covers explicit/default trust, an
explicit wrong CA despite a trusted default, hostname mismatch, expiry and a
valid numeric-IP SAN. Earlier SMTP fixtures supplied an explicit CA and did not
require SNI, so they missed the legacy Ecore TLS incompatibility found in use.

The `smtp-oauth` suite uses a non-relaying TLS loopback sink, disposable test
certificates, synthetic identities and tokens. Its 22 scenarios cover success,
capability/auth failures and challenge handling, certificate trust/hostname
refusal before credentials, recipient/final rejection, malformed and uncertain
results, timeout, cancellation and detach. A control pipe signals when the server
has reached the cancellation point, rather than relying on a delay. Constructor
checks cover invalid tokens, cleartext settings and account identity mismatch.
The existing generic SMTP suite also covers malformed/unexpected final results.

## Attachments and multipart payloads

`Eflmail_Submission` carries the validated attachment list, so the generic and
XOAUTH2 constructors use the same serializer. Without attachments the wire format
remains the existing `text/plain; charset=UTF-8` base64 message. With attachments
the message becomes `multipart/mixed` with a per-message boundary; the text part
is unchanged and each attachment follows as a base64 part with its validated
media type, an RFC 2231 `name*` parameter and `Content-Disposition: attachment`
with `filename*`. Empty files produce an empty part body. Display names are
percent-encoded, never interpolated as unquoted header text; local paths are not
transmitted.

The SMTP constructor rejects invalid names/types, more than 10 files, more than
8 MiB per file or more than 10 MiB total before building the message. The editor
uses the same validator on capture, save and send, and copies the attachment
bytes at each snapshot boundary so later caller edits cannot change a prepared or
committed payload. Gmail Send serializes the saved baseline snapshot, matching
the generic path.

`smtp-attachment` drives a non-relaying loopback sink and reconstructs the DATA
payload with Python's `email` parser. It checks the multipart structure, hidden
Bcc, threading headers, UTF-8 filenames, exact binary bytes, an empty attachment,
base64 line bounds and the final terminator. Native `drafts-ui`, `compose-guards`,
`submission-ui` and `google-submission-ui` cover editor add/remove, dirty state,
save/restore, busy rejection and real outbound multipart payloads through the
existing send routes.

## HTML alternative

`Eflmail_Submission.html_body` is an optional complete UTF-8 HTML document. The
composer supplies it only when the body carries emphasis or links; unformatted
text keeps the single-part `text/plain` format above. With HTML the message
becomes `multipart/alternative` holding the plain body first and the HTML second,
and with attachments that alternative is the first part of the `multipart/mixed`
message. Both bodies are base64 with canonical CRLF line endings. The HTML body
is limited to 512 KiB, must be valid UTF-8 and may not contain control characters
other than tab, carriage return and line feed; these checks run before any
connection. `smtp-rich` reconstructs all three shapes from a loopback sink and
confirms that invalid HTML is refused without a connection.

## Durable attempts and restart

Generic Send requires working local draft storage. Every explicit click validates
the message, saves its snapshot and then commits a pending attempt before opening
the SMTP socket. The worker verifies the exact saved bytes under a writer lock.
Changing text or permission before connection cancels the unsent intent. A
separate check after the journal commit prevents a late offline/close transition
from starting SMTP. No main-loop SQLite or blocking network work is introduced.

Schema 7 adds `submissions`, separate from the body cache. Each attempt records
the account, draft, random attempt id, snapshot SHA-256 digest and delivery state;
it contains no token or password. The attempt id supplies the wire Message-ID,
so later Sent reconciliation can identify the exact attempt. Previous rejected
attempts remain in the journal when an explicit retry creates a new attempt.
Concurrent processes cannot claim the same draft twice.

Pending, accepted and uncertain attempts lock the draft against another send and
against replacement with changed bytes. Identical saves are harmless. Only a
durably rejected attempt permits an explicit retry; there is no automatic retry.
Cache clearing and zero cache budgets preserve both drafts and the journal.
The schema-6 upgrade is transactional and preserves existing drafts.

After SMTP completes, the worker commits accepted/rejected/uncertain state before
the editor permits another send. A failed result write leaves a conservative
pending lock. Normal close cancels the active transport and waits for this write;
forced destruction/process death can leave pending state on disk. On restore,
pending is treated as an interrupted or still-active attempt whose outcome is
unknown. Accepted and uncertain drafts also remain blocked. Restoring never
starts SMTP and never resets an attempt. A process interrupted after sending can
therefore reopen the draft without silently sending it again. There is no
automatic reconciliation or manual unlock feature in this increment.

`submission-store` covers rollback, SQLITE_FULL, cancellation before commit,
stale snapshots/results, account isolation, simultaneous process claims, crash/
restart, cache clearing and schema migration. The native `submission-ui` matrix
covers eight workflows, including rejection followed by an explicit retry,
record-write failures, pre/post-DATA close and process interruption followed by
a fresh application process. The sink reads the committed pending journal before
its greeting and checks the wire Message-ID. Readiness signals trigger close/
interruption; no timing-only cancellation assertion is used.

## Google editor and Sent

Google Send is now connected to the saved account's protected grant. The editor
copies its original account id, identity and endpoint/directory settings; a main
account change never substitutes a different sender. Every explicit Send first
validates recipients and the exact From identity, saves locally, then refreshes
the original grant asynchronously. Client credentials/refresh tokens stay in
Secret Service. No browser authorization, credential fallback or automatic send
is started by restore, account setup or background reception.

A refreshed result must match both account id and email and have more than 60
seconds remaining. The saved text/permission is checked again before claiming
the journal attempt. Before opening verified-TLS SMTP, the token must still have
more than 30 seconds remaining. Failures before that point never submit mail.
Offline, account switch or normal close cancels a pending refresh; programmatic
text changes invalidate its saved snapshot. Tokens are held only in memory and
the completed refresh holder is released after its borrowed callback returns.

Within the application process, overlapping Google operations for one account/directory fail closed until the
earlier work has actually finished, including detached cancellation. This avoids
a refresh overwriting a rotated or revoked protected bundle. Application shutdown
drains cancelled Google work before stopping Ecore. This reservation is not a
cross-process keyring lock; single-instance lifecycle remains C4 work. The
durable submission journal separately protects claims across processes.

Gmail SMTP already saves Sent copies, as documented in
[Google's IMAP client settings](https://support.google.com/mail/answer/78892?hl=en).
The app never issues a second APPEND or fabricates a local Sent message. After
acceptance or an uncertain result, **Check Sent** explicitly refreshes the unique
selectable folder marked `\Sent` in the current original-account session. It
uses [special-use discovery](https://developers.google.com/workspace/gmail/imap/imap-extensions#special-use_extension_of_the_list_command),
not an English path or translated label. Missing/ambiguous roles and a changed/
offline account do not switch folders or trigger a retry. The ordinary reader
loads the provider's copy; SMTP acceptance is never reported as confirmed Sent
presence or recipient delivery. Finding a copy does not unlock an uncertain
attempt. Automatic Sent searching/unlocking is outside this increment.

`google-submission-ui` exercises 14 private-keyring/OAuth/TLS-SMTP/IMAP workflows.
The receive/Reply/send/Check Sent path verifies the exact attempt Message-ID,
threading, hidden Bcc and one synthetic provider copy. It also checks missing/
ambiguous Sent folders, SMTP rejection/uncertainty, refresh refusal/short expiry,
wrong From/local binding, absent grant and offline/switch/close/edit during refresh.
No grant/token appears in SQLite or test output. The private keyring session
does not inherit the user's keyring control environment.

Local B6a integration and fixture acceptance are complete.
Real delivery remains a separately authorized controlled acceptance step. The
earlier reading-only live acceptance does not authorize an actual send here.

The full suite passed **73/73** at the B6a/TLS step, **76/76** after C1a and
**78/78** after the attachment slice, exit 0. Both the actual application and
strict `-Werror` ASan/UBSan builds compile successfully. The SMTP TLS follow-up's
targeted TLS/SMTP/native sanitizer checks pass **7/7**, including all 14 native
Gmail workflows and the six-scenario TLS/22-scenario XOAUTH2 matrices, with the
documented `detect_leaks=0` exclusion for previously reproduced EFL global leaks.
The attachment slice adds leak-enabled sanitizer passes for `attachment` and
`drafts`, plus `draft-work`, `smtp`, `smtp-attachment`, `smtp-multi`,
`drafts-ui`, `compose-guards`, `submission-ui` and `google-submission-ui` with
`detect_leaks=0`. The preceding durable-attempt increment also passed
leak-enabled pure storage checks **4/4**. No EFL leak-cleanliness or
live-provider acceptance is implied.
