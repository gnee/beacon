"""Private keyring + OAuth + TLS SMTP + IMAP, never real grants/mail/relaying."""
import base64
import email
import email.policy
import hashlib
import http.server
import json
import os
import pathlib
import select
import socket
import sqlite3
import ssl
import subprocess
import sys
import tempfile
import threading
import urllib.parse

if sys.argv[1] != 'child':
    with tempfile.TemporaryDirectory(prefix='eflmail-google-submit-bus-') as tmp:
        env = dict(os.environ, GIO_USE_VFS='local', GSETTINGS_BACKEND='memory', GVFS_DISABLE_FUSE='1',
                   XDG_DATA_HOME=tmp+'/data', XDG_CONFIG_HOME=tmp+'/config', XDG_CACHE_HOME=tmp+'/cache',
                   XDG_RUNTIME_DIR=tmp+'/run')
        pathlib.Path(env['XDG_RUNTIME_DIR']).mkdir(mode=0o700)
        env.pop('DBUS_SESSION_BUS_ADDRESS', None)
        for variable in ('GNOME_KEYRING_CONTROL','GNOME_KEYRING_PID','EFLMAIL_PASSWORD',
                         'EFLMAIL_GOOGLE_CLIENT_ID','EFLMAIL_CALENDAR_FILE'):
            env.pop(variable,None)
        subprocess.run(['dbus-run-session', '--', sys.executable, __file__, 'child',
                        str(pathlib.Path(sys.argv[1]).resolve()), sys.argv[2], sys.argv[3]],
                       env=env, check=True, timeout=140)
    sys.exit(0)

binary, xvfb, manager = sys.argv[2:5]
subprocess.run(['gnome-keyring-daemon', '--unlock', '--components=secrets'],
               input='synthetic-keyring-password', text=True, capture_output=True, check=True)


