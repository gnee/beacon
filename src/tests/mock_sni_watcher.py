#!/usr/bin/env python3
"""Minimal org.kde.StatusNotifierWatcher for the synthetic tray test.

Modes (MOCK_SNI_MODE):
- full:      host registered; after registration the host reads the item's
             properties, then triggers ContextMenu(640,401) and Activate.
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
        read_item(connection, item_name, "ContextMenu", ("(ii)", (640, 401)), None)
        read_item(connection, item_name, "Activate", ("(ii)", (0, 0)), None)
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
    if MODE == "full":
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
