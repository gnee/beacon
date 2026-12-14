"""Synthetic OAuth peer. Never opens a browser or contacts Google."""
import base64
import hashlib
import http.server
import json
import os
import subprocess
import sys
import threading
import time
import http.client
import urllib.parse
import urllib.request

class Server(http.server.ThreadingHTTPServer):
    daemon_threads = True

class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def reply(self, body, status=200):
        payload = json.dumps(body).encode() if not isinstance(body, bytes) else body
        self.send_response(status)
        self.send_header('Content-Length', str(len(payload)))
        self.end_headers()
        try:
            self.wfile.write(payload)
        except (BrokenPipeError, ConnectionResetError):
            pass

    def do_POST(self):
        form = urllib.parse.parse_qs(self.rfile.read(int(self.headers['Content-Length'])).decode())
        if self.path == '/revoke':
            assert form['token'] == [getattr(self.server, 'refresh', 'fixture-refresh')]
            self.reply(b'')
            return
        scenario = self.path.rsplit('/', 1)[-1]
        if scenario.startswith('auth'):
            assert form['grant_type'] == ['authorization_code']
            assert form['code'] == ['fixture-code']
            assert form['redirect_uri'] == self.server.auth['redirect_uri']
            challenge = base64.urlsafe_b64encode(hashlib.sha256(form['code_verifier'][0].encode()).digest()).decode().rstrip('=')
            assert challenge == self.server.auth['code_challenge'][0]
        else:
            assert form['grant_type'] == ['refresh_token']
            assert form['refresh_token'] == ['fixture-refresh']
        assert form['client_id'] == ['fixture-desktop']
        if scenario == 'slow':
            time.sleep(.6)
        if scenario == 'invalid-client':
            self.reply({'error':'invalid_client'}, 400)
            return
        if scenario == 'invalid-grant':
            self.reply({'error': 'invalid_grant', 'error_description': 'DO-NOT-LOG-fixture-refresh'}, 400)
            return
        if scenario == 'invalid-json':
            self.reply(b'{broken')
            return
        if scenario == 'oversized':
            self.reply(b'x' * 40000)
            return
        result = dict(access_token='fixture-access', token_type='Bearer', expires_in=3600, scope='openid email https://mail.google.com/')
        if scenario.startswith('auth') or scenario == 'rotate':
            result['refresh_token'] = 'fixture-rotated' if scenario == 'rotate' else 'fixture-refresh'
        if scenario == 'auth-missing-refresh':
            result.pop('refresh_token')
        if scenario == 'auth-scope':
            result['scope'] = 'openid email'
        if scenario == 'auth-bad-scope':
            result['scope'] = 7
        if scenario == 'bad-refresh':
            result['refresh_token'] = 7
        if scenario == 'bad-expiry':
            result['expires_in'] = '3600'
        if scenario == 'bad-token':
            result['access_token'] = 'fixture\r\naccess'
        if scenario == 'rotate' and getattr(self.server, 'track_rotation', False):
            self.server.refresh = 'fixture-rotated'
        self.reply(result)

    def do_GET(self):
        assert self.headers['Authorization'] == 'Bearer fixture-access'
        scenario = self.path.rsplit('/', 1)[-1]
        self.reply(dict(sub='fixture-subject', email='other@example.invalid' if scenario == 'auth-identity' else 'fixture@example.invalid', email_verified=scenario != 'auth-unverified'))

def main():
    server = Server(('127.0.0.1', 0), Handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    base = f'http://127.0.0.1:{server.server_port}'
    scenarios = ['auth-ok', 'auth-missing-refresh', 'auth-scope', 'auth-bad-scope', 'auth-identity', 'auth-unverified', 'deny', 'state', 'duplicate', 'wait', 'cancel', 'detach', 'refresh', 'rotate', 'invalid-grant', 'invalid-json', 'oversized', 'revoke', 'slow', 'invalid-client', 'bad-refresh', 'bad-expiry', 'bad-token']
    try:
        for scenario in scenarios:
            proc = subprocess.Popen([sys.argv[1], base, scenario, '-'], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, env={**os.environ, 'EINA_LOG_LEVEL': '0'})
            first = ''
            if scenario.startswith('auth') or scenario in ['deny', 'state', 'duplicate', 'wait', 'cancel', 'detach']:
                first = proc.stdout.readline()
                assert first.startswith('URL '), (scenario, first)
                params = urllib.parse.parse_qs(urllib.parse.urlsplit(first[4:].strip()).query)
                assert params['scope'] == ['openid email https://mail.google.com/']
                assert params['access_type'] == ['offline']
                assert params['code_challenge_method'] == ['S256']
                assert len(params['state'][0]) == 43
                server.auth = params
                if scenario not in ['wait', 'cancel', 'detach']:
                    query = dict(state='wrong' if scenario == 'state' else params['state'][0])
                    query.update(error='access_denied') if scenario == 'deny' else query.update(code='fixture-code')
                    callback = params['redirect_uri'][0] + '?' + urllib.parse.urlencode(query)
                    if scenario == 'auth-ok':
                        target = urllib.parse.urlsplit(callback)
                        conn = http.client.HTTPConnection(target.hostname, target.port, timeout=1)
                        conn.request('GET',target.path+'?'+target.query,headers={'Host':'forged.invalid'})
                        assert conn.getresponse().status == 400
                        conn.close()
                    if scenario == 'duplicate':
                        callback += '&code=second'
                    try:
                        with urllib.request.urlopen(callback, timeout=2) as response:
                            assert response.status == 200
                    except urllib.error.HTTPError as error:
                        assert error.code == 400
            out, err = proc.communicate(timeout=5)
            assert proc.returncode == 0, (scenario, out, err[-3000:])
            assert 'fixture-access' not in out + err and 'fixture-refresh' not in out + err
            if scenario == 'invalid-grant':
                assert 'sign in again' in out
            print(scenario, 'OK')
    finally:
        server.shutdown()

if __name__ == "__main__":
    main()
