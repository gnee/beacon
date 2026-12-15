# Composition and reply semantics

Compose opens a native Elementary editor for the selected account. The body
accepts a restricted rich-text markup (see below); recipient and subject fields
stay plain. The account is displayed and remains bound to that editor when the
main account changes. Reply uses the loaded message's account. If its login is not a usable
email address, an explicit From-address dialog is required. This address is a
user-selected identity; it does not establish provider authorization to send.

## Rich text

The body editor uses Elementary entry markup restricted by
`eflmail_rich_normalize`: bold `<b>`, italic `<em>`, underline `<link>`,
paragraph `<ps>` and line `<br>` breaks, tabs `<tab>`, and links
`<a href="...">` whose target must be an `http://`, `https://` or `mailto:` URL
without controls or quotes. `<em>` and `<link>` are the tags styled by
Elementary's default theme; the input spellings `<i>`/`<strong>` and
`<u>`/`<underline>` are accepted and canonicalized to them, and generated HTML
still uses standard `<em>`/`<u>`. Both `<ps>` and `<br>` become a single newline in
the plain form stored in drafts and sent by SMTP. Unknown tags are dropped
while their text is kept; entities are canonicalized and text is always
entity-escaped, so pasted HTML or scripts never survive into the message.

The Bold, Italic and Underline buttons toggle their style on the current body
selection and report a status message when nothing is selected. Link… opens a
native dialog accepting an `http`, `https` or `mailto` address: the selected
text becomes the link label, and without a selection the address is inserted as
its own label. Remove link unwraps a selected link. Formatting and links are
refused while the editor is saving, sending or loading a draft. Every change
marks the draft dirty and survives save and restore through draft version 4 (see
[draft storage](drafts.md)). Drafts saved before the `<em>`/`<link>` rename
still load with their older `<i>`/`<u>` spelling and are canonicalized on the
next save.

A body carrying emphasis or links is submitted as `multipart/alternative` with
the plain text first and a generated HTML document second (see
[SMTP submission](smtp-submission.md)); unformatted text is still sent as plain
text only. The HTML is derived from the same canonical markup as the plain body,
so both alternatives always carry the same text and links.

Use Reply in the reading pane, or Reply all and Forward under More. Preparation
runs on a worker using the selected source snapshot. Switching accounts or
closing the main window cancels pending preparation. A completed preparation
never overwrites another open editor and never starts SMTP.

## Recipients

To, Cc and Bcc accept comma- or semicolon-separated mailboxes, including quoted
display names. Submission requires exactly one From address and at least one
recipient, with at most 100 distinct envelope recipients and 16,384 bytes per
address field. Unicode display names and internationalized domains are supported;
domains are converted to ASCII for transport. SMTPUTF8 local parts, address
literals, groups and obsolete mailbox syntax are rejected with an error.
Unfinished recipient input may still be saved as a draft.

Deduplication proceeds through To, Cc, then Bcc. Domain case is normalized;
local-part case is preserved. No alias, plus-address or Gmail dot equivalence is
assumed. Controls and header injection are rejected. Bcc recipients appear only
in the SMTP envelope, never in transmitted message headers. Bcc-only submission
is supported. All recipients must be accepted before DATA; rejection of one
recipient prevents submission to a subset.

Contacts opens the editor account's local contact manager. A visible checkbox
selects its account book or the shared book. Typing two characters in To/Cc/Bcc
shows bounded suggestions; explicitly select one, then Use contact or Enter in
the list. Completion replaces only the current fragment and validates the full
field before insertion. Ambiguous names require a choice. Escape dismisses the
list. Account changes in the main window never rebind the editor's contacts.
See [contacts](contacts.md) for storage, save/close behavior and validation limits.

## Replies and forwards

Reply-To takes precedence over From. Reply all additionally includes the
original To and Cc, excluding the explicit own identity and duplicate addresses.
Replying to one's own sent message targets the original To recipients. Bcc is
never copied. An empty undisclosed-recipient group is allowed in incoming
metadata; malformed or ambiguous routing otherwise requires manual recipient
selection rather than guessing. Automatic replies exceeding the recipient limit
are refused without changing the source.

Replies use validated parent Message-ID and References, falling back to a single
parent In-Reply-To when References is absent. Malformed incoming threading is
omitted with a warning. Chains are bounded to 100 identifiers and 16,384 bytes;
trimming retains the root and newest history. Draft version 2 preserves these
fields across save and restore; version 1 loads without threading fields.

