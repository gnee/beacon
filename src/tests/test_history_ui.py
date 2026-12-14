"""Exercise the production UI on synthetic complete-history IMAP and real temp SQLite."""
import os
import pathlib
import re
import socket
import subprocess
import sys
import tempfile
import threading

for scenario in (['switch']*8 if '--stress-switch' in sys.argv else ['browse','cancel','switch']):
    with tempfile.TemporaryDirectory(prefix='eflmail-history-ui-') as tmp,socket.socket() as listener:
        listener.bind(('127.0.0.1',0));listener.listen(1);listener.settimeout(8)
        failures=[]
        config=pathlib.Path(tmp,'account.conf')
        config.write_text(f'name=Synthetic history\nusername=fixture\npassword=synthetic\nimap_host=127.0.0.1\nimap_port={listener.getsockname()[1]}\nimap_tls=false\nsmtp_host=smtp.example.invalid\n')
        config.chmod(0o600)
        def serve():
            mailbox='';archive_selects=0
            try:
                conn,_=listener.accept()
                with conn,conn.makefile('rb') as stream:
                    conn.settimeout(60);conn.sendall(b'* OK mock\r\n')
                    for line in stream:
                        if line.startswith(b'A001 LOGIN '): reply=b'A001 OK\r\n'
                        elif line==b'A006 CAPABILITY\r\n': reply=b'* CAPABILITY IMAP4rev1\r\nA006 OK\r\n'
                        elif line==b'A002 LIST "" "*"\r\n': reply=b'* LIST () "/" INBOX\r\n* LIST () "/" Archive\r\nA002 OK\r\n'
                        elif line.startswith(b'A003 EXAMINE '):
                            mailbox='INBOX' if b'INBOX' in line else 'Archive'
                            if mailbox=='Archive': archive_selects+=1
                            total=10000 if mailbox=='INBOX' else 140
                            reply=f'* {total} EXISTS\r\n* OK [UIDVALIDITY {43 if archive_selects>1 else 42}]\r\nA003 OK\r\n'.encode()
                        elif line.startswith(b'A004 FETCH '):
                            match=re.match(rb'A004 FETCH (\d+):(\d+) ',line);assert match,line
                            first,last=map(int,match.groups());assert 1<=first<=last and last-first<50
                            payload=[]
                            for seq in range(first,last+1):
                                uid=seq*3;label='Reused' if mailbox=='Archive' and archive_selects>1 else mailbox
                                header=f'Subject: {label} {uid}\r\nFrom: fixture@example.invalid\r\n\r\n'.encode()
                                body_size=len(f'Subject: Synthetic\r\n\r\nBody {uid} in {mailbox}'.encode())
                                payload.append(f'* {seq} FETCH (UID {uid} RFC822.SIZE {body_size} BODY[HEADER.FIELDS (SUBJECT FROM DATE)] {{{len(header)}}}\r\n'.encode()+header+b')\r\n')
                            reply=b''.join(payload)+b'A004 OK\r\n'
                        elif line.startswith(b'A005 UID FETCH '):
                            uid=int(line.split()[3]);raw=f'Subject: Synthetic\r\n\r\nBody {uid} in {mailbox}'.encode()
                            reply=f'* 1 FETCH (UID {uid} BODY[] {{{len(raw)}}}\r\n'.encode()+raw+b')\r\nA005 OK\r\n'
                        elif line==b'A007 NOOP\r\n': reply=b'A007 OK\r\n'
                        else: raise AssertionError(line)
                        conn.sendall(reply)
            except (BrokenPipeError,ConnectionResetError):
                if scenario not in ['cancel','switch']: failures.append('Unexpected disconnect')
            except Exception as error: failures.append(repr(error))
        worker=threading.Thread(target=serve,daemon=True);worker.start()
        command=[sys.argv[1],str(config),tmp,scenario]
        if len(sys.argv)>2: command=[sys.argv[2],'-a',*command]
        run=subprocess.run(command,capture_output=True,text=True,timeout=60,env={**os.environ,'EINA_LOG_LEVEL':'0','GIO_USE_VFS':'local'})
        worker.join(2)
        assert run.returncode==0 and not failures,(scenario,run.stdout,run.stderr[-5000:],failures)
        if run.stdout.strip(): print(run.stdout.strip(),flush=True)
        print(scenario,'OK',flush=True)
