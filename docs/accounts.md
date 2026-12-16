# Saved accounts and startup

Normal startup restores up to eight configured accounts into a persistent left
sidebar. Each account expands into its own folders. Selecting one changes the
visible mail view; other enabled sessions keep receiving mail independently.
The last selected account is remembered. A new empty installation retains the
**Ajouter un compte** welcome; samples require `--demo`.

Open the **☰ Settings** menu at the top right. Use **Add/configure…** to enter an email address and password. Server settings
are detected automatically; see [account-setup.md](account-setup.md). Google uses
its existing browser authorization. Opening an existing configuration remains
available under Advanced settings.

In **Saved accounts…**, select an account and choose **Open offline** or
**Connect**. The choice is retained per account. The startup reconnect option
applies to the selected registry row, independently of other accounts. Newly registered accounts connect at startup by default. Existing explicit
startup preferences, including offline, are retained; accounts without a stored
preference also default to online. The startup checkbox in Saved accounts lets
you change this per account. A generic registration interrupted before its final
selection is committed stays offline until configured again. Clicking an account’s green/red indicator switches
its current connection without changing its startup preference. A connecting
account can be cancelled with the same button. Offline accounts open
cached folders without loading a password or Google grant. Editors keep their
original sending identity even when another account becomes visible.

Account unread totals describe cached folders only. Their labels and tooltips
explicitly identify partial or stale data; they are not whole-server counts.
Folder names from LIST are retained independently of downloaded messages. An
unvisited folder can therefore remain visible offline, with a not-downloaded
message instead of another folder's old rows. Inventory is bounded to 512 names
per account; account views and transports are bounded to eight.

Google connection reuses its protected Secret Service grant, without address
re-entry. Missing or revoked authorization leaves cached mail available and asks
for sign-in only on the affected account. Other sessions continue.

Generic profiles are read on a worker. Restore requires a regular file owned by
the current user, inaccessible to group/others, at most 1 MiB, and not a symlink.
Username, servers, ports and TLS settings must match the registered identity.
Missing, unsafe or changed profiles leave cached mail available with an error.
Older path-hash-only accounts need their configuration opened once to register
its path. Restoration never guesses a password from `EFLMAIL_PASSWORD`.
Passwords are not stored in the account registry; generic credentials remain in
the private profile. The wizard creates an application-owned profile and can
update its password without creating a duplicate account.

Transient transport failures use bounded exponential retries, including failures
before the first successful login. Authentication and certificate rejection need
explicit correction; they do not retry indefinitely. No message is sent merely
by restoring or connecting an account, and no uncertain submission is replayed.

For recovery, `EFLMAIL_CONCURRENT_ACCOUNTS=0 build/eflmail` retains the earlier
single-account UI. `EFLMAIL_RESTORE_ACCOUNTS=0` skips registry restoration entirely.
Neither override deletes saved data. Legacy synthetic fixtures use the earlier
mode; the multi-account and wizard suites explicitly enable concurrent mode.

Schema 9 adds a transactional folder inventory to schema 8's account preferences
and selected-account reference. Migration preserves cached messages, drafts and
submission guards. See [sessions.md](sessions.md) for transport ownership and
local validation. Physical-desktop and live-account acceptance remain separate.

Mailbox labels are decoded from IMAP modified UTF-7 for display, including Sent
names such as `envoy&AOk-s`. The exact server name remains the protocol and cache
key. Malformed names are displayed unchanged and markup is escaped. See
[RFC 3501 section 5.1.3](https://www.rfc-editor.org/rfc/rfc3501.html#section-5.1.3).
