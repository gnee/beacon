"""TLS validation of the OAuth HTTP client, with disposable synthetic certificates."""
import os
import pathlib
import ssl
import subprocess
import sys
import tempfile
import threading
from test_oauth import Server,Handler
class TlsServer(Server):
    # Rejected TLS clients can still be unwinding a request handler when the
    # fixture finishes. Join those threads before Python closes stderr.
    daemon_threads = False

    def get_request(self):
        request, address = super().get_request()
        request.settimeout(2)
        return request, address

with tempfile.TemporaryDirectory(prefix='eflmail-oauth-tls-') as tmp:
    cert=str(pathlib.Path(tmp,'cert.pem'));key=str(pathlib.Path(tmp,'key.pem'))
    subprocess.run(['openssl','req','-x509','-newkey','rsa:2048','-nodes','-days','1','-subj','/CN=localhost','-addext','subjectAltName=DNS:localhost','-keyout',key,'-out',cert],check=True,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
    server=TlsServer(('127.0.0.1',0),Handler)
    context=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER);context.load_cert_chain(cert,key)
    server.socket=context.wrap_socket(server.socket,server_side=True)
    worker=threading.Thread(target=server.serve_forever)
    worker.start()
    try:
        for host,trust,scenario in [('localhost',cert,'tls-ok'),('localhost','-','tls-untrusted'),('127.0.0.1',cert,'tls-wrong-host')]:
            run=subprocess.run([sys.argv[1],f'https://{host}:{server.server_port}',scenario,trust],capture_output=True,text=True,timeout=4,env={**os.environ,'EINA_LOG_LEVEL':'0'})
            assert run.returncode==0,(scenario,run.stdout,run.stderr)
            if scenario!='tls-ok': assert 'TLS verification failed' in run.stdout
            print(scenario,'OK')
    finally:
        server.shutdown()
        server.server_close()
        worker.join(timeout=3)
        assert not worker.is_alive()
