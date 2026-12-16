#!/usr/bin/env python3
"""Allocate a private X display safely across independent test/build trees."""
import fcntl
import os
import shutil
import stat
import subprocess
import sys
import tempfile

backend = shutil.which('xvfb-run')
if backend is None:
    sys.exit('xvfb-run is required for native UI tests')
args = sys.argv[1:]
help_text = subprocess.run([backend, '--help'], capture_output=True, text=True, check=True).stdout
if args and args[0] in ('-a', '--auto-servernum') and '--auto-display' in help_text:
    # Xvfb chooses its display atomically with -displayfd. Checking .X*-lock
    # first (xvfb-run -a) races when another checkout starts a test concurrently.
    args[0] = '--auto-display'
else:
    # Older wrappers cannot allocate atomically; serialize their complete UI
    # fixtures across this user's project checkouts. Keep the lock across exec.
    path = os.path.join(tempfile.gettempdir(), f'eflmail-xvfb-{os.getuid()}.lock')
    lock = os.open(path, os.O_CREAT | os.O_RDWR | os.O_NOFOLLOW, 0o600)
    info = os.fstat(lock)
    if not stat.S_ISREG(info.st_mode) or info.st_uid != os.getuid() or info.st_mode & 0o077:
        sys.exit('Unsafe native-test display lock')
    fcntl.flock(lock, fcntl.LOCK_EX)
    os.set_inheritable(lock, True)
# UI tests exercise the XEmbed transport with fake tray managers; the flag
# also keeps tray creation away from any StatusNotifier host. Never touch
# DBUS_SESSION_BUS_ADDRESS here: secrets/OAuth fixtures run this wrapper
# inside their own private dbus-run-session.
environment = os.environ.copy()
environment['EFLMAIL_TRAY_XEMBED'] = '1'
os.execve(backend, [backend, *args], environment)
