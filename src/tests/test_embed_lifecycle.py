"""Synthetic parent-driven HTML cancellation; no account or external handler."""
import json
import pathlib
import sys
import tempfile
from fake_handlers import isolated_handlers
from process_probe import run_monitored

with tempfile.TemporaryDirectory(prefix='eflmail-embed-lifecycle-') as tmp:
    root=pathlib.Path(tmp);env,record=isolated_handlers(root)
    prefs=root/'prefs';prefs.mkdir(mode=0o700)
    bundle=root/'bundle.json'
    bundle.write_text(json.dumps({'html':'<p>Synthetic lifecycle</p><!-- embedded-test-case:once -->',
        'images':[],'account':'a'*32,'sender':'fixture@example.invalid','offline':False}))
    command=[sys.argv[2],'-a','-s','-screen 0 1600x1300x24',sys.executable,
        str(pathlib.Path(__file__).with_name('test_x11_ui.py')),sys.argv[3],
        sys.argv[1],str(bundle),str(prefs),'--lifecycle']
    code,stdout,stderr,metrics=run_monitored(command,env)
    assert not code,(stdout,stderr[-6000:])
    assert not record.exists()
    print('Account popup, immediate model/account switch and active-window close passed; no surviving children')
