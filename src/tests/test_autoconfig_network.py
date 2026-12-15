"""Private provider lookup: no credentials in requests, TLS verification, cancel."""
import http.server
from pathlib import Path
import ssl
import subprocess
import sys
import tempfile
import threading
import time

binary = sys.argv[1]
XML = b'''<clientConfig version="1.1"><emailProvider id="fixture"><domain>example.invalid</domain>
<incomingServer type="imap"><hostname>imap.example.invalid</hostname><port>993</port><socketType>SSL</socketType><authentication>password-cleartext</authentication><username>%EMAILADDRESS%</username></incomingServer>
<outgoingServer type="smtp"><hostname>smtp.example.invalid</hostname><port>465</port><socketType>SSL</socketType><authentication>password-cleartext</authentication><username>%EMAILADDRESS%</username></outgoingServer>
</emailProvider></clientConfig>'''
with tempfile.TemporaryDirectory(prefix='eflmail-discovery-ca-') as certdir:
    ca, key, wrong = (Path(certdir)/name for name in ('ca.pem', 'key.pem', 'wrong.pem'))
    for cert, private in ((ca, key), (wrong, Path(certdir)/'wrong.key')):
        subprocess.run(['openssl', 'req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-days', '1',
                        '-keyout', str(private), '-out', str(cert), '-subj', '/CN=localhost',
                        '-addext', 'subjectAltName=DNS:localhost'], check=True, capture_output=True)
    for mode in ('http-fixture', 'https', 'bad-certificate', 'doctype', 'oversize', 'cancel'):
        requests = []
        class Handler(http.server.BaseHTTPRequestHandler):
            def log_message(self, *_): pass
            def do_GET(self):
                requests.append((self.path, dict(self.headers)))
                payload = XML
                if mode == 'doctype': payload = b'<!DOCTYPE clientConfig [<!ENTITY x SYSTEM "file:///does-not-exist">]>' + XML
                if mode == 'oversize': payload = b'x' * (1024*1024+1)
                self.send_response(200);self.send_header('Content-Length', str(len(payload)));self.end_headers()
                if mode == 'cancel': time.sleep(1)
                try: self.wfile.write(payload)
                except (BrokenPipeError, ConnectionResetError, ssl.SSLError):
                    if mode not in ('oversize', 'cancel'): raise
        peer = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Handler)
        secure = mode in ('https', 'bad-certificate')
        if secure:
            context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER);context.load_cert_chain(ca, key)
            peer.socket = context.wrap_socket(peer.socket, server_side=True)
        thread = threading.Thread(target=peer.serve_forever, daemon=True);thread.start()
        with tempfile.TemporaryDirectory(prefix='eflmail-discovery-') as directory:
            expected = 2 if mode == 'cancel' else int(mode in ('bad-certificate', 'doctype', 'oversize'))
            base = f'{"https://localhost" if secure else "http://127.0.0.1"}:{peer.server_address[1]}/v1.1/'
            run = subprocess.run([binary, directory, base, str(expected), str(wrong if mode == 'bad-certificate' else ca)], capture_output=True, text=True, timeout=12)
            peer.shutdown();peer.server_close();thread.join(timeout=2)
            assert run.returncode == 0, (mode, run.stdout, run.stderr)
            assert len(requests) == (0 if mode == 'bad-certificate' else 1), (mode, requests)
            for path, headers in requests:
                assert path == '/v1.1/example.invalid'
                assert not any(name.lower() in ('authorization', 'cookie') for name in headers)
                assert 'user@' not in path and 'password' not in path
            profiles = Path(directory)/'profiles'
            assert not profiles.exists() or not list(profiles.iterdir()), (mode, 'unexpected retained profile')
            print(mode + ': passed', flush=True)
