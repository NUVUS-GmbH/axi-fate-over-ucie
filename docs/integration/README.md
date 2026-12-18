# Embedding the NUVUS AXI-over-UCIe model (SystemC/TLM-2.0)

This folder documents `nuvus::aou::AxiOverUcieBridge`, the AXI-over-UCIe
transaction-fate model packaged as a reusable SystemC module with standard
TLM-2.0 sockets. COSEDA COSIDE is the first target environment
([integrations/coside/](../../integrations/coside/README.md)). The module uses
only IEEE 1666 SystemC and TLM-2.0, so other environments, Synopsys tools
included, should be able to host it the same way.

> **Status.** The bridge builds, runs and passes its tests with Accellera
> SystemC 3.0.2 and Apple clang 17 on macOS/arm64. **It has not been imported,
> compiled or run in a real COSIDE installation. COSIDE compatibility is
> unverified.** See [verification.md](verification.md).

| Document | Contents |
|---|---|
| [components.md](components.md) | Individual SystemC modules, port contracts, host services and a standalone example |
| [tlm_interface.md](tlm_interface.md) | Sockets, AXI mapping, `AxiExtension`, response mapping, supported AXI subset, limitations |
| [configuration.md](configuration.md) | `BridgeConfig` parameters, elaboration-time vs. runtime, YAML overlay, SystemC CCI evaluation |
| [fault_injection_and_diagnostics.md](fault_injection_and_diagnostics.md) | Fault API and scenario files, events, transaction records, statistics, fate monitoring |
| [build_and_compatibility.md](build_and_compatibility.md) | CMake options, SystemC discovery, install/package, compiler, SystemC version and ABI requirements |
| [verification.md](verification.md) | Test suite, standalone vs. embedded equivalence, what is verified and what is not |
| [implementation_report.md](implementation_report.md) | What changed, design decisions, limitations, open questions for Hyperstone and COSEDA |

## Architecture

```
 External AXI/TLM initiator
            |  b_transport / nb_transport_fw (+ optional AxiExtension)
   target_socket
 +----------------------------- AxiOverUcieBridge (sc_module) ------------------------------+
 |  TLM -> AXI mapping (src/bridge/axi_mapping.cpp): exact INCR burst, WSTRB, AxID/LOCK/... |
 |  admission -> ucie::Issue appended to World::run.issues (open workload)                  |
 |                                                                                          |
 |  SystemC components and default services (src/sim, src/axi, src/aou, src/ucie):          |
 |    Hypervisor -> AxiInterconnect -> AxiMaster (AXI handshakes, ERR-05/07, WDT-03/04)      |
 |    AouEndpoint / AouRuntime A (AoU 0.8 Basic Profile encode, granule credits)            |
 |    UcieAdapter A <-> UcieLink <-> UcieAdapter B (Format 6 flits, CRC, ACK/NAK, replay)   |
 |    LinkStateMachine (Retrain / LinkReset / LinkError / recovery), Sideband, Safety       |
 |    FaultInjector + World::on_phase (fault injection), TxnWatchdog                        |
 |    AouRuntime B decode -> AxiTarget: architectural commit point                          |
 |        -> ExternalTarget::execute (bridge) ------------------------------+               |
 |    response back over the link -> World::classify_now (fate A..D)       |               |
 |  finalize -> TLM response (status, read data, AxiExtension outcome)     |               |
 +-------------------------------------------------------------------------|---------------+
                                                                  initiator_socket
                                                                           |  b_transport (+ AxiExtension)
                                                            External AXI/TLM target
```

One `World` object per bridge instance holds the model state; it is a member
of the bridge, never global. The model's SystemC processes are children of the
bridge (`<bridge>.hypervisor`, `<bridge>.adapter_a`, ...). Several bridges in
one simulation are independent (tested).

Request data really crosses the modeled wire: the initiator's bytes and byte
enables become AoU 0.8 write-data messages, are encoded into Format 6 flits,
and the far side forwards the payload **as decoded from the wire**. Read data
returns the same way.

### Kernel ownership

The library contains no `sc_main`, and never calls `sc_start`, `sc_stop`,
`sc_pause`, `sc_set_time_resolution` or `exit` (checked with `nm`, see
verification.md). The standalone simulator `ucie_sim` keeps its behaviour: its
`sc_main` now owns the `sc_stop()` call (`StopWhenFinished` in `src/main.cpp`),
and `ChipletSystem` only signals `finished_event()`.

## Minimal example

```cpp
#include "nuvus/aou/axi_over_ucie_bridge.hpp"

int sc_main(int, char*[]) {
  sc_core::sc_set_time_resolution(1, sc_core::SC_PS);   // host decides

  nuvus::aou::BridgeConfig cfg;                          // model defaults
  cfg.axi.data_bytes = 32;                               // 256-bit AXI
  cfg.recovery.policy = nuvus::aou::RecoveryPolicy::LocalSlverr;  // always answer
  cfg.timeout.enabled = true;                            // WDT-03
  cfg.timeout.timeout_ns = 50000;

  MyCpu cpu("cpu");                                      // any TLM-2.0 initiator
  nuvus::aou::AxiOverUcieBridge bridge("aou_bridge", cfg);
  MyMemory mem("mem");                                   // any TLM-2.0 target
  cpu.socket.bind(bridge.target_socket);
  bridge.initiator_socket.bind(mem.socket);

  bridge.on_transaction_complete([](const nuvus::aou::TransactionRecord& r) {
    std::cout << "T" << r.index << " " << to_string(r.resp) << " fate(A)="
              << to_string(r.fate_for(nuvus::aou::Observer::A)) << "\n";
  });

  sc_core::sc_start(1, sc_core::SC_MS);                  // host decides
  return 0;
}
```

Complete, compiled and tested versions:
[minimal_bridge.cpp](../../integrations/coside/examples/minimal_bridge.cpp) and
[fault_injection.cpp](../../integrations/coside/examples/fault_injection.cpp).

## Build in one minute

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
cmake --install build --prefix /opt/nuvus_aou
```

In the consuming project:

```cmake
find_package(nuvus_aou REQUIRED)            # CMAKE_PREFIX_PATH=/opt/nuvus_aou
target_link_libraries(my_vp PRIVATE nuvus_aou::bridge)
```
