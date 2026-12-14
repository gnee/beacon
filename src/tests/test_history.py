"""10,000 synthetic headers over loopback, actual temporary SQLite, no mail sent."""
import os
import pathlib
import re
import socket
import subprocess
import sys
import tempfile
import threading

for scenario in ['static','expunge','missing','duplicate','gmail','append','gmail-generic']:
    with tempfile.TemporaryDirectory(prefix='eflmail-history-') as tmp,socket.socket() as listener:
        listener.bind(('127.0.0.1',0));listener.listen(1);listener.settimeout(8)
        failures=[]
        def serve():
            deleted=False; appended=False; fetches=0
            try:
                conn,_=listener.accept()
                with conn,conn.makefile('rb') as stream:
                    conn.settimeout(20);conn.sendall(b'* OK mock\r\n')
                    for line in stream:
                        if line.startswith(b'A001 LOGIN '): reply=b'A001 OK\r\n'
                        elif line==b'A006 CAPABILITY\r\n': reply=b'* CAPABILITY IMAP4rev1'+(b' X-GM-EXT-1' if scenario.startswith('gmail') else b'')+b'\r\nA006 OK\r\n'
                        elif line==b'A002 LIST "" "*"\r\n': reply=b'* LIST () "/" Archive\r\nA002 OK\r\n'
                        elif line==b'A003 EXAMINE "Archive"\r\n': reply=f'* {9999 if deleted else 10001 if appended else 10000} EXISTS\r\n* OK [UIDVALIDITY 42]\r\nA003 OK\r\n'.encode()
                        elif line.startswith(b'A004 FETCH '):
                            match=re.fullmatch(rb'A004 FETCH (\d+):(\d+) \(UID FLAGS RFC822.SIZE (?:X-GM-MSGID )?BODY.PEEK\[HEADER.FIELDS \(SUBJECT FROM DATE\)\]\)\r\n',line)
                            assert match,line
                            first,last=map(int,match.groups());assert 1<=first<=last<=(10001 if appended else 10000) and last-first<50
                            fetches+=1; payload=[]
                            if scenario=='append' and fetches==2:
                                appended=True;payload.append(b'* 10001 EXISTS\r\n')
                            if scenario=='expunge' and fetches==2:
                                deleted=True;payload.append(b'* 1 EXPUNGE\r\n')
                            sequences=list(range(first,last+1))
                            if scenario=='missing': sequences=sequences[1:]
                            if scenario=='duplicate': sequences.insert(0,first)
                            for seq in sequences:
                                uid=(seq+int(deleted))*3
                                header=f'Subject: Synthetic\t{uid}\r\nFrom: fixture@example.invalid\r\nDate: Synthetic\tdate\r\n\r\n'.encode()
                                gmail=f'X-GM-MSGID {2**64-seq} ' if scenario.startswith('gmail') else ''
                                flags=r'\Draft' if uid==30000 else r'\Drafted'
                                payload.append(f'* {seq} FETCH (UID {uid} FLAGS ({flags}) RFC822.SIZE 256 {gmail}BODY[HEADER.FIELDS (SUBJECT FROM DATE)] {{{len(header)}}}\r\n'.encode()+header+b')\r\n')
                            reply=b''.join(payload)+b'A004 OK\r\n'
                        elif line.startswith(b'A005 UID FETCH 30000 '):
                            raw=b'Subject: Synthetic\r\n\r\nOn demand'
                            reply=f'* 1 FETCH (UID 30000 BODY[] {{{len(raw)}}}\r\n'.encode()+raw+b')\r\nA005 OK\r\n'
                        else: raise AssertionError(line)
                        conn.sendall(reply)
            except Exception as error: failures.append(repr(error))
        worker=threading.Thread(target=serve,daemon=True);worker.start()
        run=subprocess.run([sys.argv[1],str(listener.getsockname()[1]),tmp,scenario],capture_output=True,text=True,timeout=30,env={**os.environ,'EINA_LOG_LEVEL':'0','GIO_USE_VFS':'local'})
        worker.join(2)
        assert run.returncode==0 and not failures,(scenario,run.stdout,run.stderr[-4000:],failures)
        assert pathlib.Path(tmp,'accounts.sqlite').exists() == (scenario not in ['missing','duplicate'])
        print(scenario,'OK')
