"""Email/password wizard, retry without duplication, and persistent startup."""
from pathlib import Path
import os
import re
import socket
import ssl
import subprocess
import sys
import tempfile
import threading

binary, xvfb, manager = sys.argv[1:4]
BODY = b'From: peer@example.invalid\r\nSubject: Wizard account\r\nContent-Type: text/plain; charset=UTF-8\r\n\r\nWizard account body\r\n'
with tempfile.TemporaryDirectory(prefix='eflmail-wizard-ca-') as certdir:
    ca, key = Path(certdir)/'ca.pem', Path(certdir)/'key.pem'
    subprocess.run(['openssl', 'req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-days', '1',
                    '-keyout', str(key), '-out', str(ca), '-subj', '/CN=localhost',
                    '-addext', 'subjectAltName=DNS:localhost'], check=True, capture_output=True)
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.load_cert_chain(ca, key)
    for case in ('add', 'retry', 'register-failure', 'cancel'):
        with tempfile.TemporaryDirectory(prefix='eflmail-wizard-') as directory, socket.socket() as listener:
            listener.bind(('127.0.0.1', 0));listener.listen(2);listener.settimeout(35)
            tb = Path(directory)/'tb';profile = tb/'profile';profile.mkdir(parents=True)
            (tb/'profiles.ini').write_text('[Profile0]\nIsRelative=1\nPath=profile\nDefault=1\n')
            prefs = {'mail.account.account1.server':'server1', 'mail.account.account1.identities':'id1',
                     'mail.identity.id1.useremail':'wizard@example.invalid', 'mail.identity.id1.smtpServer':'smtp1',
                     'mail.server.server1.type':'imap', 'mail.server.server1.hostname':'localhost',
                     'mail.server.server1.userName':'wizard@example.invalid', 'mail.server.server1.port':listener.getsockname()[1],
                     'mail.server.server1.socketType':3, 'mail.server.server1.authMethod':3,
                     'mail.smtpserver.smtp1.hostname':'localhost', 'mail.smtpserver.smtp1.username':'wizard@example.invalid',
                     'mail.smtpserver.smtp1.port':465, 'mail.smtpserver.smtp1.try_ssl':3, 'mail.smtpserver.smtp1.authMethod':3}
            import json
            (profile/'prefs.js').write_text(''.join(f'user_pref({json.dumps(k)}, {json.dumps(v)});\n' for k,v in prefs.items()))
            errors, logins, commands = [], [], []
            expected = 0 if case in ('cancel', 'register-failure') else 2
            def serve():
                try:
                    for _ in range(expected):
                        raw, _ = listener.accept()
                        with raw, context.wrap_socket(raw, server_side=True) as conn, conn.makefile('rb') as stream:
                            conn.settimeout(30);conn.sendall(b'* OK Wizard TLS peer\r\n')
                            while line := stream.readline():
                                commands.append(line)
                                if line.startswith(b'A001 LOGIN '):
                                    assert line in (b'A001 LOGIN "wizard@example.invalid" "wizard-secret"\r\n', b'A001 LOGIN "wizard@example.invalid" "wrong-password"\r\n'), line
                                    logins.append(b'wrong-password' in line)
                                    if logins[-1]: conn.sendall(b'A001 NO Invalid credentials\r\n');break
                                    conn.sendall(b'A001 OK Authenticated\r\n')
                                elif line == b'A006 CAPABILITY\r\n': conn.sendall(b'* CAPABILITY IMAP4rev1 IDLE\r\nA006 OK Capabilities\r\n')
                                elif line == b'A002 LIST "" "*"\r\n': conn.sendall(b'* LIST () "/" INBOX\r\nA002 OK Folders\r\n')
                                elif line == b'A003 EXAMINE "INBOX"\r\n': conn.sendall(b'* 1 EXISTS\r\n* OK [UIDVALIDITY 777] Epoch\r\nA003 OK Selected\r\n')
                                elif line.startswith(b'A004 FETCH '):
                                    header = BODY.split(b'\r\n\r\n')[0]+b'\r\n\r\n'
                                    conn.sendall(f'* 1 FETCH (UID 901 FLAGS () RFC822.SIZE {len(BODY)} BODY[HEADER.FIELDS (SUBJECT FROM DATE)] {{{len(header)}}}\r\n'.encode()+header+b')\r\nA004 OK Headers\r\n')
                                elif line.startswith(b'A005 UID FETCH '):
                                    assert b'BODY.PEEK' in line
                                    body = BODY
                                    conn.sendall(f'* 1 FETCH (UID 901 BODY[]<0> {{{len(body)}}}\r\n'.encode()+body+b')\r\nA005 OK Body\r\n')
                                elif line == b'A008 IDLE\r\n': conn.sendall(b'+ idling\r\n')
                                elif line == b'DONE\r\n': conn.sendall(b'A008 OK Done\r\n')
                                elif line == b'A007 NOOP\r\n': conn.sendall(b'A007 OK Noop\r\n')
                                else: raise AssertionError(line)
                except Exception as error: errors.append(repr(error))
            worker = threading.Thread(target=serve, daemon=True);worker.start()
            for mode in (('add', 'restart') if case == 'add' else (case,)):
                command = [xvfb, '-a', '-s', '-screen 0 1280x1024x24', sys.executable,
                           str(Path(__file__).with_name('test_x11_ui.py')), manager, binary,
                           directory, mode, str(tb), str(ca), 'unused']
                run = subprocess.run(command, capture_output=True, text=True, timeout=30,
                                     env=dict(os.environ, SSL_CERT_FILE=str(ca)))
                assert run.returncode == 0, (mode, errors, run.stdout, run.stderr[-9000:])
                if mode == 'add': (profile/'prefs.js').unlink()
                print(mode+': passed', flush=True)
            worker.join(timeout=3)
            if worker.is_alive():
                import traceback
                frame = sys._current_frames().get(worker.ident)
                if frame: traceback.print_stack(frame)
            assert not worker.is_alive() and not errors, (case, errors, logins, commands[-8:])
            assert logins == ([] if case in ('cancel', 'register-failure') else [True, False] if case == 'retry' else [False, False]), logins
            assert not any(re.search(rb'\b(APPEND|STORE|EXPUNGE|COPY|MOVE)\b', line) for line in commands)
            if case == 'cancel': assert not list(Path(directory).glob('profiles/*'))
