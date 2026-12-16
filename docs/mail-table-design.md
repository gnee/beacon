# Message table and action icons

User request (2026-12-16): attachment presence, subject, read/unread,
correspondent, date; add native theme icons, taking EDI as a visual reference.

Use native Elementary widgets and a virtualized genlist with its installed full
item style. Header and rows share a proportional five-column grid. Static row
content must pass pointer events to the selectable list item; keyboard selection
and on-demand body retrieval must remain intact. Long text ellipsizes within the
existing viewport. Show a distinct unknown attachment state until metadata is
known rather than claiming a message has no attachments.

Use mail-attachment, mail-read and mail-unread icons from the current theme.
Actions retain text plus appropriate standard icons (compose, reply, forward,
search, refresh, calendar, accounts). Preserve the user's theme configuration.
No copied EDI assets or additional GUI toolkit is needed. The installed default
EFL theme contains these icons and full genlist groups.

Correspondent means From for received folders and To for Sent, including offline
views. Attachment presence should come from bounded MIME metadata (BODYSTRUCTURE)
or a decoded cached body; never download every body merely for the icon. Agree
backend ownership and persistence fields with OpenCode before changing shared
IMAP/storage modules. Proposed fields are recipient/to and attachment_state
(-1 unknown, 0 absent, 1 present), with persistent folder roles.

The native mail list now sits above the reading pane, beside the account tree.
The horizontal divider changes the space given to list/reader. Both header and
rows use the same five proportional columns, in the requested order. Unread
messages use bold subject/correspondent text as well as a status icon. Dates use
local time, with the original header value preserved in the row tooltip. Long
subject/correspondent values ellipsize. Header cells are descriptive, not sorting
controls. The bounded 50-message page and lazy body retrieval are unchanged.

Row tooltips retain complete subject/correspondent/date and per-message cache
availability. Opening a message does not implicitly mark it read. Cached body
decoding updates its attachment indicator; unavailable metadata is visibly
unknown. Metadata for messages that have not been opened and Sent recipients
remain the separately coordinated backend delivery; do not infer attachments
from a multipart content type or a filename-like subject.

Icons also appear on account/folder rows and key compose, reply, forward, search,
reload, calendar, contacts, draft and attachment actions. Labels survive absent
theme icons. Repeated state refreshes reuse a matching action icon. No icon theme
or global user preference is changed. Synchronization/cache/unread summaries share one compact
row with complete tooltips, and the window status sits below the toolbar.

Automated native coverage includes geometry/escaping, local dates, fallback icons,
all five click targets, Down/Return selection, virtualized scrolling and a narrow
window with a long subject. Window resize tests wait for actual canvas rendering;
fixed timer delays were insufficient in the isolated headless WM. Multi-account
restart fixtures assert five cells and attachment state from the cached body.
Synthetic wide/narrow and multi-account screenshots were inspected under Xvfb;
actual Enlightenment review remains separate acceptance.

Implementation: src/ui_mail_table.c/.h, src/ui_icons.h, main mail view hooks,
compose/calendar/contact actions. No real mail or provider credential access is
needed to validate the widgets.

Rows have a common fixed height, so the genlist uses homogeneous sizing. This
keeps off-screen content virtualized instead of constructing a full set of label
and icon widgets just to measure each item. A 10,000-message history regression
caught the cost without this setting; after the correction it completes in
19.24s (baseline19.33s) with its original memory/deadline limits. The widget
fixture also bounds content creation before scrolling.

The table starts at45% of the vertical split. Status summaries share one row,
leaving enough room for both the message table and the reading/attachment panes.
The embedded HTML link/image-consent and attachment-save scenarios pass with
this layout; the earlier62% table split left too little reading space.
