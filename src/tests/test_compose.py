import os
import pathlib
import socket
import subprocess
import sys
import tempfile
import threading
from test_smtp import transaction

for mode in ['success', 'recipient-reject']:
    errors = []
    with tempfile.TemporaryDirectory(prefix='eflmail-compose-') as tmp, socket.socket() as listener:
        listener.bind(('127.0.0.1', 0)); listener.listen(1); listener.settimeout(8)
        path = pathlib.Path(tmp) / 'fixture.conf'
        path.write_text(f'name=Fixture\nimap_host=127.0.0.1\nsmtp_host=127.0.0.1\nsmtp_port={listener.getsockname()[1]}\nsmtp_tls=false\nusername=test\npassword=synthetic\n')
        os.chmod(path, 0o600)
        def serve():
            try:
                conn, _ = listener.accept()
                with conn: transaction(conn, mode)
            except Exception as error: errors.append(repr(error))
        worker = threading.Thread(target=serve); worker.start()
        command = [sys.argv[1], 'compose', str(path), mode]
        if len(sys.argv) > 2: command = [sys.argv[2], '-a', *command]
        result = subprocess.run(command, capture_output=True, text=True, timeout=12)
        worker.join(timeout=9)
        assert not worker.is_alive()
        assert not errors, errors
        assert result.returncode == 0, result.stdout + result.stderr
        print('compose ' + mode + ': passed')
