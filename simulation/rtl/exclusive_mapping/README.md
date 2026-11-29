# Exclusive ID mapping: RTL requirements experiment

This isolated SystemVerilog component studies the V0.8 IDM-04/05 and EXC-07
binding-lifetime question. It is our proposed requirements implementation,
not Tenstorrent or Synopsys RTL, and does not implement UCIe.

The interface uses real clocked ready/valid events for abstract transaction
admission and terminal response retirement. It is **not a full AXI interface**:
AW/W assembly, burst beats, response ordering, and protocol attribute checking
belong to the caller. Requests must remain stable until accepted. Responses
must remain stable until accepted. Only known outstanding target IDs may return.

`RETAIN_BINDINGS=0` releases an entry at the last response. This is the deliberate
counterexample variant. `RETAIN_BINDINGS=1` retains every assigned binding until
reset, including ordinary transactions. It prevents conflicting reassignment but
can permanently backpressure new source IDs when the table fills. It is not a
complete production reclamation policy. Reset requires coordinated abandonment
of all outstanding traffic and target reservations; unilateral reset is excluded.

Allocation is lowest-free. Each binding has a bounded outstanding counter;
saturation stalls admission. Same-edge admission and retirement of the same ID
keep the count unchanged. Saturated entries conservatively stall even if a
response retires that cycle. IDs are not reused on the same edge that frees them.

A translated target-ID offer is locked during target backpressure. Request
payload and attributes remain caller-owned and must be held stable until admission.

The test target supports aligned, single-beat 32-bit exclusive accesses, one
reservation per target ID. Any actual write invalidates all reservations at the
written address. Unsupported-exclusive targets are tested separately. Target
logic receives only the mapped ID, never the source ID.

## Run

From the repository root, with Verilator and a C++ compiler available:

```sh
python3 simulation/rtl/exclusive_mapping/run.py --output /tmp/ucie-exclusive-rtl
```

The runner builds four configurations (4/256 entries, release/retain) with
`--assert --timing --trace`. Warnings from Verilator are not globally disabled.
Each configuration must emit all 12 distinct case markers, the final campaign
marker, and normal `$finish`, and exit successfully. A separate invalid-response
run must fail at an assertion. No prior summary is used as a pass result.

The output contains source hashes, exact build commands, build/run logs, CSV
request/response events, and `wave.vcd` per configuration. VCD avoids requiring
an additional FST compression library. Open the false-success waveform and view
`request_source`, `target_id`, `request_valid/request_ready`, `response_source`,
`response_code`, `memory_zero`, and `target.reservation_valid`.

Optional comparison with the earlier Python requirements model in this workspace:

```sh
python3 simulation/rtl/exclusive_mapping/compare_python.py --output /tmp/ucie-exclusive-rtl
```

That model is not needed to build or run the RTL campaign. It remains an existing,
separately maintained study artifact; this change does not commit or modify it.
The comparison checks seven fully traced semantic cases. It does not compare
clock timings or the five additional infrastructure cases. The monitor contracts
are intentionally equivalent; agreement is not independent normative validation.

## Results (12 November 2026)

Verilator 5.054: **48/48 positive case executions**, **4/4 assertion negative
controls caught**, **28/28 Python comparisons**, **160 compared events**.
Compact logs, source hashes and false-success traces are in `evidence/`.
Build products and waveforms are generated outside the repository by default.

| Case | Release-at-zero | Retain bindings |
|---|---|---|
| Clean exclusive pair | EXOKAY, store | EXOKAY, store |
| A returns while B occupies A's old TID | A changes target ID; OKAY, no store | A keeps ID; EXOKAY, store |
| B replaces reservation at another address | A returns to same ID but fails | A's reservation survives |
| Interference, then B reserves A's old ID | A incorrectly succeeds relative to source ownership | A fails as required by interference |
| Interference without replacement reservation | OKAY, no exclusive store | Same |
| Target without exclusive support | OKAY with ordinary store | Same |
| Multiple outstanding, response backpressure | Correct source-ID restoration | Same |
| Same-edge admission and retirement | One outstanding remains | Same |
| Counter saturation | Admission stalls, coordinated reset abandons offer | Same |
| Target backpressure | No admission until ready | Same |
| Earlier binding retires during stalled offer | Offered target ID remains stable | Same |
| Abandoned sequences | Entries reused | New source stalls when full; bound source still works |

