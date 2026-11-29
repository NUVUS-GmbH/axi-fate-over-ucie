#!/usr/bin/env python3
"""Run pinned RTL pair and independently decode/check its wire traffic in C++."""
import argparse, hashlib, importlib.util, json, os, pathlib, subprocess
p=argparse.ArgumentParser();p.add_argument('--rtl',required=True);p.add_argument('--output',required=True);p.add_argument('--candidate-patch');p.add_argument('--revision', help='Explicit full commit to audit instead of the established reference pin')
a=p.parse_args();root=pathlib.Path(__file__).resolve().parents[1];rtl=pathlib.Path(a.rtl).resolve();out=pathlib.Path(a.output).resolve()
out.mkdir(parents=True,exist_ok=True)
spec=importlib.util.spec_from_file_location('pair',root/'simulation/experiments/oca_phase3_pair.py')
pair=importlib.util.module_from_spec(spec);spec.loader.exec_module(pair)
if a.revision:
 if len(a.revision)!=40 or any(c not in '0123456789abcdef' for c in a.revision):
  p.error('--revision must be a full lowercase Git commit SHA')
 pair.PIN=a.revision
pair.check_tree(rtl)
env=dict(os.environ,AOU_CORE_HOME=str(rtl));obj=out/'obj';obj.mkdir(exist_ok=True)
command=pair.verilator_cmd(root,rtl,obj,4)
patch_sha=None
if a.candidate_patch:
 patch=pathlib.Path(a.candidate_patch).resolve();patch_sha=hashlib.sha256(patch.read_bytes()).hexdigest()
 # Compile a generated candidate copy; the pinned reference checkout stays clean.
 candidate=out/'AOU_TX_CORE.sv'
 subprocess.run(['patch','--silent','-o',str(candidate),str(rtl/'RTL/AOU_TX_CORE.sv'),str(patch)],check=True)
 listing=out/'candidate.f'
 listing.write_text((rtl/'RTL/filelist.f').read_text().replace('${AOU_CORE_HOME}/RTL/AOU_TX_CORE.sv',str(candidate)))
 command[command.index(str(rtl/'RTL/filelist.f'))]=str(listing)
with (out/'build.log').open('w') as log:
 subprocess.run(command,cwd=root,env=env,stdout=log,stderr=subprocess.STDOUT,check=True)
exe=out/'decode';subprocess.run(['c++','-std=c++17','-I'+str(root/'src'),str(root/'src/aou08/protocol.cpp'),str(root/'tests/aou08_rtl_capture.cpp'),'-o',str(exe)],check=True)
results=[]
for case in pair.SCENARIOS:
 capture=out/(case+'.wire');log=out/(case+'.log')
 with log.open('w') as f:
  proc=subprocess.run([str(obj/'Vtb_aou_pair'),'+scn='+case,'+aou08_capture='+str(capture)],cwd=root,stdout=f,stderr=subprocess.STDOUT)
 verdict=pair.parse_log(log.read_text());decode=subprocess.run([str(exe),str(capture)],capture_output=True,text=True)
 results.append(dict(case=case,rtl=verdict,decode_exit=decode.returncode,decode=decode.stdout+decode.stderr))
 print(case,verdict.get('verdict'),decode.stdout+decode.stderr,flush=True)
(out/'summary.json').write_text(json.dumps(dict(pin=pair.PIN,candidate_patch_sha256=patch_sha,results=results),indent=2)+'\n')
raise SystemExit(any(r['rtl'].get('verdict')!='PASS' or r['decode_exit'] for r in results))
