# Tray menu

The persistent icon uses StatusNotifierItem when a host is available, otherwise
XEmbed. With an SNI host, the desktop renders the native **Show / Hide** and
**Quit** menu. Explicit ContextMenu/Activate calls and XEmbed right-click retain
the Elementary fallback menu. XEmbed left-click toggles the main window.
Quit uses the same draft/contact-save barriers as the normal window actions.
A lost tray host restores a hidden window so the application remains reachable.

The SNI menu is exported at `/StatusNotifierItem/menu` as
`com.canonical.dbusmenu`. Layouts use the standard recursive `(ia{sv}av)` shape,
with an array of child variants and an empty array for leaves. Root submenu
metadata, parent/depth queries, requested property/ID filters, typed property
variants and unknown-property errors are handled. Menu request arrays are
bounded. Event parsing supplies actual output pointers for the data variant and
timestamp; only clicked events invoke Show / Hide or Quit.

The wire format follows the [libdbusmenu interface](https://cgit.arctica-project.org/libdbusmenu/tree/libdbusmenu-glib/dbus-menu.xml).
It also matches the layout parser used by
[Enlightenment](https://github.com/Enlightenment/enlightenment/blob/master/src/bin/e_dbusmenu.c).
The previous draft used an incompatible child-count structure, a boolean for a
variant response and NULL Event outputs; those prevent rendering or can crash
when a desktop activates an entry.

Private-bus tests exercise ten layout/property/event/error cases, actual menu
callbacks, independent explicit-menu fallback, no-host behavior and destruction
while registration is pending. XEmbed and native window/draft lifecycle tests
remain separate. They do not operate the user's desktop or mail accounts;
physical Enlightenment acceptance still needs review after relaunch.
