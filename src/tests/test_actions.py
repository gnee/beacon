"""Independent loopback UID flag server; no real account, mail or destructive command."""
import socket
import subprocess
import sys
import threading
import pathlib
import tempfile
import os

desktop='--desktop-ui' in sys.argv
ui='--ui' in sys.argv or desktop
scenarios=('success',) if desktop else ('success','readonly','rejected','drop','drop-before') if ui else ('success','already','readonly','no-permission','changed','missing-validity','missing','rejected','missing-after','switch','drop','timeout','conflict','restore-changed','restore-writable','wrong-uid','spoof-uid','spoof-flags','drop-before')
for mode in scenarios:
    errors=[];commands=[];seen=mode=='already';writes=[];idle_resets=[]
    with tempfile.TemporaryDirectory(prefix='eflmail-actions-ui-') as tmp,socket.socket() as listener:
        listener.bind(('127.0.0.1',0));listener.listen(2);listener.settimeout(4)
        port=listener.getsockname()[1]
        def serve():
            global seen
            try:
                for session in range(2 if mode in ('drop','timeout','drop-before') else 1):
                    client,_=listener.accept()
                    with client,client.makefile('rb') as stream:
                        client.settimeout(4);client.sendall(b'* OK Synthetic actions\r\n')
                        for line in stream:
                            commands.append(line)
                            assert not any(word in line.upper() for word in (b'EXPUNGE',b'CLOSE',b'\\DELETED',b'APPEND',b'COPY',b'MOVE'))
                            if line.startswith(b'A001 LOGIN '):client.sendall(b'A001 OK Authenticated\r\n')
                            elif line==b'A006 CAPABILITY\r\n':client.sendall(b'* CAPABILITY IMAP4rev1 IDLE\r\nA006 OK Capabilities\r\n')
                            elif line==b'A002 LIST "" "*"\r\n':client.sendall(b'* LIST () "/" INBOX\r\n* LIST () "/" Other\r\nA002 OK Listed\r\n')
                            elif line==b'A003 EXAMINE "INBOX"\r\n':client.sendall(b'* 1 EXISTS\r\n* OK [UIDVALIDITY 123] Current\r\nA003 OK [READ-ONLY] Selected\r\n')
                            elif line.startswith(b'A004 FETCH '):
                                flags=b'\\Draft \\Flagged custom'+(b' \\Seen' if seen else b' \\SeenFake')
                                header=b'Subject: Synthetic flags\r\n\r\n'
                                client.sendall(b'* 1 FETCH (UID '+(b'400' if ui or mode in ('drop','timeout','drop-before') else b'901')+b' FLAGS ('+flags+b') RFC822.SIZE 100 BODY[HEADER.FIELDS (SUBJECT FROM DATE)] {'+str(len(header)).encode()+b'}\r\n'+header+b')\r\nA004 OK Headers\r\n')
                            elif line.startswith(b'A005 UID FETCH 400 '):
                                assert ui and b'BODY.PEEK[]' in line,line
                                body=b'Subject: Synthetic flags\r\n\r\nDaily body';body+=b' '*(100-len(body))
                                client.sendall(b'* 1 FETCH (UID 400 BODY[]<0> {100}\r\n'+body+b')\r\nA005 OK Body\r\n')
                            elif line==b'A008 IDLE\r\n':client.sendall(b'+ idling\r\n')
                            elif line==b'DONE\r\n':client.sendall(b'A008 OK Done\r\n')
                            elif line==b'A010 SELECT "INBOX"\r\n':
                                if mode=="drop-before" and session==0:break
                                if mode!='missing-validity':client.sendall(b'* OK [UIDVALIDITY '+(b'999' if mode=='changed' else b'123')+b'] Selected\r\n')
                                client.sendall(b'* OK [PERMANENTFLAGS ('+(b'\\Flagged' if mode=='no-permission' else b'\\Seen \\Draft \\Flagged \\*')+b')] Allowed\r\nA010 OK ['+(b'READ-ONLY' if mode=='readonly' else b'READ-WRITE')+b'] Selected\r\n')
                            elif line in (b'A011 UID FETCH 400 (UID FLAGS)\r\n',b'A013 UID FETCH 400 (UID FLAGS)\r\n'):
                                tag=line[:4]
                                if not (mode=='missing' or (mode=='missing-after' and tag==b'A013')):
                                    if mode=='spoof-uid':client.sendall(b'* 1 FETCH (FLAGS (UID 400 \\Draft) UID 401)\r\n')
                                    elif mode=='spoof-flags':client.sendall(b'* 1 FETCH (UID 400 OTHER \"FLAGS (bogus)\" FLAGS ('+(b'\\Seen' if seen else b'\\SeenFake')+b'))\r\n')
                                    else:client.sendall(b'* 1 FETCH (UID '+(b'401' if mode=='wrong-uid' else b'400')+b' FLAGS (\\Draft \\Flagged custom'+(b' \\Seen' if seen and not (mode=='conflict' and tag==b'A013') else b' \\SeenFake')+b'))\r\n')
                                client.sendall(tag+b' OK Flags\r\n')
                            elif line.startswith(b'A012 UID STORE '):
                                assert line in (b'A012 UID STORE 400 +FLAGS.SILENT (\\Seen)\r\n',b'A012 UID STORE 400 -FLAGS.SILENT (\\Seen)\r\n')
                                writes.append(line)
                                if mode=='rejected':client.sendall(b'A012 NO Not permitted\r\n')
                                else:
                                    seen=b' +FLAGS' in line
                                    if mode=='drop':break
                                    if mode=='timeout':continue
                                    client.sendall(b'A012 OK Stored\r\n')
                            elif line==b'A014 EXAMINE "INBOX"\r\n':
                                client.sendall(b'* OK [UIDVALIDITY '+(b'999' if mode=='restore-changed' else b'123')+b'] Restored\r\nA014 OK ['+(b'READ-WRITE' if mode=='restore-writable' else b'READ-ONLY')+b'] Selected\r\n')
                            elif line==b'A003 EXAMINE \"Other\"\r\n' and mode=='switch':break
                            else:raise AssertionError(('Unexpected command',line))
            except ConnectionResetError as error:
                # The UI client can exit while an IDLE continuation is still unread;
                # closing then sends an RST instead of a FIN. A disconnect during
                # IDLE is a normal IMAP session end, so record it separately; the
                # harness still requires a clean client exit and every command and
                # write assertion below. Any other reset stays a hard error.
                if commands and commands[-1]==b'A008 IDLE\r\n':idle_resets.append((session,repr(error)))
                else:errors.append(repr(error))
            except Exception as error:errors.append(repr(error))
        worker=threading.Thread(target=serve);worker.start()
        cmd=([sys.argv[2],'-a',sys.executable,str(pathlib.Path(__file__).with_name('test_x11_ui.py')),sys.argv[3]] if ui and not desktop else [])+[sys.argv[1],str(port),mode]+([tmp] if ui else [])
        env=os.environ.copy()
        for key in ('EFLMAIL_PASSWORD','EFLMAIL_GOOGLE_CLIENT_ID','EFLMAIL_CALENDAR_FILE'):env.pop(key,None)
        run=subprocess.run(cmd,env=env,capture_output=True,text=True,timeout=25 if ui else 10)
        worker.join(timeout=5)
        assert not worker.is_alive() and not errors,(mode,errors)
        assert not run.returncode,(mode,run.stdout,run.stderr)
        assert len(idle_resets)<=1,(mode,idle_resets)
        assert len(writes)==(2 if mode=='success' else 1 if mode in ('drop','timeout','rejected','missing-after','conflict','restore-changed','restore-writable','spoof-flags') else 0),(mode,writes)
        assert commands.count(b'A010 SELECT "INBOX"\r\n')==(2 if mode=='success' else 1),(mode,commands)
        if idle_resets:print(mode,'idle teardown reset accepted',idle_resets)
        print(mode,'passed',len(writes),'explicit UID writes')
