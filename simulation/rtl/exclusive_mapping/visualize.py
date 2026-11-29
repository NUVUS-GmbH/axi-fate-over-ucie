#!/usr/bin/env python3
"""Prepare local Surfer views and Yosys schematics from completed RTL runs.

No upload or server. VCD slices retain original timestamps and the complete
signal state at their start. Full traces remain the authoritative originals.
"""
import argparse
import hashlib
import html
import json
from pathlib import Path
import re
import shlex
import subprocess

HERE = Path(__file__).resolve().parent
SIGNALS = ['clk', 'reset_n', 'request_source', 'request_valid', 'request_ready',
           'target_ready', 'target_id', 'exclusive_request', 'write_request',
           'response_valid', 'response_ready', 'response_source', 'response_code',
           'memory_zero', 'effect_count', 'dut.offer_locked', 'dut.offered_id']


def parse_vcd(path):
    """Read scalar/vector VCD changes emitted by this Verilator bench."""
    lines = path.read_text().splitlines(keepends=True)
    header_end = next(i for i, line in enumerate(lines) if '$enddefinitions' in line)
    header = ''.join(lines[:header_end + 1])
    events = []
    tick = 0
    for raw in lines[header_end + 1:]:
        line = raw.strip()
        if not line or line.startswith('$'):
            continue
        if re.fullmatch(r'#[0-9]+', line):
            tick = int(line[1:])
        elif line[0] in '01xXzZ':
            events.append((tick, line[1:], line))
        elif line[0] in 'bBrR':
            _, identifier = line.split()
            events.append((tick, identifier, line))
        else:
            raise ValueError(f'Unsupported VCD change: {line!r}')
    return header, events


def crop_vcd(header, events, start, end):
    if end <= start:
        raise ValueError('Empty or inverted time window')
    state = {}
    for tick, identifier, value in events:
        if tick > start:
            break
        state[identifier] = value
    if not state:
        raise ValueError('No initial signal state for window')
    chunks = [header, f'#{start}\n$dumpvars\n',
              ''.join(value+'\n' for value in state.values()), '$end\n']
    last = start
    for tick, _, value in events:
        if start < tick <= end:
            if tick != last:
                chunks.append(f'#{tick}\n')
                last = tick
            chunks.append(value+'\n')
    if last != end:
        chunks.append(f'#{end}\n')
    return ''.join(chunks)


def windows(log):
    result = {}
    active = None
    for line in log.splitlines():
        match = re.fullmatch(r'CASE_(BEGIN|END) name=(\w+) tick=(\d+)', line)
        if not match:
            continue
        kind, name, tick = match.groups()
        if kind == 'BEGIN':
            if active is not None or name in result:
                raise ValueError('Overlapping or repeated scenario')
            active = (name, int(tick))
        else:
            if active is None or active[0] != name or int(tick) <= active[1]:
                raise ValueError('Invalid scenario boundary')
            result[name] = (active[1], int(tick))
            active = None
    if active is not None:
        raise ValueError('Unfinished scenario')
    return result


