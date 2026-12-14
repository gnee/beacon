"""OAuth peer + actual SQLite + libsecret in a private desktop service."""
import os
import pathlib
import subprocess
import sys
import tempfile
import threading
import urllib.parse
import urllib.request
from test_oauth import Server, Handler

with tempfile.TemporaryDirectory(prefix='eflmail-google-') as tmp:
    if len(sys.argv) == 2:
        env = dict(os.environ, GIO_USE_VFS='local', GSETTINGS_BACKEND='memory', GVFS_DISABLE_FUSE='1', HOME=tmp, XDG_DATA_HOME=tmp+'/data', XDG_CONFIG_HOME=tmp+'/config', XDG_CACHE_HOME=tmp+'/cache', XDG_RUNTIME_DIR=tmp+'/run')
        pathlib.Path(env['XDG_RUNTIME_DIR']).mkdir(mode=0o700)
        env.pop('DBUS_SESSION_BUS_ADDRESS', None)
        script = 'printf "%s" "synthetic-keyring-password" | gnome-keyring-daemon --unlock --components=secrets > /dev/null; "$1" "$2" "$3" child'
        subprocess.run(['dbus-run-session', '--', 'sh', '-c', script, 'test-google', sys.executable, __file__, str(pathlib.Path(sys.argv[1]).resolve())], env=env, check=True, timeout=20)
    else:
        server = Server(('127.0.0.1',0), Handler)
        server.track_rotation = True
        threading.Thread(target=server.serve_forever,daemon=True).start()
        try:
            proc = subprocess.Popen([sys.argv[1], f'http://127.0.0.1:{server.server_port}', tmp], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, env={**os.environ,'EINA_LOG_LEVEL':'0'})
            first = proc.stdout.readline()
            assert first.startswith('URL '), first
            server.auth = urllib.parse.parse_qs(urllib.parse.urlsplit(first[4:].strip()).query)
            with urllib.request.urlopen(server.auth['redirect_uri'][0]+'?'+urllib.parse.urlencode(dict(code='fixture-code',state=server.auth['state'][0])),timeout=2) as response:
                assert response.status == 200
            out, err = proc.communicate(timeout=12)
            assert proc.returncode==0, (out,err)
            raw = pathlib.Path(tmp,'accounts.sqlite').read_bytes()
            assert b'fixture-refresh' not in raw and b'fixture-access' not in raw and b'fixture-rotated' not in raw
            assert 'fixture-access' not in out+err and 'fixture-refresh' not in out+err
        finally:
            server.shutdown()
print('Google lifecycle: authorize/save/reload/refresh/revoke/missing secret OK')
