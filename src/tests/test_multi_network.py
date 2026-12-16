"""Concurrent Gmail/Gmail/generic TLS UI, private keyring and local SMTP sink."""
import base64
import email
import email.policy
import http.server
import json
import os
from pathlib import Path
import re
import select
import socket
import ssl
import subprocess
import sys
import tempfile
import threading
import time
import traceback
import urllib.parse

if sys.argv[1] != 'child':
    with tempfile.TemporaryDirectory(prefix='eflmail-multi-bus-') as tmp:
        env = dict(os.environ, GIO_USE_VFS='local', GSETTINGS_BACKEND='memory', GVFS_DISABLE_FUSE='1',
                   XDG_DATA_HOME=tmp+'/data', XDG_CONFIG_HOME=tmp+'/config', XDG_CACHE_HOME=tmp+'/cache',
                   XDG_RUNTIME_DIR=tmp+'/run')
        Path(env['XDG_RUNTIME_DIR']).mkdir(mode=0o700)
        for name in ('DBUS_SESSION_BUS_ADDRESS', 'GNOME_KEYRING_CONTROL', 'GNOME_KEYRING_PID',
                     'EFLMAIL_PASSWORD', 'EFLMAIL_GOOGLE_CLIENT_ID', 'EFLMAIL_CALENDAR_FILE'):
            env.pop(name, None)
        subprocess.run(['dbus-run-session', '--', sys.executable, __file__, 'child',
                        str(Path(sys.argv[1]).resolve()), *sys.argv[2:4]], env=env, check=True, timeout=145)
    sys.exit(0)

binary, xvfb, manager = sys.argv[2:5]
subprocess.run(['gnome-keyring-daemon', '--unlock', '--components=secrets'], input='private-fixture',
               text=True, capture_output=True, check=True)
