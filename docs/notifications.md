# New-mail notifications (C3 foundation)

`src/notify.[ch]` is a self-contained gate and transport for new-mail
notifications. It is not yet wired into the connection/UI hooks: that
integration is a separate, agreed change. This document describes the module
that the desktop acceptance checklist exercises in C3.

## Identity and duplicate suppression

The caller supplies:

- the stable storage account id and an optional human label;
- the canonical mailbox name;
- `UIDVALIDITY` and the decimal `UID`;
- an optional `Message-ID`, used as identity only when the provider has no UID;
- sender and subject display text.

The persistent key is a SHA-256 over
`account, mailbox, UIDVALIDITY, uid|message-id`. One message therefore notifies
at most once per mailbox generation, even across restarts, reconnects or
repeat synchronization passes. `UIDVALIDITY` changes deliberately create a new
identity because the provider renumbered the mailbox.

Initial synchronization and historical backfill must call
`eflmail_notify_arrival(..., initial_sync = 1, ...)`: the message is recorded
but nothing is displayed. A genuinely new message during an established
session uses `initial_sync = 0`.

## Bounded persistent history

The history lives in `notifications.seen` inside the caller's existing private
state directory:

- 64 hex characters per key, newest last;
- at most `EFLMAIL_NOTIFY_SEEN_MAX` keys (default 4096, about 270 KiB);
- header `eflmail-notify 1` for format/version checking;
- written with `O_EXCL`, `0600`, `fsync` and atomic `rename`;
- rejected on load when the directory or file is not owned by the user, is
  group/world accessible, is a symlink, has multiple hard links, contains NUL
  bytes, exceeds 512 KiB or does not match the documented shape.

Eviction is oldest-first. A delivery failure still records the key, so a broken
notification service cannot create a retry storm on every synchronization.

## Delivery

The default transport is the freedesktop.org notification service over the
session bus (Eldbus):

- `Notify` with app name `eflmail`, icon `mail-unread`;
- summary is the sender, body identifies the subject and account;
- a single `default` action labelled `Open`;
- `suppress-sound` and `desktop-entry=eflmail` hints, `timeout = -1`;
- no message body, attachment, network fetch, image or sound is involved.

`ActionInvoked` invokes the supplied open callback with the original account,
mailbox and UID (or Message-ID when no UID exists). `NotificationClosed`
releases the pending entry. Strings are made valid UTF-8, control characters
are replaced by spaces and lengths are bounded.

When no session-bus address is available, delivery fails explicitly and
`eflmail_notify_arrival` returns `-1`; the identity stays recorded. The module
never tries to start a notification daemon.

`eflmail_notify_set_deliver` replaces the transport for tests or an embedding
host. Calls must run from the Ecore main loop because Eldbus replies and
signals are dispatched there.

## Callback and threading

`eflmail_notify_arrival` is intended to be called from the application's Ecore
main loop with already-parsed message metadata. It does no network I/O and no
blocking read of message content; the only file I/O is the bounded local
history update. The open callback is likewise invoked on the main loop.

## Validation

Synthetic tests only: no real account, message, sound or desktop notification.

- `notify`: identity semantics per mailbox/UIDVALIDITY/UID, Message-ID
  fallback, initial-sync suppression, invalid input, failure recording,
  permissions and corrupt/symlink history rejection, reopen persistence.
- `notify-bounded`: oldest-first eviction at the history bound and the same
  behavior after restart.
- `notify-dbus`: a mock `org.freedesktop.Notifications` service on a private
  `dbus-run-session` bus checks the exact `Notify` arguments, hints and
  timeout, then emits `ActionInvoked`; the C process must report the expected
  open callback and the duplicate/initial-sync suppression. The test refuses
  to use the real desktop session bus.

`notify.c` is not yet part of the application executable; the raccordement to
the mailbox/connection flow and the physical Enlightenment acceptance remain
open.
