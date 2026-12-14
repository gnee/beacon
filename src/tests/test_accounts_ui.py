"""Saved-account startup across real processes, private D-Bus/grants and loopback."""
import base64,http.server,json,os,pathlib,select,socket,sqlite3,subprocess,sys,tempfile,threading,urllib.parse
if sys.argv[1]!='child':
    with tempfile.TemporaryDirectory(prefix='eflmail-accounts-bus-') as tmp:
        env=dict(os.environ,XDG_DATA_HOME=tmp+'/data',XDG_CONFIG_HOME=tmp+'/config',XDG_CACHE_HOME=tmp+'/cache',XDG_RUNTIME_DIR=tmp+'/run',GIO_USE_VFS='local',GSETTINGS_BACKEND='memory')
        pathlib.Path(env['XDG_RUNTIME_DIR']).mkdir(mode=0o700)
        for key in ('DBUS_SESSION_BUS_ADDRESS','GNOME_KEYRING_CONTROL','GNOME_KEYRING_PID'):env.pop(key,None)
        subprocess.run(['dbus-run-session','--',sys.executable,__file__,'child',str(pathlib.Path(sys.argv[1]).resolve()),sys.argv[2],sys.argv[3]],env=env,check=True,timeout=100)
    sys.exit(0)
binary,xvfb,manager=sys.argv[2:5]
subprocess.run(['gnome-keyring-daemon','--unlock','--components=secrets'],input='synthetic-keyring-password',text=True,capture_output=True,check=True)
workflows=(('list','restore-offline','enable-google','missing-grant','opt-out','google-auto'),('generic-auto',),('changed-profile',),('missing-profile',),('list','switch'))
if os.environ.get('EFLMAIL_ACCOUNTS_TEST'):workflows=(tuple(os.environ['EFLMAIL_ACCOUNTS_TEST'].split(',')),)
for workflow in workflows:
    with tempfile.TemporaryDirectory(prefix='eflmail-accounts-ui-') as tmp:
        for mode in workflow:
            calls,errors,commands=[],[],[]
            class Handler(http.server.BaseHTTPRequestHandler):
                def log_message(self,*_):pass
                def do_POST(self):
                    try:
                        fields=urllib.parse.parse_qs(self.rfile.read(int(self.headers['Content-Length'])).decode());calls.append(fields)
                        assert mode=='google-auto' and fields['refresh_token']==['fixture-refresh']
                        payload=json.dumps(dict(access_token='fixture-restored',token_type='Bearer',expires_in=3600)).encode()
                        self.send_response(200);self.send_header('Content-Type','application/json');self.send_header('Content-Length',str(len(payload)));self.end_headers();self.wfile.write(payload)
                    except Exception as error:errors.append(repr(error))
            peer=http.server.ThreadingHTTPServer(('127.0.0.1',0),Handler);threading.Thread(target=peer.serve_forever,daemon=True).start()
            with socket.socket() as listener:
                listener.bind(('127.0.0.1',0));listener.listen(2);listener.settimeout(8)
                def serve():
                    try:
                        conn,_=listener.accept()
                        with conn,conn.makefile('rb') as stream:
                            conn.settimeout(8);conn.sendall(b'* OK Registry fixture\r\n')
                            for line in stream:
                                commands.append(line);tag=line[:4]
                                if tag==b'A001':
                                    if mode=='google-auto':assert base64.b64decode(line.split()[3])==b'user=saved@example.invalid\x01auth=Bearer fixture-restored\x01\x01'
                                    else:assert line==b'A001 LOGIN "generic@example.invalid" "synthetic-password"\r\n'
                                    reply=b'A001 OK Login\r\n'
                                elif tag==b'A006':reply=b'* CAPABILITY IMAP4rev1 IDLE\r\nA006 OK Capabilities\r\n'
                                elif tag==b'A002':reply=b'* LIST () "/" INBOX\r\nA002 OK List\r\n'
                                elif tag==b'A003':reply=b'* 0 EXISTS\r\n* OK [UIDVALIDITY 123] Current\r\nA003 OK Selected\r\n'
                                elif tag==b'A008':reply=b'+ idling\r\n'
                                elif line==b'DONE\r\n':reply=b'A008 OK Done\r\n'
                                else:raise AssertionError(line)
                                conn.sendall(reply)
                    except Exception as error:errors.append(repr(error))
                worker=None
                if mode in ('google-auto','generic-auto'):worker=threading.Thread(target=serve);worker.start()
                command=[xvfb,'-a','-s','-screen 0 1280x1024x24',sys.executable,str(pathlib.Path(__file__).with_name('test_x11_ui.py')),manager,binary,tmp,mode,str(listener.getsockname()[1]),f'http://127.0.0.1:{peer.server_port}/token']
                result=subprocess.run(command,capture_output=True,text=True,timeout=25)
                if worker:worker.join(8)
                peer.shutdown();peer.server_close()
                assert not errors and result.returncode==0,(mode,listener.getsockname(),errors,commands,result.stdout,result.stderr[-4500:])
                assert not worker or not worker.is_alive()
                assert bool(calls)==(mode=='google-auto') and bool(commands)==(mode in ('google-auto','generic-auto')),(mode,calls,commands)
                assert not select.select([listener],[],[],.02)[0],(mode,'unexpected connection')
                raw=pathlib.Path(tmp,'accounts.sqlite').read_bytes()
                for secret in (b'synthetic-password',b'fixture-refresh',b'fixture-restored',b'should-not-be-used'):assert secret not in raw and secret.decode() not in result.stdout+result.stderr
                with sqlite3.connect(pathlib.Path(tmp,'accounts.sqlite')) as db:
                    assert db.execute('select count(*) from accounts').fetchone()[0]==2
                    if mode=='enable-google':assert db.execute('select startup_online from account_preferences p join accounts a on a.id=p.account_id where a.provider=1').fetchone()[0]==1
                    if mode=='switch':assert db.execute('select a.provider from startup_selection s join accounts a on a.id=s.account_id').fetchone()[0]==0
                print(mode+': passed',flush=True)
