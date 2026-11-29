# NUVUS AXI-over-UCIe bridge: COSIDE integration package

Target: COSEDA COSIDE, for Hyperstone's chiplet-based system.

> **COSIDE compatibility is UNVERIFIED.** Everything in this package is
> standard SystemC/TLM-2.0 and was built and tested with Accellera SystemC
> 3.0.2 outside COSIDE. No COSIDE installation, COSIDE documentation of its
> module import workflow, or COSIDE file formats were available while this
> package was written. COSIDE-specific steps below are therefore described as
> manual steps; **no COSIDE project, symbol or library files are invented here**.

## Contents

| Path | |
|---|---|
| `../../include/nuvus/aou/` | public headers (installed to `<prefix>/include/nuvus/aou`) |
| `examples/minimal_bridge.cpp` | minimal host: initiator -> bridge -> memory |
| `examples/fault_injection.cpp` | fault scenario, event and fate monitoring, report files |
| `examples/nuvus_example_components.hpp` | example TLM initiators (blocking and AT) and memory target |
| `examples/CMakeLists.txt` | builds the examples in-tree or against an installed package |
| `testbench/` | how the repository's integration tests serve as testbench |
| `configuration/*.yaml` | model overlay and fault scenario examples |
| `import/` | module interface description for creating the COSIDE symbol |

Reference documentation: [docs/integration/](../../docs/integration/README.md).

## 1. Build the library against COSIDE's SystemC

COSIDE ships or references a SystemC installation and a compiler. The bridge
must be built with **that** SystemC and the same compiler and C++ standard
(otherwise two SystemC runtimes or an ABI mismatch result):

```bash
cmake -S <repo> -B build-coside -DCMAKE_BUILD_TYPE=Release \
      -DNUVUS_AOU_SYSTEMC_ROOT=<SystemC prefix used by COSIDE> \
      -DCMAKE_CXX_COMPILER=<compiler used by COSIDE> \
      -DNUVUS_AOU_CXX_STANDARD=<standard of that SystemC build, >= 17> \
      -DNUVUS_AOU_BUILD_STANDALONE=OFF
cmake --build build-coside -j
ctest --test-dir build-coside --output-on-failure     # bridge tests and examples
cmake --install build-coside --prefix <install prefix>
```

Choose `-DNUVUS_AOU_SHARED=ON` if COSIDE loads models from shared libraries,
and `-DNUVUS_AOU_TLM_BUSWIDTH=<n>` if the Hyperstone TLM sockets use a
non-default `BUSWIDTH`.

Result: `<prefix>/include/nuvus/aou/*.hpp`, `<prefix>/lib/libnuvus_aou_bridge.*`
(+ `libucie_system.a`, `libucie_core.a` for the static variant) and a CMake
package in `<prefix>/lib/cmake/nuvus_aou`.

## 2. Import the module into COSIDE (manual, unverified)

Public COSEDA material (user-group presentations) describes symbols for SystemC
models, graphical system assembly with automatic netlist generation, and
schematic integration of a module from its header. The detailed procedure is
in the COSIDE product documentation, which was not available. Expected steps,
to be confirmed in COSIDE:

1. Add `<prefix>/include` to the project's include paths and
   `NUVUS_AOU_TLM_BUSWIDTH=<n>` to its preprocessor definitions.
2. Add the library (`nuvus_aou_bridge`, and for the static variant
   `ucie_system` and `ucie_core`, in this order) and the **same** `systemc`
   library to the link settings. With CMake-based COSIDE projects:
   `find_package(nuvus_aou)` and `nuvus_aou::bridge`.
3. Import/declare the module from
   `nuvus/aou/axi_over_ucie_bridge.hpp`, class `nuvus::aou::AxiOverUcieBridge`.
   If COSIDE's import parses headers, the interface it must find is described
   in [`import/module_interface.md`](import/module_interface.md).
4. Create the symbol (step 3 below) and place instances in the schematic.
5. Make sure the generated top level does **not** call any bridge-internal
   API and that COSIDE (not the bridge) owns `sc_start()`.

## 3. Graphical symbol (manual)

Create one symbol per bridge with:

| Pin | Direction | Type | Bind to |
|---|---|---|---|
| `target_socket` | input (TLM target) | `tlm::tlm_target_socket<BUSWIDTH>` | AXI/TLM initiator of chiplet A |
| `initiator_socket` | output (TLM initiator) | `tlm::tlm_initiator_socket<BUSWIDTH>` | AXI/TLM target of chiplet B |

Constructor: `AxiOverUcieBridge(sc_module_name name, const BridgeConfig& config = {})`.
`BridgeConfig` is a C++ struct, not a set of constructor scalars. Options for
exposing parameters on the symbol (pick what COSIDE supports):

* a small generated wrapper module whose constructor takes the symbol's scalar
  parameters (data width, policy, timeout, seed, trace level, scenario file,
  YAML file ...) and builds the `BridgeConfig`; see
  [`import/module_interface.md`](import/module_interface.md) for a template;
* only `model_yaml` and `faults.scenario_file` paths as string parameters
  (everything else from the YAML files in `configuration/`).

## 4. Run inside COSIDE

* Keep the time resolution at 1 ps or finer.
* Both sockets must be bound.
* The link needs about 2 us of simulated time to come up (`reactivation_ns` +
  AoU activation); transactions issued earlier wait.
* With `RecoveryPolicy::Discard` (model default) a transaction interrupted by
  LinkError is answered `TLM_GENERIC_ERROR_RESPONSE` with
  `Completion::NoResponse`. Use `LocalSlverr` and `timeout.enabled` for an
  always-answering AXI bridge.
* For reports set `diagnostics.report_directory` or call `write_report()`.

## 5. Remaining COSIDE-specific validation

- [ ] Import the header/library in a real COSIDE installation; record the COSIDE and SystemC versions.
- [ ] Confirm COSIDE's SystemC kernel and compiler; rebuild accordingly.
- [ ] Generate the symbol; check socket kinds and BUSWIDTH are recognised.
- [ ] Decide how parameters are passed (wrapper module, YAML, or CCI).
- [ ] Run `examples/minimal_bridge.cpp` and `examples/fault_injection.cpp` logic as a COSIDE schematic.
- [ ] Connect Hyperstone's initiator/target models; check data width, IDs, LT vs. AT, temporal decoupling.
- [ ] Compare results with the standalone run (`bridge_standalone_equivalence` method).
- [ ] Check simulation control (pause/continue/stop) from the COSIDE GUI.

Until these are done, **treat COSIDE compatibility as unverified**.
