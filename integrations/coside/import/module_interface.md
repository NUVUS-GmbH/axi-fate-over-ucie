# COSIDE symbol interface

Import the installed header `nuvus/aou/coside_adapter.hpp` and select
`nuvus::aou::CosideAdapter`. Link `nuvus_aou::bridge` or use the manual
[link settings](../README.md). This document describes the C++ interface.
Native COSIDE symbol generation still requires verification in COSIDE.

| Public socket | Type | External connection |
|---|---|---|
| `target_socket` | `tlm::tlm_target_socket<NUVUS_AOU_TLM_BUSWIDTH>` | initiator on chiplet A |
| `initiator_socket` | `tlm::tlm_initiator_socket<NUVUS_AOU_TLM_BUSWIDTH>` | target on chiplet B |

Bind both sockets once. The adapter binds its target socket to the child
target and the child's initiator to its outer initiator. TLM handles the
backward path. Binding child sockets again would bypass this hierarchy.
The default socket width is 32 bits and must match the compiled library.
The model is internally timed and has no clock or reset pins.

## Constructor parameters in order

The first argument is `sc_core::sc_module_name name`. The remaining arguments
are elaboration parameters. Trailing arguments may be omitted.

| Parameter | C++ type | Default | Meaning |
|---|---|---|---|
| `data_bytes` | `unsigned` | 32 | AXI data width in bytes, 32, 64 or 128, independent of socket width |
| `local_slverr` | `bool` | true | Local SLVERR on destructive link failure. False selects Discard. |
| `timeout_ns` | `double` | 0 | Finite nonnegative watchdog interval. Zero disables it. |
| `seed` | `unsigned long long` | 1 | Fault generator seed |
| `model_yaml` | `std::string` | empty | Optional model overlay path |
| `fault_scenario` | `std::string` | empty | Optional fault scenario path |
| `trace_level` | `unsigned` | 2 | 0 None, 1 Errors, 2 Summary, 3 Transactions, 4 Full |
| `clock_period_ns` | `double` | 1 | Positive finite model clock period in ns |
| `max_outstanding` | `unsigned` | 8 | Admission limit, 1 to 1024 |
| `serialized` | `bool` | false | True waits for classification and link idle between issues |

The adapter defaults to LocalSlverr as in the original symbol proposal.
The direct `AxiOverUcieBridge` constructor still defaults to Discard.
The model YAML overlay takes precedence over corresponding model settings,
subject to the bridge's structural requirements. Use absolute paths if the
simulator changes working directory. The fault file is loaded once during
construction. The adapter never enables unsafe reissue.

```cpp
#include "nuvus/aou/coside_adapter.hpp"

// In the host's elaboration code
nuvus::aou::CosideAdapter dut("dut", 32, true, 50000.0, 7);
cpu.socket.bind(dut.target_socket);
dut.initiator_socket.bind(memory.socket);
```

The host controls simulation time. Access diagnostics and runtime controls
through `dut.bridge`, for example `dut.bridge.statistics()` and
`dut.bridge.on_transaction_complete(...)`. For the complete typed
configuration API, instantiate `AxiOverUcieBridge` directly.
