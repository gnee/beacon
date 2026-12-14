"""Synthetic SMTP sink: never relays or delivers mail."""
import base64
import email
import email.policy
import socket
import subprocess
import sys
import threading


def transaction(conn, mode='success', commands=None):
    if commands is None:
        commands = []
    conn.settimeout(4)
    with conn.makefile('rb') as stream:
        if mode == 'silent':
            assert not stream.read(1)
            return
        conn.sendall(b'220 Local fixture\r\n')
        line = stream.readline()
        if not line:
            return
        commands.append(line)
        assert line == b'EHLO eflmail.local\r\n'
        if mode == 'malformed':
            conn.sendall(b'250-First\r\n550 Wrong code\r\n')
            assert not stream.read(1)
            return
        if mode == 'no-auth':
            conn.sendall(b'250-AUTH LOGIN\r\n250 Done\r\n')
            assert not stream.read(1)
            return
        # Fragmented multiline capability response.
        conn.sendall(b'250-fixture\r\n250-AUTH PL')
        conn.sendall(b'AIN LOGIN\r\n250 SIZE 400000\r\n')
        line = stream.readline()
        commands.append(line)
        assert line.startswith(b'AUTH PLAIN ')
        assert base64.b64decode(line.split()[2]) == b'\0test\0synthetic'
        if mode == 'auth-reject':
            conn.sendall(b'535 Rejected\r\n')
            assert not stream.read(1)
            return
        conn.sendall(b'235 Authenticated\r\n')
        assert stream.readline() == b'MAIL FROM:<from@example.invalid>\r\n'
        conn.sendall(b'250 Sender OK\r\n')
        assert stream.readline() == b'RCPT TO:<to@example.invalid>\r\n'
        if mode == 'disconnect':
            return
        if mode == 'recipient-reject':
            conn.sendall(b'550 Recipient rejected\r\n')
            assert not stream.read(1)
            return
        conn.sendall(b'250 Recipient OK\r\n')
        assert stream.readline() == b'DATA\r\n'
        conn.sendall(b'354 Send fixture\r\n')
        lines = []
        for line in stream:
            if line == b'.\r\n':
                break
            assert len(line) <= 998
            lines.append(line)
        else:
            raise AssertionError('missing DATA terminator')
        message = email.message_from_bytes(b''.join(lines), policy=email.policy.default)
        assert str(message['Subject']) == 'Fixture café'
        assert message.get_content().rstrip() == 'Line one\r\n.dot\r\nFin é'
        assert message['Date'] and message['Message-ID']
        if mode == 'uncertain':
            return
        if mode in ('malformed-result', 'unexpected-result'):
            conn.sendall(b'Invalid response\r\n' if mode == 'malformed-result' else b'354 Unexpected\r\n')
            assert not stream.read(1)
            return
        conn.sendall(b'550 Rejected\r\n' if mode == 'data-reject' else b'250 Accepted by fixture sink\r\n')
        assert not stream.read(1)


def run(binary, mode):
    errors = []
    with socket.socket() as listener:
        listener.bind(('127.0.0.1', 0))
        listener.listen(1)
        listener.settimeout(4)

        def serve():
            try:
                conn, _ = listener.accept()
                with conn:
                    transaction(conn, mode)
            except Exception as error:
                errors.append(repr(error))

        worker = threading.Thread(target=serve)
        worker.start()
        result = subprocess.run([binary, '127.0.0.1', str(listener.getsockname()[1]),
                                 'plain', str(int(mode == 'success'))],
                                capture_output=True, text=True, timeout=5)
        worker.join(timeout=5)
        assert not worker.is_alive()
        assert not errors, (mode, errors)
        assert result.returncode == 0, (mode, result.stdout, result.stderr)
        if mode in ('uncertain', 'malformed-result', 'unexpected-result'):
            assert 'status unknown' in result.stdout
        print(mode + ': passed')


if __name__ == '__main__':
    for mode in ['success', 'auth-reject', 'recipient-reject', 'disconnect',
                 'data-reject', 'uncertain', 'malformed-result', 'unexpected-result',
                 'silent', 'malformed', 'no-auth']:
        run(sys.argv[1], mode)
