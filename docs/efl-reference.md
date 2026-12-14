# EFL reference for eflmail

Local target: EFL / Elementary / Ecore / Ecore_Con / Evas **1.29.0**.
The application currently uses the **Elementary legacy C API**. Stay consistent
with this API family; do not infer a function name from GTK, Qt or Unified EFL.
This reference is project context, not a change to the model's trained knowledge.

## First use the compiled example

`examples/efl-ui-reference.c` demonstrates a folder list, a virtualized message
list, a reading entry, a status label, and resizable panes. It is standalone;
reuse a relevant pattern rather than replacing the application with the example.

Verified locally on 2026-12-11: compilation with `-Wall -Wextra -Werror` exited
0; the reference mapped a 1000 x 600 window under Xvfb; sending WM_DELETE_WINDOW
closed the application with exit code 0. This validates the reference patterns,
not the separate eflmail implementation or its remaining PLAN.md milestones.

Compile from the project root:

```sh
cc -std=gnu11 -Wall -Wextra -Werror examples/efl-ui-reference.c \
  -o /tmp/efl-ui-reference $(pkg-config --cflags --libs elementary)
```

## API map for the next UI milestone

| Need | Existing legacy API | Installed header under `/usr/include/elementary-1/` |
| --- | --- | --- |
| Window | `elm_win_util_standard_add`, `elm_win_autodel_set` | `elm_win_legacy.h` |
| Entry point / event loop | `elm_main`, `ELM_MAIN()`, `elm_run`, `elm_exit` | `elm_general.h` |
| Show / resize / delete an object | `evas_object_show`, `evas_object_resize`, `evas_object_del` | Evas headers, included by `Elementary.h` |
| Main growing child | `elm_win_resize_object_add(win, child)` with a real child | `elm_win_legacy.h` |
| Growing/filling layout | `evas_object_size_hint_weight_set`, `evas_object_size_hint_align_set` | Evas headers |
| Box | `elm_box_add`, `elm_box_pack_end` | `elm_box_legacy.h`, `elm_box_eo.legacy.h` |
| Resizable split | `elm_panes_add`, `elm_panes_content_left_size_set` | `elm_panes_legacy.h` |
| Split contents | `elm_object_part_content_set(panes, "left", child)` and `"right"` | `elm_object.h` |
| Small folder list | `elm_list_add`, `elm_list_item_append`, `elm_list_go` | `elm_list_legacy.h`, `elm_list_eo.legacy.h` |
| Virtualized message list | `elm_genlist_add`, `elm_genlist_item_append` | `elm_genlist_legacy.h`, `elm_genlist_eo.legacy.h` |
| Genlist class | `elm_genlist_item_class_new`, `.func.text_get`, `elm_genlist_item_class_free` | `elm_genlist_common.h` |
| Read-only message view | `elm_entry_add`, `elm_entry_editable_set`, `elm_entry_scrollable_set`, `elm_entry_entry_set` | `elm_entry_legacy.h`, `elm_entry_eo.legacy.h` |
| Text / button / status | `elm_label_add`, `elm_button_add`, `elm_object_text_set` | widget legacy headers; `elm_object.h` |
| Widget callback | `evas_object_smart_callback_add` | Evas headers |

## Avoid the searches that previously stalled the agent

- Use `elm_panes_*`, not guessed `elm_paned_*` functions. Put children in its
  named parts with `elm_object_part_content_set`; do not invent `elm_panes_content_set`.
- A status area can be an `elm_label` packed into a box. Do not keep searching
  for `elm_statusbar_*`.
- Show widgets with `evas_object_show`, not guessed `elm_show` or
  `elm_object_show` functions.
- Many declarations are in `*_eo.legacy.h`, not only `*_legacy.h`.
  A function can also be a macro: `elm_object_text_set` is defined in
  `elm_object.h`. Searching only for lines beginning `EAPI` misses it.
- Read one relevant declaration range; do not recursively dump all installed
  headers. Compile the next small change to resolve actual API errors.

## Ownership and behavior

- Genlist text callbacks return an allocated string; `strdup` is appropriate
  for a string that Elementary will free. Never return a string literal there.
- Keep item data alive until item removal. Add a deletion callback if items own
  heap data. Releasing the item-class reference does not release application data.
- Show children and set both weight and alignment hints when they must expand.
- For an application that exits after its last window closes, set
  `ELM_POLICY_QUIT_LAST_WINDOW_CLOSED`; autodel alone describes window deletion.
- Entry text uses markup. Escape untrusted message text using the relevant
  text-to-markup conversion before inserting it; static demo markup is not a
  safe model for rendering arbitrary email.
- Widget callbacks execute on the UI loop. Keep network I/O asynchronous and
  bound the parsing work done in a single callback.

## Official references: read the relevant section only

- Legacy overview: https://www.enlightenment.org/develop/legacy/start
- Panes: https://www.enlightenment.org/develop/legacy/tutorial/panes_tutorial
- Genlist setup: https://www.enlightenment.org/develop/legacy/tutorial/genlist/set-up
- Basic widgets: https://www.enlightenment.org/develop/legacy/tutorial/basic_tutorial
- Upstream examples: https://git.enlightenment.org/enlightenment/efl/src/branch/master/src/examples/elementary

The main `/develop/tutorials/c/` tutorials target the Unified API. Use legacy
examples for this project and confirm availability against the installed 1.29
headers and a compiler before adopting code from another API family or version.

`elementary_test` is also installed on this machine and provides an interactive
widget gallery for a human to inspect when a visual behavior is unclear.

## Genlist initialization and headless realization

B0 exposed an important distinction: load the initial message independently,
then select its Genlist row on the `realized` callback. Selecting a freshly
appended unrealized row can request an unregistered focus-manager node on the
installed EFL build. Preserve normal user selection callbacks, cancel pending
initial selection before clearing rows, and do not hide focus diagnostics.
The MIME UI regression observes matching logs and checks actual selected state.

Xvfb supplies a display server, not a window manager. With no WM_STATE, EFL may
keep its window withdrawn and leave its entire layout unallocated. The same
binary passed with normal managed state; changing rendering backend alone did
not fix it. The fixture-only manager handles mapping/configuration and refuses
an existing WM; it does not change the user's Enlightenment configuration:

```sh
xvfb-run -a python3 src/tests/test_x11_ui.py build/headless_wm build/test_mime_ui
```

This supports deterministic widget interaction checks, not a substitute for
actual-desktop rendering inspection or user-assisted live-account validation.

## Protected HTML surface and child ownership

B0 keeps reader chrome in Elementary and only the WebKit surface in a separate
X11 plug. A native slot must follow the actual allocated Evas rectangle; handle
XEmbed focus and child configure requests without forwarding arbitrary windows.
Hide/destroy the slot before showing an EFL popup or switching models.

The installed Elementary/GLib combination showed competing child reapers:
2/100 minimal synthetic subprocesses were reported by ECORE_EXE_EVENT_DEL and
then failed GLib waitid(ECHILD). Do not fix this by overriding global signal
handlers or accepting unknown exit status. The HTML launch path now uses
posix_spawn registered on the Ecore loop, one exit-status owner, bounded worker
IPC and pidfd cancellation. Drain cancelled workers before shutting Ecore down.
The protocol/environment and parent-driven lifecycle regressions cover this
boundary; WebKit content restrictions remain in the isolated renderer.
