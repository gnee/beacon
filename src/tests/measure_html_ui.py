"""Synthetic desktop fixture only; separate simultaneous EFL/WebKit sampling."""
import json
import pathlib
import sys
import tempfile
from fake_handlers import isolated_handlers
from process_probe import run_monitored

with tempfile.TemporaryDirectory(prefix='eflmail-html-measure-') as tmp:
    env,record=isolated_handlers(pathlib.Path(tmp))
    env['EFLMAIL_MEASURE_RENDERER']='1'
    result,stdout,stderr,metrics=run_monitored([sys.argv[1]],env,timeout=35)
    assert not result,(stdout,stderr[-6000:])
    assert metrics['separate_components'].get('webkit_tree',{}).get('processes',0)>0,metrics
    assert metrics['separate_components']['efl_host']['processes']==1,metrics
    # The MIME fixture also checks one explicit Save/Open using this private
    # recorder; no installed desktop handler or real account is accessed.
    assert record.exists()
    pathlib.Path(sys.argv[2]).write_text(json.dumps(metrics,indent=2)+'\n')
    print(json.dumps(metrics,indent=2))
