import http.server
import pathlib
import socket
import ssl
import subprocess
import sys
import tempfile
import threading
import time
FIXTURE = b'BEGIN:VCALENDAR\r\nVERSION:2.0\r\nBEGIN:VEVENT\r\nUID:remote-fixture\r\nSUMMARY:Remote fixture\r\nDTSTART:20261212T100000Z\r\nDTEND:20261212T110000Z\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n'
class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self, *args): pass
    def do_GET(self):
        if self.path == '/slow': time.sleep(0.7)
        status = 503 if self.path == '/fail' else 302 if self.path == '/redirect' else 200
        body = b'not ICS' if self.path == '/invalid' else b'x'*(1024*1024+1) if self.path == '/large' else FIXTURE
        self.send_response(status)
        if self.path == '/redirect': self.send_header('Location','file:///etc/hosts')
        self.send_header('Content-Length',str(len(body))); self.end_headers()
        try: self.wfile.write(body)
        except (BrokenPipeError, ConnectionResetError, ssl.SSLError): pass

class FixtureServer(http.server.ThreadingHTTPServer):
    # Join request threads before interpreter exit, including failed TLS clients.
    daemon_threads = False
    block_on_close = True
    def __init__(self, *args):
        self.errors = []
        super().__init__(*args)
    def handle_error(self, request, address):
        error = sys.exc_info()[1]
        if not isinstance(error, (ConnectionError, ssl.SSLError)):
            self.errors.append(repr(error))

with tempfile.TemporaryDirectory(prefix='eflmail-feed-tls-') as tmp:
    ca, key = str(pathlib.Path(tmp)/'cert.pem'), str(pathlib.Path(tmp)/'key.pem')
    subprocess.run(['openssl','req','-x509','-newkey','rsa:2048','-nodes','-days','1',
                    '-subj','/CN=localhost','-addext','subjectAltName=DNS:localhost',
                    '-keyout',key,'-out',ca],check=True,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
    for secure in [False, True]:
        server = FixtureServer(('127.0.0.1',0),Handler)
        if secure:
            context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); context.load_cert_chain(ca,key)
            server.socket = context.wrap_socket(server.socket,server_side=True)
        worker = threading.Thread(target=server.serve_forever); worker.start()
        cases = [('ok','localhost',ca,1),('ok','127.0.0.1',ca,0),('ok','localhost','-',0)] if secure else [
            ('ok','127.0.0.1','-',1),('fail','127.0.0.1','-',0),('invalid','127.0.0.1','-',0),
            ('large','127.0.0.1','-',0),('slow','127.0.0.1','-',0),('redirect','127.0.0.1','-',0)]
        try:
            for path,host,trust,expected in cases:
                url = f'{"https" if secure else "http"}://{host}:{server.server_port}/{path}'
                result = subprocess.run([sys.argv[1],url,trust,str(expected)],capture_output=True,text=True,timeout=5)
                assert result.returncode == 0,(path,host,expected,result.stdout,result.stderr)
                print(('https ' if secure else 'http ')+path+': passed')
        finally: server.shutdown(); server.server_close(); worker.join()
        assert not server.errors, server.errors
