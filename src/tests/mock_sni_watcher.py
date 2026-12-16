#!/usr/bin/env python3
"""Minimal org.kde.StatusNotifierWatcher for the synthetic tray test.

Modes (MOCK_SNI_MODE):
- full:      host registered; after registration the host reads the item's
             properties, then reads dbusmenu and activates its entries.
- fallback:  host calls ContextMenu(640,401) and Activate explicitly.
- nohost:    watcher present but IsStatusNotifierHostRegistered is false; the
             item must fall back without ever calling RegisterStatusNotifierItem.
- latefree:  host registered but the Register reply is delayed, so the item can
             be freed before the reply arrives.
"""
import json
import os
import sys

import gi

gi.require_version("Gio", "2.0")
from gi.repository import Gio, GLib  # noqa: E402

PATH = "/StatusNotifierWatcher"
INTERFACE = "org.kde.StatusNotifierWatcher"
ITEM_PATH = "/StatusNotifierItem"
ITEM_INTERFACE = "org.kde.StatusNotifierItem"
MODE = os.environ.get("MOCK_SNI_MODE", "full")
record_path = os.environ["MOCK_SNI_RECORD"]
ready_path = os.environ["MOCK_SNI_READY"]
record = {"mode": MODE, "register_calls": [], "host_checks": 0, "getall": None,
          "menu": None, "activate": 0}
loop = GLib.MainLoop()


def write_record():
    temporary = record_path + ".tmp"
    with open(temporary, "w", encoding="utf-8") as stream:
        json.dump(record, stream, ensure_ascii=False)
    os.replace(temporary, record_path)


def read_item(connection, name, method, arguments, callback):
    def done(connection, result):
        if callback is None:
            return
        try:
            value = connection.call_finish(result)
            callback(connection, value)
        except GLib.Error as error:
            record["error"] = str(error)
            write_record()
    connection.call(name, ITEM_PATH, ITEM_INTERFACE, method,
                    GLib.Variant(arguments[0], arguments[1]) if arguments else None,
                    None, Gio.DBusCallFlags.NONE, 5000, None, done)


def probe_menu(connection, item_name, menu_path):
    def on_layout(connection, result):
        try:
            value = connection.call_finish(result)
        except GLib.Error as error:
            record["error"] = "GetLayout: %s" % error
            write_record()
            return
        try:
            assert value.get_type_string() == "(u(ia{sv}av))"
            root = value.get_child_value(1)
            assert root.get_child_value(0).get_int32() == 0
            assert root.get_child_value(1).unpack()["children-display"] == "submenu"
            children = root.get_child_value(2)
            assert children.n_children() == 2
            for index, label in enumerate(("Show / Hide", "Quit")):
                child = children.get_child_value(index).get_variant()
                assert child.get_type_string() == "(ia{sv}av)"
                assert child.get_child_value(0).get_int32() == index + 1
                assert child.get_child_value(1).unpack()["label"] == label
                assert child.get_child_value(2).n_children() == 0
            record["layout_signature"] = value.get_type_string()
            record["layout"] = str(value)[:400]
        except (AssertionError, KeyError) as error:
            record["error"] = "Invalid standard menu layout: %s (%s)" % (value, error)
            write_record()
            return
        write_record()
        probe_menu_requests(connection, item_name, menu_path)
    connection.call(item_name, menu_path, "com.canonical.dbusmenu", "GetLayout",
                    GLib.Variant("(iias)", (0, -1, [])), None,
                    Gio.DBusCallFlags.NONE, 5000, None, on_layout)


def probe_menu_requests(connection, item_name, menu_path):
    # Exercise the actual wire API, including filters, leaf/depth queries,
    # typed properties, errors and a non-click event that must do nothing.
    cases = [
        ("GetLayout", "(iias)", (0, 0, []),
         lambda v: v.unpack()[1][2] == [], None),
        ("GetLayout", "(iias)", (2, -1, ["label"]),
         lambda v: v.unpack()[1] == (2, {"label": "Quit"}, []), None),
        ("GetGroupProperties", "(aias)", ([2], ["label"]),
         lambda v: v.unpack()[0] == [(2, {"label": "Quit"})], None),
        ("GetGroupProperties", "(aias)", ([], []),
         lambda v: [row[0] for row in v.unpack()[0]] == [0, 1, 2], None),
        ("GetProperty", "(is)", (1, "enabled"),
         lambda v: v.get_type_string() == "(v)" and v.get_child_value(0).get_variant().get_boolean(), None),
        ("GetProperty", "(is)", (0, "children-display"),
         lambda v: v.get_child_value(0).get_variant().get_string() == "submenu", None),
        ("GetProperty", "(is)", (2, "unknown"), None, "UnknownProperty"),
        ("GetLayout", "(iias)", (9, -1, []), None, "InvalidArgs"),
        ("AboutToShow", "(i)", (0,), lambda v: v.unpack() == (False,), None),
        ("Event", "(isvu)", (1, "hovered", GLib.Variant("s", ""), 0),
         lambda v: v.get_type_string() == "()", None),
    ]
    def run(index):
        if index == len(cases):
            record["protocol_checks"] = index
            write_record()
            read_item_menu(connection, item_name, 1)
            return
        method, signature, args, check, expected_error = cases[index]
        def done(bus, result):
            try:
                value = bus.call_finish(result)
                assert expected_error is None and check(value), str(value)
            except GLib.Error as error:
                if expected_error is None or expected_error not in str(error):
                    record["error"] = "%s: %s" % (method, error)
                    write_record()
                    return
            except AssertionError as error:
                record["error"] = "%s: unexpected response %s" % (method, error)
                write_record()
                return
            run(index + 1)
        connection.call(item_name, menu_path, "com.canonical.dbusmenu", method,
                        GLib.Variant(signature, args), None,
                        Gio.DBusCallFlags.NONE, 5000, None, done)
    run(0)


