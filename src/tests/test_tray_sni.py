#!/usr/bin/env python3
"""Run the StatusNotifierItem tray test against a private session bus."""
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
MOCK = os.path.join(HERE, "mock_sni_watcher.py")
MODES = ("full", "fallback", "nohost", "latefree")


def reexec_in_session():
    if os.environ.get("EFLMAIL_SNI_PRIVATE_BUS") == "1":
        return
    launcher = shutil.which("dbus-run-session")
    if not launcher:
        raise SystemExit("dbus-run-session is required for tray-sni")
    environment = os.environ.copy()
    environment["EFLMAIL_SNI_PRIVATE_BUS"] = "1"
    os.execvpe(launcher, [launcher, "--", sys.executable,
                          os.path.abspath(__file__), *sys.argv[1:]], environment)


def check(mode, record, output):
    failures = []
    if record.get("mode") != mode:
        failures.append(f"mock ran in mode {record.get('mode')!r}")
    if record.get("error"):
        failures.append(f"mock error: {record['error']}")
    if mode == "full":
        if len(record.get("register_calls") or []) != 1:
            failures.append(f"register calls: {record.get('register_calls')!r}")
        if not record.get("register_calls") or not \
                record["register_calls"][0].startswith("org.kde.StatusNotifierItem.eflmail-"):
            failures.append(f"registered name: {record.get('register_calls')!r}")
        props = record.get("getall") or {}
        expected = {"Id": "eflmail", "Category": "Communications",
                    "Title": "eflmail", "Status": "Active",
                    "IconName": "mail-unread", "Menu": "/StatusNotifierItem/menu"}
        for key, want in expected.items():
            if props.get(key) != want:
                failures.append(f"{key} is {props.get(key)!r}, want {want}")
        if "(24, 24, [255, 31, 78, 121" not in (props.get("IconPixmap") or ""):
            failures.append("IconPixmap missing 24x24 envelope data")
        if record.get("error"):
            failures.append(f"menu probe error: {record['error']}")
        if record.get("layout_signature") != "(u(ia{sv}av))" or record.get("protocol_checks") != 10:
            failures.append("standard menu wire/property/error checks did not finish")
        if "EVENT=menu" in output:
            failures.append("native dbusmenu unexpectedly opened the fallback window")
        if "EVENT=toggle" not in output:
            failures.append("dbusmenu Show/Hide entry did not toggle the window")
        if "EVENT=quit" not in output:
            failures.append("dbusmenu Quit entry did not reach the quit callback")
        if "CLOSED=0" not in output:
            failures.append("the tray reported a spurious loss")
    if mode == "fallback":
        if "EVENT=menu 640,401" not in output:
            failures.append("ContextMenu was not forwarded with coordinates")
        if "EVENT=menu 0,0" not in output:
            failures.append("Activate did not open the menu")
        if "EVENT=toggle" in output or "EVENT=quit" in output:
            failures.append("explicit menu calls must not toggle or quit")
    if mode == "nohost":
        if record.get("register_calls"):
            failures.append("the item registered although no host exists")
        if "CLOSED=1" not in output:
            failures.append("missing tray must be reported closed")
    if mode == "latefree":
        # Both outcomes are correct: either the request was cancelled before
        # reaching the watcher, or it arrived and the reply was discarded.
        if "LATEFREE=1" not in output:
            failures.append("free during registration did not complete cleanly")
    return failures


def run_mode(mode, binary, directory):
    record_path = os.path.join(directory, f"record-{mode}.json")
    ready_path = os.path.join(directory, f"ready-{mode}")
    environment = os.environ.copy()
    environment["MOCK_SNI_RECORD"] = record_path
    environment["MOCK_SNI_READY"] = ready_path
    environment["MOCK_SNI_MODE"] = mode
    # The fallback must not dock anything into a real X session.
    environment.pop("DISPLAY", None)
    environment.pop("WAYLAND_DISPLAY", None)
    service = subprocess.Popen([sys.executable, MOCK], env=environment,
                               stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                               text=True)
    try:
        deadline = time.monotonic() + 5
        while not os.path.exists(ready_path):
            if service.poll() is not None:
                stdout, stderr = service.communicate()
                raise SystemExit(f"mock watcher exited early: {stdout}\n{stderr}")
            if time.monotonic() > deadline:
                raise SystemExit("mock watcher did not become ready")
            time.sleep(0.02)
        result = subprocess.run([binary, mode], env=environment,
                                capture_output=True, text=True, timeout=45)
        output = result.stdout + result.stderr
        if result.returncode:
            print(output, file=sys.stderr)
            return [f"binary exited {result.returncode} in mode {mode}"]
        with open(record_path, encoding="utf-8") as stream:
            record = json.load(stream)
        return check(mode, record, output)
    finally:
        service.terminate()
        try:
            service.wait(timeout=3)
        except subprocess.TimeoutExpired:
            service.kill()
            service.wait()


def main():
    reexec_in_session()
    if len(sys.argv) != 2:
        raise SystemExit("usage: test_tray_sni.py TRAY_SNI_BINARY")
    binary = os.path.abspath(sys.argv[1])
    directory = tempfile.mkdtemp(prefix="eflmail-tray-sni-")
    failures = []
    try:
        for mode in MODES:
            failures.extend(run_mode(mode, binary, directory))
    finally:
        shutil.rmtree(directory, ignore_errors=True)
    if failures:
        print("\n".join(failures), file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
