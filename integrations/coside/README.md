# NUVUS AXI-over-UCIe bridge: COSIDE integration package

Target: COSEDA COSIDE, for Hyperstone's chiplet-based system.

The compiled `nuvus::aou::CosideAdapter` exposes the bridge through two
hierarchical TLM sockets and scalar constructor parameters. The host can
also provide two optional YAML file paths.

> **COSIDE compatibility is unverified.** The adapter and its standalone
> testbench have been exercised with Accellera SystemC 3.0.1 outside COSIDE.
> This package includes C++ sources and import instructions. Creating and
> running a native graphical symbol requires a COSIDE installation.

## Contents

| Path | |
|---|---|
| `../../include/nuvus/aou/` | public headers (installed to `<prefix>/include/nuvus/aou`) |
| `examples/minimal_bridge.cpp` | minimal host: initiator -> bridge -> memory |
| `examples/fault_injection.cpp` | fault scenario, event and fate monitoring, report files |
| `examples/nuvus_example_components.hpp` | example TLM initiators (blocking and AT) and memory target |
| `examples/CMakeLists.txt` | builds the examples in-tree or against an installed package |
| `testbench/` | standalone adapter testbench with four CTest cases |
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
   `nuvus/aou/coside_adapter.hpp`, class `nuvus::aou::CosideAdapter`.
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

Use the [constructor parameter table](import/module_interface.md) for
symbol properties. Bind the outer sockets only. The child `bridge` exposes
monitoring, fault injection and report methods. Run the
[standalone adapter testbench](testbench/README.md) against the installed
package before importing the symbol.

## 4. Run inside COSIDE

* Keep the time resolution at 1 ps or finer.
* Both sockets must be bound.
* The link needs about 2 us of simulated time to come up (`reactivation_ns` +
  AoU activation); transactions issued earlier wait.
* With `local_slverr=false` (Discard) a transaction interrupted by
  LinkError is answered `TLM_GENERIC_ERROR_RESPONSE` with
  `Completion::NoResponse`. The adapter defaults to local SLVERR. Set a positive
  `timeout_ns` to enable the watchdog.
* For reports call `dut.bridge.write_report(directory)`.

## 5. Remaining COSIDE-specific validation

- [ ] Import the header/library in a real COSIDE installation; record the COSIDE and SystemC versions.
- [ ] Confirm COSIDE's SystemC kernel and compiler; rebuild accordingly.
- [ ] Generate the symbol; check socket kinds and BUSWIDTH are recognised.
- [ ] Confirm scalar and file path parameters in the generated constructor call.
- [ ] Run `examples/minimal_bridge.cpp` and `examples/fault_injection.cpp` logic as a COSIDE schematic.
- [ ] Connect Hyperstone's initiator/target models; check data width, IDs, LT vs. AT, temporal decoupling.
- [ ] Compare results with the standalone run (`bridge_standalone_equivalence` method).
- [ ] Check simulation control (pause/continue/stop) from the COSIDE GUI.

Until these are done, **treat COSIDE compatibility as unverified**.
