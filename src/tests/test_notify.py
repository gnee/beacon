#!/usr/bin/env python3
"""Run the C3 notification transport test against a private session bus."""
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
MOCK = os.path.join(HERE, "mock_notifications.py")


def reexec_in_session():
    # Never touch the real desktop session: notifications would become visible
    # and another service already owns org.freedesktop.Notifications there.
    if os.environ.get("EFLMAIL_NOTIFY_PRIVATE_BUS") == "1":
        return
    launcher = shutil.which("dbus-run-session")
    if not launcher:
        raise SystemExit("dbus-run-session is required for notify-dbus")
    environment = os.environ.copy()
    environment["EFLMAIL_NOTIFY_PRIVATE_BUS"] = "1"
    os.execvpe(launcher, [launcher, "--", sys.executable, os.path.abspath(__file__),
                         *sys.argv[1:]], environment)


def check(record, output):
    failures = []
    if record.get("count") != 2:
        failures.append(f"notification count is {record.get('count')!r}, want 2")
    notifications = record.get("notifications") or []
    if len(notifications) < 2:
        failures.append(f"only {len(notifications)} notifications were delivered")
        return failures
    item = notifications[0]
    if item.get("app_name") != "eflmail":
        failures.append(f"app_name is {item.get('app_name')!r}")
    if item.get("summary") != "Alice &lt;alice@example.invalid&gt;":
        failures.append(f"summary is not markup-escaped: {item.get('summary')!r}")
    body = item.get("body") or ""
    for fragment in ("&lt;b&gt;Hello&lt;/b&gt; from C3", "&amp;", "&lt;a href="):
        if fragment not in body:
            failures.append(f"body is not markup-escaped: {body!r}")
            break
    if "Work" not in body:
        failures.append(f"body does not identify the account: {body!r}")
    actions = item.get("actions") or []
    if "default" not in actions:
        failures.append(f"default action is missing: {actions!r}")
    hints = item.get("hints") or {}
    if hints.get("suppress-sound") is not True:
        failures.append(f"suppress-sound is {hints.get('suppress-sound')!r}")
    if hints.get("desktop-entry") != "eflmail":
        failures.append(f"desktop-entry is {hints.get('desktop-entry')!r}")
    if item.get("timeout") != -1:
        failures.append(f"timeout is {item.get('timeout')!r}")
    late = notifications[1]
    if late.get("summary") != "Alice" or "Late" not in (late.get("body") or ""):
        failures.append(f"late notification is wrong: {late!r}")
    if "OPENED=1" not in output or "UID=7" not in output:
        failures.append("the C test did not report the activation callback")
    if "LATE=1" not in output:
        failures.append("the C test did not report the late delivery")
    return failures


def main():
    reexec_in_session()
    if len(sys.argv) != 2:
        raise SystemExit("usage: test_notify.py NOTIFY_DBUS_BINARY")
    binary = os.path.abspath(sys.argv[1])
    directory = tempfile.mkdtemp(prefix="eflmail-notify-dbus-")
    record_path = os.path.join(directory, "record.json")
    ready_path = os.path.join(directory, "ready")
    state_path = os.path.join(directory, "state")
    os.mkdir(state_path, 0o700)
    environment = os.environ.copy()
    environment["MOCK_NOTIFY_RECORD"] = record_path
    environment["MOCK_NOTIFY_READY"] = ready_path
    service = subprocess.Popen([sys.executable, MOCK], env=environment,
                               stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                               text=True)
    try:
        deadline = time.monotonic() + 5
        while not os.path.exists(ready_path):
            if service.poll() is not None:
                stdout, stderr = service.communicate()
                raise SystemExit(f"mock service exited early: {stdout}\n{stderr}")
            if time.monotonic() > deadline:
                raise SystemExit("mock notification service did not become ready")
            time.sleep(0.02)
        result = subprocess.run([binary, state_path], env=environment,
                                capture_output=True, text=True, timeout=20)
        output = result.stdout + result.stderr
        if result.returncode:
            print(output, file=sys.stderr)
            return 1
        with open(record_path, encoding="utf-8") as stream:
            record = json.load(stream)
        failures = check(record, output)
        if failures:
            print("\n".join(failures), file=sys.stderr)
            print(output, file=sys.stderr)
            return 1
        print(output.strip())
        return 0
    finally:
        service.terminate()
        try:
            service.wait(timeout=3)
        except subprocess.TimeoutExpired:
            service.kill()
            service.wait()
        shutil.rmtree(directory, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
