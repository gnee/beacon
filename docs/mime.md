# MIME reading and attachments

A6 extends the existing C decoder on Ecore workers; IMAP still uses Ecore.
No external MIME package is installed. Nested mixed/alternative/related bodies
preserve plain text, HTML, binary attachments and Content-ID resources. Base64
and quoted-printable are strict; text charsets use iconv without transliteration.
RFC2047 names and RFC2231 extended/continued filenames are supported.
NUL-bearing text encodings such as UTF-16 are currently rejected explicitly;
iconv support is not a claim that every possible MIME charset is accepted. Unknown
charsets, incomplete multipart boundaries and malformed encodings are explicit
errors. Encrypted/signed content is not decrypted or signature-verified;
message/rfc822 is an attachment, not an implicitly opened nested message.

Ordinary BODY.PEEK retrieval now requests at most **4 MiB plus one sentinel**.
Messages beyond that limit are unavailable, never saved as partial bodies.
**Retrieve larger message** explicitly permits a complete body up to **64 MiB**,
including attachments, for that selected message. The cache uses complete raw
RFC822 data and its declared-size check. Protected policy does not bypass this
retrieval limit automatically. A larger body requires this explicit action.

Other hard bounds: 128 MIME parts, 16 nested multipart levels, 64 KiB headers per
part, 64 MiB aggregate decoded binary data, 8 MiB decoded text per representation.
A violation produces an error; no malformed partial model is exposed. Whole raw
messages retained in the cache can be decoded again after parser improvements.
The IMAP parser grows its bounded buffer on demand rather than allocating its
maximum up front. One large content model is retained for reading; eight cache entries may retain
small content models up to 1 MiB each. Large text clears prior text entries.

B0's first increment shows attachment rows directly below the message in an
adjustable reading-pane split, including embedded images. Rows show name, type,
size and that payload bytes are loaded locally; this does not alone promise a
persistent offline copy (message cache markers remain separate). Attachments
toggles the inline list; no model/attachments collapse the area. The previous
separate-list code remains a fallback when no inline host is available.
Save chooses an explicit destination. Names are decoded, reduced
to a basename and stripped of control/path characters. Writes run on a worker,
create a private 0600 file exclusively, refuse overwrite and symlinks, and remove
failed partial files. Save and open is a separate explicit choice: the chooser
title explains that the external application is outside mail protections. The
system handler is launched asynchronously only after a successful complete save.
Nothing is auto-opened or executed when selecting a message or attachment.

## Inline previews for ordinary image attachments

Referenced `multipart/related` images (`Content-ID`) were already rendered by
the protected HTML surface. The reader now also appends ordinary raster image
attachments that are not referenced by the message HTML: PNG, JPEG, GIF, WebP
and AVIF, at most 16 images, 8 MiB each and 32 MiB in total. The generated
section is built locally from the decoded MIME bytes, uses a safe synthetic
`cid:` when the part has no Content-ID, escapes the filename and keeps the
existing sandbox/CSP. No URL, external application or active content is
introduced.

Plain-text (or attachment-only) messages with a previewable image get the same
protected HTML view; ordinary text without images keeps the native EFL reader.
SVG is deliberately excluded because it can contain active content. PDF and
office documents are not embedded: they still require the explicit save/open
path and its external-application warning. Images with sender-supplied,
HTML-unsafe Content-IDs are shown through a generated local CID.

Tests cover the selection limits, referenced-image suppression, filename
escaping, unsafe CIDs, empty/oversized images, end-to-end MIME parsing and the
existing MIME reader UI with a non-referenced image attachment. This is a
synthetic/tested increment; physical desktop inspection of a real message with
many image attachments remains part of the acceptance checklist.

Synthetic tests cover parser bounds/malformed inputs, binary bytes, CID resources,
encoding/filename decoding, private exclusive saves and symlink refusal. The UI
fixture opens cached MIME without a connection, interacts with the attachment
inline rows and native file chooser, saves bytes on a worker, refuses overwrite and clears
attachment controls on message change. A separate loopback test exercises the
4 MiB rejection followed by explicit larger retrieval. Desktop screenshot:
`/tmp/eflmail-b0-verified/mime-attachments-inline.png` (inspected actual-desktop
synthetic validation artifact). Headless MIME UI/opener tests run under Xvfb
with a fixture-only minimal WM: without WM_STATE, EFL considers windows withdrawn
and leaves layouts unallocated. The same binary comparison isolated that cause.
The fixture refuses an already managed display; no user/global WM settings change.
A separate isolated GIO registry test verifies one explicit Save and open dispatch
to a private recorder with the exact selected synthetic file. Installed user
applications remain untested. Subsequent user-assisted Gmail checks passed
selected real-message plain/HTML reading and attachment listing/save. This does
not cover every MIME structure or independently compare saved attachment bytes.
HTML layout/network evidence and user-assisted desktop validation are documented
in [Protected HTML reading](html-reader.md); exposing HTML data alone is not
layout validation.
