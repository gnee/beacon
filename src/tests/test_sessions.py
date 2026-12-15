"""Concurrent isolated account sessions against two independent IMAP peers."""
import base64
import pathlib
import ssl
import tempfile
import select
import socket
import subprocess
import sys
import threading
import time

binary = sys.argv[1]
result = subprocess.run([binary, 'unit'], capture_output=True, text=True, timeout=5)
assert result.returncode == 0, (result.stdout, result.stderr)
print('lifecycle/capacity: passed', flush=True)

certificates = tempfile.TemporaryDirectory(prefix='eflmail-session-certificates-')
contexts, cas = [], []
for index in range(2):
    cert = pathlib.Path(certificates.name) / f'ca-{index}.pem'
    key = pathlib.Path(certificates.name) / f'key-{index}.pem'
    subprocess.run(['openssl', 'req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-days', '1',
                    '-keyout', str(key), '-out', str(cert), '-subj', '/CN=localhost',
                    '-addext', 'subjectAltName=DNS:localhost'], check=True, capture_output=True)
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.load_cert_chain(cert, key)
    contexts.append(context);cas.append(str(cert))

for mode in ('independent', 'failure', 'cold-retry', 'reconnect', 'oauth', 'replace', 'password-replace', 'tls', 'tls-failure', 'grant-failure'):
    errors, transcripts = [], [[], []]
    body_counts, idle_counts, login_counts = [0, 0], [0, 0], [0, 0]
    body_seen = [threading.Event(), threading.Event()]
    final_a_closed = threading.Event()
    listeners = [socket.socket(), socket.socket()]
    for listener in listeners:
        listener.bind(('127.0.0.1', 0))
        listener.listen(3)
        listener.settimeout(8)
    oauth = mode in ('reconnect', 'oauth', 'replace', 'grant-failure')

    def serve(index):
        rounds = 2 if index == 0 and mode in ('cold-retry', 'reconnect', 'replace', 'password-replace') else 1
        try:
            for round_number in range(rounds):
                conn, _ = listeners[index].accept()
                if index == 0 and mode == 'cold-retry' and round_number == 0:
                    conn.close();continue  # Transient failure before any greeting/login.
                sent_two = sent_three = False
                try:
                    if mode.startswith('tls'):
                        conn = contexts[index].wrap_socket(conn, server_side=True)
                    with conn:
                        conn.settimeout(3)
                        conn.sendall(b'* OK Private account fixture\r\n')
                        buffer = bytearray()
                        total, idling, sent_two, sent_three = 1, False, False, False
                        deadline = time.monotonic() + 8
                        while time.monotonic() < deadline:
                            if idling:
                                bodies_ready = body_seen[1].is_set() and (body_seen[0].is_set() or mode in ('failure', 'tls-failure', 'grant-failure'))
                                if mode == 'reconnect':
                                    bodies_ready = bodies_ready and body_counts[0] >= 2
                                if index == 0 and mode == 'reconnect' and round_number == 0 and all(event.is_set() for event in body_seen):
                                    break  # Only A reconnects; B must keep its session.
                                if bodies_ready and not sent_two:
                                    total = 2
                                    conn.sendall((b'* 1 FETCH (UID 901 FLAGS (\\Seen))\r\n' if index == 0 else b'') + b'* 2 EXISTS\r\n')
                                    sent_two = True
                                if index == 1 and final_a_closed.is_set() and body_seen[1].is_set() and idle_counts[1] >= 2 and not sent_three:
                                    total = 3
                                    conn.sendall(b'* 3 EXISTS\r\n')
                                    sent_three = True
                            if b'\n' not in buffer:
                                if not (isinstance(conn, ssl.SSLSocket) and conn.pending()) and not select.select([conn], [], [], .01)[0]:
                                    continue
                                chunk = conn.recv(65536)
                                if not chunk:
                                    break
                                buffer.extend(chunk)
                                continue
                            end = buffer.index(b'\n') + 1
                            line = bytes(buffer[:end]); del buffer[:end]
                            transcripts[index].append(line)
                            user = 'account-b' if index else 'account-a'
                            password = 'synthetic-b' if index else 'synthetic-a-rotated' if mode == 'password-replace' and round_number else 'synthetic-a'
                            if line.startswith(b'A001 '):
                                login_counts[index] += 1
                                if oauth:
                                    assert line.startswith(b'A001 AUTHENTICATE XOAUTH2 '), line
                                    expected = f'user={user}\x01auth=Bearer token-{chr(98 if index else 97)}-{round_number + 1}\x01\x01'.encode()
                                    assert base64.b64decode(line.split()[3]) == expected
                                else:
                                    assert line == f'A001 LOGIN "{user}" "{password}"\r\n'.encode(), line
                                conn.sendall(b'A001 NO Refused account A\r\n' if index == 0 and mode == 'failure' else b'A001 OK Authenticated\r\n')
                            elif line == b'A006 CAPABILITY\r\n':
                                conn.sendall(b'* CAPABILITY IMAP4rev1 IDLE AUTH=XOAUTH2\r\nA006 OK Capabilities\r\n')
                            elif line == b'A002 LIST "" "*"\r\n':
                                conn.sendall(b'* LIST () "/" INBOX\r\nA002 OK Listed\r\n')
                            elif line == b'A003 EXAMINE "INBOX"\r\n':
                                conn.sendall(f'* {total} EXISTS\r\n* OK [UIDVALIDITY {222 if index else 111}] Epoch\r\nA003 OK Selected\r\n'.encode())
                            elif line.startswith(b'A004 FETCH '):
                                assert line == f'A004 FETCH 1:{total} (UID FLAGS RFC822.SIZE BODY.PEEK[HEADER.FIELDS (SUBJECT FROM DATE)])\r\n'.encode(), line
                                frames = []
                                for number in range(1, total + 1):
                                    header = f'Subject: Account {"B" if index else "A"} {number}\r\nFrom: {user}@example.invalid\r\n\r\n'.encode()
                                    frames.append(f'* {number} FETCH (UID {900+number} FLAGS () RFC822.SIZE 100 BODY[HEADER.FIELDS (SUBJECT FROM DATE)] {{{len(header)}}}\r\n'.encode() + header + b')\r\n')
                                conn.sendall(b''.join(frames) + b'A004 OK Headers\r\n')
                            elif line == b'A005 UID FETCH 901 (UID BODY.PEEK[]<0.4194305>)\r\n':
                                body = f'Subject: Account {"B" if index else "A"}\r\nContent-Type: text/plain; charset=UTF-8\r\n\r\nBody {"B" if index else "A"} round {round_number}\r\n'.encode()
                                conn.sendall(f'* 1 FETCH (UID 901 BODY[]<0> {{{len(body)}}}\r\n'.encode() + body + b')\r\nA005 OK Body\r\n')
                                body_counts[index] += 1; body_seen[index].set()
                            elif line == b'A008 IDLE\r\n':
                                idle_counts[index] += 1;idling = True;conn.sendall(b'+ idling\r\n')
                            elif line == b'DONE\r\n':
                                assert idling;idling = False;conn.sendall(b'A008 OK Done\r\n')
                            else:
                                raise AssertionError('unexpected command ' + repr(line))
                        else:
                            raise AssertionError('peer deadline')
                except (ConnectionResetError, BrokenPipeError):
                    # These scenarios intentionally destroy transports inside
                    # callbacks while read-only refresh replies may be pending.
                    # A reset before the explicit shutdown trigger is a failure.
                    expected = (index == 1 and sent_three) or (index == 0 and (sent_two or mode in ('failure', 'tls-failure', 'grant-failure')))
                    if not expected:
                        raise
                except ssl.SSLError:
                    expected = (mode == 'tls-failure' and index == 0) or (index == 1 and sent_three) or (index == 0 and sent_two)
                    if not expected:
                        raise
                finally:
                    conn.close()
                if index == 0 and round_number == rounds - 1:
                    final_a_closed.set()
        except Exception as error:
            errors.append((index, repr(error)))

    workers = [threading.Thread(target=serve, args=(i,)) for i in range(2)]
    for worker in workers: worker.start()
    try:
        args = [binary, mode, str(listeners[0].getsockname()[1]), str(listeners[1].getsockname()[1])]
        if mode.startswith('tls'):
            args += [cas[1] if mode == 'tls-failure' else cas[0], cas[1]]
        result = subprocess.run(args, capture_output=True, text=True, timeout=12)
    finally:
        for worker in workers: worker.join(timeout=9)
        for listener in listeners: listener.close()
    assert all(not worker.is_alive() for worker in workers), (mode, 'peer did not finish')
    assert not errors, (mode, errors, result.stdout, result.stderr, transcripts)
    assert result.returncode == 0, (mode, result.stdout, result.stderr, transcripts)
    assert login_counts == ([0, 1] if mode in ('tls-failure', 'grant-failure') else [2, 1] if mode in ('reconnect', 'replace', 'password-replace') else [1, 1]), (mode, login_counts)
    assert idle_counts[1] >= 2, (mode, idle_counts)
    assert not any(b' STORE ' in line or b' APPEND ' in line or b' SMTP ' in line for lines in transcripts for line in lines)
    print(mode + ': passed', flush=True)

certificates.cleanup()
