# Implementation report: COSIDE integration of NUVUS AXI-over-UCIe

Date: 2026-11-29. Baseline: commit `ded49eb`.

**Verified** = built and tested in this repository (environment in
verification.md). **Unverified** = assumption, not tested.

## 1. Analysis of the existing implementation

* Build: one CMake project; `ucie_core` (protocol codecs), `ucie_system`
  (SystemC model), `ucie_experiments` (scenario definitions and verdicts),
  executables `ucie_sim` (own `sc_main`), five discrete studies,
  `oca_profile_sim`, 82 CTest tests. SystemC via pkg-config only.
* Model: `ucie::World` is the per-run state (transactions, queues, link
  control, retry buffers, credits, AoU 0.8 runtime, trace). It was already a
  member of `ChipletSystem`, not global; no mutable globals exist in the
  simulator layer (checked). 13 SystemC modules (`Hypervisor`,
  `AxiInterconnect`, `AxiMaster`, `AouEndpoint`, two `UcieAdapter`, `UcieLink`,
  `AxiTarget`, `LinkStateMachine`, `Sideband`, `SafetyManager`,
  `FaultInjector`, `TxnWatchdog`) operate on it.
* Lifecycle: `Hypervisor` allocates transactions from a fixed `RunSpec::issues`
  list; AXI accept -> AoU encode -> Format 6 flits -> CRC/ACK/NAK/replay ->
  far-side AoU decode -> `AxiTarget` architectural commit (built-in
  `TargetModel`/`AouRuntime` memory) -> response -> `World::complete*` or
  `abandon` -> `classify_now` (observers A..D).
* Simulation control: `sc_start()` in `src/main.cpp`, `src/oca/main.cpp`,
  `tests/test_aou08_binding_api.cpp`; **`sc_stop()` in
  `ChipletSystem::campaign()` (library code)** and in the separate
  `oca::ReferenceProfile`; `sc_set_time_resolution` in `main.cpp`; `exit` only
  in `main.cpp` argument parsing. The fixed workload ends by a quiescence
  event; a global sim-timeout watchdog marks deadlock.
* The AoU 0.8 Basic Profile path is the only one that carries real AXI bytes,
  strobes, burst geometry and IDs over the wire, so it is the bridge's data path.

## 2. Changes to existing code (minimal, behaviour-preserving)

| File | Change |
|---|---|
| `src/sim/system.cpp`, `src/sim/modules.hpp` | `ChipletSystem` no longer calls `sc_stop()`; it notifies `finished_event()`. The 13-module set is factored into `ModelComponents` (same hierarchy names). Result collection factored into `collect_run_result()`; `write_outputs` exposed as `write_run_outputs()`. |
| `src/main.cpp` | `StopWhenFinished` module calls `sc_stop()` on `finished_event()` (keeps the standalone workflow; SYSTEMC_SIM_002 trace tag moved here). |
| `src/sim/world.hpp/.cpp` | Optional hooks, empty in standalone runs: `ExternalTarget* external_target`, `on_classified`, `on_event`; `apply_timed_fault()` factored out of `FaultInjector`; pool reserve honours `RunSpec::transaction_capacity`. |
| `src/sim/run_spec.hpp` | `open_workload`, `transaction_capacity` (defaults keep old behaviour). |
| `src/virtualization/hypervisor.cpp` | Open workload: never declares quiescence, and does not create new transactions while a destructive recovery is in progress (see 4.3). |
| `src/sim/aou_runtime.hpp/.cpp` | Per-issue validation factored into `aou08_issue_error()` (reused for runtime admission); `commit_external()` executes the decoded request through `ExternalTarget` with the same response construction. |
| `src/ucie/sideband.cpp` | `FaultInjector` keeps indices instead of pointers into `run.faults` (safe against runtime appends). |
| `src/common/config.cpp`, new `src/common/yaml_subset.hpp` | YAML-subset parser moved to a header, reused by the fault-scenario loader. |
| `CMakeLists.txt` | sections, options, `nuvus_aou_systemc` interface target, bridge library, install/export/package config; all existing targets and tests unchanged. |

Proof of preservation: all 82 existing tests pass and all 69 experiment output
directories are byte-identical to the baseline.

## 3. Added files

* Public API: `include/nuvus/aou/{axi_over_ucie_bridge,axi_extension,bridge_config,diagnostics,types}.hpp`
* Implementation: `src/bridge/{bridge.cpp, axi_mapping.hpp/.cpp, config.cpp, model_config.hpp, types.cpp, bridge_internal.hpp}`
* Build: `cmake/NuvusSystemC.cmake`, `cmake/nuvus_aouConfig.cmake.in`
* Tests: `tests/bridge/{tests.cmake, test_axi_mapping.cpp, test_bridge.cpp, test_equivalence.cpp}`
* COSIDE package: `integrations/coside/{README.md, examples/, configuration/, import/, testbench/}`
* Documentation: `docs/integration/*.md`

## 4. Architectural decisions

1. **Reuse, not rewrite.** The bridge owns one `World` + `ModelComponents`;
   AXI/AoU/UCIe behaviour, timing, recovery, watchdog and classification are the
   model's code paths. The only new protocol-adjacent code is the TLM <-> AXI
   beat mapping.
2. **Far-side execution at the architectural commit point**, from the request
   decoded off the wire. This keeps the model's commit semantics (a later link
   fault cannot undo it) and makes the external target the ground truth.
3. **Admission gate during destructive recovery.** An embedded initiator can
   send while a LinkError is in progress; the existing model would accept such
   a transaction and drop it without classification (fixed workloads never hit
   this because they serialize on `!link.busy`). The open-workload hypervisor
   holds new transactions until recovery ends (request-channel backpressure).
   This is a bridge policy, documented as such.
