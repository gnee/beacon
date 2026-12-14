"""Synthetic Gmail label fixture: assert exact commands, never real mail."""
import socket, subprocess, sys, threading, tempfile, pathlib, os
ui="--ui" in sys.argv
desktop="--desktop-ui" in sys.argv
scenarios=("archive",) if desktop else ("archive","remove","rejected","drop") if ui else ("archive","archive-work","remove","already","rejected","wrong-id","draft","readonly","post-conflict","lost-label","dest-id","drop")
for mode in scenarios:
    errors=[]; writes=[]; commands=[]; applied=mode=='already'
    with tempfile.TemporaryDirectory(prefix="eflmail-label-ui-") as tmp, socket.socket() as listener:
        listener.bind(('127.0.0.1',0));listener.listen(2);listener.settimeout(4)
        folder=b'Work' if mode in ('remove','archive-work') else b'INBOX'
        def serve():
            global applied
            try:
                for session in range(2 if mode=='drop' else 1):
                    client,_=listener.accept()
                    with client,client.makefile('rb') as stream:
                        client.settimeout(4);client.sendall(b'* OK Synthetic labels\r\n')
                        def send(value):client.sendall(value+b'\r\n')
                        for line in stream:
                            commands.append(line)
                            assert not any(word in line.upper() for word in (b'EXPUNGE',b'CLOSE',b'\\DELETED',b'APPEND',b'COPY',b' MOVE ')),line
                            tag=line[:4]
                            if line.startswith(b'A001 LOGIN '):send(tag+b' OK Login')
                            elif tag==b'A006':send(b'* CAPABILITY IMAP4rev1 IDLE X-GM-EXT-1\r\nA006 OK Capabilities')
                            elif tag==b'A002':send(b'* LIST () "/" INBOX\r\n* LIST () "/" Work\r\n* LIST (\\All) "/" "[Synthetic]/All Mail"\r\n* LIST (\\Trash) "/" "[Synthetic]/Trash"\r\nA002 OK Listed')
                            elif tag==b'A003':send(b'* '+(b'0' if applied and mode in ('archive','drop','remove') else b'1')+b' EXISTS\r\n* OK [UIDVALIDITY 123] Current\r\nA003 OK [READ-ONLY] Selected')
                            elif tag==b'A004':
                                header=b'Subject: Synthetic labels\r\n\r\n'
                                send(b'* 1 FETCH (UID 400 FLAGS () X-GM-MSGID 123456 RFC822.SIZE 100 BODY[HEADER.FIELDS (SUBJECT FROM DATE)] {'+str(len(header)).encode()+b'}\r\n'+header+b')\r\nA004 OK Headers')
                            elif tag==b'A005':
                                assert ui or desktop
                                body=b'Subject: Synthetic labels\r\n\r\nSynthetic body';body+=b' '*(100-len(body))
                                send(b'* 1 FETCH (UID 400 BODY[]<0> {100}\r\n'+body+b')\r\nA005 OK Body')
                            elif tag==b'A008':send(b'+ idling')
                            elif line==b'DONE\r\n':send(b'A008 OK Done')
                            elif tag==b'A010':
                                assert line==b'A010 SELECT "'+folder+b'"\r\n'
                                send(b'* OK [UIDVALIDITY 123] Valid\r\nA010 OK ['+(b'READ-ONLY' if mode=='readonly' else b'READ-WRITE')+b'] Selected')
                            elif tag in (b'A011',b'A017'):
                                assert b'(UID FLAGS X-GM-MSGID X-GM-LABELS)' in line
                                post=tag==b'A017'; labels=[b'\\Inbox',b'Work',b'Important']
                                if applied and mode!='post-conflict':labels.remove(b'Work' if mode=='remove' else b'\\Inbox')
                                if post and mode=='lost-label':labels.remove(b'Important')
                                gmid=b'987654' if (mode=='wrong-id' and not post) or (mode=='dest-id' and post) else b'123456'
                                send(b'* 1 FETCH (UID '+(b'700' if post else b'400')+b' FLAGS ('+(b'\\Draft' if mode=='draft' else b'')+b') X-GM-MSGID '+gmid+b' X-GM-LABELS ('+b' '.join(labels)+b'))\r\n'+tag+b' OK Attributes')
                            elif tag==b'A012':
                                expected=b'A012 UID STORE 400 -X-GM-LABELS ("'+(b'Work' if mode=='remove' else b'\\\\Inbox')+b'")\r\n'
                                assert line==expected,(line,expected); writes.append(line)
                                if mode=='rejected':send(b'A012 NO Not permitted')
                                else:
                                    applied=True
                                    if mode=='drop':break
                                    send(b'A012 OK Stored')
                            elif tag==b'A015':
                                assert line==b'A015 EXAMINE "[Synthetic]/All Mail"\r\n'
                                send(b'* OK [UIDVALIDITY 335] Destination\r\nA015 OK [READ-ONLY] Selected')
                            elif tag==b'A016':
                                assert line==b'A016 UID SEARCH X-GM-MSGID 123456\r\n'
                                send(b'* SEARCH 700\r\nA016 OK Found')
                            elif tag==b'A014':send(b'* OK [UIDVALIDITY 123] Restored\r\nA014 OK [READ-ONLY] Selected')
                            else:raise AssertionError(line)
            except Exception as e:errors.append(repr(e))
        thread=threading.Thread(target=serve);thread.start()
        cmd=([sys.argv[2],'-a',sys.executable,str(pathlib.Path(__file__).with_name('test_x11_ui.py')),sys.argv[3]] if ui and not desktop else [])+[sys.argv[1],str(listener.getsockname()[1]),mode]+([tmp] if ui or desktop else [])
        env=os.environ.copy()
        for key in ('EFLMAIL_PASSWORD','EFLMAIL_GOOGLE_CLIENT_ID','EFLMAIL_CALENDAR_FILE'):env.pop(key,None)
        run=subprocess.run(cmd,env=env,capture_output=True,text=True,timeout=25 if ui or desktop else 10)
        thread.join(5)
        assert not thread.is_alive() and not errors,(mode,errors,run.returncode,run.stdout,run.stderr,commands[-8:])
        assert not run.returncode,(mode,run.stdout,run.stderr)
        assert len(writes)==(0 if mode in ('already','wrong-id','draft','readonly') else 1),(mode,writes)
        if mode=='drop':assert sum(x.startswith(b'A010') for x in commands)==1,commands
        print(mode,'passed')
