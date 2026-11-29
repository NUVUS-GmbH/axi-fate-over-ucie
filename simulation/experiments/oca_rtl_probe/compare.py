"""Differential component campaign. Does not exercise a UCIe transport or target."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile

PIN = '701208f6d66b265f5bfae185c542e22a4d449ed7'
FIELDS = 'reset_n early always cache locked id aw wvalid remote remote_id remote_resp ready watchdog threshold wlast awlen'.split()

def scenario(name, *, early=1, cache=1, always=0, locked=0, watchdog=0, responses=(), errors=(), timeouts=0, done=1):
    rows = [dict(zip(FIELDS,[int(c>=2),early,always,cache,locked,1,0,0,0,1,0,1,watchdog,8,1,0])) for c in range(90)]
    return dict(name=name, rows=rows, expected=dict(B=list(responses), ERROR=list(errors), TIMEOUT=timeouts, DONE=done))

def write(s,c,id=1,**kw):
    s['rows'][c].update(aw=1,id=id,**kw)
    s['rows'][c+2]['wvalid']=1

def remote(s,c,id=1,resp=0):
    s['rows'][c].update(remote=1,remote_id=id,remote_resp=resp)

def cases():
    out=[]
    s=scenario('early_then_remote_slverr',responses=[(1,0)],errors=[(1,2)]); write(s,5); remote(s,30,resp=2); out.append(s)
    s=scenario('early_disabled',early=0,responses=[(1,2)]); write(s,5); remote(s,30,resp=2); out.append(s)
    s=scenario('nonbufferable',cache=0,responses=[(1,2)]); write(s,5); remote(s,30,resp=2); out.append(s)
    s=scenario('exclusive_even_with_always',always=1,locked=1,responses=[(1,1)]); write(s,5); remote(s,30,resp=1); out.append(s)
    s=scenario('always_nonbufferable',always=1,cache=0,responses=[(1,0)],errors=[(1,3)]); write(s,5); remote(s,30,resp=3); out.append(s)
    s=scenario('early_backpressure',responses=[(1,0)],errors=[(1,2)]); write(s,5)
    for r in s['rows'][4:22]: r['ready']=0
    remote(s,30,resp=2); out.append(s)
    s=scenario('two_same_id',responses=[(1,0),(1,0)],errors=[(1,2)]); write(s,5); write(s,15); remote(s,35); remote(s,45,resp=2); out.append(s)
    s=scenario('two_ids_remote_reversed',responses=[(1,0),(2,0)],errors=[(2,2)]); write(s,5); write(s,15,id=2); remote(s,35,id=2,resp=2); remote(s,45); out.append(s)
    s=scenario('same_id_waits_for_nonbufferable',responses=[(1,2),(1,0)]); write(s,5,cache=0); write(s,15); remote(s,35,resp=2); remote(s,50); out.append(s)
    s=scenario('reset_before_local_response'); write(s,5); s['rows'][8]['reset_n']=0; out.append(s)
    s=scenario('reset_after_early_okay',responses=[(1,0)]); write(s,5); s['rows'][25]['reset_n']=0; out.append(s)
    s=scenario('watchdog_pending_after_early',watchdog=1,responses=[(1,0)],timeouts=1,done=0); write(s,5); out.append(s)
    s=scenario('watchdog_disabled_pending',responses=[(1,0)],done=0); write(s,5); out.append(s)
    s=scenario('watchdog_aw_progress',watchdog=1,responses=[(1,0),(2,0)],timeouts=1,done=0); write(s,5); write(s,11,id=2); out.append(s)
    s=scenario('watchdog_remote_progress',watchdog=1,responses=[(1,0),(2,0)],timeouts=1,done=0); write(s,5); write(s,11,id=2); remote(s,18); out.append(s)
    s=scenario('watchdog_reset_rearms',watchdog=1,responses=[(1,0),(2,0)],timeouts=2,done=0); write(s,5); s['rows'][30]['reset_n']=0; write(s,40,id=2); out.append(s)
    s=scenario('different_id_passes_blocked_id',responses=[(2,0),(1,2)]); write(s,5,cache=0); write(s,15,id=2); remote(s,35,resp=2); remote(s,50,id=2); out.append(s)
    s=scenario('wait_for_final_write_beat',responses=[(1,0)]); write(s,5); s['rows'][7]['wvalid']=0; s['rows'][20]['wvalid']=1; remote(s,40); out.append(s)
    s=scenario('reset_while_b_backpressured'); write(s,5)
    for r in s['rows'][4:25]: r['ready']=0
    s['rows'][20]['reset_n']=0; out.append(s)
    s=scenario('watchdog_without_early_no_synthetic_b',early=0,watchdog=1,timeouts=1,done=0); write(s,5); out.append(s)
    s=scenario('remote_held_against_early_backpressure',responses=[(1,0),(2,0)],errors=[(1,2)])
    write(s,5); write(s,12,id=2)
    for r in s['rows'][4:20]: r['ready']=0
    for r in s['rows'][9:26]: r.update(remote=1,remote_id=1,remote_resp=2)
    remote(s,35,id=2); out.append(s)
    s=scenario('remote_passthrough_backpressure',early=0,responses=[(1,2)]); write(s,5)
    for r in s['rows'][20:35]: r['ready']=0
    for r in s['rows'][25:40]: r.update(remote=1,remote_resp=2)
    out.append(s)
    s=scenario('four_slots_full_then_release',responses=[(i,0) for i in range(1,6)])
    for c,id in [(5,1),(10,2),(15,3),(20,4)]: write(s,c,id=id)
    for r in s['rows'][25:38]: r.update(aw=1,id=5)
    s['rows'][40]['wvalid']=1
    for c,id in [(35,1),(45,2),(50,3),(55,4),(60,5)]: remote(s,c,id=id)
    out.append(s)
    s=scenario('aw_fifo_full_then_data',responses=[(i,0) for i in range(1,6)])
    for c,id in [(5,1),(8,2),(11,3),(14,4)]: s['rows'][c].update(aw=1,id=id)
    for r in s['rows'][17:29]: r.update(aw=1,id=5)
    for c in [22,30,34,38,42]: s['rows'][c]['wvalid']=1
    for c,id in [(26,1),(50,2),(55,3),(60,4),(65,5)]: remote(s,c,id=id)
    out.append(s)
    s=scenario('four_beat_write',responses=[(1,0)]); s['rows'][5].update(aw=1,awlen=3)
    for c in [7,10,13,16]: s['rows'][c].update(wvalid=1,wlast=int(c==16))
    remote(s,30); out.append(s)
    for name in ['reset_reused_id_fresh_response','reset_reused_id_stale_injected']:
        s=scenario(name,early=0,responses=[(1,2)]); write(s,5); s['rows'][15]['reset_n']=0
        write(s,22); remote(s,35,resp=2)
        s['provenance']='old pre-reset operation (fault injection)' if 'stale' in name else 'new post-reset operation (control)'
        out.append(s)
    return out

def parse(text):
    return [(int(c),kind,int(id),int(value)) for line in text.splitlines() if line.startswith('EV ') for _,c,kind,id,value in [line.split()]]

def check(events,s):
    expected=s['expected']; errors=[]
    for kind in ('B','ERROR'):
        got=[(id,v) for _,k,id,v in events if k==kind]
        if got!=expected[kind]: errors.append(f'{kind}: {got} != {expected[kind]}')
    if sum(k=='TIMEOUT' for _,k,_,_ in events)!=expected['TIMEOUT']: errors.append('timeout count')
    if [id for _,k,id,_ in events if k=='DONE'][-1]!=expected['DONE']: errors.append('final pending')
    # Local response must remain stable while BREADY is withheld.
    offers={c:(id,v) for c,k,id,v in events if k=='OFFER'}
    held=None
    for c,row in enumerate(s['rows']):
        if not row['reset_n']: held=None; continue
        if held is not None and offers.get(c)!=held: errors.append(f'unstable B at {c}')
        held=offers.get(c) if not row['ready'] else None
    if any(not s['rows'][c]['ready'] for c,k,_,_ in events if k=='B'): errors.append('B accepted without BREADY')
    if s['name'] in ('early_disabled','nonbufferable','exclusive_even_with_always'):
        if [(c,id,v) for c,k,id,v in events if k=='B'] != [(c,id,v) for c,k,id,v in events if k=='REMOTE']:
            errors.append('non-early response does not coincide with remote handshake')
    if s['name'] in ('early_then_remote_slverr','always_nonbufferable','early_backpressure'):
        if not max(c for c,k,_,_ in events if k=='B') < min(c for c,k,_,_ in events if k=='REMOTE'):
            errors.append('early response did not precede remote')
    if s['name']=='wait_for_final_write_beat' and any(c<=20 for c,k,_,_ in events if k=='B'):
        errors.append('early response before final write beat')
    required_stalls={'remote_held_against_early_backpressure':'REMOTE_STALL','remote_passthrough_backpressure':'REMOTE_STALL','four_slots_full_then_release':'AW_STALL','aw_fifo_full_then_data':'AW_STALL'}
    if s['name'] in required_stalls and not any(k==required_stalls[s['name']] for _,k,_,_ in events): errors.append('required backpressure was not exercised')
    if s['name']=='four_beat_write':
        if [v for _,k,_,v in events if k=='W'] != [0,0,0,1]: errors.append('four beat handshakes missing')
        if any(c<=16 for c,k,_,_ in events if k=='B'): errors.append('B before WLAST')
    if s['name'] in ('four_slots_full_then_release','aw_fifo_full_then_data'):
        if [id for _,k,id,_ in events if k=='AW'] != [1,2,3,4,5]: errors.append('fifth AW lost or repeated')
    return errors

def run(cmd,log):
    p=subprocess.run([str(x) for x in cmd],text=True,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,timeout=180)
    log.write_text(p.stdout)
    if p.returncode: raise RuntimeError(f'{log.name}: exit {p.returncode}')
    return p.stdout

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--rtl-root',type=Path,required=True)
    p.add_argument('--model',type=Path,default=Path('build/oca_profile_sim'))
    p.add_argument('--output',type=Path,default=Path('simulation/results/oca_boundary_review'))
    a=p.parse_args(); root=a.rtl_root.resolve(); dest=a.output.resolve(); dest.mkdir(parents=True,exist_ok=True)
    head=subprocess.check_output(['git','-C',str(root),'rev-parse','HEAD'],text=True).strip()
    if head!=PIN or subprocess.check_output(['git','-C',str(root),'status','--porcelain'],text=True).strip(): raise RuntimeError('requires clean pinned RTL checkout')
    files=[root/'RTL'/f for f in ['AOU_WRITE_TRANS_WDT.sv','AOU_EARLY_BRESP_CTRL_AWCACHE.sv','AOU_EARLY_TABLE.sv','AOU_SYNC_FIFO_REG.v']]
    bench=Path(__file__).with_name('scenario_tb.sv').resolve()
    summary=dict(profile='oca_reference_components_v2',upstream_commit=PIN,scope='component behavioral comparison; not full bridge or cycle equivalence', experimental_clock_ns=10,
                 verilator=subprocess.check_output(['verilator','--version'],text=True).strip(),
                 sha256={f.name:hashlib.sha256(f.read_bytes()).hexdigest() for f in files+[bench,a.model.resolve(),Path(__file__).resolve(),Path('src/oca/reference_profile.cpp').resolve(),Path('src/oca/reference_profile.hpp').resolve()]},cases=[])
    with tempfile.TemporaryDirectory(prefix='oca-compare-') as tmp:
        run(['verilator','--binary','--timing','-Wno-fatal','--top-module','scenario_tb','--Mdir',tmp,bench,*files],dest/'rtl_build.log')
        for s in cases():
            name=s['name']; stimulus=dest/(name+'.txt')
            stimulus.write_text(''.join(' '.join(str(r[f]) for f in FIELDS)+'\n' for r in s['rows']))
            rtl=parse(run([Path(tmp)/'Vscenario_tb','+stimulus='+str(stimulus)],dest/(name+'.rtl.log')))
            model=parse(run([a.model.resolve(),stimulus],dest/(name+'.systemc.log')))
            issues=['RTL '+x for x in check(rtl,s)]+['SystemC '+x for x in check(model,s)]
            # Per-channel sequence equivalence, explicitly NOT timed full-history equivalence.
            for kind in ('RESET','AW','W','B','REMOTE','ERROR','TIMEOUT','AW_STALL','W_STALL','REMOTE_STALL'):
                if [(id,v) for _,k,id,v in rtl if k==kind]!=[(id,v) for _,k,id,v in model if k==kind]: issues.append(kind+' sequence mismatch')
            # Pending state and progress watchdog are edge-exact in this restricted profile.
            for kind in ('DONE','TIMEOUT'):
                if [e for e in rtl if e[1]==kind]!=[e for e in model if e[1]==kind]: issues.append(kind+' cycle mismatch')
            timing={label:[dict(cycle=c,id=id,response=v) for c,k,id,v in ev if k=='B'] for label,ev in [('rtl',rtl),('systemc',model)]}
            summary['cases'].append(dict(name=name,passed=not issues,issues=issues,expected=s['expected'],stimulus_sha256=hashlib.sha256(stimulus.read_bytes()).hexdigest(),provenance=s.get('provenance','normal scenario'),response_timing=timing,timed_B_equal=timing['rtl']==timing['systemc']))
            print(name, 'PASS' if not issues else 'FAIL '+repr(issues))
    pair=[c for c in summary['cases'] if c['name'].startswith('reset_reused_id_')]
    summary['reset_pair_identical_inputs']=len({c['stimulus_sha256'] for c in pair})==1
    pair_traces=[parse((dest/(c['name']+'.rtl.log')).read_text()) for c in pair]
    summary['reset_pair_identical_component_observations']=pair_traces[0]==pair_traces[1]
    if not summary['reset_pair_identical_inputs'] or not summary['reset_pair_identical_component_observations']:
        raise AssertionError('reset provenance control mismatch')
    summary['distinct_stimuli']=len({c['stimulus_sha256'] for c in summary['cases']})
    summary['passed']=sum(c['passed'] for c in summary['cases']); summary['total']=len(summary['cases'])
    (dest/'summary.json').write_text(json.dumps(summary,indent=2)+'\n')
    return int(summary['passed']!=summary['total'])
if __name__=='__main__': raise SystemExit(main())
