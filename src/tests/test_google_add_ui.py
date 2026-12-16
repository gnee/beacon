"""Add a second Google identity through the primary native wizard button."""
import base64
import hashlib
import http.server
import json
import os
from pathlib import Path
import socket
import ssl
import subprocess
import sys
import tempfile
import threading
import urllib.parse
import urllib.request

if sys.argv[1] != 'child':
    with tempfile.TemporaryDirectory(prefix='eflmail-google-add-bus-') as tmp:
        env=dict(os.environ, GIO_USE_VFS='local', GSETTINGS_BACKEND='memory', XDG_DATA_HOME=tmp+'/data',
                 XDG_CONFIG_HOME=tmp+'/config', XDG_CACHE_HOME=tmp+'/cache', XDG_RUNTIME_DIR=tmp+'/run')
        Path(env['XDG_RUNTIME_DIR']).mkdir(mode=0o700)
        for key in ('DBUS_SESSION_BUS_ADDRESS','GNOME_KEYRING_CONTROL','GNOME_KEYRING_PID','EFLMAIL_GOOGLE_CLIENT_ID'):
            env.pop(key,None)
        subprocess.run(['dbus-run-session','--',sys.executable,__file__,'child',str(Path(sys.argv[1]).resolve()),*sys.argv[2:4]],env=env,check=True,timeout=75)
    sys.exit(0)
binary,xvfb,manager=sys.argv[2:5]
subprocess.run(['gnome-keyring-daemon','--unlock','--components=secrets'],input='private-fixture',text=True,capture_output=True,check=True)
with tempfile.TemporaryDirectory(prefix='eflmail-google-add-ca-') as tmp:
    ca,key=Path(tmp)/'ca.pem',Path(tmp)/'key.pem'
    subprocess.run(['openssl','req','-x509','-newkey','rsa:2048','-nodes','-days','1','-keyout',str(key),'-out',str(ca),'-subj','/CN=localhost','-addext','subjectAltName=DNS:localhost'],capture_output=True,check=True)
    context=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER);context.load_cert_chain(ca,key)
    for mode in ('success','wrong','missing','bad-source','explicit','reauthorize','cancel'):
        with tempfile.TemporaryDirectory(prefix='eflmail-google-add-') as directory, socket.socket() as listener:
            listener.bind(('127.0.0.1',0));listener.listen(2);listener.settimeout(20)
            errors=[];requests=[];logins=[];connections=[];stop=threading.Event()
            class Handler(http.server.BaseHTTPRequestHandler):
                def log_message(self,*_): pass
                def reply(self,value):
                    body=json.dumps(value).encode();self.send_response(200);self.send_header('Content-Length',str(len(body)));self.end_headers();self.wfile.write(body)
                def do_POST(self):
                    try:
                        fields=urllib.parse.parse_qs(self.rfile.read(int(self.headers['Content-Length'])).decode());requests.append(fields)
                        assert self.path=='/token' and fields['grant_type']==['authorization_code']
                        assert fields['client_id']==['fixture-desktop'] and fields['client_secret']==['fixture-client-secret']
                        assert fields['code']==['fixture-code'] and fields['redirect_uri']==self.server.auth['redirect_uri']
                        challenge=base64.urlsafe_b64encode(hashlib.sha256(fields['code_verifier'][0].encode()).digest()).decode().rstrip('=')
                        assert self.server.auth['code_challenge']==[challenge]
                        assert 'refresh_token' not in fields and 'password' not in fields and 'never-send-this' not in str(fields)
                        self.reply(dict(access_token='access-second',refresh_token='refresh-second',token_type='Bearer',expires_in=3600,scope='openid email https://mail.google.com/'))
                    except Exception as error: errors.append(repr(error));self.send_error(500)
                def do_GET(self):
                    assert self.path=='/user' and self.headers['Authorization']=='Bearer access-second'
                    self.reply(dict(sub='second-'+mode,email='first@gmail.com' if mode=='wrong' else 'second@gmail.com',email_verified=True))
            peer=http.server.ThreadingHTTPServer(('127.0.0.1',0),Handler)
            threading.Thread(target=peer.serve_forever,daemon=True).start()
            def imap():
                try:
                    raw,_=listener.accept()
                    with raw,context.wrap_socket(raw,server_side=True) as conn,conn.makefile('rb') as stream:
                        connections.append(conn);conn.settimeout(20);conn.sendall(b'* OK Private Google peer\r\n')
                        while line:=stream.readline():
                            if line.startswith(b'A001 AUTHENTICATE XOAUTH2 '):
                                credential=base64.b64decode(line.split()[3]);assert credential==b'user=second@gmail.com\x01auth=Bearer access-second\x01\x01'
                                logins.append(1);conn.sendall(b'A001 OK Authenticated\r\n')
                            elif line==b'A006 CAPABILITY\r\n': conn.sendall(b'* CAPABILITY IMAP4rev1 IDLE X-GM-EXT-1\r\nA006 OK Capabilities\r\n')
                            elif line==b'A002 LIST "" "*"\r\n': conn.sendall(b'* LIST () "/" INBOX\r\nA002 OK Folders\r\n')
                            elif line==b'A003 EXAMINE "INBOX"\r\n': conn.sendall(b'* 0 EXISTS\r\n* OK [UIDVALIDITY 777] Epoch\r\nA003 OK Selected\r\n')
                            elif line==b'A008 IDLE\r\n': conn.sendall(b'+ idling\r\n')
                            elif line==b'DONE\r\n': conn.sendall(b'A008 OK Done\r\n')
                            else: raise AssertionError(line)
                except OSError as error:
                    if not stop.is_set(): errors.append(repr(error))
                except Exception as error: errors.append(repr(error))
            worker=None
            if mode in ('success','explicit','reauthorize'): worker=threading.Thread(target=imap,daemon=True);worker.start()
            command=[xvfb,'-a','-s','-screen 0 1280x1024x24',sys.executable,str(Path(__file__).with_name('test_x11_ui.py')),manager,binary,
                     f'http://127.0.0.1:{peer.server_port}',directory,str(listener.getsockname()[1]),str(ca),mode]
            proc=subprocess.Popen(command,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True)
            first=proc.stdout.readline()
            if mode in ('success','explicit','reauthorize','wrong'):
                assert first.startswith('URL '),(mode,first,proc.stderr.read())
                peer.auth=urllib.parse.parse_qs(urllib.parse.urlsplit(first[4:].strip()).query)
                assert peer.auth['login_hint']==['second@gmail.com'] and peer.auth['client_id']==['fixture-desktop']
                assert 'select_account' in peer.auth['prompt'][0]
                callback=peer.auth['redirect_uri'][0]+'?'+urllib.parse.urlencode(dict(code='fixture-code',state=peer.auth['state'][0]))
                with urllib.request.urlopen(callback,timeout=3) as response: assert response.status==200
            else: assert not first,(mode,first)
            out,err=proc.communicate(timeout=25)
            stop.set()
            for conn in connections:
                try: conn.shutdown(socket.SHUT_RDWR)
                except OSError: pass
            if worker: worker.join(timeout=3)
            peer.shutdown();peer.server_close()
            assert proc.returncode==0,(mode,out,err[-8000:],errors)
            assert not errors and (not worker or not worker.is_alive()),(mode,errors)
            assert len(requests)==(1 if mode in ('success','explicit','reauthorize','wrong') else 0),(mode,requests)
            assert len(logins)==(1 if mode in ('success','explicit','reauthorize') else 0),(mode,logins)
            assert 'access-second' not in out+err and 'refresh-first' not in out+err and 'refresh-second' not in out+err
            print(mode+': passed',flush=True)
