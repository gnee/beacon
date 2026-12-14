"""Bounded multipart/mixed SMTP payload against a non-relaying loopback sink."""
import base64
import email
import email.policy
import socket
import subprocess
import sys
import threading

binary = sys.argv[1]
errors = []
with socket.socket() as listener:
    listener.bind(('127.0.0.1', 0))
    listener.listen(1)
    listener.settimeout(5)

    def serve():
        try:
            conn, _ = listener.accept()
            with conn, conn.makefile('rb') as stream:
                conn.settimeout(5)
                conn.sendall(b'220 Attachment fixture\r\n')
                assert stream.readline() == b'EHLO eflmail.local\r\n'
                conn.sendall(b'250-AUTH PLAIN\r\n250 Done\r\n')
                line = stream.readline()
                assert line.startswith(b'AUTH PLAIN ')
                assert base64.b64decode(line.split()[2]) == b'\0test\0synthetic'
                conn.sendall(b'235 Authenticated\r\n')
                assert stream.readline() == b'MAIL FROM:<from@example.invalid>\r\n'
                conn.sendall(b'250 Sender OK\r\n')
                for recipient in ('to@example.invalid', 'cc@example.invalid', 'secret@example.invalid'):
                    assert stream.readline() == f'RCPT TO:<{recipient}>\r\n'.encode()
                    conn.sendall(b'250 Recipient OK\r\n')
                assert stream.readline() == b'DATA\r\n'
                conn.sendall(b'354 Send fixture\r\n')
                lines = []
                for line in stream:
                    if line == b'.\r\n':
                        break
                    assert line.endswith(b'\r\n') and len(line) <= 998
                    lines.append(line)
                else:
                    raise AssertionError('missing DATA terminator')
                raw = b''.join(lines)
                message = email.message_from_bytes(raw, policy=email.policy.default)
                assert not message.defects, message.defects
                assert message.get_content_type() == 'multipart/mixed'
                assert str(message['Subject']) == 'Attachment café'
                assert message['From'] == 'Sender café <from@example.invalid>'
                assert not message['Bcc'] and b'secret@example.invalid' not in raw
                assert str(message['In-Reply-To']).strip() == '<parent@fixture.invalid>'
                assert str(message['References']).strip() == '<parent@fixture.invalid>'
                body = message.get_body(preferencelist=('plain',))
                assert body and body.get_content_type() == 'text/plain'
                assert body['Content-Transfer-Encoding'] == 'base64'
                assert body.get_content().rstrip() == 'Line one\r\n.dot\r\nFin é'
                assert b'filename*=UTF-8\'\'caf%C3%A9%20notes.txt' in raw
                assert b'filename*=UTF-8\'\'100%25%20&%20%22quoted%22%20%E2%98%95.bin' in raw
                parts = list(message.iter_attachments())
                assert len(parts) == 3
                expected = [
                    ('café notes.txt', 'text/plain',
                     b'attachment caf\xc3\xa9\n.dot\x00\xff'),
                    ('empty.bin', 'application/octet-stream', b''),
                    ('100% & "quoted" ☕.bin', 'application/octet-stream', bytes(range(256))),
                ]
                for part, (name, kind, data) in zip(parts, expected):
                    assert part.get_filename() == name
                    assert part.get_content_type() == kind
                    assert part['Content-Transfer-Encoding'] == 'base64'
                    assert part.get_content_disposition() == 'attachment'
                    assert part.get_payload(decode=True) == data
                    assert not part.defects, part.defects
                conn.sendall(b'250 Accepted by fixture sink\r\n')
                assert not stream.read(1)
        except Exception as error:
            errors.append(repr(error))

    worker = threading.Thread(target=serve)
    worker.start()
    result = subprocess.run([binary, '127.0.0.1', str(listener.getsockname()[1])],
                            capture_output=True, text=True, timeout=5)
    worker.join(timeout=5)
    assert not worker.is_alive()
    assert not errors, errors
    assert result.returncode == 0, (result.stdout, result.stderr)
    print('smtp attachment multipart/mixed: passed')
