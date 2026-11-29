#!/usr/bin/env python3
"""Optional comparison with the existing Python requirements model.

Requires simulation/model/exclusive_id_mapping.py from the earlier study.
Only the seven semantic cases with complete request/response CSV events are
compared; timing, saturation, simultaneous handshakes and table-full behavior
are checked by the RTL bench, not claimed as differential coverage here.
"""
import argparse
import csv
import hashlib
import json
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
from simulation.model.exclusive_id_mapping import ExclusiveMonitor, MappingTable

CASES = {'clean_pair', 'changed_mapping', 'reservation_replaced', 'false_success',
         'interference', 'unsupported_target', 'multiple_outstanding'}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, default=Path('/tmp/ucie-exclusive-rtl'))
    args = parser.parse_args()
    compared = 0
    rows_checked = 0
    for entries in (4, 256):
        for retain in (0, 1):
            previous = None
            seen = set()
            with (args.output / f'entries_{entries}_retain_{retain}/events.csv').open() as f:
                for row in csv.DictReader(f):
                    case = row['case']
                    if case not in CASES:
                        continue
                    if case != previous:
                        table = MappingTable(policy='retain' if retain else 'outstanding_only',
                                             table_size=entries, strategy='lowest_free')
                        target = ExclusiveMonitor(supported=case != 'unsupported_target')
                        target.memory[0x1000] = 0x11111111
                        target.memory[0x1004] = 0
                        effects = 0
                        previous = case
                        seen.add(case)
                    source = int(row['source_id'])
                    tid = int(row['target_id'])
                    if row['event'] == 'response':
                        assert table.source_of(tid) == source, row
                        table.decrement(source)
                    else:
                        allocation = table.allocate(source)
                        assert allocation.tid == tid, row
                        table.increment(source)
                        # Exact scenario operands; the CSV also records resulting memory/effects.
                        data = 0x22222222
                        if case in {'false_success', 'interference'}:
                            data = 0x44444444 if source == 0x1001 else 0x33333333
                        effect = target.observe(target_id=tid,
                            kind='write' if int(row['write']) else 'read',
                            addr=0x1000+4*int(row['address_word']),
                            exclusive=bool(int(row['exclusive'])),
                            data=data if int(row['write']) else None,
                            size_bytes=4, beats=1, burst='INCR', cache=0)
                        effects += int(effect.updated)
                        assert int(row['response']) == (1 if effect.response == 'EXOKAY' else 0), row
                        assert int(row['memory_zero'],16) == target.memory[0x1000], row
                        assert int(row['effects']) == effects, row
                    rows_checked += 1
            assert seen == CASES
            compared += len(seen)
    model = ROOT / 'simulation/model/exclusive_id_mapping.py'
    result = dict(status='PASS', cases=compared, events=rows_checked,
                  python_model_sha256=hashlib.sha256(model.read_bytes()).hexdigest(),
                  limitation='Shared monitor semantics; this is a cross-language consistency check, not independent standards validation.')
    (args.output / 'python_comparison.json').write_text(json.dumps(result,indent=2)+'\n')
    print(json.dumps(result))


if __name__ == '__main__':
    main()
