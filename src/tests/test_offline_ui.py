"""Synthetic online/offline restarts and protected cache clear; never delivers mail."""
import collections
import os
import pathlib
import re
import select
import socket
import sqlite3
import subprocess
import sys
import tempfile
import threading
import time
os.environ.pop('EFLMAIL_PASSWORD',None);os.environ.pop('EFLMAIL_GOOGLE_CLIENT_ID',None)

def raw(uid,folder):
    return f'Subject: Synthetic\r\n\r\nOffline body {uid} in {folder}\n'.encode()+b'synthetic data '*500

with tempfile.TemporaryDirectory(prefix='eflmail-offline-ui-') as tmp,socket.socket() as listener:
    listener.bind(('127.0.0.1',0));listener.listen(4);listener.settimeout(.1)
    config=pathlib.Path(tmp,'account.conf');config.write_text(f'name=Synthetic\nusername=fixture\npassword=synthetic\nimap_host=127.0.0.1\nimap_port={listener.getsockname()[1]}\nimap_tls=false\nsmtp_host=smtp.example.invalid\n');config.chmod(0o600)
    failures=[];commands=[];lifecycle=[];downloads=collections.Counter();stop=threading.Event()
    def peer():
        try:
            accepted=0
            while accepted<3 and not stop.is_set():
                try: conn,_=listener.accept()
                except TimeoutError: continue
                accepted+=1;lifecycle.append(('accept',accepted));folder='INBOX'
                try:
                    with conn,conn.makefile('rb') as stream:
                        conn.settimeout(20);conn.sendall(b'* OK mock\r\n')
                        for line in stream:
                            commands.append(line)
                            if line.startswith(b'A001 LOGIN '): reply=b'A001 OK\r\n'
                            elif line==b'A006 CAPABILITY\r\n': reply=b'* CAPABILITY IMAP4rev1\r\nA006 OK\r\n'
                            elif line==b'A002 LIST "" "*"\r\n': reply=b'* LIST () "/" INBOX\r\n* LIST () "/" Archive\r\nA002 OK\r\n'
                            elif line.startswith(b'A003 EXAMINE '):
                                folder='INBOX' if b'INBOX' in line else 'Archive'
                                reply=f'* {4 if folder=="INBOX" else 2} EXISTS\r\n* OK [UIDVALIDITY 7]\r\nA003 OK\r\n'.encode()
                            elif line.startswith(b'A004 FETCH '):
                                match=re.match(rb'A004 FETCH (\d+):(\d+) ',line);assert match,line
                                first,last=map(int,match.groups());assert last-first<50
                                payload=[]
                                for seq in range(first,last+1):
                                    uid=seq if folder=='INBOX' else seq+10
                                    header=f'Subject: {folder} {uid}\r\nFrom: fixture@example.invalid\r\n\r\n'.encode()
                                    payload.append(f'* {seq} FETCH (UID {uid} RFC822.SIZE {len(raw(uid,folder))} BODY[HEADER.FIELDS (SUBJECT FROM DATE)] {{{len(header)}}}\r\n'.encode()+header+b')\r\n')
                                reply=b''.join(payload)+b'A004 OK\r\n'
                            elif line.startswith(b'A005 UID FETCH '):
                                uid=int(line.split()[3]);downloads[folder,uid]+=1;body=raw(uid,folder);time.sleep(.04)
                                if accepted==3 and uid==4:
                                    conn.sendall(b'A005 NO Synthetic unavailable\r\n');continue
                                reply=f'* 1 FETCH (UID {uid} BODY[] {{{len(body)}}}\r\n'.encode()+body+b')\r\nA005 OK\r\n'
                            elif line==b'A007 NOOP\r\n': reply=b'A007 OK\r\n'
                            else: raise AssertionError('Unexpected or mutating IMAP command: '+repr(line))
                            conn.sendall(reply)
                except (BrokenPipeError,ConnectionResetError): pass  # Deliberate interruption before a body completes.
                lifecycle.append(('closed',accepted))
        except Exception as error: failures.append((repr(error),accepted,lifecycle,commands[-10:]))
    thread=threading.Thread(target=peer,daemon=True);thread.start()
    for scenario in ['interrupt','complete','error','offline','google']:
        error_config=pathlib.Path(tmp,'error.conf')
        if scenario=='error': error_config.write_text(config.read_text()); error_config.chmod(0o600)
        command=[sys.argv[1],str(error_config if scenario=='error' else config),tmp,scenario]
        if len(sys.argv)>2: command=[sys.argv[2],'-a',*command]
        env={**os.environ,'EINA_LOG_LEVEL':'0','GIO_USE_VFS':'local','GSETTINGS_BACKEND':'memory','DBUS_SESSION_BUS_ADDRESS':'unix:path='+tmp+'/absent-bus'}
        result=subprocess.run(command,capture_output=True,text=True,timeout=32,env=env)
        assert result.returncode==0 and not failures,(scenario,result.stdout,result.stderr[-5000:],failures,lifecycle,commands[-10:])
        print(scenario,'OK',flush=True)
        if scenario=='complete':
            assert downloads['INBOX',4]==1 and downloads['INBOX',3]==1,downloads
            with sqlite3.connect(pathlib.Path(tmp,'accounts.sqlite')) as db:
                count=db.execute('SELECT count(*) FROM bodies c JOIN memberships b ON c.account_id=b.account_id AND c.message_id=b.message_id JOIN mailboxes f ON f.account_id=b.account_id AND f.id=b.mailbox_id WHERE f.wire_name="Archive"').fetchone()[0]
                assert count==2,count
        if scenario=='error':
            thread.join(2);assert not thread.is_alive()
            assert downloads['INBOX',4]==2, ('Unavailable selection was retried by unrelated background downloads',downloads)
        if scenario in ['offline','google']:
            assert not select.select([listener],[],[],0)[0], 'Offline startup attempted an IMAP connection'
    stop.set();thread.join(2)
    assert not any(word in line.upper().split() for line in commands for word in [b'STORE',b'APPEND',b'EXPUNGE',b'DELETE',b'MOVE',b'COPY']),commands
    print('Completed bodies reused; cache clear preserved protected data and issued no server mutation')