def read_item_menu(connection, item_name, item_id):
    def on_event(connection, result):
        try:
            connection.call_finish(result)
        except GLib.Error as error:
            record["error"] = "Event: %s" % error
            write_record()
            return
        next_id = 2 if item_id == 1 else None
        if next_id:
            read_item_menu(connection, item_name, next_id)
    connection.call(item_name, os.environ.get("MOCK_SNI_MENU_PATH", "/StatusNotifierItem/menu"),
                    "com.canonical.dbusmenu", "Event",
                    GLib.Variant("(isvu)", (item_id, "clicked",
                                            GLib.Variant("s", ""), 0)),
                    None, Gio.DBusCallFlags.NONE, 5000, None, on_event)


def probe_item(connection, item_name):
    def on_properties(connection, result):
        try:
            value = connection.call_finish(result)
        except GLib.Error as error:
            record["error"] = str(error)
            write_record()
            return
        record["getall"] = {key: str(variant) for key, variant in value.unpack()[0].items()}
        write_record()
        menu_path = record["getall"].get("Menu", "")
        if menu_path.startswith("@o "):
            menu_path = menu_path[3:].strip("'")
        if MODE == "fallback":
            # Host without dbusmenu support: the item must still answer the
            # explicit ContextMenu and Activate calls.
            read_item(connection, item_name, "ContextMenu", ("(ii)", (640, 401)), None)
            read_item(connection, item_name, "Activate", ("(ii)", (0, 0)), None)
        elif menu_path and menu_path != "/NO_DBUSMENU":
            # A host with a working dbusmenu routes clicks through the menu
            # and does not call ContextMenu.
            record["menu_path"] = menu_path
            write_record()
            probe_menu(connection, item_name, menu_path)
    connection.call(item_name, ITEM_PATH, "org.freedesktop.DBus.Properties",
                    "GetAll", GLib.Variant("(s)", (ITEM_INTERFACE,)), None,
                    Gio.DBusCallFlags.NONE, 5000, None, on_properties)


def on_register(connection, invocation, name):
    record["register_calls"].append(name)
    write_record()
    if MODE == "latefree":
        # Delay the reply so the item may be freed before it arrives.
        def reply():
            invocation.return_value(None)
            return GLib.SOURCE_REMOVE
        GLib.timeout_add(400, reply)
        return
    invocation.return_value(None)
    if MODE in ("full", "fallback"):
        GLib.timeout_add(50, probe_item, connection, name)


def on_method_call(connection, sender, path, interface, method, parameters, invocation):
    if method == "RegisterStatusNotifierItem":
        on_register(connection, invocation, parameters.unpack()[0])
        return
    if method == "RegisterStatusNotifierHost":
        invocation.return_value(None)
        return
    invocation.return_dbus_error("org.freedesktop.DBus.Error.UnknownMethod",
                                 "unknown method")


def on_get_property(connection, sender, path, interface, name):
    # The closure returns a Variant of the property type itself, not a tuple.
    if name == "IsStatusNotifierHostRegistered":
        return GLib.Variant.new_boolean(MODE != "nohost")
    if name == "RegisteredStatusNotifierItems":
        return GLib.Variant.new_strv([])
    if name == "ProtocolVersion":
        return GLib.Variant.new_int32(0)
    raise GLib.Error("org.freedesktop.DBus.Error.UnknownProperty: %s" % name)


XML = """<node>
  <interface name="org.kde.StatusNotifierWatcher">
    <method name="RegisterStatusNotifierItem"><arg type="s" direction="in"/></method>
    <method name="RegisterStatusNotifierHost"><arg type="s" direction="in"/></method>
    <property name="IsStatusNotifierHostRegistered" type="b" access="read"/>
    <property name="RegisteredStatusNotifierItems" type="as" access="read"/>
    <property name="ProtocolVersion" type="i" access="read"/>
  </interface>
</node>"""


def on_bus_acquired(connection, name):
    node = Gio.DBusNodeInfo.new_for_xml(XML)
    connection.register_object(PATH, node.interfaces[0], on_method_call,
                               on_get_property, None)


def on_name_acquired(connection, name):
    with open(ready_path, "w", encoding="utf-8") as stream:
        stream.write(str(os.getpid()))
    write_record()


def on_name_lost(connection, name):
    print(f"mock watcher could not own {name}", file=sys.stderr)
    sys.exit(3)


Gio.bus_own_name(Gio.BusType.SESSION, INTERFACE, Gio.BusNameOwnerFlags.NONE,
                 on_bus_acquired, on_name_acquired, on_name_lost)
loop.run()
