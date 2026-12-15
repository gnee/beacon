# Per-account signatures

The composer keeps a signature separate from the editable message. A profile is
scoped to the original draft account and its canonical From address. Changing
accounts in the main window never changes that binding. Changing From selects
its profile after a short debounce; it never searches/replaces the user's body
text or appends another signature into that text. Invalid/incomplete From input
withholds the signature. SMTP independently refuses a signature for another From.

## Setup and use

Open **Signature settings…** in the composer, then **Import HTML signature…**.
The selected regular HTML file can reference relative local PNG/JPEG/GIF files
inside its directory, or inline base64 data URIs (`data:image/...;base64,...`).
Data URIs are decoded with the same strict validation and 2 MiB per-image bound
(4 images/4 MiB total) as other assets, and identical sources are stored once.
Parent traversal, symlinks, absolute paths and `file:` URIs are refused. For an
HTML file that references HTTPS images, explicitly
select **Download HTTPS images once during this import** before choosing the
file. That option is off by default. Import and storage run on a worker; no
signature resources are fetched when composing, restoring a draft or sending.

HTTPS acquisition verifies the certificate and hostname, refuses credentials
in URLs and redirects, and has bounded connection/transfer timeouts and response
sizes. It makes direct requests (no proxy/netrc credentials). Download failures
leave the current editor signature available. Repeated references to one image
source are acquired only once per import. The actual professional signature and
its remotely hosted assets have not been accessed during development.

**Include signature for this From identity** changes only this message.
**Clear saved signature for this identity** commits an empty profile; existing
saved drafts keep their own snapshots. Importing another file updates that
identity's profile and the current message. New composers use the current profile.
The native settings dialog previews text and embedded images as thumbnails. The
original table structure, links, allowed inline typography and declared image
sizes are preserved in sanitized HTML for sending; this preview is not a full
HTML table renderer. Exact desktop layout and the actual professional template
remain unverified. The signature is appended after the message body, including
any quoted text already in that body.

## Bounds and HTML handling

`signature_html.c` parses without external DTD/entity loading or network access.
It retains table structures, basic formatting, safe links, dimensions and a
restricted set of inline CSS properties. It removes scripts, stylesheets,
embedded documents, forms, active elements, event handlers, external image/CSS
sources and unsupported attributes. Each image source becomes an internal
`cid:signature-…@eflmail.invalid` reference. SVG is not supported. The signature
contains no local asset paths or remote image dependencies; ordinary hyperlinks
remain hyperlinks. Unsupported styling can change presentation and should be
reviewed before using a professional template.

HTML and derived plain text each have a 256 KiB bound. There are at most four
unique embedded images, at most 2 MiB each and 4 MiB total. Image header dimensions
are bounded to 4096 pixels per edge and four million pixels overall before a
native preview can load them. Regular attachments retain their separate existing
10 MiB limit. Serialized signature snapshots are bounded to 8 MiB; the account
store's existing aggregate draft payload limit still applies.

## Persistence and sending

`signature_profile.c` stores versioned JSON files named by a SHA-256 namespace
of account id and canonical From address. Profiles live in the existing private
application directory, with private regular files. Writes use an exclusive
private temporary file, fsync, atomic rename and directory fsync. Unknown formats,
unsafe permissions and invalid profiles are refused without overwriting their
contents. A write reported as failed after rename may already have reached the
filesystem; reload/check storage before retrying. No automatic retry occurs.

`signature_work.c` copies each account/identity/import request, executes file and
network work off the UI loop and delivers borrowed results on Ecore. Destroying
the owner detaches callbacks and requests cooperative cancellation. A profile
already committed remains committed. Shutdown drains active signature workers.
Save/Send/Restore/New wait while signature preparation is pending. Normal close
waits for preparation, then saves the complete draft. Errors retain the editor.

Draft version 5 stores an immutable signature snapshot separately from the body,
including exact image bytes. Drafts without a signature still use version 4;
versions 1–4 remain readable. Restoring a draft retains its saved signature even
if the configured profile changed. Toggling inclusion on a restored snapshot
never silently substitutes the current profile. A canonical identity change
loads that identity's profile. The durable submission claim includes the complete
signature snapshot, and existing accepted/uncertain replay locks remain intact.

Plain delivery appends the derived signature text with the standard `-- `
separator. HTML delivery places the sanitized signature inside the body. Images
are inline MIME parts in `multipart/related`, within the HTML alternative of
`multipart/alternative`. Regular attachments wrap that structure in
`multipart/mixed`. Bcc remains envelope-only. Both generic SMTP and refreshed
Google OAuth submission build from the same saved signature/body snapshot. The
OAuth reconstruction also retains an ordinary formatted body's HTML alternative.

## Validation

The `signature` suite uses temporary files to cover layout/dimensions,
mailbox normalization, active-content removal, inline base64 data URI import
and deduplication, local/remote resource refusal,
profile restart/account/identity isolation, unsupported-format byte preservation,
private permissions and cancelled saves. `signature-https` uses a local TLS
server and a test-only trust wrapper: explicit acquisition succeeds, a wrong CA,
redirect and oversized image fail, and no request occurs without opt-in.

`signature-ui` exercises two embedded images, account-bound profiles, identity
changes without body loss/duplication, failed import retaining the old signature,
close/save and restoration after a profile update. A held real storage open
verifies main-loop progress and that normal close waits. The SMTP rich fixture
reconstructs related/alternative/mixed payloads and compares decoded image bytes.
The Google end-to-end fixture checks formatted reply, CID signature and ordinary
attachment after token refresh against the journaled snapshot, then checks Sent.

All fixtures use disposable stores, loopback peers and synthetic identities.
Physical Enlightenment interaction, exact HTML preview, importing the actual
professional signature and live-provider delivery are separate acceptance work.
