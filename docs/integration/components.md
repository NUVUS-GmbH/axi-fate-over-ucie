# Using individual SystemC modules

The installed target `nuvus_aou::components` exposes the twelve module types
in namespace `ucie`. The two adapters in the default system are instances of
the same type. The target links the C++ protocol core and SystemC. A host
provides `sc_main`, owns simulation time and chooses which modules to bind.

For the complete AoU 0.8 simulation with its existing policies, use
[`nuvus_aou::bridge`](tlm_interface.md). Its public TLM sockets are unchanged.
The individual components use project-specific SystemC interfaces. They
exchange transaction slots, flits and sideband records, with no AXI pin bus.

## Build a host

After [installing the package](build_and_compatibility.md), copy
[the tested host](../../tests/test_components.cpp) to `main.cpp` beside this
`CMakeLists.txt` and set `CMAKE_PREFIX_PATH` to the installation prefix.

```cmake
cmake_minimum_required(VERSION 3.16)
project(Host LANGUAGES CXX)
find_package(nuvus_aou CONFIG REQUIRED)
set(CMAKE_CXX_STANDARD "${nuvus_aou_CXX_STANDARD}")
add_executable(host main.cpp)
target_link_libraries(host PRIVATE nuvus_aou::components)
```

A minimal link needs two input channels, two output channels, a status
provider and a delay function. This complete `main.cpp` sends one flit.

```cpp
#include "sim/components.hpp"

int sc_main(int, char**) {
  ucie::LinkCtrl control;
  ucie::TimedQueue<ucie::Flit> wire[2], arrive[2];
  ucie::UcieLink link("link", {[] { return sc_core::sc_time(3, sc_core::SC_NS); }});
  link.link_control.bind(control);
  for (int i = 0; i < 2; ++i) {
    link.wire[i].bind(wire[i]);
    link.arrive[i].bind(arrive[i]);
  }
  ucie::Flit flit;
  flit.link_epoch = control.wire_gen;
  flit.logical_id = 42;
  if (!wire[0].push(flit)) return 1;
  sc_core::sc_start(4, sc_core::SC_NS);
  ucie::Flit received;
  return arrive[1].try_pop(received) && received.logical_id == 42 ? 0 : 1;
}
```

Input `wire[i]` routes to `arrive[1-i]`. A change to `wire_gen` invalidates
flits in flight. The link calls the delay function once per transfer. An
optional second callback receives the logical ID of a dropped flit.

## Binding contracts

The [module declarations](../../src/sim/components.hpp) list the exact ports
and constructor arguments. The [interfaces](../../src/sim/interfaces.hpp)
define the operations. In the default host,
[`ModelComponents`](../../src/sim/system.cpp) constructs and binds the
modules for both the simulator and the TLM bridge.

| Module | Data path and host responsibilities |
|---|---|
| `Hypervisor` | Reads the workload and reissue channel, allocates slots via admission and pushes to three guest queues. |
| `AxiInterconnect` | Arbitrates between guest queues and writes the selected slot to `axi_q`. Each instance owns its arbiter. |
| `AxiMaster` | Consumes `axi_q` and `completion_q`, emits `aou_q` and uses completion and observation services. |
| `AouEndpoint` | Consumes `aou_q`. Emits abstract flits on `send_q` or calls the Basic Profile request service. |
| `UcieAdapter` | Binds one side (0 or 1) to send, control, replay, wire and arrival channels. Supply credit, retry, scheduling, reassembly, delivery, fault and observation services for that side. |
| `UcieLink` | Propagates flits in both directions as shown above. |
| `AxiTarget` | Consumes `target_q`. Calls a host `DeviceIf` for abstract transactions or the Basic Profile service for decoded requests. |
| `LinkStateMachine` | Controls link transitions and reactivation, resets queues, emits sideband notifications and schedules reissues. |
| `Sideband` | Transfers `sb_out` to `sb_in` with priority-dependent latency. Observes mainband occupancy for saturation studies. |
| `SafetyManager` | Consumes `sb_in` and reports safe-state entry or calls the throttle service. |
| `FaultInjector` | Applies scheduled faults through `FaultScheduleIf` after the link-up event. |
| `TxnWatchdog` | Checks transaction deadlines and requests local errors or recovery through the bound services. |

* Create the referenced configuration, protocol state, channels and services
  before the modules. Keep them alive until the modules are destroyed.
  Each module copies its `State` aggregate. Reference fields stay borrowed.
* Bind each ordinary port once before starting the kernel. A `ProfilePort`
  may be unbound when its profile is disabled. Missing required profile
  bindings cause an elaboration error. Keep profile selections fixed.
* The [queue interfaces](../../src/common/queue.hpp) separate read, write,
  occupancy and flush access. Blocking calls can suspend an `SC_THREAD`.
  A destructive flush cancels blocked transfers and returns false. Use
  nonblocking operations in contexts where waiting is illegal.
* Give communicating modules a consistent transaction table. Slot indices
  and references must remain valid across waits. With `TransactionTable`,
  reserve enough vector capacity before the run and never erase live slots.
  Supply matching reassembly storage to the adapters and recovery logic.
* Use one link status source per link. The state machine controls `LinkCtrl`.
  Consumers observe status and events through `LinkStatusIf`. Adapters
  additionally maintain sequence state. The safety manager uses `ThrottleIf`.
* Services execute synchronously in the calling process. Keep timing queries
  and diagnostic callbacks free of waits. The default AoU dispatch service
  runs in the endpoint receive threads and may wait for wire traffic.

## Scope of reuse

The default simulation supplies several interfaces with one per-instance
`World`. Its AoU runtime and AXI bridge policy still use that host internally.
An independent host provides implementations of the ports used by its
selected modules, including the AoU services if it enables the Basic Profile.
The component archive excludes these simulator-specific implementations.

The `independent_components` test uses abstract flits. It checks arbitration
and handshake timing, queue backpressure, bidirectional propagation,
in-flight invalidation and a custom device commit. It drives the link and
target explicitly. The existing bridge and standalone regression tests cover
the assembled system, including the AoU 0.8 path.