The false-success trace is particularly relevant: A reserves address 0; C writes
0x33333333, invalidating A; B reserves that address; A writes 0x44444444. Releasing
bindings lets A inherit B's target-visible reservation. Retaining mappings rejects
A's write and leaves 0x33333333. The target itself follows the IDs it receives.
This confirms a lifetime gap in the proposed mapping rule, not a defect in every
TABLE implementation or in any vendor IP.

## Review boundaries

- Original normative basis: ARM IHI 0022F.b A7.2, as recorded in the earlier
  V0.8 exclusive-mapping study. The locally named Issue H file identifies itself
  as F.b. This experiment does not introduce new AXI protocol interpretations.
- No full AXI channels, bursts, clock-domain crossing, reset recovery, address
  decoding, timeout/zombie IDs, or UCIe transport are implemented here.
- `address_word` selects one of two fixed aligned words (0x1000/0x1004).
  AXI alignment/attribute enforcement is outside this component.
- The target computes effects at admission; responses can be retired later.
  A response-code observation in CSV is the target decision, not a B-pin trace.
- Retention applies to every source, not just exclusive sources. It is a bounded
  safety control, not a scalable production allocator. Reservation abandonment
  and safe reclamation remain architectural decisions.
- The Python semantic cases are traced exhaustively. Infrastructure cases use
  direct testbench drives as well as helper tasks, so their CSV is not a complete
  event history; use the waveform and assertions for those cases.
- Reset is coordinated with the target; no claim about stale responses after
  unilateral reset follows.

## Files

- `exclusive_id_mapper.sv`: mapping state and local assertions.
- `exclusive_target_model.sv`: explicitly bounded target contract, no source ID.
- `tb_exclusive_mapping.sv`: scenario stimulus and expected outcomes.
- `run.py`: reproducible builds and strict completion/negative-control checks.
- `compare_python.py`: optional semantic comparison with the existing model.

## Scenario-specific Surfer and Yosys views

Generate a fresh campaign and prepare local views:

```sh
python3 simulation/rtl/exclusive_mapping/run.py --output /tmp/ucie-scenario-views/runs
python3 simulation/rtl/exclusive_mapping/visualize.py \
  --runs /tmp/ucie-scenario-views/runs --output /tmp/ucie-scenario-views/views
python3 simulation/rtl/exclusive_mapping/test_visualize.py
```

Requires Verilator, Surfer, Yosys and Graphviz (`dot`). The generator creates:

- 48 cropped VCDs: all 12 scenarios, at 4/256 entries, release/retain policies.
- A selected-signal `.sucl` file and executable `.command` launcher for each VCD.
- `index.html`, a local catalogue; `manifest.json`, provenance and time windows.
- Full and focused Yosys schematics for both policies at four entries.

For example:

```sh
/tmp/ucie-scenario-views/views/entries_4_retain_0/false_success.command
/tmp/ucie-scenario-views/views/entries_4_retain_1/false_success.command
```

Compare `target_id`, `response_code`, and `memory_zero`. The target-response code
is still the bounded target decision, not a complete AXI B-channel simulation.
Also inspect `stalled_offer_survives_retirement` to see why `offered_id` must be
latched when a target blocks acceptance, and `abandoned_sequences` for the
retained policy's exhaustion limit.

The testbench emits explicit CASE_BEGIN/CASE_END ticks, including cases that
bypass transaction helper tasks. Cropping reconstructs every signal's value at
the start and preserves subsequent changes and absolute timestamps. The 1ps VCD
timescale is an abstract testbench tick; it is not a physical UCIe timing result.
The generator rejects changed source hashes and missing/inconsistent boundaries.
No original traces or historical evidence files are overwritten.

Yosys reads the actual mapper source. `SYNTHESIS` excludes only simulation SVA;
Verilator runs retain those assertions. `check -assert` checks the generated
netlist structure, not the temporal properties. Schematics contain generic RTL
cells, not a technology-mapped implementation or a timing/area qualification.

Everything stays local. No waveform upload or web server is used. Native Surfer
window automation was not verified; the generated CLI launchers are the intended
entry point. The browser-hosted public Surfer example is not a project result.

This visualization coverage is specifically the isolated exclusive-ID RTL
campaign. No saved VCD/FST files were found under `simulation/results`,
`timed_results`, or `build/results` during this integration. Older SystemC,
Python and OCA campaigns need their own trace-generation and signal-selection
integration; they are not represented by these 48 views.
