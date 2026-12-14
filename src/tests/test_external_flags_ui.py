"""Native Seen reconciliation; a private Unix socket signals actual UI readiness."""
import os, pathlib, socket, subprocess, sys, tempfile, threading
for mode in ('uid','old','sequence','unknown','guards'):
    commands, errors = [], []
    selections = 0
    updated = False
    connected = threading.Event()
    lock = threading.Lock()
    with tempfile.TemporaryDirectory(prefix='eflmail-external-ui-') as tmp, socket.socket() as listener, socket.socket(socket.AF_UNIX) as control:
        listener.bind(('127.0.0.1',0));listener.listen(1);listener.settimeout(12)
        control.bind(tmp+'/control');control.listen(2);control.settimeout(12)
        client = None
        def send(data):
            with lock: client.sendall(data+b'\r\n')
        def notify():
            global updated
            try:
                assert connected.wait(12)
                for _ in range(2 if mode=='uid' else 1):
                    connection,_=control.accept()
                    with connection: value=connection.recv(1)
                    if value==b'G': return
                    updated=value==b'1'
                    uid=b'1' if mode=='old' else b'999999' if mode=='unknown' else b'400'
                    send(b'* 1 FETCH ('+(b'' if mode=='sequence' else b'UID '+uid+b' ')+b'FLAGS ('+(b'\\Seen' if updated else b'')+b'))')
            except Exception as error: errors.append(('notify',repr(error)))
        def serve():
            global client,selections
            try:
                client,_=listener.accept();connected.set()
                with client,client.makefile('rb') as stream:
                    client.settimeout(12);send(b'* OK Synthetic native flags')
                    for line in stream:
                        commands.append(line)
                        assert not any(word in line.upper() for word in (b'STORE',b'EXPUNGE',b'CLOSE',b'APPEND',b'COPY',b'MOVE',b'SELECT ')),line
                        tag=line[:4]
                        if tag==b'A001': send(b'A001 OK Login')
                        elif tag==b'A006': send(b'* CAPABILITY IMAP4rev1 IDLE X-GM-EXT-1\r\nA006 OK Capabilities')
                        elif tag==b'A002': send(b'* LIST () "/" INBOX\r\n* LIST () "/" Label\r\nA002 OK List')
                        elif tag==b'A003':
                            selections+=1;send(b'* '+(b'160' if mode=='old' else b'1')+b' EXISTS\r\n* OK [UIDVALIDITY 123] Current\r\nA003 OK [READ-ONLY] Selected')
                        elif tag==b'A004':
                            first,last=map(int,line.split()[2].split(b':'))
                            for seq in range(first,last+1):
                                uid=400 if seq==(160 if mode=='old' else 1) else seq
                                provider=123456 if uid==400 else 100000+uid
                                flags=(b'\\Draft' if uid==400 else b'')+(b' \\Seen' if updated and (uid==1 if mode=='old' else True) else b'')
                                header=b'Subject: Synthetic external flags\r\n\r\n'
                                send(b'* '+str(seq).encode()+b' FETCH (UID '+str(uid).encode()+b' FLAGS ('+flags+b') X-GM-MSGID '+str(provider).encode()+b' RFC822.SIZE 100 BODY[HEADER.FIELDS (SUBJECT FROM DATE)] {'+str(len(header)).encode()+b'}\r\n'+header+b')')
                            send(b'A004 OK Headers')
                        elif tag==b'A005':
                            assert b'UID FETCH 400 ' in line and b'BODY.PEEK' in line,line
                            body=b'Subject: Synthetic\r\n\r\nSynthetic body';body+=b' '*(100-len(body))
                            send(b'* 1 FETCH (UID 400 BODY[]<0> {100}\r\n'+body+b')\r\nA005 OK Body')
                        elif tag==b'A008': send(b'+ idling')
                        elif line==b'DONE\r\n': send(b'A008 OK Done')
                        else: raise AssertionError(line)
            except Exception as error: errors.append(('server',repr(error)))
        server=threading.Thread(target=serve);notifier=threading.Thread(target=notify);server.start();notifier.start()
        cmd=[sys.argv[2],'-a',sys.executable,str(pathlib.Path(__file__).with_name('test_x11_ui.py')),sys.argv[3],sys.argv[1],str(listener.getsockname()[1]),mode,tmp]
        env=os.environ.copy()
        for key in ('EFLMAIL_PASSWORD','EFLMAIL_GOOGLE_CLIENT_ID','EFLMAIL_CALENDAR_FILE'):env.pop(key,None)
        result=subprocess.run(cmd,env=env,capture_output=True,text=True,timeout=25)
        server.join(13);notifier.join(13)
        assert not server.is_alive() and not notifier.is_alive() and not errors,(mode,errors,result.returncode,result.stdout,result.stderr,commands[-8:])
        assert not result.returncode,(mode,result.stdout,result.stderr,commands)
        assert selections==(2 if mode in ('unknown','sequence') else 1),(mode,commands)
        assert sum(line.startswith(b'A005') for line in commands)==1,(mode,commands)
        print(mode,'passed')
