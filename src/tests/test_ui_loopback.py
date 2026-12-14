"""Run the real widgets against an independent synthetic IMAP server."""
import os
import pathlib
import socket
import subprocess
import sys
import tempfile
import threading

monitor = '--monitor' in sys.argv
if monitor: sys.argv.remove('--monitor')
errors = []
body_requests = []
message_count = 2
notified = False
with tempfile.TemporaryDirectory(prefix='eflmail-ui-') as tmp, socket.socket() as listener:
    listener.bind(('127.0.0.1', 0))
    listener.listen(1)
    listener.settimeout(8)
    port = listener.getsockname()[1]
    path = pathlib.Path(tmp) / 'fixture.conf'
    path.write_text(f'name = Local fixture\nimap_host = 127.0.0.1\nimap_port = {port}\n'
                    'imap_tls = false\nsmtp_host = smtp.example.invalid\n'
                    'username = test\npassword = synthetic\n')
    os.chmod(path, 0o600)

    def serve():
        global message_count, notified
        try:
            conn, _ = listener.accept()
            with conn, conn.makefile('rb') as stream:
                conn.settimeout(8)
                conn.sendall(b'* OK Local fixture\r\n')
                for line in stream:
                    if line == b'A001 LOGIN "test" "synthetic"\r\n':
                        conn.sendall(b'A001 OK Authenticated\r\n')
                    elif line == b'A006 CAPABILITY\r\n':
                        conn.sendall(b'* CAPABILITY IMAP4rev1' + (b' IDLE' if monitor else b'') + b'\r\nA006 OK Capabilities\r\n')
                    elif line == b'A002 LIST "" "*"\r\n':
                        conn.sendall(b'* LIST () "/" INBOX\r\n* LIST () "/" Empty\r\nA002 OK Done\r\n')
                    elif line == b'A003 EXAMINE "INBOX"\r\n':
                        conn.sendall(f'* {message_count} EXISTS\r\nA003 OK Selected\r\n'.encode())
                    elif line == b'A003 EXAMINE "Empty"\r\n':
                        conn.sendall(b'* 0 EXISTS\r\nA003 OK Selected\r\n')
                    elif line == f'A004 FETCH 1:{message_count} (UID FLAGS RFC822.SIZE BODY.PEEK[HEADER.FIELDS (SUBJECT FROM DATE)])\r\n'.encode():
                        messages = [(1, 'Fixture <subject>'), (2, 'Second fixture')]
                        if message_count == 3: messages.append((99, 'New fixture'))
                        for uid, subject in messages:
                            header = f'Subject: {subject}\r\nFrom: Test <test@example.invalid>\r\nDate: Synthetic date\r\n\r\n'.encode()
                            conn.sendall(f'* {uid} FETCH (UID {uid} FLAGS () RFC822.SIZE 256 BODY[HEADER.FIELDS (SUBJECT FROM DATE)] {{{len(header)}}}\r\n'.encode() + header + b')\r\n')
                        conn.sendall(b'A004 OK Done\r\n')
                    elif line.startswith(b'A005 UID FETCH '):
                        uid = int(line.split()[3])
                        assert line == f'A005 UID FETCH {uid} (UID BODY.PEEK[]<0.4194305>)\r\n'.encode()
                        body_requests.append(uid)
                        raw = f'Content-Type: text/plain; charset=UTF-8\r\nContent-Transfer-Encoding: quoted-printable\r\n\r\nBody {uid}: caf=C3=A9\r\nSecond line'.encode()
                        conn.sendall(f'* {uid} FETCH (UID {uid} BODY[]<0> {{{len(raw)}}}\r\n'.encode() + raw + b')\r\nA005 OK Done\r\n')
                    elif line == b'A008 IDLE\r\n':
                        assert monitor
                        conn.sendall(b'+ idling\r\n')
                        if not notified:
                            notified = True
                            message_count = 3
                            conn.sendall(b'* 3 EXISTS\r\n')
                    elif line == b'DONE\r\n':
                        conn.sendall(b'A008 OK Done\r\n')
                    else:
                        raise AssertionError('unexpected command in local fixture')
        except Exception as error:
            errors.append(repr(error))

    worker = threading.Thread(target=serve)
    worker.start()
    command = [sys.argv[1], str(path)] + (["monitor"] if monitor else [])
    if len(sys.argv) > 2:
        command = [sys.argv[2], '-a', *command]
    result = subprocess.run(command, capture_output=True, text=True, timeout=12)
    worker.join(timeout=9)
    assert not worker.is_alive(), 'local UI mock did not finish'
    assert not errors, errors
    assert body_requests == ([1, 1, 99] if monitor else [1, 2]), body_requests
    assert result.returncode == 0, result.stdout + result.stderr
    print('live folder/message selection, empty folder, account popup and clean close passed')
