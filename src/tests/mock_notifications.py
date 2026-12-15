#!/usr/bin/env python3
"""Minimal freedesktop.org notification service for the synthetic C3 test."""
import json
import os
import sys

import gi

gi.require_version("Gio", "2.0")
from gi.repository import Gio, GLib  # noqa: E402

PATH = "/org/freedesktop/Notifications"
INTERFACE = "org.freedesktop.Notifications"
XML = """<node>
  <interface name="org.freedesktop.Notifications">
    <method name="GetCapabilities"><arg type="as" direction="out"/></method>
    <method name="Notify">
      <arg type="s" direction="in"/><arg type="u" direction="in"/>
      <arg type="s" direction="in"/><arg type="s" direction="in"/>
      <arg type="s" direction="in"/><arg type="as" direction="in"/>
      <arg type="a{sv}" direction="in"/><arg type="i" direction="in"/>
      <arg type="u" direction="out"/>
    </method>
    <method name="CloseNotification"><arg type="u" direction="in"/></method>
    <method name="GetServerInformation">
      <arg type="s" direction="out"/><arg type="s" direction="out"/>
      <arg type="s" direction="out"/><arg type="s" direction="out"/>
    </method>
    <signal name="ActionInvoked"><arg type="u"/><arg type="s"/></signal>
    <signal name="NotificationClosed"><arg type="u"/><arg type="u"/></signal>
  </interface>
</node>"""

record_path = os.environ["MOCK_NOTIFY_RECORD"]
ready_path = os.environ["MOCK_NOTIFY_READY"]
record = {"count": 0, "notifications": []}
loop = GLib.MainLoop()


def write_record():
    temporary = record_path + ".tmp"
    with open(temporary, "w", encoding="utf-8") as stream:
        json.dump(record, stream, ensure_ascii=False)
    os.replace(temporary, record_path)


def emit_action(connection, notification_id):
    connection.emit_signal(None, PATH, INTERFACE, "ActionInvoked",
                           GLib.Variant("(us)", (notification_id, "default")))
    return GLib.SOURCE_REMOVE


def on_method_call(connection, sender, path, interface, method, parameters, invocation):
    if method == "GetCapabilities":
        invocation.return_value(GLib.Variant("(as)", (["body"],)))
        return
    if method == "GetServerInformation":
        invocation.return_value(GLib.Variant("(ssss)", ("eflmail-mock", "eflmail", "1.0", "1.2")))
        return
    if method == "CloseNotification":
        invocation.return_value(None)
        return
    if method != "Notify":
        invocation.return_dbus_error("org.freedesktop.Notifications.Error.UnknownMethod",
                                     "unknown method")
        return
    (app_name, replaces_id, app_icon, summary, body, actions, hints,
     timeout) = parameters.unpack()
    record["count"] += 1
    record["notifications"].append({
        "app_name": app_name,
        "replaces_id": replaces_id,
        "app_icon": app_icon,
        "summary": summary,
        "body": body,
        "actions": list(actions),
        "hints": {key: value.unpack() if isinstance(value, GLib.Variant) else value
                  for key, value in hints.items()},
        "timeout": timeout,
    })
    write_record()
    notification_id = record["count"]
    invocation.return_value(GLib.Variant("(u)", (notification_id,)))
    GLib.timeout_add(200, emit_action, connection, notification_id)


def on_bus_acquired(connection, name):
    node = Gio.DBusNodeInfo.new_for_xml(XML)
    connection.register_object(PATH, node.interfaces[0], on_method_call, None, None)


def on_name_acquired(connection, name):
    with open(ready_path, "w", encoding="utf-8") as stream:
        stream.write(str(os.getpid()))
    write_record()


def on_name_lost(connection, name):
    print(f"mock notification service could not own {name}", file=sys.stderr)
    loop.quit()


Gio.bus_own_name(Gio.BusType.SESSION, INTERFACE, Gio.BusNameOwnerFlags.NONE,
                 on_bus_acquired, on_name_acquired, on_name_lost)
loop.run()
