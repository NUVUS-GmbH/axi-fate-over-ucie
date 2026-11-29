#!/usr/bin/env python3
"""Build isolated mapping RTL; require all case markers and normal completion."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess

HERE = Path(__file__).resolve().parent
CASES = {'clean_pair', 'changed_mapping', 'reservation_replaced', 'false_success',
         'interference', 'unsupported_target', 'multiple_outstanding',
         'same_edge_retirement', 'counter_saturation', 'target_backpressure',
         'abandoned_sequences', 'stalled_offer_survives_retirement'}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, default=Path('/tmp/ucie-exclusive-rtl'))
    args = parser.parse_args()
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    # A failed rerun must not leave a stale success manifest.
    (output / 'summary.json').unlink(missing_ok=True)
    sources = [HERE / name for name in ('exclusive_id_mapper.sv',
               'exclusive_target_model.sv', 'tb_exclusive_mapping.sv')]
    summary = {'tool': subprocess.check_output(['verilator', '--version'], text=True).strip(),
               'source_sha256': {p.name: hashlib.sha256(p.read_bytes()).hexdigest() for p in sources},
               'scope': 'Abstract transaction interface, not AXI/UCIe or commercial-IP conformance',
               'runs': []}
    for entries in (4, 256):
        for retain in (0, 1):
            run = output / f'entries_{entries}_retain_{retain}'
            run.mkdir(exist_ok=True)
            cmd = ['verilator', '--binary', '--timing', '--assert', '--trace',
                   '--top-module', 'tb_exclusive_mapping', '-j', '4',
                   f'-GENTRIES={entries}', f"-GRETAIN_BINDINGS=1'b{retain}",
                   '--Mdir', str(run / 'obj'), *map(str, sources)]
            (run / 'build_command.json').write_text(json.dumps(cmd, indent=2)+'\n')
            with (run / 'build.log').open('w') as log:
                subprocess.run(cmd, stdout=log, stderr=subprocess.STDOUT, check=True)
            cmd = [str(run / 'obj/Vtb_exclusive_mapping'),
                   f'+trace={run / "events.csv"}', f'+wave={run / "wave.vcd"}']
            result = subprocess.run(cmd, text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
            (run / 'run.log').write_text(result.stdout)
            found = [line.split('name=')[1].split()[0] for line in result.stdout.splitlines()
                     if line.startswith('CASE_PASS ')]
            expected = f'CAMPAIGN_PASS cases={len(CASES)} entries={entries} retain={retain}'
            if result.returncode or set(found) != CASES or len(found) != len(CASES) or expected not in result.stdout or '$finish' not in result.stdout:
                raise RuntimeError(f'Incomplete or failed run: {run / "run.log"}')
            negative = subprocess.run([cmd[0], '+negative_unknown_response',
                       f'+trace={run / "negative.csv"}', f'+wave={run / "negative.vcd"}'],
                       text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
            (run / 'negative.log').write_text(negative.stdout)
            if negative.returncode == 0 or 'Assertion failed' not in negative.stdout or 'NEGATIVE_CONTROL_NOT_CAUGHT' in negative.stdout:
                raise RuntimeError(f'Unknown-response assertion did not catch negative control: {run}')
            summary['runs'].append(dict(entries=entries, retain=retain, cases=found, status='PASS'))
            print(f'PASS entries={entries} retain={retain}: {len(found)} cases', flush=True)
    (output / 'summary.json').write_text(json.dumps(summary, indent=2)+'\n')


if __name__ == '__main__':
    main()
