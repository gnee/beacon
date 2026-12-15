"""Multipart/alternative SMTP payloads against a non-relaying loopback sink."""
import base64
import email
import email.policy
import socket
import subprocess
import sys
import threading

binary = sys.argv[1]
errors = []
HTML = ('<!DOCTYPE html>\r\n<html><head><meta charset="UTF-8"></head><body>\r\n'
        '<p><strong>Bold</strong> <em>it</em> <a href="https://example.invalid/">link</a></p>\r\n'
        '</body></html>\r\n')
PLAIN = 'Bold it link\r\nSecond line'


def check_alternative(part):
    assert part.get_content_type() == 'multipart/alternative', part.get_content_type()
    assert not part.defects, part.defects
    bodies = list(part.iter_parts())
    assert [p.get_content_type() for p in bodies] == ['text/plain', 'text/html']
    for body in bodies:
        assert body['Content-Transfer-Encoding'] == 'base64'
        assert not body.defects, body.defects
    assert bodies[0].get_content() == PLAIN
    assert bodies[1].get_content() == HTML
    assert '<strong>Bold</strong>' in bodies[1].get_content()


def serve(listener, sink):
    try:
        for index in range(5):
            conn, _ = listener.accept()
            with conn, conn.makefile('rb') as stream:
                conn.settimeout(5)
                conn.sendall(b'220 Rich fixture\r\n')
                assert stream.readline() == b'EHLO eflmail.local\r\n'
                conn.sendall(b'250-AUTH PLAIN\r\n250 Done\r\n')
                line = stream.readline()
                assert line.startswith(b'AUTH PLAIN ')
                assert base64.b64decode(line.split()[2]) == b'\0test\0synthetic'
                conn.sendall(b'235 Authenticated\r\n')
                assert stream.readline() == b'MAIL FROM:<from@example.invalid>\r\n'
                conn.sendall(b'250 Sender OK\r\n')
                assert stream.readline() == b'RCPT TO:<to@example.invalid>\r\n'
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
                sink.append(b''.join(lines))
                conn.sendall(b'250 Accepted by fixture sink\r\n')
                assert not stream.read(1)
    except Exception as error:
        errors.append(repr(error))


with socket.socket() as listener:
    listener.bind(('127.0.0.1', 0))
    listener.listen(3)
    listener.settimeout(5)
    sink = []
    worker = threading.Thread(target=serve, args=(listener, sink))
    worker.start()
    result = subprocess.run([binary, '127.0.0.1', str(listener.getsockname()[1])],
                            capture_output=True, text=True, timeout=5)
    worker.join(timeout=5)
    assert not worker.is_alive()
    assert not errors, errors
    assert result.returncode == 0, (result.stdout, result.stderr)
    assert len(sink) == 5, len(sink)

    message = email.message_from_bytes(sink[0], policy=email.policy.default)
    assert not message.defects, message.defects
    assert str(message['Subject']) == 'Rich alternative'
    check_alternative(message)

    message = email.message_from_bytes(sink[1], policy=email.policy.default)
    assert not message.defects, message.defects
    assert message.get_content_type() == 'multipart/mixed', message.get_content_type()
    parts = list(message.iter_parts())
    assert len(parts) == 2, [p.get_content_type() for p in parts]
    check_alternative(parts[0])
    attachment = parts[1]
    assert attachment.get_filename() == 'notes.txt'
    assert attachment.get_content_type() == 'text/plain'
    assert attachment.get_content_disposition() == 'attachment'
    assert attachment.get_payload(decode=True) == b'rich'
    assert b'filename*=UTF-8\'\'notes.txt' in sink[1]

    message = email.message_from_bytes(sink[2], policy=email.policy.default)
    assert not message.defects, message.defects
    assert message.get_content_type() == 'text/plain'
    assert not message.is_multipart()
    assert message.get_content() == PLAIN
    assert b'multipart' not in sink[2]
print('smtp rich multipart/alternative: passed')

for index in (3, 4):
    message = email.message_from_bytes(sink[index], policy=email.policy.default)
    alternative = list(message.iter_parts())[0] if index == 4 else message
    assert alternative.get_content_type() == 'multipart/alternative'
    plain, related = list(alternative.iter_parts())
    assert 'Company' in plain.get_content()
    assert related.get_content_type() == 'multipart/related'
    html, image = list(related.iter_parts())
    assert html.get_content_type() == 'text/html'
    assert image.get_content_type() == 'image/png'
    assert image.get_content_disposition() == 'inline'
    cid = str(image['Content-ID']).strip('<>')
    assert 'src="cid:' + cid + '"' in html.get_content()
    assert 'width="174"' in html.get_content() and 'height="65"' in html.get_content()
    assert image.get_payload(decode=True) == base64.b64decode('iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mP8/x8AAwMCAO+jRZkAAAAASUVORK5CYII=')
    assert 'file:' not in html.get_content() and '/tmp/' not in html.get_content()
    if index == 4:
        assert message.get_content_type() == 'multipart/mixed'
        assert list(message.iter_parts())[1].get_payload(decode=True) == b'rich'
