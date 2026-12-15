"""Durable-send UI matrix: isolated display, private SQLite and loopback SMTP sink."""
import base64
import email
import email.policy
import hashlib
import pathlib
import select
import socket
import sqlite3
import subprocess
import sys
import tempfile
import threading

binary, xvfb, manager = sys.argv[1:4]
for mode in ('success', 'reject-retry', 'uncertain', 'begin-failure', 'finish-failure',
             'cancel-before-data', 'cancel-after-data', 'crash'):
    with tempfile.TemporaryDirectory(prefix='eflmail-submission-ui-') as tmp, socket.socket() as listener, socket.socket(socket.AF_UNIX) as control:
        path = pathlib.Path(tmp) / 'accounts.sqlite'
        control.bind(str(pathlib.Path(tmp) / 'control.sock')); control.listen(3); control.settimeout(8)
        controls = []
        listener.bind(('127.0.0.1', 0)); listener.listen(3); listener.settimeout(8)
        errors, messages, attempts = [], [], []

        def serve():
            try:
                for attempt in range(2 if mode == 'reject-retry' else 1):
                    conn, _ = listener.accept()
                    if not attempt:
                        notifier, _ = control.accept(); controls.append(notifier)
                    with conn, conn.makefile('rb') as stream:
                        conn.settimeout(6)
                        # The journal must be durably readable before greeting,
                        # including rejection retry; no premature socket opens.
                        with sqlite3.connect(path) as db:
                            rows = db.execute('SELECT attempt,state,digest,d.raw FROM submissions a '
                                'JOIN local_payloads d ON d.account_id=a.account_id AND d.id=a.draft_id ORDER BY seq').fetchall()
                        assert len(rows) == attempt + 1 and rows[-1][1] == 1, rows
                        assert rows[-1][2] == hashlib.sha256(rows[-1][3]).hexdigest()
                        attempts.append(rows[-1][0])
                        if attempt: assert rows[0][1] == 2 and attempts[0] != attempts[1]
                        conn.sendall(b'220 Durable fixture\r\n')
                        assert stream.readline() == b'EHLO eflmail.local\r\n'
                        conn.sendall(b'250-AUTH PLAIN\r\n250 Done\r\n')
                        line = stream.readline(); assert line.startswith(b'AUTH PLAIN ')
                        assert base64.b64decode(line.split()[2]) == b'\0sender@example.invalid\0synthetic'
                        conn.sendall(b'235 OK\r\n')
                        assert stream.readline() == b'MAIL FROM:<sender@example.invalid>\r\n'; conn.sendall(b'250 Sender\r\n')
                        for address in ('to@example.invalid', 'cc@example.invalid', 'hidden@example.invalid'):
                            assert stream.readline() == f'RCPT TO:<{address}>\r\n'.encode()
                            if mode == 'cancel-before-data':
                                notifier.sendall(b'C'); assert not stream.read(1); return
                            if mode == 'reject-retry' and not attempt:
                                conn.sendall(b'550 Rejected\r\n'); assert not stream.read(1); break
                            conn.sendall(b'250 Recipient\r\n')
                        else:
                            assert stream.readline() == b'DATA\r\n'; conn.sendall(b'354 Content\r\n')
                            lines = []
                            while True:
                                line = stream.readline(); assert line
                                if line == b'.\r\n': break
                                lines.append(line)
                            raw = b''.join(lines); message = email.message_from_bytes(raw, policy=email.policy.default)
                            assert str(message['Message-ID']) == f'<{attempts[-1]}@eflmail.local>'
                            assert not message['Bcc'] and b'hidden@example.invalid' not in raw
                            if mode == 'success':
                                assert message.get_content_type() == 'multipart/mixed'
                                body = message.get_body(preferencelist=('plain',))
                                assert body and body.get_content_type() == 'text/plain'
                                assert body.get_content().rstrip() == 'Synthetic durable submission\r\n.dot'
                                attachments = list(message.iter_attachments())
                                assert len(attachments) == 1
                                assert attachments[0].get_filename() == 'submission notes.txt'
                                assert attachments[0].get_content_type() == 'text/plain'
                                assert attachments[0].get_payload(decode=True) == b'submission \x00\xff\n.dot'
                                html = message.get_body(preferencelist=('html',))
                                assert html and html.get_content_type() == 'text/html'
                                assert '<strong>Synthetic durable submission' in html.get_content()
                            else:
                                body = message.get_body(preferencelist=('plain',)) if message.is_multipart() else message
                                assert body.get_content().rstrip() == 'Synthetic durable submission\r\n.dot'
                                assert message.get_content_type() == 'multipart/alternative', message.get_content_type()
                            messages.append(message)
                            if mode == 'uncertain': return
                            if mode in ('cancel-after-data', 'crash'):
                                notifier.sendall(b'X' if mode == 'crash' else b'C')
                            else: conn.sendall(b'250 Accepted by synthetic sink\r\n')
                            assert not stream.read(1)
            except Exception as error:
                errors.append(repr(error))

        def run(selected_mode):
            command = [xvfb, '-a', '-s', '-screen 0 1280x1024x24', sys.executable,
                       str(pathlib.Path(__file__).with_name('test_x11_ui.py')), manager, binary,
                       tmp, str(listener.getsockname()[1]), selected_mode]
            return subprocess.run(command, capture_output=True, text=True, timeout=25)

        worker = None
        if mode != 'begin-failure':
            worker = threading.Thread(target=serve); worker.start()
        result = run(mode)
        if worker: worker.join(8)
        assert not worker or not worker.is_alive(), mode
        assert not errors, (mode, errors, result.stdout, result.stderr)
        assert result.returncode == 0, (mode, result.stdout, result.stderr)
        expected = {'success': [3], 'reject-retry': [2, 3], 'uncertain': [4], 'begin-failure': [],
                    'finish-failure': [1], 'cancel-before-data': [2], 'cancel-after-data': [4], 'crash': [1]}[mode]
        with sqlite3.connect(path) as db:
            assert [r[0] for r in db.execute('SELECT state FROM submissions ORDER BY seq')] == expected
            assert db.execute('SELECT count(*) FROM local_payloads WHERE kind=0').fetchone()[0] == 1
            if mode == 'success':
                saved = db.execute('SELECT raw FROM local_payloads WHERE kind=0').fetchone()[0]
                if isinstance(saved, bytes): saved = saved.decode()
                assert '"version":4' in saved and 'submission notes.txt' in saved and '"attachments"' in saved
        if mode == 'crash':
            result = run('restore-pending')
            assert result.returncode == 0, (mode, result.stdout, result.stderr)
            with sqlite3.connect(path) as db:
                assert db.execute('SELECT state FROM submissions').fetchall() == [(1,)]
        assert not select.select([listener], [], [], .05)[0], (mode, 'unexpected duplicate connection')
        assert len(messages) == (mode not in ('begin-failure', 'cancel-before-data'))
        for notifier in controls: notifier.close()
        print(mode + ': passed')
