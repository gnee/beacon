"""One configured synthetic account reads IMAP and submits to an SMTP sink."""
import os
import pathlib
import socket
import subprocess
import sys
import tempfile
import threading
from test_smtp import transaction
errors = []

def serve_imap(listener):
    try:
        conn,_ = listener.accept()
        with conn, conn.makefile('rb') as stream:
            conn.settimeout(10); conn.sendall(b'* OK Integrated fixture\r\n')
            for line in stream:
                if line == b'A001 LOGIN "test" "synthetic"\r\n': reply = b'A001 OK Authenticated\r\n'
                elif line == b'A006 CAPABILITY\r\n': reply = b'* CAPABILITY IMAP4rev1\r\nA006 OK Capabilities\r\n'
                elif line == b'A002 LIST "" "*"\r\n': reply = b'* LIST () "/" INBOX\r\nA002 OK Done\r\n'
                elif line == b'A003 EXAMINE "INBOX"\r\n': reply = b'* 1 EXISTS\r\nA003 OK Selected\r\n'
                elif line == b'A004 FETCH 1:1 (UID FLAGS RFC822.SIZE BODY.PEEK[HEADER.FIELDS (SUBJECT FROM DATE)])\r\n':
                    header = b'Subject: Integrated fixture\r\nFrom: Local <fixture@example.invalid>\r\n\r\n'
                    reply = f'* 1 FETCH (UID 1 BODY[HEADER.FIELDS (SUBJECT FROM DATE)] {{{len(header)}}}\r\n'.encode()+header+b')\r\nA004 OK Done\r\n'
                elif line == b'A005 UID FETCH 1 (UID BODY.PEEK[]<0.4194305>)\r\n':
                    body = b'Subject: Integrated fixture\r\n\r\nIntegrated body'
                    reply = f'* 1 FETCH (UID 1 BODY[]<0> {{{len(body)}}}\r\n'.encode()+body+b')\r\nA005 OK Done\r\n'
                else: raise AssertionError('unexpected integrated IMAP command')
                conn.sendall(reply)
    except Exception as error: errors.append(repr(error))

def serve_smtp(listener):
    try:
        conn,_ = listener.accept()
        with conn: transaction(conn)
    except Exception as error: errors.append(repr(error))

with tempfile.TemporaryDirectory(prefix='eflmail-integrated-') as tmp, socket.socket() as imap, socket.socket() as smtp:
    for listener in [imap,smtp]: listener.bind(('127.0.0.1',0)); listener.listen(1); listener.settimeout(10)
    path = pathlib.Path(tmp)/'account.conf'
    path.write_text(f'name=Integrated fixture\nimap_host=127.0.0.1\nimap_port={imap.getsockname()[1]}\nimap_tls=false\nsmtp_host=127.0.0.1\nsmtp_port={smtp.getsockname()[1]}\nsmtp_tls=false\nusername=test\npassword=synthetic\n')
    os.chmod(path,0o600)
    threads = [threading.Thread(target=serve_imap,args=(imap,)),threading.Thread(target=serve_smtp,args=(smtp,))]
    for worker in threads: worker.start()
    command = [sys.argv[1],'integrated',str(path),'success']
    if len(sys.argv)>2: command = [sys.argv[2],'-a',*command]
    env = os.environ.copy(); env["XDG_DATA_HOME"] = tmp
    result = subprocess.run(command,capture_output=True,text=True,timeout=15,env=env)
    for worker in threads: worker.join(timeout=11)
    assert all(not worker.is_alive() for worker in threads)
    assert not errors,errors
    assert result.returncode == 0,result.stdout+result.stderr
    print('one-account IMAP reading and SMTP composition/submission passed')
