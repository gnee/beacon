# Layout and account status

Open **☰ Settings** at the top right, then **Layout**, to choose:

- **Three columns**: accounts/folders, message list, reading pane.
- **List above reader**: accounts/folders on the left, message list above the
  reading pane on the right.

The choice applies to every account, including accounts opened later. Changing
layout retains the selected message, its content and an active HTML reader.
Native dividers remain draggable; each account remembers its divider proportions
for each layout during the current run. The layout choice itself is restored
at startup. Reader and pagination buttons use compact native tables, with two
rows in the three-column layout so the panes remain usable at ordinary widths.

Account rows show the account name and cached unread count. A small green dot
means an authenticated, connected account; a red dot means offline or not yet
connected. Click this indicator to connect or disconnect that account; while
connecting, click to cancel. Other accounts keep their state. The saved startup
preference is independent of this temporary switch. Hover the account row for the identity, IMAP server, exact connection
status/error, partial/stale unread count and download availability. Transport
state supplies the dot; a running session alone is not proof of connectivity.
The row owns keyboard focus; its embedded indicator is not an independent tab
stop. This avoids Elementary registering the indicator under a row before the
row exists in its focus manager. Account/folder keyboard navigation remains
available; Saved accounts provides keyboard-accessible Connect/Open offline.
Account information no longer repeats below the main toolbar or above the list.
For restored accounts the shared account tree is the only folder navigation.
The legacy per-account folder list is kept hidden for controller compatibility,
not placed in a second pane: setting a split ratio to zero alone does not remove
its themed minimum width. The message/list-reader area fills the remaining width
in both layouts. The standalone demo/legacy view retains its own folder pane.
Account setup, saved accounts, offline storage policy and layout are grouped in
the settings menu. Registry failures mark the Saved accounts button
and provide their explanation in its tooltip.

View preferences contain only a version and the layout name in `ui.conf`, under
an explicitly selected application data directory or `$XDG_DATA_HOME/eflmail`
(default `~/.local/share/eflmail`). Reading and atomic saving run on a worker.
Rapid changes coalesce to the latest choice; shutdown finishes pending saves.
Missing settings use the stacked layout. Invalid or unsafe settings leave the
view usable and mark **Layout (!)** with an explanatory tooltip. This file
contains no account credentials and does not change the user's EFL theme.

Native regression exercises both orientations across three independent accounts,
retained selection/content, the stored choice after process restart and red/green
status against private authenticated/reconnecting/failing transports. The actual
protected HTML fixture switches layout while rendering and asserts the same job,
content and embed socket. Persistence tests cover missing/invalid settings,
coalesced writes, private permissions, symlink rejection and early cancellation.
Physical desktop review is separate from isolated Xvfb fixture acceptance.
