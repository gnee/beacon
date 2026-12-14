import base64
import os
import pathlib
import socket
import subprocess
import sys
import tempfile
import threading
import urllib.parse
import urllib.request
from test_oauth import Server,Handler

with tempfile.TemporaryDirectory(prefix='eflmail-google-ui-') as tmp:
    if len(sys.argv)<4 or sys.argv[-1]!='child':
        env=dict(os.environ, GIO_USE_VFS='local', GSETTINGS_BACKEND='memory', GVFS_DISABLE_FUSE='1', HOME=tmp, XDG_DATA_HOME=tmp+'/data', XDG_CONFIG_HOME=tmp+'/config', XDG_CACHE_HOME=tmp+'/cache', XDG_RUNTIME_DIR=tmp+'/run')
        pathlib.Path(env['XDG_RUNTIME_DIR']).mkdir(mode=0o700)
        env.pop('DBUS_SESSION_BUS_ADDRESS',None)
        env.pop('EFLMAIL_PASSWORD',None);env.pop('EFLMAIL_GOOGLE_CLIENT_ID',None)
        script='printf "%s" "synthetic-keyring-password" | gnome-keyring-daemon --unlock --components=secrets > /dev/null; "$1" "$2" "$3" "$4" child'
        subprocess.run(['dbus-run-session','--','sh','-c',script,'test-ui',sys.executable,__file__,str(pathlib.Path(sys.argv[1]).resolve()),sys.argv[2] if len(sys.argv)>2 else '-'],env=env,check=True,timeout=22)
    else:
        peer=Server(('127.0.0.1',0),Handler)
        threading.Thread(target=peer.serve_forever,daemon=True).start()
        failures=[]
        with socket.socket() as listener:
            listener.bind(('127.0.0.1',0));listener.listen(1);listener.settimeout(8)
            def imap():
                try:
                    conn,_=listener.accept()
                    with conn,conn.makefile('rb') as stream:
                        conn.settimeout(8);conn.sendall(b'* OK mock\r\n')
                        for line in stream:
                            if line.startswith(b'A001 AUTHENTICATE XOAUTH2 '):
                                assert base64.b64decode(line.split()[3])==b'user=fixture@example.invalid\x01auth=Bearer fixture-access\x01\x01'
                                reply=b'A001 OK\r\n'
                            elif line==b'A006 CAPABILITY\r\n': reply=b'* CAPABILITY IMAP4rev1\r\nA006 OK\r\n'
                            elif line==b'A002 LIST "" "*"\r\n': reply=b'* LIST () "/" INBOX\r\nA002 OK\r\n'
                            elif line==b'A003 EXAMINE "INBOX"\r\n': reply=b'* 0 EXISTS\r\n* OK [UIDVALIDITY 13]\r\nA003 OK\r\n'
                            else: raise AssertionError('unexpected command')
                            conn.sendall(reply)
                except Exception as error: failures.append(repr(error))
            thread=threading.Thread(target=imap,daemon=True);thread.start()
            command=[sys.argv[1],f'http://127.0.0.1:{peer.server_port}',tmp,str(listener.getsockname()[1])]
            if sys.argv[2]!='-': command=[sys.argv[2],'-a',*command]
            proc=subprocess.Popen(command,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,env={**os.environ,'EINA_LOG_LEVEL':'0'})
            first=proc.stdout.readline()
            assert first.startswith('URL '),first
            peer.auth=urllib.parse.parse_qs(urllib.parse.urlsplit(first[4:].strip()).query)
            with urllib.request.urlopen(peer.auth['redirect_uri'][0]+'?'+urllib.parse.urlencode(dict(code='fixture-code',state=peer.auth['state'][0])),timeout=2) as response:
                assert response.status==200
            out,err=proc.communicate(timeout=15)
            thread.join(2);peer.shutdown()
            assert proc.returncode==0 and not failures,(out,err[-5000:],failures)
            assert 'fixture-access' not in out+err and 'fixture-refresh' not in out+err
print('Google UI: setup/error/authorize/connect/revoke/missing/cancel OK')