Forward starts a new conversation with empty recipients and no reply threading.
It copies text and visible source metadata without Bcc. Formatting, images and
attachments are not copied; the UI explains this limit. Rich composition belongs
to B4. HTML-only source content is converted to text locally, with no resource
retrieval or script execution. Quote preparation refuses content that cannot fit
the aggregate 8-MiB draft text limit instead of silently truncating it.

## Attachments

Attach file… opens the native Elementary file selector. Selected regular files
are read once into editor-owned memory and listed with name and size; Remove
removes one entry before sending. Symbolic links, directories, FIFOs and other
non-regular files are refused without blocking the interface. The editor accepts
at most 10 files, 8 MiB per file and 10 MiB in total; names are validated UTF-8
of at most 180 bytes and the media type is derived conservatively from the file
extension. Unreadable, oversized or invalid files leave the existing list
unchanged and show an explicit status message. Adding or removing an attachment
marks the draft dirty and enables Save; attachments cannot change while a draft
is saving/restoring or while sending is pending, accepted or uncertain.

File loading runs on a worker; the interface remains responsive while the file
is read. Save, Send, Restore, New and attachment changes wait for completion.
Closing during loading waits for the selected file, then saves the complete
draft before closing. A read failure keeps the editor open with its existing
text and attachments available. Closing never submits the message.

Drafts preserve attachment names, types and exact bytes in version 3 (see
[draft storage](drafts.md)). Generic SMTP and Gmail Send serialize the same
snapshot as `multipart/mixed`: the plain-text body remains a base64 text part and
each attachment becomes a base64 part with a UTF-8 RFC 2231 filename and
`Content-Disposition: attachment`. No local path, credential or external resource
reference is placed in the message. An empty attachment is represented by an
empty base64 body. Drag and drop and clipboard attachment creation remain B8
conveniences; this increment only uses the native file selector.

## Signatures

Signature settings imports a local HTML file for the original draft account and
current From identity. Relative local images are copied once; HTTPS images need
explicit download opt-in. The native dialog previews text and images; the table
HTML, links and declared image dimensions are retained for sending. Inclusion is
per message. Signature state stays separate from body edits, and draft v5 saves
its immutable snapshot. Identity changes never rewrite body text or duplicate
signatures. Generic SMTP and Google OAuth carry embedded CID images, including
with regular attachments. See [signatures](signatures.md) for setup, constraints,
restore behavior and the remaining physical-desktop/template acceptance.

## Saving and submission

Save draft, Restore and New use account-isolated durable storage. Normal close
saves modified text first; failed saves leave the editor available. There is no
periodic autosave, so abrupt termination may lose edits since the latest save.
See [draft storage](drafts.md) for recovery, cache retention and worker boundaries.
Final background/explicit Quit integration remains later work.

An explicit generic Send validates and saves an immutable snapshot before
starting SMTP. Changes to text or sending permission before that save completes
cancel the unsent intent. Pending or uncertain sending state cannot be cleared
by Restore or New. Restoring a saved draft never sends. SMTP acceptance does not
prove delivery; an ambiguous post-DATA disconnect never triggers automatic retry.
The durable attempt journal now also blocks accepted, uncertain and interrupted
submissions after reopening the editor or restarting. A failed attempt/outcome
write fails closed; only durable rejection permits an explicit retry. The wire
Message-ID is bound to the committed attempt. See [SMTP submission](smtp-submission.md).
Gmail Send renews the original editor account's protected grant before the journal
claim and uses verified-TLS XOAUTH2. Refresh, identity or expiry failures never
submit. Check Sent explicitly loads the same account's unique special-use folder;
Gmail stores the copy and the app never appends another. Offline/account change/
close cancels pending refresh. Real-provider acceptance remains separate.

## Verification limits

Acceptance uses synthetic messages, temporary account stores, loopback SMTP sinks
and native EFL interaction tests under Xvfb. It covers restart recovery, recipient
privacy, reply routing/threading, account races, close/save failures, bounded
quote preparation and attachment add/remove/save/restore/send. The wire checks
reconstruct multipart messages and compare exact attachment bytes. No live mail
was sent. Physical Enlightenment interaction and live-provider sending have not
been validated by these tests.