def yosys_views(output):
    schematic = output / 'schematics'
    schematic.mkdir(exist_ok=True)
    source = HERE / 'exclusive_id_mapper.sv'
    tools = {tool: subprocess.check_output([tool, option], stderr=subprocess.STDOUT,
                                          text=True).strip()
             for tool, option in [('yosys', '-V'), ('dot', '-V')]}
    for retain in (0, 1):
        prefix = schematic / f'mapper_retain_{retain}'
        script = f'''read_verilog -sv "{source}"
chparam -set ENTRIES 4 -set SOURCE_WIDTH 16 -set COUNT_WIDTH 3 -set RETAIN_BINDINGS {retain} exclusive_id_mapper
hierarchy -top exclusive_id_mapper
proc
opt
check -assert
stat
write_json "{prefix}.json"
show -format dot -prefix {prefix.name} exclusive_id_mapper
select exclusive_id_mapper/w:offered_id %ci4
show -format dot -prefix {prefix.name}_offer 
'''
        ys = prefix.with_suffix('.ys')
        ys.write_text(script)
        with prefix.with_suffix('.log').open('w') as log:
            subprocess.run(['yosys', '-Q', '-T', '-s', str(ys)], check=True,
                           stdout=log, stderr=subprocess.STDOUT, cwd=schematic)
        for suffix in ('', '_offer'):
            base = Path(str(prefix)+suffix)
            for extension in ('svg', 'png'):
                subprocess.run(['dot', f'-T{extension}', str(base)+'.dot',
                                '-o', str(base)+'.'+extension], check=True)
    return tools


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--runs', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    runs, output = args.runs.resolve(), args.output.resolve()
    if runs == output or runs in output.parents:
        raise ValueError('Keep visualization output separate from original run files')
    summary = json.loads((runs / 'summary.json').read_text())
    for name, expected in summary['source_sha256'].items():
        if hashlib.sha256((HERE/name).read_bytes()).hexdigest() != expected:
            raise ValueError(f'Source changed since simulation: {name}; rerun first')
    output.mkdir(parents=True, exist_ok=True)
    (output/'manifest.json').unlink(missing_ok=True)
    index = []
    for run in summary['runs']:
        if run['status'] != 'PASS':
            raise ValueError('Nonpassing run')
        profile = f"entries_{run['entries']}_retain_{run['retain']}"
        original = runs/profile/'wave.vcd'
        header, events = parse_vcd(original)
        if not re.search(r'\$timescale\s+1ps\s+\$end', header):
            raise ValueError('Expected 1ps trace ticks; do not infer physical link timing')
        spans = windows((runs/profile/'run.log').read_text())
        if set(spans) != set(run['cases']):
            raise ValueError('Scenario boundary coverage differs from campaign')
        dest = output/profile
        dest.mkdir(exist_ok=True)
        for case, (start, end) in spans.items():
            wave = dest/f'{case}.vcd'
            wave.write_text(crop_vcd(header, events, start, end))
            command = dest/f'{case}.sucl'
            command.write_text(''.join(f'variable_add tb_exclusive_mapping.{s}\n'
                                       for s in SIGNALS)+'zoom_fit\n')
            # No unsupported zoom_to command: each waveform is already one scenario.
            launch = dest/f'{case}.command'
            launch.write_text('#!/bin/sh\nexec surfer '+shlex.quote(str(wave))+
                              ' --command-file '+shlex.quote(str(command))+'\n')
            launch.chmod(0o755)
            index.append(dict(profile=profile, case=case, start_tick=start, end_tick=end,
                              waveform=str(wave.relative_to(output)),
                              command=str(launch.relative_to(output)),
                              original=str(original)))
    tools = yosys_views(output)
    manifest = dict(tools=tools, sources=summary['source_sha256'],
                    timescale='1ps abstract testbench tick, not measured link latency',
                    views=index, data_policy='Local files only; no uploads',
                    schematic_scope='4 entries, generic RTL cells, SVA excluded by SYNTHESIS; not formal verification')
    (output/'manifest.json').write_text(json.dumps(manifest,indent=2)+'\n')
    rows=''.join(f'<tr><td>{html.escape(r["profile"])}</td><td>{html.escape(r["case"])}</td>'
                 f'<td>{r["start_tick"]}–{r["end_tick"]}</td><td><a href="{r["waveform"]}">VCD</a></td>'
                 f'<td><code>./{r["command"]}</code></td></tr>' for r in index)
    (output/'index.html').write_text('''<!doctype html><meta charset="utf-8"><title>Local RTL scenario views</title>
<style>body{font:16px system-ui;margin:32px;color:#172536}table{border-collapse:collapse}td,th{padding:8px;border-bottom:1px solid #ddd;text-align:left}img{max-width:100%}code{font-size:12px}</style>
<h1>Repository RTL scenarios</h1><p>Actual Verilator traces. Local Surfer views; no data uploaded.
Times are abstract testbench ticks, not UCIe latency.</p>
<h2>Yosys: held target-ID register</h2><img src="schematics/mapper_retain_1_offer.svg">
<p>Full mapper: <a href="schematics/mapper_retain_0.svg">release</a> · <a href="schematics/mapper_retain_1.svg">retain</a>.</p>
<h2>Surfer scenarios</h2><p>Run the listed .command script locally; each opens a cropped trace with selected signals.</p>
<table><tr><th>Profile</th><th>Scenario</th><th>Original ticks</th><th>Trace</th><th>Launch from this directory</th></tr>'''+rows+'</table>')
    print(f'Prepared {len(index)} scenario views and two mapper schematics in {output}')


if __name__ == '__main__':
    main()