4. **Finality one delta after classification**, so manager retry policies
   (ERR-07) that re-arm a transaction right after its classification are seen.
5. **No unintended retries or duplicate writes.** `AutoRetry`/`BlindRetry`
   require `permit_unsafe_reissue`; a second delivery to the target is
   suppressed by default (`DuplicateCommitPolicy::Suppress`), forwarding is
   opt-in for hazard studies. No-response outcomes are TLM errors, never OKAY.
6. **pimpl + mirrored public enums.** Only `include/nuvus/aou` is installed;
   model headers stay private, so the model can evolve without breaking hosts.
7. **Own `tlm_target_socket`/`tlm_initiator_socket`** bound to the bridge's
   `tlm_fw/bw_transport_if` implementation: no `tlm_utils` dependency in the
   public header.
8. **No CCI dependency** (see configuration.md).
9. **Bounded transaction history.** The model keeps every transaction for fate
   analysis and holds references into a reserved pool; the capacity is a
   configuration value and overflow is a visible rejection.

## 5. Build and test results

See [verification.md](verification.md): 102/102 in-tree tests pass, outputs of
existing experiments byte-identical, shared variant 19/19, installed-package
consumer 2/2, standalone/embedded equivalence 6 experiments x 16 transactions
with 0 mismatches (including exact completion times).

## 6. Remaining limitations

* COSIDE: unverified (no installation or documentation available).
* AXI subset: INCR only (WRAP rejected, FIXED single beat), no 4 KiB splitting,
  no xUSER on data/response channels, AxID 10 bits, data width 256/512/1024 bit.
* The far side is served in order by one model process, as in the standalone
  model; far-side transport is blocking only.
* Transaction history is bounded (`transaction_capacity`, default 4096) and
  several model loops are O(number of transactions), so the model suits fault
  and fate analysis scenarios (thousands of transactions), not long throughput
  runs. Each record is a few KiB.
* Timing is the model's study timing (cycle-quantized abstractions), not a
  cycle-accurate UCIe PHY. LinkError residency of 16 ms means long simulated
  times after a LinkError.
* Not loosely timed: annotated delays are synchronised (`wait`) at the bridge;
  temporal decoupling of the initiator is honoured only up to that point.
* Pre-existing model counter quirks preserved (see fault_injection_and_diagnostics.md).
* A model invariant violation that the model throws for propagates out of
  `sc_start()` (standard SystemC behaviour); configured faults never do.
* SystemC 2.3.x is not expected to compile the existing model (code reading, not tested) (`SC_THREAD` without
  `SC_HAS_PROCESS`); README previously suggested otherwise and is corrected.
* `oca_profile_sim` (separate OCA executable) still calls `sc_stop()` itself;
  it is not part of the reusable library.

## 7. Open questions

For Hyperstone:
1. AXI data width, ID width and ID usage of the chiplet interface; need for
   WRAP/FIXED bursts, xUSER signals, AXI5 features, or 4 KiB splitting in the bridge.
2. Initiator style: LT with temporal decoupling, or AT? Expected throughput /
   transaction counts per run (history capacity)?
3. Required recovery behaviour of the real bridge (Discard vs. LocalSlverr,
   watchdog value, retry policy) and whether the target side has duplicate
   suppression.
4. Should the far side be pipelined (several outstanding far-side transactions)?
5. Which UCIe/AoU timing parameters correspond to the real link (clock,
   serialization, FDI width, buffer sizes)?

For COSEDA:
1. Officially supported SystemC kernel(s), compiler and C++ standard in the
   COSIDE version Hyperstone uses; is a vendor SystemC used?
2. Documented workflow to import an external compiled SystemC/TLM module
   (header parsing, library registration) and to create its symbol.
3. How symbol parameters are passed to C++ constructors (scalars only? structs?
   CCI?), and whether CCI parameters are consumed.
4. Support for TLM-2.0 sockets with non-default `BUSWIDTH` and for custom TLM
   extensions on schematic connections.
5. Does COSIDE require any particular module base class, registration macro
   or naming, and how does it control `sc_start`/pause/stop?

## 8. Exact build and integration instructions

```bash
# 1. Build and test (choose the SystemC COSIDE uses)
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DNUVUS_AOU_SYSTEMC_ROOT=<systemc prefix>
cmake --build build -j
ctest --test-dir build --output-on-failure
# 2. Install
cmake --install build --prefix <prefix>
# 3. Consume (CMake)
#    find_package(nuvus_aou REQUIRED)  ->  target_link_libraries(vp PRIVATE nuvus_aou::bridge)
# 4. Instantiate in the host (see docs/integration/README.md):
#    nuvus::aou::AxiOverUcieBridge bridge("aou_bridge", cfg);
#    initiator.socket.bind(bridge.target_socket); bridge.initiator_socket.bind(target.socket);
# 5. COSIDE: follow integrations/coside/README.md (manual, unverified steps).
```

## Sources consulted for the COSIDE workflow

No official COSIDE import documentation is publicly available. Public COSEDA
material only mentions symbols for SystemC models, graphical assembly with
generated netlists and header-based schematic integration:
[QEMU integration in COSIDE (COSEDA/GreenSocs)](https://www.coseda-tech.com/files/Files/Dokumente/QEMO_Integration_in_COSIDE_and_SystemC.pdf),
[COSIDE multi-simulator SystemC usage (Infineon, UGM 2019)](https://coseda-tech.com/files/Files/Dokumente/COSEDA_UGM_2019_Infineon.pdf).
