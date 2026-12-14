"""Run one UI fixture under a private Xvfb WM; clean its own process tree only."""
import os
import select
import signal
import subprocess
import sys

manager = subprocess.Popen([sys.argv[1]], stdout=subprocess.PIPE, text=True)
client = None
try:
    ready, _, _ = select.select([manager.stdout], [], [], 3)
    if not ready or manager.stdout.readline().strip() != 'READY':
        raise RuntimeError('Fixture WM failed to acquire the isolated X display')
    client = subprocess.Popen(sys.argv[2:], start_new_session=True)
    result = client.wait(timeout=22)
finally:
    if client is not None:
        # Helpers inherit this fixture's process group; never touch user clients.
        try:
            os.killpg(client.pid, signal.SIGKILL)
        except ProcessLookupError:
            pass
        client.wait()
    manager.terminate()
    try:
        manager.wait(timeout=2)
    except subprocess.TimeoutExpired:
        manager.kill()
        manager.wait()
sys.exit(result)
