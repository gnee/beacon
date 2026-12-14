"""Independent IMAP IDLE/NOOP/reconnect server; no real service or mail."""
import socket
import subprocess
import sys
import threading

for mode in ['idle', 'poll', 'reconnect', 'idle-body', 'busy-update']:
    errors, idle_rounds, logins = [], [], []
    with socket.socket() as listener:
        listener.bind(('127.0.0.1', 0))
        listener.listen(2)
        listener.settimeout(4)
        port = listener.getsockname()[1]

        def serve():
            try:
                for session in range(2 if mode == 'reconnect' else 1):
                    conn, _ = listener.accept()
                    with conn, conn.makefile('rb') as stream:
                        conn.settimeout(4)
                        conn.sendall(b'* OK Local monitor fixture\r\n')
                        message_count = 2 if session else 1
                        for line in stream:
                            if line == b'A001 LOGIN "test" "synthetic"\r\n':
                                logins.append(1)
                                conn.sendall(b'A001 OK Authenticated\r\n')
                            elif line == b'A006 CAPABILITY\r\n':
                                caps = b'IMAP4rev1' + (b'' if mode == 'poll' else b' IDLE')
                                conn.sendall(b'* CAPABILITY ' + caps + b'\r\nA006 OK Capabilities\r\n')
                            elif line == b'A002 LIST "" "*"\r\n':
                                conn.sendall(b'* LIST () "/" INBOX\r\nA002 OK Done\r\n')
                            elif line == b'A003 EXAMINE "INBOX"\r\n':
                                conn.sendall(f'* {message_count} EXISTS\r\nA003 OK Selected\r\n'.encode())
                            elif line.startswith(b'A004 FETCH '):
                                assert line == f'A004 FETCH 1:{message_count} (UID FLAGS RFC822.SIZE BODY.PEEK[HEADER.FIELDS (SUBJECT FROM DATE)])\r\n'.encode()
                                for number in range(1, message_count + 1):
                                    header = f'Subject: Monitor {number}\r\n\r\n'.encode()
                                    conn.sendall(f'* {number} FETCH (UID {900+number} BODY[HEADER.FIELDS (SUBJECT FROM DATE)] {{{len(header)}}}\r\n'.encode() + header + b')\r\n')
                                conn.sendall(b'A004 OK Done\r\n')
                            elif line == b'A008 IDLE\r\n':
                                idle_rounds.append(1)
                                conn.sendall(b'+ idling\r\n')
                                if mode == 'reconnect' and session == 0:
                                    break  # deliberate disconnect; next accept must reauthenticate
                                if mode == 'idle' and len(idle_rounds) >= 2:
                                    message_count = 2
                                    conn.sendall(b'* 2 EXISTS\r\n')
                            elif line == b'DONE\r\n':
                                conn.sendall(b'A008 OK IDLE finished\r\n')
                            elif line == b'A007 NOOP\r\n':
                                assert mode == 'poll'
                                message_count = 2
                                conn.sendall(b'* 2 EXISTS\r\nA007 OK Poll complete\r\n')
                            elif line == b'A005 UID FETCH 901 (UID BODY.PEEK[]<0.4194305>)\r\n':
                                assert mode in ['idle-body', 'busy-update']
                                if mode == 'busy-update':
                                    message_count = 2
                                    conn.sendall(b'* 2 EXISTS\r\n')
                                body = b'Subject: Monitor\r\n\r\nMonitor body'
                                conn.sendall(f'* 1 FETCH (UID 901 BODY[]<0> {{{len(body)}}}\r\n'.encode() + body + b')\r\nA005 OK Done\r\n')
                            else:
                                raise AssertionError('unexpected command/state')
            except Exception as error:
                errors.append(repr(error))

        worker = threading.Thread(target=serve)
        worker.start()
        result = subprocess.run([sys.argv[1], '--monitor', str(port), mode],
                                capture_output=True, text=True, timeout=5)
        worker.join(timeout=5)
        assert not worker.is_alive(), mode + ': mock did not finish'
        assert not errors, (mode, errors)
        assert result.returncode == 0, mode + ': ' + result.stdout + result.stderr
        assert len(logins) == (2 if mode == 'reconnect' else 1), (mode, logins)
        if mode == 'idle':
            assert len(idle_rounds) >= 2, 'IDLE was not renewed'
        print(mode + ': passed')
