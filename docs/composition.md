# Composition and reply semantics

Compose opens a native Elementary plain-text editor for the selected account.
The account is displayed and remains bound to that editor when the main account
changes. Reply uses the loaded message's account. If its login is not a usable
email address, an explicit From-address dialog is required. This address is a
user-selected identity; it does not establish provider authorization to send.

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
privacy, reply routing/threading, account races, close/save failures and bounded
quote preparation. No live mail was sent. Physical Enlightenment interaction and
live-provider sending have not been validated by these tests.
