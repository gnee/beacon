import base64
import os
import socket
import subprocess
import sys
import threading

for scenario in ['ok','reject','invalid','missing','reconnect']:
    server=socket.socket(); server.bind(('127.0.0.1',0)); server.listen(2); server.settimeout(5)
    failures=[]
    def peer():
        try:
            for attempt in range(2 if scenario=='reconnect' else 1):
                conn,_=server.accept()
                with conn:
                    conn.settimeout(3)
                    reader=conn.makefile('rb')
                    conn.sendall(b'* OK mock\r\n')
                    line=reader.readline()
                    if scenario in ['invalid','missing']:
                        assert line==b''
                        continue
                    assert line.startswith(b'A001 AUTHENTICATE XOAUTH2 '), line
                    assert base64.b64decode(line.split()[3])==b'user=fixture@example.invalid\x01auth=Bearer fixture-access\x01\x01'
                    if scenario=='reject':
                        conn.sendall(b'+ eyJzdGF0dXMiOiI0MDEifQ==\r\n')
                        assert reader.readline()==b'\r\n'
                        conn.sendall(b'A001 NO fixture-access\r\n')
                        continue
                    conn.sendall(b'A001 OK authorized\r\n')
                    assert reader.readline()==b'A006 CAPABILITY\r\n'
                    conn.sendall(b'* CAPABILITY IMAP4rev1\r\nA006 OK\r\n')
                    assert reader.readline()==b'A002 LIST "" "*"\r\n'
                    conn.sendall(b'* LIST () "/" INBOX\r\nA002 OK\r\n')
                    if scenario=='reconnect' and attempt==0:
                        conn.sendall(b'* BYE reconnect fixture\r\n')
        except Exception as error:
            failures.append(error)
    thread=threading.Thread(target=peer,daemon=True); thread.start()
    run=subprocess.run([sys.argv[1],str(server.getsockname()[1]),scenario],capture_output=True,text=True,timeout=6,env={**os.environ,'EINA_LOG_LEVEL':'0'})
    thread.join(5); server.close()
    assert run.returncode==0 and not failures, (scenario,run.stdout,run.stderr,failures)
    assert 'fixture-access' not in run.stdout+run.stderr
    print(scenario,'OK')
