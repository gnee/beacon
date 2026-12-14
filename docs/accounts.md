# Saved accounts and startup (C1a)

Normal startup lists saved accounts without reading their credentials or opening
a network connection. If an account was previously selected, it opens its cached
folders and messages automatically. Otherwise **Saved accounts** offers the
existing registry, including accounts created before this feature. A new empty
installation retains the **Ajouter un compte** welcome; samples require `--demo`.

In **Saved accounts…**, select an account and choose **Open offline** or
**Connect**. The last choice survives restart. **Reconnect selected account at
startup** enables automatic connection for that selected account; it defaults
to off. Selecting this option also remembers the selected account. **First** and
**More** page through the registry; **Add/configure…** opens account setup.
Only one account session is active in C1a. Concurrent sessions and expandable
per-account folder trees remain C1b. Open editors retain their original sending
identity when the displayed account changes.

Google connection reuses its protected Secret Service grant, with no email
re-entry. Listing accounts and reading cached mail never load the grant. Missing
or revoked authorization leaves cached mail available and reports the need to
sign in again. Account metadata and other saved accounts are retained.

For generic IMAP, opening a configuration explicitly records its absolute path
alongside the existing account identity. Earlier versions stored only a path
hash: those accounts remain visible offline, but need their configuration opened
once to register the path. Restore and Reconnect read the file on a worker and
require a regular file owned by the current user, inaccessible to group/others,
at most 1 MiB, and not a symlink. The username, servers, ports and TLS settings
must match the registered identity. Missing, unsafe or changed profiles leave
cached mail available; open the intended configuration explicitly to update it.
Restoration does not guess a password from `EFLMAIL_PASSWORD`. A profile without
a password requires explicit configuration. Passwords are never copied into
the account registry; generic credentials remain in the user's configuration.

Network connection errors appear in the existing connection status. Cached
data remains stored and can be reopened through **Open offline**.

For recovery, `EFLMAIL_RESTORE_ACCOUNTS=0 build/eflmail` skips the registry UI and
automatic restoration without deleting anything. Explicit configuration and
Google setup remain accessible. Automated legacy UI fixtures use this override;
the restoration suite enables the feature in private stores and keyrings.

Storage schema 8 adds account preferences and one selected-account reference.
Migration is transactional and preserves cached mail, drafts and submission
guards. Neither startup nor restoring a draft submits a message.

Local C1a acceptance (2026-12-14): account-store/worker tests and the ten native
restart/offline/reconnect/unavailable-grant workflows pass, and the final full
regression passes **76/76**, exit 0. Tests use private Xvfb displays, stores and
keyrings; no live grant, profile or account was read, and physical-desktop
restart acceptance remains pending. Concurrent sessions and per-account trees
remain C1b.
