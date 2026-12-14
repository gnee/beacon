"""Read-only external Seen notifications: no real account, no mutation command."""
import socket
import subprocess
import sys
import threading

for mode in ('idle', 'poll', 'body', 'sequence', 'scan', 'duplicate', 'decline', 'quoted', 'nested', 'action'):
    commands, errors = [], []
    selections = 0
    with socket.socket() as listener:
        listener.bind(('127.0.0.1', 0));listener.listen(1);listener.settimeout(4)
        def serve():
            global selections
            try:
                client, _ = listener.accept()
                with client, client.makefile('rb') as stream:
                    client.settimeout(4)
                    def send(data): client.sendall(data + b'\r\n')
                    send(b'* OK Synthetic flags')
                    for line in stream:
                        commands.append(line)
                        assert not any(word in line.upper() for word in (b'EXPUNGE', b'CLOSE', b'COPY', b'MOVE', b'APPEND')), line
                        if mode!='action': assert b'STORE' not in line.upper() and b'SELECT ' not in line.upper(),line
                        tag = line[:4]
                        if tag == b'A001': send(b'A001 OK Login')
                        elif tag == b'A006': send(b'* CAPABILITY IMAP4rev1' + (b'' if mode == 'poll' else b' IDLE') + b'\r\nA006 OK Capabilities')
                        elif tag == b'A002': send(b'* LIST () "/" INBOX\r\nA002 OK List')
                        elif tag == b'A003':
                            selections += 1
                            send(b'* '+(b'2' if mode=='action' else b'1')+b' EXISTS\r\n* OK [UIDVALIDITY 123] Current\r\nA003 OK [READ-ONLY] Selected')
                        elif tag == b'A004':
                            if mode == 'scan' and selections == 1:
                                send(b'* 1 FETCH (UID 400 FLAGS (\\Seen))')
                            header = b'Subject: Synthetic flags\r\n\r\n'
                            flags = b'\\Seen' if selections > 1 else b''
                            send(b'* 1 FETCH (UID 400 FLAGS (' + flags + b') RFC822.SIZE 100 BODY[HEADER.FIELDS (SUBJECT FROM DATE)] {' + str(len(header)).encode() + b'}\r\n' + header + b')')
                            if mode=='action': send(b'* 2 FETCH (UID 777 FLAGS ('+flags+b') RFC822.SIZE 100 BODY[HEADER.FIELDS (SUBJECT FROM DATE)] {'+str(len(header)).encode()+b'}\r\n'+header+b')')
                            send(b'A004 OK Headers')
                        elif tag == b'A008':
                            send(b'+ idling')
                            if selections == 1 and mode not in ('scan', 'body', 'action'):
                                if mode == 'sequence': send(b'* 1 FETCH (FLAGS (\\Seen))')
                                elif mode == 'duplicate': send(b'* 1 FETCH (UID 400 UID 401 FLAGS (\\Seen))')
                                elif mode == 'quoted': send(b'* 1 FETCH (UID 400 FLAGS ("\\Seen"))')
                                elif mode == 'nested': send(b'* 1 FETCH (UID 400 FLAGS ((\\Seen)))')
                                elif mode == 'decline': send(b'* 1 FETCH (UID 400 FLAGS (\\Seen))')
                                else:
                                    send(b'* 1 FETCH (UID 400 OTHER "FLAGS (\\Seen)")\r\n* 1 FETCH (UID 400 FLAGS (\\Seen))\r\n* 1 FETCH (UID 400 FLAGS (\\SeenFake))')
                        elif line == b'DONE\r\n': send(b'A008 OK Done')
                        elif tag==b'A010':
                            assert mode=='action' and line==b'A010 SELECT "INBOX"\r\n'
                            send(b'* OK [UIDVALIDITY 123] Current\r\n* OK [PERMANENTFLAGS (\\Seen)] Allowed\r\nA010 OK [READ-WRITE] Selected')
                        elif tag in (b'A011',b'A013'):
                            assert mode=='action'
                            if tag==b'A011': send(b'* 2 FETCH (UID 777 FLAGS (\\Seen))')
                            send(b'* 1 FETCH (UID 400 FLAGS ('+(b'\\Seen' if tag==b'A013' else b'')+b'))\r\n'+tag+b' OK Flags')
                        elif tag==b'A012':
                            assert mode=='action' and line==b'A012 UID STORE 400 +FLAGS.SILENT (\\Seen)\r\n'
                            send(b'A012 OK Explicit user action')
                        elif tag==b'A014': send(b'* OK [UIDVALIDITY 123] Restored\r\nA014 OK [READ-ONLY] Selected')
                        elif tag == b'A007': send(b'* 1 FETCH (UID 400 FLAGS (\\Seen))\r\nA007 OK Poll')
                        elif tag == b'A005':
                            assert mode == 'body' and b'BODY.PEEK' in line
                            body = b'Subject: Synthetic\r\n\r\nKept body'
                            send(b'* 1 FETCH (UID 400 FLAGS (\\Seen))\r\n* 1 FETCH (UID 400 BODY[]<0> {' + str(len(body)).encode() + b'}\r\n' + body + b')\r\nA005 OK Body')
                        else: raise AssertionError(line)
            except Exception as error: errors.append(repr(error))
        thread=threading.Thread(target=serve);thread.start()
        result=subprocess.run([sys.argv[1],str(listener.getsockname()[1]),mode],capture_output=True,text=True,timeout=5)
        thread.join(5)
        assert not thread.is_alive() and not errors,(mode,errors,result.stderr,commands)
        assert not result.returncode,(mode,result.stdout,result.stderr,commands)
        assert selections == (2 if mode in ('sequence','scan','duplicate','decline','quoted','nested','action') else 1),(mode,commands)
        assert sum(b' UID STORE ' in line for line in commands)==(mode=='action')
        assert sum(line.startswith(b'A005') for line in commands)==(mode=='body')
        print(mode,'passed')
