import http.server
import pathlib
import subprocess
import sys
import tempfile
import threading
import time
FIXTURE = b'BEGIN:VCALENDAR\r\nVERSION:2.0\r\nBEGIN:VEVENT\r\nUID:remote\r\nSUMMARY:Remote fixture\r\nDTSTART:20261212T100000Z\r\nDTEND:20261212T110000Z\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n'
requests = []
class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self,*args): pass
    def do_GET(self):
        requests.append(self.path)
        if self.path == '/slow': time.sleep(.5)
        body = b'bad ICS' if self.path == '/invalid' else FIXTURE
        self.send_response(503 if self.path == '/fail' else 200)
        self.send_header('Content-Length',str(len(body))); self.end_headers()
        try: self.wfile.write(body)
        except (BrokenPipeError,ConnectionResetError): pass
    def do_POST(self): raise AssertionError('read-only feed must not POST')
class FixtureServer(http.server.ThreadingHTTPServer):
    daemon_threads = False
    block_on_close = True
    def __init__(self, *args):
        self.errors = []
        super().__init__(*args)
    def handle_error(self, request, address):
        error = sys.exc_info()[1]
        if not isinstance(error, ConnectionError): self.errors.append(repr(error))
server = FixtureServer(('127.0.0.1',0),Handler)
worker = threading.Thread(target=server.serve_forever); worker.start()
try:
    with tempfile.TemporaryDirectory(prefix='eflmail-feed-ui-') as tmp:
        path = pathlib.Path(tmp)/'calendar.ics'
        command = [sys.argv[1],'feed',str(path),f'http://127.0.0.1:{server.server_port}']
        if len(sys.argv)>2: command = [sys.argv[2],'-a',*command]
        result = subprocess.run(command,capture_output=True,text=True,timeout=18)
        assert result.returncode == 0,result.stdout+result.stderr
        assert not path.exists(), 'remote feed changed local storage'
        assert requests[:4] == ['/ok','/invalid','/fail','/ok'],requests
        print('read-only feed, refresh/errors, return to local, pending-close passed')
finally: server.shutdown(); server.server_close(); worker.join()
assert not server.errors,server.errors
