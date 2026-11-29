# Verification

Environment of all results below: macOS 26.6 (arm64), Apple clang 17.0.0,
CMake 4.4, Accellera SystemC 3.0.2 (Homebrew), Release build.

## Results

| Suite | Result |
|---|---|
| Existing regression tests (82: protocol, binding, layering, studies, all `ucie_sim` experiments, Python guards) | 82/82 pass, before and after the change |
| Existing experiment outputs | all 69 output directories written by the CTest experiment runs (`trace.csv`, `trace.txt`, `occupancy.csv`, `link_state.csv`, `aou08_wire.csv`, `result.json`) **byte-identical** to the pre-change baseline (`diff -r`) |
| New bridge tests (`bridge_*`, `coside_example_*`) | 20/20 pass |
| Total in-tree | 102/102 pass |
| Shared-library build (`NUVUS_AOU_SHARED=ON`, standalone off) | 19/19 pass; test binaries link one `libsystemc` and `libnuvus_aou_bridge.dylib` |
| Installed package consumed by a separate CMake project (`find_package(nuvus_aou)`) | examples build and pass (2/2) |
| Library symbol check (`nm -u` on `libnuvus_aou_bridge.a`, `libucie_system.a`, `libucie_core.a`) | no reference to `sc_start`, `sc_stop`, `sc_pause`, `sc_set_time_resolution`, `exit`; no `sc_main` |
| New code with `-Wall -Wextra -Wshadow` | no warnings (remaining warnings are inside SystemC headers) |

Reproduce:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j
ctest --test-dir build --output-on-failure
```

## New tests

| Test | Covers |
|---|---|
| `bridge_axi_mapping` | exact INCR derivation, unaligned/narrow beats, 4 KiB rule, WRAP/FIXED, size/ID/RP limits, byte enables end to end, read byte enables |
| `bridge_read_write` | successful read and write, data, OKAY, fate COMPLETED, records, statistics, LinkUp |
| `bridge_burst_and_strobes` | 256-byte 8-beat burst, unaligned 16-byte beat, WSTRB pattern, explicit AxLEN/AxSIZE/AxID reach the target |
| `bridge_unsupported_attributes` | WRAP, 4 KiB crossing, streaming width, ID > 1023, IGNORE: correct TLM errors, reasons, no index consumed, target never called |
| `bridge_outstanding_and_ordering` | 8 concurrent initiator threads, >= 8 outstanding, same-ID admission order at the target, distinct IDs preserved |
| `bridge_nb_transport` | AT base protocol, several requests in flight, END_RESP handling, memory manager balanced |
| `bridge_exclusive_and_target_errors` | EXOKAY read/write, failed exclusive (no update, no commit), DECERR from target, transport_dbg, DMI refused |
| `bridge_replay` | CRC error -> link replay, data intact, write executed once |
| `bridge_link_error_discard` | LinkError at commit: NoResponse + fate UNKNOWN while ground truth shows the commit; recovery; later transactions succeed |
| `bridge_link_error_local_slverr` | ERR-05 local SLVERR from Bridge source; continuation |
| `bridge_transaction_timeout` | WDT-03 watchdog SLVERR, late target access, WDT-04 late discard, runtime timeout change |
| `bridge_duplicate_write_prevention` | AutoRetry after LinkError: `Suppress` -> target writes once; `Forward` -> twice (hazard reproduced) |
| `bridge_multiple_instances` | three bridges in one kernel; identical configs give identical results; a fault in one does not affect the others; hierarchy names |
| `bridge_external_kernel_control` | host runs `sc_start(15 us)`, kernel PAUSED (not stopped), fault scheduled while paused, `sc_start` again runs to exactly the requested time, host's own `sc_stop` |
| `bridge_fault_scenario_file` | YAML scenario files (phase and timed), invalid file refused |
| `bridge_seeded_random_faults` | same seed -> identical faults and completion times; other seed -> different pattern |
| `bridge_config_validation` | invalid values, unsafe reissue refused, YAML structural override reported, runtime-control misuse |
| `bridge_standalone_equivalence` | see below |
| `coside_example_minimal`, `coside_example_fault_injection` | the shipped examples run and pass |

## Standalone vs. embedded equivalence

`tests/bridge/test_equivalence.cpp` runs, **in one simulation**, six AoU 0.8
experiments twice each: through `ucie::ChipletSystem` exactly as `ucie_sim`
does (built-in target memory), and through an `AxiOverUcieBridge` driven by a
TLM initiator with an external TLM memory target and the same faults. Compared
per transaction: fate A, B, C, D, AXI response, response source, ground-truth
commit count, creation time, completion time, final phase, retries; per run:
CRC failures, transparent retries, retrain and LinkError events, internal
errors; read data against the standalone read value. The standalone
experiments' own verdicts must still pass.

| Experiment | Transactions | Mismatches | CRC | Retries | LinkErrors |
|---|---|---|---|---|---|
| aou08_clean | 16 | 0 | 0 | 0 | 0 |
| aou08_replay | 16 | 0 | 1 | 0 | 0 |
| aou08_duplicate | 16 | 0 | 0 | 1 | 0 |
| aou08_ack_loss | 16 | 0 | 0 | 1 | 0 |
| aou08_retrain | 16 | 0 | 0 | 1 | 0 |
| aou08_recovery | 16 | 0 | 0 | 0 | 1 |

Completion times are equal to the picosecond, so the external TLM target path
(with zero target delay) adds no timing compared with the built-in memory, and
the fate semantics are unchanged.

## Not verified

* **COSIDE**: no import, compilation or simulation in COSIDE has been done.
* Other SystemC kernels than Accellera 3.0.2; SystemC 2.3.x (not expected to compile
  the existing model code, see build_and_compatibility.md).
* Linux/GCC and Windows/MSVC builds.
* Real Hyperstone initiator/target models, their bus width, ID usage and
  timing; interaction with LT/temporal-decoupling initiators (quantum keepers).
* Long-running throughput workloads (see limitations in implementation_report.md).
