"""Independent TLS IMAP mock: disposable certificates and loopback only."""
import os
import pathlib
import socket
import ssl
import subprocess
import sys
import tempfile
import threading
from test_smtp import transaction

smtp = len(sys.argv) > 2 and sys.argv[2] == "smtp"


def openssl(*args):
    subprocess.run(['openssl', *args], check=True, stdout=subprocess.DEVNULL,
                   stderr=subprocess.DEVNULL)


with tempfile.TemporaryDirectory(prefix='eflmail-tls-') as tmp:
    root = pathlib.Path(tmp)
    ca, key = str(root / 'ca.pem'), str(root / 'key.pem')
    openssl('req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-days', '1',
            '-subj', '/CN=eflmail test CA', '-keyout', str(root / 'ca.key'), '-out', ca)
    openssl('req', '-newkey', 'rsa:2048', '-nodes', '-subj', '/CN=localhost',
            '-keyout', key, '-out', str(root / 'leaf.csr'))
    (root / 'ext').write_text('subjectAltName=DNS:localhost\nextendedKeyUsage=serverAuth\n')
    cert = str(root / 'leaf.pem')
    openssl('x509', '-req', '-in', str(root / 'leaf.csr'), '-CA', ca,
            '-CAkey', str(root / 'ca.key'), '-CAcreateserial', '-days', '1',
            '-extfile', str(root / 'ext'), '-out', cert)
    wrong_ca = str(root / 'wrong-ca.pem')
    openssl('req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-days', '1',
            '-subj', '/CN=untrusted test CA', '-keyout', str(root / 'wrong.key'),
            '-out', wrong_ca)
    expired = str(root / 'expired.pem')
    (root / 'index').write_text('')
    (root / 'serial').write_text('1000\n')
    (root / 'ca.conf').write_text(f"""[ca]
default_ca=test
[test]
database={root / 'index'}
serial={root / 'serial'}
new_certs_dir={root}
certificate={ca}
private_key={root / 'ca.key'}
default_md=sha256
policy=policy
x509_extensions=ext
[policy]
commonName=supplied
[ext]
subjectAltName=DNS:localhost
extendedKeyUsage=serverAuth
""")
    openssl('ca', '-batch', '-notext', '-config', str(root / 'ca.conf'),
            '-in', str(root / 'leaf.csr'), '-startdate', '20000101000000Z',
            '-enddate', '20010101000000Z', '-out', expired)
    (root / 'ip-ext').write_text('subjectAltName=IP:127.0.0.1\nextendedKeyUsage=serverAuth\n')
    ip_cert = str(root / 'ip.pem')
    openssl('x509', '-req', '-in', str(root / 'leaf.csr'), '-CA', ca,
            '-CAkey', str(root / 'ca.key'), '-CAserial', str(root / 'ca.srl'),
            '-days', '1', '-extfile', str(root / 'ip-ext'), '-out', ip_cert)
    scenarios = [('trusted', 'localhost', ca, 1, cert),
                 ('untrusted', 'localhost', wrong_ca, 0, cert),
                 ('wrong-host', '127.0.0.1', ca, 0, cert)]
    scenarios += [('default-trust', 'localhost', '-', 1, cert),
                  ('expired', 'localhost', ca, 0, expired),
                  ('numeric-ip', '127.0.0.1', ca, 1, ip_cert)]
    for name, host, trust, expect, leaf in scenarios:
        context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        context.load_cert_chain(leaf, key)
        commands, errors, server_names = [], [], []
        def require_sni(tls, server_name, ctx):
            server_names.append(server_name)
            if host == 'localhost' and server_name != 'localhost':
                return ssl.ALERT_DESCRIPTION_UNRECOGNIZED_NAME
        context.set_servername_callback(require_sni)
        with socket.socket() as listener:
            listener.bind(('127.0.0.1', 0))
            listener.listen(1)
            listener.settimeout(3)
            port = listener.getsockname()[1]

            def serve():
                try:
                    raw, _ = listener.accept()
                    raw.settimeout(3)
                    with raw, context.wrap_socket(raw, server_side=True) as conn:
                        if smtp:
                            transaction(conn, commands=commands)
                        else:
                            conn.sendall(b'* OK Local TLS fixture\r\n')
                            with conn.makefile('rb') as stream:
                                line = stream.readline()
                                if not line:
                                    return
                                commands.append(line)
                                assert line == b'A001 LOGIN "test" "synthetic"\r\n', line
                                conn.sendall(b'A001 OK Authenticated\r\n')
                                line = stream.readline()
                                commands.append(line)
                                assert line == b'A006 CAPABILITY\r\n', line
                                conn.sendall(b'* CAPABILITY IMAP4rev1\r\nA006 OK Capabilities\r\n')
                                line = stream.readline()
                                commands.append(line)
                                assert line == b'A002 LIST "" "*"\r\n', line
                                conn.sendall(b'* LIST () "/" INBOX\r\nA002 OK Done\r\n')
                                stream.read(1)  # let the client close, no early disconnect race
                except (ssl.SSLError, ConnectionError) as err:
                    if expect:
                        errors.append(str(err))
                except Exception as err:
                    errors.append(repr(err))

            worker = threading.Thread(target=serve)
            worker.start()
            command = ([sys.argv[1], host, str(port), trust, str(expect)] if smtp else
                       [sys.argv[1], '--tls', host, str(port), trust, str(expect)])
            env = os.environ.copy()
            # Default trust must load; an explicit wrong CA must remain
            # exclusive even with a trusted default available, on both clients.
            empty = root / 'empty-ca-dir'; empty.mkdir(exist_ok=True)
            env.update(SSL_CERT_FILE=ca, SSL_CERT_DIR=str(empty))
            result = subprocess.run(command, capture_output=True, text=True, timeout=5, env=env)
            worker.join(timeout=4)
            assert not worker.is_alive(), name + ': mock did not finish'
            assert result.returncode == 0, name + ': ' + result.stdout + result.stderr
            assert not errors, (name, errors)
            assert server_names == (['localhost'] if host == 'localhost' else [None]), (name, server_names)
            assert expect or not commands, (name, 'credentials sent before certificate validation')
            print(name + ': passed')
