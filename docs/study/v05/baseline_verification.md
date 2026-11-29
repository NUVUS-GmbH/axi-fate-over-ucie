# Baseline verification

Fresh runs were executed on 4 November 2026 from the dirty working tree at HEAD `2d8e6f8`. Existing result trees were not overwritten. These results establish executable inventory and exit status only. They do not establish that V0.5 matches UCIe or Arm.

## Commands and isolation

```bash
cmake -S . -B build
cmake --build build -j
ctest --test-dir build --output-on-failure
python3 -m unittest discover -s simulation/tests -v
UCIE_OUT_TAG=v05_phase1_20261104 python3 -m simulation.experiments.fault_handling_campaign
UCIE_OUT_TAG=v05_phase1_20261104 python3 -m simulation.experiments.axis_campaign
UCIE_OUT_TAG=v05_phase1_20261104 python3 -m simulation.experiments.axi5_mm_p1_campaign
```

The Format 5/6 campaign has a fixed output constant, so it was invoked with that output redirected to:

`simulation/results/v05_phase1_20261104/format56_extension`

Every campaign deletes its per-run directory before starting. The Format campaign also rejects a `result.json` whose modification time predates the invocation. A missing result is a failure. The shared campaigns do not have the timestamp check; their directory deletion is the stale-result control.

## Inventory discovered from code

| Campaign | Source list | Automotive | Reference | Fresh result |
| --- | --- | ---: | ---: | --- |
| CTest | `CMakeLists.txt` registered tests | 53 | — | 53/53 passed, exit 0 |
| Python unit tests | `simulation/tests` | 26 | — | 26/26 OK, exit 0 |
| Fault handling | `EXPERIMENTS`, `REFERENCE_EXPERIMENTS` | 19 | 12 | both all-pass, exit 0 |
| AXIS-P1 | `axis_campaign.py` | 24 | 7 | both all-pass, exit 0 |
| AXI5-MM-P1 | `axi5_mm_p1_campaign.py` | 20 | 7 | both all-pass, exit 0 |
| Format 5/6 | `format56_campaign.cells()` | 111 | — | 111/111, exit 0 |

The Format groups discovered from the fresh summary are: 40 memory-mapped write pairs, 14 pressure cells, 2 budget refusals, 16 stream cells, 3 flush cells, 4 reads, 2 clean atomics, 2 backpressure cells, 20 fault pairs, and 8 atomic-retry cells.

`constant_bonus_invariant` is true for the fresh Format run. All recorded Format process exit codes are 0. No failed names were returned.

Seed 1 is the campaign default. The fault, AXIS, and AXI5 campaigns use `configs/automotive.yaml` and `configs/torsten_reference_ucie2x.yaml`. Format cells generate overlays on the automotive configuration.

## What the passing results cover

- The current fault-handling model can execute its 19+12 scenario assertions.
- AXIS-P1-Continuous can execute its 24+7 assertions. This profile is not STR-01 through STR-12.
- AXI5-MM-P1 can execute its 20+7 assertions. Its WPOISON path is not POI-01 through POI-10.
- Format geometry, buffer accounting, and the modeled CRC flags can execute all 111 assertions.
- The one-shot blind atomic retry still performs two additions. Under MST-02 this remains a counterexample, not a successful project-policy result.

## What they do not cover

- Optional Bytes forced to zero.
- `pl_flit_cancel` and suppression of a replayed first half.
- FDI ready/valid or four-transfer bubble timing.
- A UCIe-defined mainband credit field.
- Sequence-number handshake and PCIe-incorporated duplicate rules.
- AXI USER poison, position bytes, `Continuous_Packets=False`, or 512-bit stream data.
- DECERR, cache-line-consistent decode errors, and exclusive-access rules.
- Separate master and link watchdog timeouts.
- The draft’s read/write/DECERR retry table.

## Preserved trees

The new outputs are under `simulation/results/v05_phase1_20261104/`. Prior trees, including `format56_extension/`, `format56_extension_corrected/`, `repro_format56_corrected/`, and `_baseline_archive_phase1/`, were left in place. No website file was edited and no commit or push was made.