def openssl(*args):
    subprocess.run(['openssl', *args], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


with tempfile.TemporaryDirectory(prefix='eflmail-google-submit-ca-') as cert_dir:
    root = pathlib.Path(cert_dir); ca, key, cert = (str(root/name) for name in ('ca.pem', 'key.pem', 'leaf.pem'))
    openssl('req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-days', '1', '-subj', '/CN=Submission fixture CA',
            '-keyout', str(root/'ca.key'), '-out', ca)
    openssl('req', '-newkey', 'rsa:2048', '-nodes', '-subj', '/CN=localhost', '-keyout', key, '-out', str(root/'leaf.csr'))
    (root/'ext').write_text('subjectAltName=DNS:localhost\nextendedKeyUsage=serverAuth\n')
    openssl('x509', '-req', '-in', str(root/'leaf.csr'), '-CA', ca, '-CAkey', str(root/'ca.key'),
            '-CAcreateserial', '-days', '1', '-extfile', str(root/'ext'), '-out', cert)
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); context.load_cert_chain(cert, key)
    modes = ('success', 'no-sent', 'ambiguous-sent', 'auth-reject', 'uncertain', 'refresh-reject',
             'short-token', 'wrong-from', 'wrong-binding', 'missing-secret', 'offline-refresh',
             'switch-refresh', 'close-refresh', 'edit-refresh')
    for mode in modes:
        with tempfile.TemporaryDirectory(prefix='eflmail-google-submit-') as tmp, socket.socket() as smtp, socket.socket() as imap, socket.socket(socket.AF_UNIX) as control:
            db_path = pathlib.Path(tmp)/'accounts.sqlite'
            smtp.bind(('127.0.0.1',0)); smtp.listen(3); smtp.settimeout(8)
            imap.bind(('127.0.0.1',0)); imap.listen(3); imap.settimeout(8)
            control.bind(str(pathlib.Path(tmp)/'control.sock')); control.listen(1); control.settimeout(8)
            errors, commands, messages, controls, refreshes = [], [], [], [], []
            original = (b'From: Peer <peer@example.invalid>\r\nTo: fixture@example.invalid\r\nSubject: Controlled message\r\n'
                        b'Message-ID: <parent@fixture.invalid>\r\nReferences: <root@fixture.invalid>\r\n'
                        b'Content-Type: text/plain; charset=UTF-8\r\n\r\nOriginal synthetic message\r\n')

            class Handler(http.server.BaseHTTPRequestHandler):
                def log_message(self, *_): pass
                def do_POST(self):
                    try:
                        assert self.path == '/token'
                        fields = urllib.parse.parse_qs(self.rfile.read(int(self.headers['Content-Length'])).decode())
                        assert fields['grant_type'] == ['refresh_token'] and fields['refresh_token'] == ['fixture-refresh']
                        assert fields['client_id'] == ['fixture-desktop'] and fields['client_secret'] == ['synthetic-client-secret']
                        refreshes.append(fields)
                        if mode in ('offline-refresh','switch-refresh','close-refresh','edit-refresh'):
                            notifier, _ = control.accept(); controls.append(notifier)
                            notifier.sendall({'offline-refresh':b'O','switch-refresh':b'S','close-refresh':b'C','edit-refresh':b'E'}[mode])
                            assert notifier.recv(1) == b'K'
                        payload = json.dumps({'error':'invalid_grant'} if mode == 'refresh-reject' else
                            {'access_token':'fixture-fresh-access','refresh_token':'fixture-rotated',
                             'token_type':'Bearer','expires_in':10 if mode == 'short-token' else 3600}).encode()
                        self.send_response(400 if mode == 'refresh-reject' else 200)
                        self.send_header('Content-Type','application/json'); self.send_header('Content-Length',str(len(payload)))
                        self.end_headers(); self.wfile.write(payload)
                    except (BrokenPipeError, ConnectionResetError):
                        if mode not in ('offline-refresh','switch-refresh','close-refresh'): errors.append('Unexpected OAuth disconnect')
                    except Exception as error: errors.append(repr(error))

            peer = http.server.ThreadingHTTPServer(('127.0.0.1',0),Handler)
            threading.Thread(target=peer.serve_forever,daemon=True).start()

            def read_imap():
                try:
                    conn, _ = imap.accept()
                    with conn, conn.makefile('rb') as stream:
                        conn.settimeout(10); conn.sendall(b'* OK Gmail fixture\r\n'); selected = 'INBOX'
                        for line in stream:
                            commands.append(line); tag = line[:4]
                            assert not any(word in line.upper() for word in (b'APPEND',b'STORE',b'EXPUNGE',b' COPY ',b' MOVE ')), line
                            def send(data): conn.sendall(data+b'\r\n')
                            if tag == b'A001':
                                assert line.startswith(b'A001 AUTHENTICATE XOAUTH2 ')
                                assert base64.b64decode(line.split()[3]) == b'user=fixture@example.invalid\x01auth=Bearer fixture-initial\x01\x01'
                                send(tag+b' OK Authenticated')
                            elif tag == b'A006': send(b'* CAPABILITY IMAP4rev1 IDLE X-GM-EXT-1\r\nA006 OK Capabilities')
                            elif tag == b'A002':
                                listing = b'* LIST () "/" INBOX\r\n'
                                if mode != 'no-sent': listing += b'* LIST (\\Sent) "/" "Archive/Delivered"\r\n'
                                if mode == 'ambiguous-sent': listing += b'* LIST (\\Sent) "/" "Other/Delivered"\r\n'
                                send(listing+b'A002 OK List')
                            elif tag == b'A003':
                                selected = 'INBOX' if b'"INBOX"' in line else 'Sent'
                                assert selected == 'INBOX' or (mode == 'success' and len(messages) == 1), line
                                send(b'* 1 EXISTS\r\n* OK [UIDVALIDITY '+(b'123' if selected=='INBOX' else b'456')+b'] Current\r\nA003 OK [READ-ONLY] Selected')
                            elif tag == b'A004':
                                raw = original if selected == 'INBOX' else messages[0]
                                uid = b'400' if selected == 'INBOX' else b'700'
                                header = raw.split(b'\r\n\r\n')[0]+b'\r\n\r\n'
                                send(b'* 1 FETCH (UID '+uid+b' FLAGS (\\Seen) X-GM-MSGID '+uid+b' RFC822.SIZE '+str(len(raw)).encode()+
                                    b' BODY[HEADER.FIELDS (SUBJECT FROM DATE)] {'+str(len(header)).encode()+b'}\r\n'+header+b')\r\nA004 OK Headers')
                            elif tag == b'A005':
                                raw = original if selected == 'INBOX' else messages[0]; uid = b'400' if selected == 'INBOX' else b'700'
                                assert b'BODY.PEEK' in line
                                send(b'* 1 FETCH (UID '+uid+b' BODY[]<0> {'+str(len(raw)).encode()+b'}\r\n'+raw+b')\r\nA005 OK Body')
                            elif tag == b'A008': send(b'+ idling')
                            elif line == b'DONE\r\n': send(b'A008 OK Done')
                            else: raise AssertionError(line)
                except Exception as error: errors.append(('imap',repr(error)))

            def receive_smtp():
                try:
                    raw, _ = smtp.accept(); raw.settimeout(8)
                    with raw, context.wrap_socket(raw,server_side=True) as conn, conn.makefile('rb') as stream:
                        with sqlite3.connect(db_path) as db:
                            attempt, state, digest, snapshot = db.execute('SELECT attempt,state,digest,d.raw FROM submissions a '
                                'JOIN local_payloads d ON d.account_id=a.account_id AND d.id=a.draft_id').fetchone()
                        assert state == 1 and digest == hashlib.sha256(snapshot).hexdigest()
                        conn.sendall(b'220 Gmail SMTP fixture\r\n'); assert stream.readline() == b'EHLO eflmail.local\r\n'
                        conn.sendall(b'250-AUTH PLAIN XOAUTH2\r\n250 Done\r\n'); line = stream.readline()
                        assert line.startswith(b'AUTH XOAUTH2 ')
                        assert base64.b64decode(line.split()[2]) == b'user=fixture@example.invalid\x01auth=Bearer fixture-fresh-access\x01\x01'
                        if mode == 'auth-reject': conn.sendall(b'535 Rejected\r\n'); assert not stream.read(1); return
                        conn.sendall(b'235 Authenticated\r\n'); assert stream.readline() == b'MAIL FROM:<fixture@example.invalid>\r\n'
                        conn.sendall(b'250 Sender\r\n')
                        for recipient in ('peer@example.invalid','hidden@example.invalid'):
                            assert stream.readline() == f'RCPT TO:<{recipient}>\r\n'.encode(); conn.sendall(b'250 Recipient\r\n')
                        assert stream.readline() == b'DATA\r\n'; conn.sendall(b'354 Content\r\n'); lines = []
                        while True:
                            line = stream.readline(); assert line
                            if line == b'.\r\n': break
                            lines.append(line)
                        payload = b''.join(lines); message = email.message_from_bytes(payload,policy=email.policy.default)
                        assert str(message['Message-ID']) == f'<{attempt}@eflmail.local>'
                        assert str(message['In-Reply-To']).strip() == '<parent@fixture.invalid>'
                        assert str(message['References']).split() == ['<root@fixture.invalid>','<parent@fixture.invalid>']
                        assert not message['Bcc'] and b'hidden@example.invalid' not in payload
                        if mode == 'success':
                            assert message.get_content_type() == 'multipart/mixed'
                            body = message.get_body(preferencelist=('plain',))
                            assert body and body.get_content_type() == 'text/plain'
                            assert body.get_content().rstrip().startswith('Synthetic Gmail reply\r\n.dot\r\n\r\n-- \r\nOAuth signature')
                            html = message.get_body(preferencelist=('html',))
                            assert html and '<strong>Synthetic Gmail reply</strong>' in html.get_content()
                            images = [p for p in message.walk() if p.get_content_type() == 'image/png']
                            assert len(images) == 1 and images[0].get_content_disposition() == 'inline'
                            signature = json.loads(json.loads(snapshot)['signature'])
                            assert 'cid:' + signature['assets'][0]['cid'] in html.get_content()
                            assert images[0].get_payload(decode=True) == base64.b64decode(signature['assets'][0]['data'])
                            attachments = list(message.iter_attachments())
                            assert len(attachments) == 1
                            assert attachments[0].get_filename() == 'google attachment.txt'
                            assert attachments[0].get_content_type() == 'text/plain'
                            assert attachments[0].get_payload(decode=True) == b'gmail \x00\xff\n.dot'
                        else:
                            assert message.get_content().rstrip() == 'Synthetic Gmail reply\r\n.dot'
                        messages.append(payload)  # Simulate the provider's one automatic Sent copy.
                        if mode == 'uncertain': return
                        conn.sendall(b'250 Accepted by synthetic sink\r\n'); assert not stream.read(1)
                except Exception as error: errors.append(('smtp',repr(error)))

            imap_thread = threading.Thread(target=read_imap); imap_thread.start()
            smtp_thread = None
            if mode in ('success','no-sent','ambiguous-sent','auth-reject','uncertain'):
                smtp_thread = threading.Thread(target=receive_smtp); smtp_thread.start()
            command = [xvfb,'-a','-s','-screen 0 1280x1024x24',sys.executable,
                       str(pathlib.Path(__file__).with_name('test_x11_ui.py')),manager,binary,tmp,
                       f'http://127.0.0.1:{peer.server_port}',mode,ca,str(imap.getsockname()[1]),str(smtp.getsockname()[1])]
            result = subprocess.run(command,capture_output=True,text=True,timeout=25)
            imap_thread.join(8)
            if smtp_thread: smtp_thread.join(8)
            peer.shutdown(); peer.server_close()
            assert not imap_thread.is_alive() and (not smtp_thread or not smtp_thread.is_alive()), mode
            assert not errors, (mode,errors,result.stdout,result.stderr[-5000:],commands[-8:])
            assert result.returncode == 0, (mode,result.stdout,result.stderr[-5000:])
            for value in ('fixture-refresh','fixture-rotated','fixture-fresh-access','synthetic-client-secret'):
                assert value not in result.stdout+result.stderr and value.encode() not in db_path.read_bytes(), mode
            with sqlite3.connect(db_path) as db:
                states = [r[0] for r in db.execute('SELECT state FROM submissions ORDER BY seq')]
                assert states == ([3] if mode in ('success','no-sent','ambiguous-sent') else [2] if mode=='auth-reject' else [4] if mode=='uncertain' else []), (mode,states)
                assert db.execute('SELECT count(*) FROM local_payloads WHERE kind=0').fetchone()[0] == 1
            assert len(refreshes) == (mode not in ('wrong-from','missing-secret')), (mode,refreshes)
            assert len(messages) == (mode in ('success','no-sent','ambiguous-sent','uncertain')), mode
            assert not select.select([smtp],[],[],.02)[0], (mode,'duplicate SMTP connection')
            assert sum(b'A003 EXAMINE "Archive/Delivered"' in c for c in commands) == (mode=='success')
            for notifier in controls: notifier.close()
            print(mode+': passed',flush=True)
