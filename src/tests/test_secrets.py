"""Real libsecret against a disposable private Secret Service, never the desktop bus."""
import os
import pathlib
import subprocess
import sys
import tempfile
with tempfile.TemporaryDirectory(prefix='eflmail-keyring-') as directory:
    env = dict(os.environ, GIO_USE_VFS='local', GSETTINGS_BACKEND='memory', GVFS_DISABLE_FUSE='1', HOME=directory, XDG_DATA_HOME=directory+'/data', XDG_CONFIG_HOME=directory+'/config', XDG_CACHE_HOME=directory+'/cache', XDG_RUNTIME_DIR=directory+'/run')
    pathlib.Path(env['XDG_RUNTIME_DIR']).mkdir(mode=0o700)
    env.pop('DBUS_SESSION_BUS_ADDRESS', None)
    binary = str(pathlib.Path(sys.argv[1]).resolve())
    subprocess.run([binary, 'unavailable'], env={**env, 'DBUS_SESSION_BUS_ADDRESS': 'unix:path='+directory+'/absent-bus'}, check=True, timeout=8)
    # Positional shell argument avoids interpreting the binary path as shell code.
    script = 'printf "%s" "synthetic-keyring-password" | gnome-keyring-daemon --unlock --components=secrets > /dev/null; "$1"'
    subprocess.run(['dbus-run-session', '--', 'sh', '-c', script, 'test-secrets', binary], env=env, check=True, timeout=15)
print('Private Secret Service: store/read/replace/isolation/cancel/delete OK')
