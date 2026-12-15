"""Explicit one-time HTTPS image import; private CA and non-relaying fixtures."""
import base64
import http.server
import os
import pathlib
import ssl
import subprocess
import sys
import tempfile
import threading

PNG = base64.b64decode('iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mP8/x8AAwMCAO+jRZkAAAAASUVORK5CYII=')
hits = []
class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self, *_): pass
    def do_GET(self):
        hits.append(self.path)
        if self.path == '/redirect':
            self.send_response(302)
            self.send_header('Location', '/logo')
            self.end_headers()
            return
        self.send_response(200)
        body = b'x' * (2 * 1024 * 1024 + 1) if self.path == '/large' else PNG
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        try: self.wfile.write(body)
        except (BrokenPipeError, ConnectionResetError, ssl.SSLError): pass

with tempfile.TemporaryDirectory(prefix='eflmail-signature-tls-') as name:
    directory = pathlib.Path(name)
    cert, key = directory / 'cert.pem', directory / 'key.pem'
    subprocess.run(['openssl', 'req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-days', '1',
                    '-keyout', str(key), '-out', str(cert), '-subj', '/CN=localhost',
                    '-addext', 'subjectAltName=IP:127.0.0.1'], check=True, capture_output=True)
    server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Handler)
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.load_cert_chain(cert, key)
    server.socket = context.wrap_socket(server.socket, server_side=True)
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    environment = dict(os.environ, EFLMAIL_FIXTURE_CA=str(cert))
    try:
        wrong_cert, wrong_key = directory / 'wrong.pem', directory / 'wrong.key'
        subprocess.run(['openssl', 'req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-days', '1',
                        '-keyout', str(wrong_key), '-out', str(wrong_cert), '-subj', '/CN=untrusted'],
                       check=True, capture_output=True)
        html = directory / 'signature.html'
        html.write_text(f'<img src="https://127.0.0.1:{server.server_port}/logo">')
        rejected = subprocess.run([sys.argv[1], str(html), 'fail'],
                                  env=dict(environment, EFLMAIL_FIXTURE_CA=str(wrong_cert)),
                                  capture_output=True, text=True, timeout=30)
        assert rejected.returncode == 0 and not hits, rejected.stderr
        for path, mode in (('/logo', 'ok'), ('/redirect', 'fail'), ('/large', 'fail')):
            html = directory / 'signature.html'
            html.write_text(f'<table><tr><td>Signature</td><td><img width="174" height="65" src="https://127.0.0.1:{server.server_port}{path}"></td></tr></table>')
            result = subprocess.run([sys.argv[1], str(html), mode], env=environment,
                                    capture_output=True, text=True, timeout=30)
            assert result.returncode == 0, (path, result.stdout, result.stderr)
        assert hits == ['/logo', '/redirect', '/large'], hits
    finally:
        server.shutdown()
        server.server_close()
        thread.join()