with tempfile.TemporaryDirectory(prefix='eflmail-multi-ca-') as certdir:
    ca, key = Path(certdir)/'ca.pem', Path(certdir)/'key.pem'
    subprocess.run(['openssl', 'req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-days', '1',
                    '-keyout', str(key), '-out', str(ca), '-subj', '/CN=localhost',
                    '-addext', 'subjectAltName=DNS:localhost'], check=True, capture_output=True)
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.load_cert_chain(ca, key)
    for mode in ('online', 'cold-retry', 'reconnect', 'missing-grant', 'changed-profile'):
        with tempfile.TemporaryDirectory(prefix='eflmail-multi-online-') as directory, socket.socket() as imap, socket.socket() as smtp:
            imap.bind(('127.0.0.1', 0)); imap.listen(5); imap.settimeout(12)
            smtp.bind(('127.0.0.1', 0)); smtp.listen(1); smtp.settimeout(12)
            errors, commands, messages = [], [], []
            logins = {'alpha': 0, 'beta': 0, 'generic': 0}
            refreshes = {'alpha': 0, 'beta': 0}
            idled = {user: threading.Event() for user in logins}
            generic_closed = threading.Event()
            peers = []

            class Tokens(http.server.BaseHTTPRequestHandler):
                def log_message(self, *_): pass
                def do_POST(self):
                    try:
                        fields = urllib.parse.parse_qs(self.rfile.read(int(self.headers['Content-Length'])).decode())
                        user = fields['refresh_token'][0].removeprefix('refresh-')
                        assert user in refreshes and fields['client_id'] == ['multi-fixture']
                        assert fields['grant_type'] == ['refresh_token']
                        refreshes[user] += 1
                        payload = json.dumps({'access_token': f'access-{user}-{refreshes[user]}',
                                              'token_type': 'Bearer', 'expires_in': 3600}).encode()
                        self.send_response(200); self.send_header('Content-Length', str(len(payload)))
                        self.send_header('Content-Type', 'application/json'); self.end_headers(); self.wfile.write(payload)
                    except Exception as error:
                        errors.append(('oauth', repr(error)))

            tokens = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Tokens)
            threading.Thread(target=tokens.serve_forever, daemon=True).start()

            def raw_message(user, uid):
                return (f'From: Peer <peer@example.invalid>\r\nTo: {user}@example.invalid\r\n'
                        f'Subject: Network {user} {uid}\r\nMessage-ID: <{user}-{uid}@fixture.invalid>\r\n'
                        f'Content-Type: text/plain; charset=UTF-8\r\n\r\nNetwork body {user} {uid}\r\n').encode()

            def imap_peer(raw):
                user, sent_change, deliberate_reconnect = None, False, False
                try:
                    with raw, context.wrap_socket(raw, server_side=True) as conn:
                        conn.settimeout(3); conn.sendall(b'* OK Private TLS peer\r\n')
                        buffer = bytearray(); total = 1; idle = False
                        deadline = time.monotonic() + 24
                        while time.monotonic() < deadline:
                            if idle and user == 'alpha' and mode == 'reconnect' and logins[user] == 1 and all(e.is_set() for e in idled.values()):
                                deliberate_reconnect = True; break
                            if idle and user == 'beta' and generic_closed.is_set() and not sent_change:
                                total = 2; conn.sendall(b'* 2 EXISTS\r\n'); sent_change = True
                            if b'\n' not in buffer:
                                if not conn.pending() and not select.select([conn], [], [], .01)[0]: continue
                                chunk = conn.recv(65536)
                                if not chunk: break
                                buffer.extend(chunk); continue
                            end = buffer.index(b'\n') + 1
                            line = bytes(buffer[:end]); del buffer[:end]
                            commands.append((user, line))
                            assert not any(word in line.upper() for word in (b'APPEND', b' STORE ', b'EXPUNGE', b' COPY ', b' MOVE ')), line
                            if line.startswith(b'A001 AUTHENTICATE XOAUTH2 '):
                                decoded = base64.b64decode(line.split()[3]).decode()
                                match = re.fullmatch(r'user=(alpha|beta)@example.invalid\x01auth=Bearer access-\1-(\d+)\x01\x01', decoded)
                                assert match, decoded
                                user = match[1]; assert int(match[2]) == refreshes[user]
                                logins[user] += 1
                                if mode == 'cold-retry' and user == 'alpha' and logins[user] == 1: break
                                conn.sendall(b'A001 OK Authenticated\r\n')
                            elif line.startswith(b'A001 LOGIN '):
                                assert line == b'A001 LOGIN "generic@example.invalid" "generic-secret"\r\n', line
                                user = 'generic'; logins[user] += 1; conn.sendall(b'A001 OK Authenticated\r\n')
                            elif line == b'A006 CAPABILITY\r\n':
                                conn.sendall(b'* CAPABILITY IMAP4rev1 IDLE' + (b' X-GM-EXT-1' if user != 'generic' else b'') + b'\r\nA006 OK Capabilities\r\n')
                            elif line == b'A002 LIST "" "*"\r\n': conn.sendall(b'* LIST () "/" INBOX\r\n* LIST () "/" "Unvisited <notes>"\r\nA002 OK Folders\r\n')
                            elif line == b'A003 EXAMINE "INBOX"\r\n':
                                validity = 500 + ('alpha', 'beta', 'generic').index(user)
                                conn.sendall(f'* {total} EXISTS\r\n* OK [UIDVALIDITY {validity}] Epoch\r\nA003 OK Selected\r\n'.encode())
                            elif line.startswith(b'A004 FETCH '):
                                match = re.match(rb'A004 FETCH (\d+):(\d+) ', line); assert match, line
                                frames = []
                                for seq in range(int(match[1]), int(match[2]) + 1):
                                    uid = 900 + seq; body = raw_message(user, uid); header = body.split(b'\r\n\r\n')[0] + b'\r\n\r\n'
                                    gmid = b'' if user == 'generic' else f'X-GM-MSGID {900000 + uid} '.encode()
                                    frames.append(f'* {seq} FETCH (UID {uid} FLAGS () RFC822.SIZE {len(body)} '.encode() + gmid +
                                                  f'BODY[HEADER.FIELDS (SUBJECT FROM DATE)] {{{len(header)}}}\r\n'.encode() + header + b')\r\n')
                                conn.sendall(b''.join(frames) + b'A004 OK Headers\r\n')
                            elif line.startswith(b'A005 UID FETCH '):
                                uid = int(line.split()[3]); body = raw_message(user, uid); assert b'BODY.PEEK' in line
                                conn.sendall(f'* 1 FETCH (UID {uid} BODY[]<0> {{{len(body)}}}\r\n'.encode() + body + b')\r\nA005 OK Body\r\n')
                            elif line == b'A008 IDLE\r\n':
                                idle = True;idled[user].set();conn.sendall(b'+ idling\r\n')
                            elif line == b'DONE\r\n': idle = False;conn.sendall(b'A008 OK Done\r\n')
                            elif line == b'A007 NOOP\r\n': conn.sendall(b'A007 OK Noop\r\n')
                            else: raise AssertionError(line)
                        else: raise AssertionError('IMAP fixture deadline')
                except (ConnectionResetError, BrokenPipeError, ssl.SSLEOFError):
                    # Root close/offline can cancel a read-only refresh reply.
                    if user is None or not idled[user].is_set(): errors.append(('early-disconnect', user))
                except Exception as error: errors.append(('imap', user, repr(error)))
                finally:
                    raw.close()
                    if user == 'generic': generic_closed.set()

            def accept_imap():
                try:
                    count = 5 if mode in ('cold-retry', 'reconnect') else 2 if mode in ('missing-grant', 'changed-profile') else 4
                    for _ in range(count):
                        conn, _ = imap.accept(); worker = threading.Thread(target=imap_peer, args=(conn,), daemon=True)
                        peers.append(worker);worker.start()
                except Exception as error: errors.append(('accept', repr(error)))

            def smtp_peer():
                try:
                    raw, _ = smtp.accept(); raw.settimeout(8)
                    with raw, context.wrap_socket(raw, server_side=True) as conn, conn.makefile('rb') as stream:
                        conn.sendall(b'220 Private TLS sink\r\n'); assert stream.readline() == b'EHLO eflmail.local\r\n'
                        conn.sendall(b'250-AUTH PLAIN LOGIN\r\n250 Done\r\n'); line = stream.readline()
                        if line.startswith(b'AUTH PLAIN '):
                            assert base64.b64decode(line.split()[2]) == b'\0generic@example.invalid\0generic-secret'
                        else:
                            assert line == b'AUTH LOGIN\r\n';conn.sendall(b'334 VXNlcm5hbWU6\r\n')
                            assert base64.b64decode(stream.readline()) == b'generic@example.invalid';conn.sendall(b'334 UGFzc3dvcmQ6\r\n')
                            assert base64.b64decode(stream.readline()) == b'generic-secret'
                        conn.sendall(b'235 Authenticated\r\n');assert stream.readline() == b'MAIL FROM:<generic@example.invalid>\r\n'
                        conn.sendall(b'250 Sender\r\n');assert stream.readline() == b'RCPT TO:<sink@example.invalid>\r\n'
                        conn.sendall(b'250 Recipient\r\n');assert stream.readline() == b'DATA\r\n';conn.sendall(b'354 Content\r\n')
                        lines = []
                        for line in stream:
                            if line == b'.\r\n': break
                            lines.append(line[1:] if line.startswith(b'..') else line)
                        else: raise AssertionError('SMTP DATA interrupted')
                        payload = b''.join(lines);msg = email.message_from_bytes(payload, policy=email.policy.default)
                        assert msg['From'].addresses[0].addr_spec == 'generic@example.invalid' and msg['To'].addresses[0].addr_spec == 'sink@example.invalid'
                        assert str(msg['Subject']) == 'Explicit generic TLS sink', str(msg['Subject'])
                        parts = list(msg.walk()) if msg.is_multipart() else [msg]
                        assert any(part.get_content_type() == 'text/plain' and 'Generic account owns this send' in part.get_content() for part in parts)
                        messages.append(payload);conn.sendall(b'250 Accepted\r\n')
                        if stream.readline() == b'QUIT\r\n': conn.sendall(b'221 Bye\r\n')
                except Exception as error: errors.append(('smtp', repr(error), traceback.format_exc(limit=1)))

            acceptor = threading.Thread(target=accept_imap, daemon=True);acceptor.start()
            sink = None
            if mode in ('online', 'cold-retry', 'reconnect'):
                sink = threading.Thread(target=smtp_peer, daemon=True);sink.start()
            command = [xvfb, '-a', '-s', '-screen 0 1280x1024x24', sys.executable,
                       str(Path(__file__).with_name('test_x11_ui.py')), manager, binary, directory, mode,
                       str(imap.getsockname()[1]), str(smtp.getsockname()[1]),
                       f'http://127.0.0.1:{tokens.server_address[1]}/token', str(ca)]
            result = subprocess.run(command, env={**os.environ, 'SSL_CERT_FILE': str(ca)}, capture_output=True, text=True, timeout=30)
            acceptor.join(timeout=3)
            for worker in peers: worker.join(timeout=3)
            if sink: sink.join(timeout=3)
            tokens.shutdown();tokens.server_close()
            assert result.returncode == 0, (mode, result.stdout, result.stderr[-7000:], errors, commands[-18:])
            assert 'node_get()' not in result.stderr and 'not registered in manager' not in result.stderr, (mode, result.stderr[-7000:])
            assert not errors and not acceptor.is_alive() and all(not p.is_alive() for p in peers), (mode, errors)
            assert logins == {'alpha': 2 if mode in ('cold-retry', 'reconnect') else 1, 'beta': 0 if mode == 'missing-grant' else 1,
                              'generic': 0 if mode == 'changed-profile' else 1 if mode == 'missing-grant' else 2}, (mode, logins)
            assert len(messages) == (1 if mode in ('online', 'cold-retry', 'reconnect') else 0), (mode, len(messages))
            print(mode + ': passed', flush=True)
