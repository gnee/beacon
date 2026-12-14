"""Linux fixture-only process-tree sampling; no user processes are inspected."""
import os
import pathlib
import select
import subprocess
import time

def tree(root):
    seen=set();todo=[root]
    while todo:
        pid=todo.pop()
        if pid in seen:continue
        seen.add(pid)
        try:
            for task in pathlib.Path(f'/proc/{pid}/task').iterdir():
                try:todo.extend(map(int,(task/'children').read_text().split()))
                except (OSError,ValueError):pass
        except OSError:pass
    return seen

def sample(pids):
    rss=pss=ticks=missing=0
    for pid in pids:
        try:
            fields=pathlib.Path(f'/proc/{pid}/stat').read_text().rsplit(')',1)[1].split()
            ticks+=int(fields[11])+int(fields[12])
            lines=pathlib.Path(f'/proc/{pid}/status').read_text().splitlines()
            rss+=next((int(s.split()[1]) for s in lines if s.startswith('VmRSS:')),0)
        except (OSError,ValueError,IndexError):continue
        try:
            lines=pathlib.Path(f'/proc/{pid}/smaps_rollup').read_text().splitlines()
            pss+=next((int(s.split()[1]) for s in lines if s.startswith('Pss:')),0)
        except (OSError,ValueError):missing+=1
    return rss,pss,ticks,missing

def components(pids):
    """Classify only this fixture tree, never arbitrary desktop applications."""
    host=set();engine=set()
    for pid in pids:
        try:name=pathlib.Path(os.readlink(f'/proc/{pid}/exe')).name
        except OSError:continue
        if name in ('eflmail-html-view','test_html'):engine.update(tree(pid))
        elif name in ('eflmail','test_mime_ui','test_embed_ui'):host.add(pid)
    return {'efl_host':host-engine,'webkit_tree':engine}

def run_monitored(cmd,env,timeout=35):
    process=subprocess.Popen(cmd,env=env,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True)
    started=time.monotonic();ready=None;output=[];known=set();idle=[]
    peak_rss=peak_pss=peak_count=missing=0;component_samples=[]
    while process.poll() is None:
        now=time.monotonic()
        if now-started>timeout:
            process.kill();raise AssertionError('Fixture timed out')
        pids=tree(process.pid);known.update(pids);rss,pss,cpu,unreadable=sample(pids)
        peak_rss=max(peak_rss,rss);peak_pss=max(peak_pss,pss);peak_count=max(peak_count,len(pids));missing=max(missing,unreadable)
        if ready and 3<now-ready<6:idle.append((now,cpu,frozenset(pids)))
        if env.get('EFLMAIL_MEASURE_RENDERER') and ready and 3<now-ready<6:
            groups=components(pids)
            component_samples.append((now,{name:(frozenset(ids),sample(ids)) for name,ids in groups.items()}))
        readable,_,_=select.select([process.stdout],[],[],.1)
        if readable:
            line=process.stdout.readline();output.append(line)
            if line.strip()=='HTML_READY':ready=time.monotonic()
    stdout,stderr=process.communicate();output.append(stdout)
    # Teardown must end fixture children, including sandbox helper descendants.
    deadline=time.monotonic()+3
    while True:
        alive=[]
        for pid in known-{process.pid}:
            try:
                state=pathlib.Path(f'/proc/{pid}/stat').read_text().rsplit(')',1)[1].split()[0]
                if state!='Z':alive.append(pid)
            except OSError:pass
        if not alive or time.monotonic()>deadline:break
        time.sleep(.05)
    assert not alive,('Fixture children survived shutdown',alive)
    cpu_percent=None
    stable=[s for s in idle if s[2]==idle[-1][2]] if idle else []
    if len(stable)>1:
        a,b=stable[0],stable[-1]
        if b[0]-a[0]>.5:cpu_percent=round(max(0,b[1]-a[1])/os.sysconf('SC_CLK_TCK')/(b[0]-a[0])*100,2)
    separate={}
    if component_samples:
        # Report host and engine from the SAME final idle sample. Independent
        # maxima cannot be subtracted to infer a component's memory usage.
        a,b=component_samples[0],component_samples[-1]
        for name,(ids,values) in b[1].items():
            rss,pss,cpu,unreadable=values;initial_ids,initial=a[1][name]
            seconds=b[0]-a[0]
            separate[name]={'processes':len(ids),'rss_kib':rss,'pss_kib':pss,
                'pss_unreadable_processes':unreadable,
                'idle_cpu_one_core_percent':round(max(0,cpu-initial[2])/os.sysconf('SC_CLK_TCK')/seconds*100,2)
                    if ids==initial_ids and seconds>.5 else None}
        separate['same_sample_seconds_after_ready']=round(b[0]-ready,2)
        separate['idle_sample_seconds']=round(b[0]-a[0],2)
    return process.returncode,''.join(output),stderr,{'peak_tree_rss_kib':peak_rss,'peak_tree_pss_kib':peak_pss,
        'pss_unreadable_processes':missing,'peak_processes':peak_count,'idle_cpu_one_core_percent':cpu_percent,
        'idle_sample_seconds':round(stable[-1][0]-stable[0][0],2) if len(stable)>1 else 0,'surviving_children':0,
        'separate_components':separate}
