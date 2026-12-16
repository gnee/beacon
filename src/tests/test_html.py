"""Actual WebKit rendering and HTTP monitoring; synthetic loopback resources only."""
import base64
import http.server
import json
import os
import pathlib
import struct
import subprocess
import sys
import tempfile
import threading
import zlib
from process_probe import run_monitored
from fake_handlers import isolated_handlers

def chunk(kind,data):
    return struct.pack('!I',len(data))+kind+data+struct.pack('!I',zlib.crc32(kind+data)&0xffffffff)
png=b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('!2I5B',16,16,8,2,0,0,0))+chunk(b'IDAT',zlib.compress((b'\0'+b'\x42\xa0\x72'*16)*16))+chunk(b'IEND',b'')
requests=[]
class Peer(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        requests.append((self.path,dict(self.headers)))
        if self.path=='/redirect':
            self.send_response(302);self.send_header('Location','/redirected');self.end_headers();return
        self.send_response(200);self.send_header('Content-Type','image/png');self.send_header('Content-Length',str(len(png)));self.end_headers();self.wfile.write(png)
    def log_message(self,*args): pass

with tempfile.TemporaryDirectory(prefix='eflmail-html-') as tmp,http.server.ThreadingHTTPServer(('127.0.0.1',0),Peer) as server:
    thread=threading.Thread(target=server.serve_forever,daemon=True);thread.start()
    root=pathlib.Path(tmp);prefs=root/'prefs';prefs.mkdir(mode=0o700)
    local=root/'local.png';local.write_bytes(png)
    base=f'http://127.0.0.1:{server.server_port}'
    html=f'''<!doctype html><html><head><title>Synthetic layout</title>
    <meta http-equiv="refresh" content="0;url=eflmail://message/">
    <meta http-equiv="Content-Security-Policy" content="default-src * 'unsafe-inline' data: file: cid:">
    <style>@import url('{base}/css'); @font-face{{font-family:hostile;src:url('{base}/font')}}
    body{{font-family:sans-serif;padding:24px;color:#213545;background:white}}
    table{{width:600px;border-collapse:collapse}}td{{border:1px solid #679;padding:18px}}
    .background{{background-image:url('{base}/background');width:24px;height:24px}}</style>
    <script>window.scriptRan=true;fetch('{base}/script')</script><script src="{base}/script-src"></script>
    <link rel="stylesheet" href="{base}/stylesheet"><link rel="prefetch" href="{base}/prefetch">
    </head><body><h2>Synthetic formatted message</h2><table><tr><td style="background:#e5f1fc"><b>Table layout</b><br>Inline CSS, spacing and text</td>
    <td><img id="cid" src="cid:picture" width="64" height="64"><br>Embedded image</td></tr>
    <tr><td><a id="link" style="position:fixed;left:48px;top:240px;display:block;width:200px;height:40px;line-height:20px" href="{base}/external">Explicit external link</a></td><td>Second table row</td></tr></table>
    <p>Remote resources are blocked by default.</p><img id="remote" src="{base}/image" onload="window.scriptRan=true">
    <img src="{base}/redirect"><div class="background"></div>
    <img id="local" src="{local.as_uri()}"><iframe src="{base}/frame"></iframe><object data="{base}/object"></object>
    <form action="{base}/form"><button>Blocked form</button></form></body></html>'''
    bundle={'html':html,'images':[{'cid':'picture','type':'image/png','data':base64.b64encode(png).decode()}],
            'account':'a'*32,'sender':'Synthetic <fixture@example.invalid>','offline':False}
    capture_dir=os.environ.get('EFLMAIL_UI_SCREENSHOTS')
    embedded='--embedded' in sys.argv
    capture_only='--capture-only' in sys.argv
    desktop_input='--desktop-input' in sys.argv
    sys.argv=[arg for arg in sys.argv if arg not in ('--capture-only','--desktop-input','--embedded')]
    if (capture_only or desktop_input) and not embedded:
        # Inspect the actual desktop's theme/input context without ever launching
        # its installed browser. Dispatcher tests use the private registry below.
        env=os.environ.copy();handler_record=root/'unused-handler-record'
        for key in list(env):
            if key.startswith('EFLMAIL_') or key.lower() in ('http_proxy','https_proxy','all_proxy'):env.pop(key,None)
        env.update(GIO_USE_PROXY_RESOLVER='dummy',GSETTINGS_BACKEND='memory',NO_PROXY='127.0.0.1,localhost')
    else:env,handler_record=isolated_handlers(root)
    env.pop('WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS',None)
    metrics=[]
    scenarios=['capture'] if capture_only else ['once'] if desktop_input else ['once','blocked-again','optin','trusted','other-sender','other-account','offline','revoke','revoked','missing-filter']
    for scenario in scenarios:
        data=dict(bundle)
        if embedded:
            data['html']+=f'<!-- embedded-test-case:{scenario} -->'
            if scenario=='once':data['html']+='<div style="height:1200px"></div>'
        if scenario=='capture':
            data['html']='<!doctype html><html><head><title>Synthetic layout</title><style>body{font-family:sans-serif;padding:24px;color:#213545;background:white}table{width:600px;border-collapse:collapse}td{border:1px solid #679;padding:18px}</style></head><body><h2>Synthetic formatted message</h2><table><tr><td style="background:#e5f1fc"><b>Table layout</b><br>Inline CSS, spacing and text</td><td><img id="cid" src="cid:picture" width="64" height="64"><br>Embedded image</td></tr><tr><td><a href="https://example.invalid/">Explicit external link</a></td><td>Second table row</td></tr></table><p>Remote images blocked. Embedded images are available.</p></body></html>'
        if scenario=='other-sender':data['sender']='second@example.invalid'
        if scenario=='other-account':data['account']='b'*32
        if scenario=='offline':data['offline']=True
        path=root/'bundle.json';path.write_text(json.dumps(data))
        if handler_record.exists():handler_record.unlink()
        before=len(requests)
        capture=str(pathlib.Path(capture_dir,'html-default.png')) if capture_dir and scenario in ('once','capture') else '-'
        if embedded:
            cmd=[sys.argv[2],'-a','-s','-screen 0 1600x1300x24',sys.executable,
                 str(pathlib.Path(__file__).with_name('test_x11_ui.py')),sys.argv[3],
                 sys.argv[1],str(path),str(prefs)]
        else:cmd=([sys.argv[2],'-a'] if len(sys.argv)>2 else [])+[sys.argv[1],str(path),str(prefs),scenario,capture]
        code,stdout,stderr,measurement=run_monitored(cmd,env)
        metrics.append(dict(scenario=scenario,**measurement))
        if capture_dir:pathlib.Path(capture_dir,'html-process-metrics.json').write_text(json.dumps(metrics,indent=2))
        assert code==0,(scenario,stdout,stderr)
        if scenario in ('once','optin') and not desktop_input:assert handler_record.read_text()==base+'/external\n'
        else:assert not handler_record.exists()
        actual=requests[before:];paths={p for p,h in actual}
        if scenario in ('once','optin','trusted','revoke'):
            assert {'/image','/redirect','/redirected','/background'} <= paths,(scenario,paths,stderr[-3000:])
            assert paths <= {'/image','/redirect','/redirected','/background'},(scenario,paths)
            for path,headers in actual:
                assert not any(key.lower() in ('cookie','authorization','referer') for key in headers),headers
        else: assert not actual,(scenario,actual)
        print(scenario,'passed',len(actual),'HTTP requests',flush=True)
    if capture_dir:pathlib.Path(capture_dir,'html-process-metrics.json').write_text(json.dumps(metrics,indent=2))
    print('Renderer tree measurement:',metrics[0],flush=True)
    server.shutdown();thread.join()
print('Desktop capture only; no input or external application launched' if capture_only else 'Actual-desktop native link/image-consent scenario passed; no external application launched' if desktop_input else 'Default block, image-only opt-in, redirects, trusted sender/account/offline isolation and explicit recorder dispatch verified')
