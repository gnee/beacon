"""XOAUTH2 over verified TLS, disposable identities and a non-relaying sink only."""
import base64
import email
import email.policy
import os
import pathlib
import socket
import ssl
import subprocess
import sys
import tempfile
import threading


def openssl(*args):
    subprocess.run(['openssl', *args], check=True, stdout=subprocess.DEVNULL,
                   stderr=subprocess.DEVNULL)


with tempfile.TemporaryDirectory(prefix='eflmail-smtp-oauth-') as tmp:
    root = pathlib.Path(tmp)
    ca, key, cert = (str(root / name) for name in ('ca.pem', 'key.pem', 'leaf.pem'))
    openssl('req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-days', '1',
            '-subj', '/CN=SMTP OAuth fixture CA', '-keyout', str(root / 'ca.key'), '-out', ca)
    openssl('req', '-newkey', 'rsa:2048', '-nodes', '-subj', '/CN=localhost',
            '-keyout', key, '-out', str(root / 'leaf.csr'))
    (root / 'ext').write_text('subjectAltName=DNS:localhost\nextendedKeyUsage=serverAuth\n')
    openssl('x509', '-req', '-in', str(root / 'leaf.csr'), '-CA', ca,
            '-CAkey', str(root / 'ca.key'), '-CAcreateserial', '-days', '1',
            '-extfile', str(root / 'ext'), '-out', cert)
    wrong_ca = str(root / 'wrong-ca.pem')
    openssl('req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-days', '1',
            '-subj', '/CN=Untrusted fixture CA', '-keyout', str(root / 'wrong.key'), '-out', wrong_ca)
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.load_cert_chain(cert, key)
    modes = ('success', 'auth-equals', 'no-auth', 'fake-capability', 'auth-reject',
             'challenge', 'challenge-repeat', 'challenge-success', 'challenge-timeout',
             'recipient-reject', 'data-reject', 'uncertain', 'unexpected-result',
             'malformed-result', 'result-timeout', 'cancel-before-data', 'cancel-after-data',
             'detach', 'wrong-host', 'untrusted', 'default-trust', 'before-start')
    for mode in modes:
        commands, errors, messages = [], [], []
        notify_read, notify_write = os.pipe()
        expected = 3 if mode in ('success', 'auth-equals', 'default-trust') else 4 if mode in (
            'uncertain', 'unexpected-result', 'malformed-result', 'result-timeout', 'cancel-after-data') else 2
        with socket.socket() as listener:
            server_names = []
            def require_sni(tls, name, ctx):
                server_names.append(name)
                if mode != 'wrong-host' and name != 'localhost':
                    return ssl.ALERT_DESCRIPTION_UNRECOGNIZED_NAME
            context.set_servername_callback(require_sni)
            listener.bind(('127.0.0.1', 0)); listener.listen(1); listener.settimeout(4)

            def serve():
                try:
                    raw, _ = listener.accept(); raw.settimeout(4)
                    with raw, context.wrap_socket(raw, server_side=True) as conn, conn.makefile('rb') as stream:
                        def read():
                            line = stream.readline(); commands.append(line); return line
                        conn.sendall(b'220 Synthetic OAuth sink\r\n')
                        line = read()
                        if mode in ('wrong-host', 'untrusted'):
                            assert not line; return
                        assert line == b'EHLO eflmail.local\r\n'
                        if mode in ('no-auth', 'fake-capability'):
                            conn.sendall(b'250-AUTH PLAIN XOAUTH2FAKE\r\n250 Done\r\n' if mode == 'no-auth'
                                         else b'250-HELP AUTH XOAUTH2\r\n250 Done\r\n')
                            assert not read(); return
                        conn.sendall(b'250-fixture\r\n250-AUTH' + (b'=' if mode == 'auth-equals' else b' ') + b'PLAIN XOA')
                        conn.sendall(b'UTH2\r\n250 SIZE 400000\r\n')
                        line = read(); assert line.startswith(b'AUTH XOAUTH2 ')
                        assert base64.b64decode(line.split()[2], validate=True) == b'user=sender@example.invalid\x01auth=Bearer synthetic-token\x01\x01'
                        if mode == 'auth-reject':
                            conn.sendall(b'535 Rejected\r\n'); assert not read(); return
                        if mode.startswith('challenge'):
                            conn.sendall(b'334 eyJzdGF0dXMiOiI0MDEifQ==\r\n')
                            assert read() == b'\r\n'
                            if mode != 'challenge-timeout':
                                conn.sendall(b'334 Repeated\r\n' if mode == 'challenge-repeat' else
                                             b'235 Invalid success\r\n' if mode == 'challenge-success' else
                                             b'535-Authentication failed\r\n535 Rejected\r\n')
                            assert not read(); return
                        conn.sendall(b'235 Authenticated\r\n')
                        assert read() == b'MAIL FROM:<sender@example.invalid>\r\n'; conn.sendall(b'250 Sender\r\n')
                        for address in ('to@example.invalid', 'cc@example.invalid', 'hidden@example.invalid'):
                            assert read() == f'RCPT TO:<{address}>\r\n'.encode()
                            if mode in ('cancel-before-data', 'detach'):
                                os.write(notify_write, b'C'); assert not read(); return
                            if mode == 'recipient-reject':
                                conn.sendall(b'550 Rejected\r\n'); assert not read(); return
                            conn.sendall(b'250 Recipient\r\n')
                        assert read() == b'DATA\r\n'; conn.sendall(b'354 Content\r\n')
                        lines = []
                        while True:
                            line = read(); assert line
                            if line == b'.\r\n': break
                            assert len(line) <= 998; lines.append(line)
                        payload = b''.join(lines)
                        message = email.message_from_bytes(payload, policy=email.policy.default); messages.append(message)
                        assert not message['Bcc'] and b'hidden@example.invalid' not in payload
                        assert str(message['Subject']) == 'OAuth café'
                        assert message.get_content().rstrip() == 'Synthetic only\r\n.dot'
                        assert str(message['In-Reply-To']).strip() == '<parent@fixture.invalid>'
                        assert str(message['References']).split() == ['<root@fixture.invalid>', '<parent@fixture.invalid>']
                        if mode == 'uncertain': return
                        if mode == 'cancel-after-data': os.write(notify_write, b'C')
                        elif mode == 'unexpected-result': conn.sendall(b'354 Unexpected\r\n')
                        elif mode == 'malformed-result': conn.sendall(b'not an SMTP response\r\n')
                        elif mode == 'data-reject': conn.sendall(b'550 Rejected\r\n')
                        elif mode != 'result-timeout': conn.sendall(b'250 Accepted by synthetic sink\r\n')
                        assert not read()
                except (ssl.SSLError, ConnectionError) as error:
                    if mode not in ('wrong-host', 'untrusted'): errors.append(repr(error))
                except Exception as error:
                    errors.append(repr(error))

            worker = None
            if mode != 'before-start':
                worker = threading.Thread(target=serve); worker.start()
            empty = root / 'empty-ca-dir'; empty.mkdir(exist_ok=True)
            trust = wrong_ca if mode == 'untrusted' else '-' if mode == 'default-trust' else ca
            result = subprocess.run([sys.argv[1], '127.0.0.1' if mode == 'wrong-host' else 'localhost',
                                     str(listener.getsockname()[1]), trust,
                                     str(expected), str(notify_read), mode],
                                    pass_fds=(notify_read,), capture_output=True, text=True, timeout=7,
                                    env={**os.environ,'SSL_CERT_FILE':ca,'SSL_CERT_DIR':str(empty)})
            if worker:
                worker.join(5); assert not worker.is_alive(), mode
            os.close(notify_read); os.close(notify_write)
            assert not errors, (mode, errors, result.stdout, result.stderr)
            assert result.returncode == 0, (mode, result.stdout, result.stderr)
            assert 'synthetic-token' not in result.stdout + result.stderr
            assert 'must-never-use-this-password' not in result.stdout + result.stderr
            assert server_names == ([] if mode == 'before-start' else [None] if mode == 'wrong-host' else ['localhost']), (mode,server_names)
            assert len(messages) == (mode in ('success', 'auth-equals', 'default-trust', 'data-reject', 'uncertain',
                'unexpected-result', 'malformed-result', 'result-timeout', 'cancel-after-data'))
            assert sum(line.startswith(b'AUTH XOAUTH2 ') for line in commands) <= 1
            assert not any(line.startswith(b'AUTH PLAIN ') for line in commands)
            if mode in ('wrong-host', 'untrusted', 'before-start'): assert not any(commands)
            print(mode + ': passed')
