"""Recipient envelopes and private headers, using only a non-relaying loopback sink."""
import base64,email,email.policy,socket,subprocess,sys,threading
for mode in ('success','bcc-only','reject-second','drop-before-data','timeout-second','uncertain'):
    errors=[];commands=[];messages=[]
    with socket.socket() as listener:
        listener.bind(('127.0.0.1',0));listener.listen(1);listener.settimeout(4)
        addresses=['secret@example.invalid'] if mode=='bcc-only' else ['to@example.invalid','second@example.invalid','cc@example.invalid','secret@example.invalid']
        def serve():
            try:
                c,_=listener.accept()
                with c,c.makefile('rb') as stream:
                    c.settimeout(4)
                    def read():
                        line=stream.readline();commands.append(line);return line
                    c.sendall(b'220 Synthetic multi\r\n');assert read()==b'EHLO eflmail.local\r\n'
                    c.sendall(b'250-AUTH PLAIN\r\n250 Done\r\n');line=read();assert line.startswith(b'AUTH PLAIN ')
                    assert base64.b64decode(line.split()[2])==b'\0test\0synthetic';c.sendall(b'235 OK\r\n')
                    assert read()==b'MAIL FROM:<from@example.invalid>\r\n';c.sendall(b'250 Sender\r\n')
                    for i,address in enumerate(addresses):
                        assert read()==f'RCPT TO:<{address}>\r\n'.encode()
                        if mode=='drop-before-data':return
                        if i==1 and mode=='reject-second':c.sendall(b'550 Rejected\r\n');assert not read();return
                        if i==1 and mode=='timeout-second':assert not read();return
                        c.sendall(b'250 Recipient\r\n')
                    assert read()==b'DATA\r\n';c.sendall(b'354 Content\r\n');lines=[]
                    while True:
                        line=read();assert line
                        if line==b'.\r\n':break
                        assert len(line)<=998;lines.append(line)
                    raw=b''.join(lines);msg=email.message_from_bytes(raw,policy=email.policy.default);messages.append(msg)
                    assert not msg.get_all('Bcc') and b'secret@example.invalid' not in raw
                    assert str(msg['In-Reply-To']).strip()=='<parent@fixture.invalid>'
                    assert str(msg['References']).split()==['<root@fixture.invalid>','<parent@fixture.invalid>']
                    assert str(msg['Subject'])=='Multi café' and msg.get_content().rstrip()=='Synthetic only\r\n.dot'
                    assert email.utils.parseaddr(str(msg['From']))==('Sender café','from@example.invalid')
                    if mode=='bcc-only':assert str(msg['To'])=='undisclosed-recipients:;' and not msg.get_all('Cc')
                    else:
                        assert email.utils.getaddresses([str(msg['To'])])==[('Doe, Jane','to@example.invalid'),('','second@example.invalid')]
                        assert email.utils.getaddresses([str(msg['Cc'])])==[('','cc@example.invalid')]
                    if mode=='uncertain':return
                    c.sendall(b'250 Accepted by synthetic sink\r\n');assert not read()
            except Exception as e:errors.append(repr(e))
        t=threading.Thread(target=serve);t.start()
        result=subprocess.run([sys.argv[1],str(listener.getsockname()[1]),mode],capture_output=True,text=True,timeout=6);t.join(5)
        assert not t.is_alive() and not errors,(mode,errors)
        assert result.returncode==0,(mode,result.stdout,result.stderr)
        assert len(messages)==(mode in ('success','bcc-only','uncertain'))
        assert commands.count(b'MAIL FROM:<from@example.invalid>\r\n')==1
        if mode=='uncertain':assert 'status unknown' in result.stdout
        if mode in ('reject-second','drop-before-data','timeout-second'):assert b'DATA\r\n' not in commands
        print(mode,'passed')
