"""Reproduce isolated probes against an external, pinned upstream checkout."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile

PIN = '701208f6d66b265f5bfae185c542e22a4d449ed7'
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--rtl-root', type=Path, required=True)
p.add_argument('--output', type=Path, required=True)
a = p.parse_args()
a.rtl_root = a.rtl_root.resolve()
a.output = a.output.resolve()
a.output.mkdir(parents=True, exist_ok=True)
head = subprocess.check_output(['git', '-C', str(a.rtl_root), 'rev-parse', 'HEAD'], text=True).strip()
if head != PIN:
    raise SystemExit(f'Expected {PIN}, got {head}')
if subprocess.check_output(['git', '-C', str(a.rtl_root), 'status', '--porcelain'], text=True).strip():
    raise SystemExit('Upstream checkout must be clean')
bench_dir = Path(__file__).resolve().parent
files = ['AOU_WRITE_TRANS_WDT.sv', 'AOU_EARLY_BRESP_CTRL_AWCACHE.sv', 'AOU_EARLY_TABLE.sv', 'AOU_SYNC_FIFO_REG.v']
result = {'upstream': 'https://github.com/tenstorrent/tt-oca-harness-aou', 'commit': head,
          'scope': 'isolated components; not full bridge, UVM, or protocol conformance',
          'verilator': subprocess.check_output(['verilator', '--version'], text=True).strip(),
          'sha256': {f: hashlib.sha256((a.rtl_root/'RTL'/f).read_bytes()).hexdigest() for f in files}, 'probes': []}
with tempfile.TemporaryDirectory(prefix='oca-rtl-') as tmp:
    for name, inputs, expected in [('watchdog', files[:1], 8), ('early_response', files, 2)]:
        top = name + '_tb'
        build = Path(tmp)/name
        cmd = ['verilator', '--binary', '--timing', '-Wno-fatal', '--top-module', top, '--Mdir', str(build), str(bench_dir/(top+'.sv'))]
        cmd += [str(a.rtl_root/'RTL'/f) for f in inputs]
        compiled = subprocess.run(cmd, text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        (a.output/(name+'_build.log')).write_text(compiled.stdout)
        if compiled.returncode:
            raise SystemExit(f'{name}: compiler failed; inspect build log')
        run = subprocess.run([str(build/('V'+top))], text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=30)
        (a.output/(name+'.log')).write_text(run.stdout)
        checks = [line[5:] for line in run.stdout.splitlines() if line.startswith('PASS ')]
        passed = run.returncode == 0 and len(checks) == expected
        result['probes'].append({'name': name, 'passed': passed, 'checks': checks, 'exit_code': run.returncode})
        print(name, 'PASS' if passed else 'FAIL', len(checks))
        if not passed:
            (a.output/'summary.json').write_text(json.dumps(result, indent=2)+'\n')
            raise SystemExit(1)
(a.output/'summary.json').write_text(json.dumps(result, indent=2)+'\n')
