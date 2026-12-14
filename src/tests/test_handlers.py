"""Exercise the explicit attachment opener with a private synthetic GIO app."""
import pathlib
import subprocess
import sys
import tempfile
import urllib.parse
from fake_handlers import isolated_handlers
with tempfile.TemporaryDirectory(prefix='eflmail-handlers-') as tmp:
    env,record=isolated_handlers(pathlib.Path(tmp))
    prefix = ([sys.argv[2], '-a', sys.executable,
               str(pathlib.Path(__file__).with_name('test_x11_ui.py')), sys.argv[3]]
              if len(sys.argv)>3 else [sys.argv[2], '-a'] if len(sys.argv)>2 else [])
    command=prefix+[sys.argv[1]]
    result=subprocess.run(command,env=env,capture_output=True,text=True,timeout=30)
    assert result.returncode==0,(result.stdout,result.stderr[-5000:])
    lines=record.read_text().splitlines()
    assert len(lines)==1,lines
    value=lines[0];target=pathlib.Path(urllib.parse.unquote(urllib.parse.urlsplit(value).path) if value.startswith('file:') else value)
    assert target.name=='opened.bin' and target.parent.name.startswith('eflmail-mime-ui-') and target.parent.parent==pathlib.Path('/tmp'),lines
print('Explicit save-and-open dispatched once to an isolated URI recorder; no real desktop app or mail used')
