"""Synthetic startup/account boundaries; no external credentials or services."""
import os
import pathlib
import socket
import subprocess
import sys
import tempfile
import threading

cases = ['welcome', 'demo', 'configured-invalid', 'transition-invalid',
         'configured-success', 'transition-success', 'configured-reject',
         'transition-reject', 'configured-empty', 'transition-empty']
if '--desktop-subset' in sys.argv:
    sys.argv.remove('--desktop-subset')
    cases = ['welcome', 'demo', 'transition-invalid', 'transition-success',
             'configured-reject', 'configured-empty']

for scenario in cases:
    errors = []
    network = not (scenario in ['welcome', 'demo'] or 'invalid' in scenario)
    with tempfile.TemporaryDirectory(prefix='eflmail-onboarding-') as tmp, socket.socket() as listener:
        listener.bind(('127.0.0.1', 0))
        listener.listen(1)
        listener.settimeout(8)
        path = pathlib.Path(tmp) / 'account.conf'
        if 'invalid' not in scenario:
            path.write_text(f'name=Synthetic account\nimap_host=127.0.0.1\nimap_port={listener.getsockname()[1]}\nimap_tls=false\nsmtp_host=smtp.example.invalid\nusername=test\npassword=synthetic\n')
            os.chmod(path, 0o600)

        def serve():
            try:
                conn, _ = listener.accept()
                with conn, conn.makefile('rb') as stream:
                    conn.settimeout(8)
                    conn.sendall(b'* OK Onboarding fixture\r\n')
                    for line in stream:
                        if line == b'A001 LOGIN "test" "synthetic"\r\n':
                            reply = b'A001 NO Onboarding rejected\r\n' if 'reject' in scenario else b'A001 OK Authenticated\r\n'
                        elif line == b'A006 CAPABILITY\r\n':
                            reply = b'* CAPABILITY IMAP4rev1\r\nA006 OK Capabilities\r\n'
                        elif line == b'A002 LIST "" "*"\r\n':
                            reply = b'A002 OK Done\r\n' if 'empty' in scenario else b'* LIST () "/" OnlyServerFolder\r\nA002 OK Done\r\n'
                        elif line == b'A003 EXAMINE "OnlyServerFolder"\r\n':
                            reply = b'* 1 EXISTS\r\nA003 OK Selected\r\n'
                        elif line == b'A004 FETCH 1:1 (UID FLAGS RFC822.SIZE BODY.PEEK[HEADER.FIELDS (SUBJECT FROM DATE)])\r\n':
                            header = b'Subject: Server account message\r\nFrom: Test <test@example.invalid>\r\n\r\n'
                            reply = f'* 1 FETCH (UID 71 BODY[HEADER.FIELDS (SUBJECT FROM DATE)] {{{len(header)}}}\r\n'.encode() + header + b')\r\nA004 OK Done\r\n'
                        elif line == b'A005 UID FETCH 71 (UID BODY.PEEK[]<0.4194305>)\r\n':
                            body = b'Subject: Server account message\r\n\r\nServer body'
                            reply = f'* 1 FETCH (UID 71 BODY[]<0> {{{len(body)}}}\r\n'.encode() + body + b')\r\nA005 OK Done\r\n'
                        else:
                            raise AssertionError('unexpected onboarding command')
                        conn.sendall(reply)
            except Exception as error:
                errors.append(repr(error))

        worker = threading.Thread(target=serve) if network else None
        if worker: worker.start()
        command = [sys.argv[1], scenario]
        if scenario not in ['welcome', 'demo']: command.append(str(path))
        if len(sys.argv) > 2: command = [sys.argv[2], '-a', *command]
        result = subprocess.run(command, capture_output=True, text=True, timeout=16)
        if worker:
            worker.join(timeout=9)
            assert not worker.is_alive(), scenario + ': mock did not finish'
        assert not errors, (scenario, errors)
        assert result.returncode == 0, (scenario, result.stdout, result.stderr)
        print(scenario + ': passed', flush=True)
