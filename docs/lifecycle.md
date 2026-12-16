# Background lifecycle: tray icon, relaunch and quit (C4)

`src/single_instance.[ch]`, `src/tray.[ch]`, `src/ui_tray.inc` and the
`src/main.c` wiring give the application a Thunderbird-like lifecycle: closing
the window keeps reception running, relaunching activates the running instance,
and only an explicit Quit ends the process.

## Single instance

`eflmail_instance_start(application, display, activate, data, &instance, error)`
is called once from `src/main.c`, before any window exists. Ownership is an
abstract Unix socket named from the application name, the user id and a hash of
the display, so different users and different sessions never collide, and a
crash leaves no stale lock file behind.

- Return `1` with `*instance` set: this process owns the session.
- Return `0`: an instance was already running, one activation request was
  written and the launcher exits without opening a window.
- Return `-1`: invalid arguments or a local socket failure; the error is a
  `malloc`'d string owned by the caller and the launcher fails.

If the owner is still between `bind()` and `listen()`, the launcher retries the
activation for about 100 ms before reporting failure. The activation handler is
an Ecore fd handler, so it runs on the main loop; it accepts, reads one request
and calls `eflmail_ui_activate()`, which shows, de-iconifies, raises and
activates the existing window. The handler must not free the instance object.

The gate lives in `src/main.c`, so the UI test binaries — which call
`eflmail_ui_run()` directly — are unaffected and can still run in parallel.

## Tray icon

`src/tray.c` speaks two transports, chosen automatically:

- **StatusNotifierItem** (default): when `DBUS_SESSION_BUS_ADDRESS` is set and
  the session has an `org.kde.StatusNotifierWatcher` whose
  `IsStatusNotifierHostRegistered` is true, the icon is registered on the
  session bus at `/StatusNotifierItem` under the name
  `org.kde.StatusNotifierItem.eflmail-<pid>`. Properties expose Id, Category,
  Title, Status, `IconName=mail-unread` and a 24x24 locally drawn envelope as
  `IconPixmap`; `Menu` is the documented `/NO_DBUSMENU` sentinel because right
  click is served by the `ContextMenu(x,y)` method, which opens the same
  Elementary menu at the pointer. `Activate` and `SecondaryActivate` open the
  same menu (Enlightenment triggers Activate on left click; the host
  forwards the event coordinates). The watcher's owner is monitored: when it disappears the tray
  reports the loss. Unanswered name, host-check and registration requests keep
  their `Eldbus_Pending` handles and are cancelled on free, so the shared
  session connection can never dispatch into freed state.
- **XEmbed fallback**: for managers without StatusNotifier support, the
  freedesktop.org XEmbed protocol with Xlib: selection owner of
  `_NET_SYSTEM_TRAY_S<screen>`, 22x22 override-redirect window,
  `_XEMBED_INFO`, `SYSTEM_TRAY_REQUEST_DOCK`, and `ButtonPress`/`Expose` from
  an Ecore fd handler. Left click toggles the window, other buttons open the
  menu. The envelope is drawn in place: no theme, icon file, network access,
  image download or sound is involved.

`EFLMAIL_TRAY_XEMBED=1` forces the XEmbed transport (test fixture support).
When no transport can show an icon — no session bus watcher with a registered
host and no XEmbed manager — `eflmail_tray_new()` reports the failure (or the
closed callback fires), the reason is logged on stderr, and closing the window
keeps its plain quit behaviour so the application is never unreachable.

On the XEmbed transport a left click toggles the window and other buttons
open the menu; on StatusNotifierItem every click opens the menu (a right
click on the shelf gadget may still be consumed by the desktop itself, which
would require a dbusmenu implementation to override). The menu offers
`Show`/`Hide` and `Quit` and closes on selection or focus loss. If the tray
manager or watcher disappears, the window is shown again and the next close
ends the application rather than hiding a process that can no longer be
reached.

## Close, hide and quit

`main_close_requested()` keeps the existing order of safeguards: a pending
contact editor and a pending composer answer the close request first, so drafts
are saved before the main window is hidden or deleted. With a tray icon
available the window is then hidden and reception continues; otherwise it is
deleted.

An explicit Quit sets `quitting`, then follows the same barriers. A failed draft
or contact save keeps the window open and clears `quitting`, so the next close
hides again and a relaunch can still raise the window. After the main window is
really deleted nothing can raise it any more.

## Validation

Synthetic tests only: no real account, message, credential or desktop session.

- `single-instance`: primary/second launcher, activation delivery, an
  independent display, ownership after release, invalid arguments.
- `tray`: a fake tray manager under Xvfb; the dock request, `_XEMBED_INFO`,
  embedding state, left-click toggle, context-menu coordinates, manager loss
  and the missing-manager fallback are checked.
- `tray-sni`: a mock `org.kde.StatusNotifierWatcher` on a private
  `dbus-run-session` bus in three modes: full registration (the host reads all
  item properties including the 24x24 pixmap and the `/NO_DBUSMENU` sentinel,
  then triggers `ContextMenu(640,401)` and `Activate`), a watcher without a
  registered host (the item must fall back without registering and report the
  loss), and a registration freed before its delayed reply (no dispatch into
  freed state). The test refuses the real desktop bus and unsets the X
  display, so the fallback cannot dock into a real session.
- `lifecycle-ui` / `lifecycle-fallback-ui`: hide on close, activation, tray
  menu, aborted quit (contact and draft barriers), manager loss, explicit Quit,
  and the no-tray close-then-quit path.

`meson test -C build` runs green with the new suites. ASan/UBSan pass for all
three suites; leak detection is off for the two suites that start Ecore,
because EFL itself reports allocations at `ecore_init()`/first loop iteration —
none of the reports contains a frame from `single_instance.c` or `tray.c`.

## Multi-account integration (C1/C2 merge)

With the concurrent account sessions merged, the lifecycle state lives on the
primary context only, per `docs/sessions.md`:

- tray, tray menu, `quitting` and `tray_lost` belong to `primary_app`; the raw
  tray and Ecore fd callbacks never follow `current_app`, so they cannot write
  tray state onto a hidden account's context;
- `eflmail_ui_activate()` always raises the primary window, from the
  single-instance callback or the tray menu, whatever account was focused;
- `main_close_requested()` takes the root decision first — with a tray icon it
  hides the primary window and reception continues — and only then hands over
  to `multi_close_requested()`, which walks every account-owned contact and
  compose window through the existing save barriers before the primary window
  is deleted;
- a refused draft or contact save clears the root `quitting` flag even when the
  editor belongs to a hidden account, so the next close hides again;
- `window_deleted()` sets the root quitting flag and closes the tray menu once,
  then per-view cleanup runs for every account.

## Open items

- Real Enlightenment acceptance: tray presence, menu, hidden reception, relaunch
  activation and notification integration on the actual desktop, including the
  combined C1/C4 checks from `docs/sessions.md` (activation while another
  account is selected, hidden reception, quit with an unsaved editor on a
  hidden account).
- Automatic session startup is deliberately not implemented.
- `main.c`'s single-instance wiring is compiled but not exercised by a test;
  the UI tests enter through `eflmail_ui_run()`.
