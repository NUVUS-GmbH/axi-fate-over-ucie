# Build, installation and compatibility

## Targets

| Target | Kind | Contents |
|---|---|---|
| `ucie_core` | static, PIC | protocol codecs and pure models (no SystemC) |
| `ucie_components` / `nuvus_aou::components` | static, PIC | [Individual SystemC modules](components.md) and wait probe, linked with the core and SystemC |
| `ucie_system` | static, PIC | SystemC simulator modules (`World`, `ModelComponents`, `ChipletSystem`); no `sc_main` |
| `nuvus_aou_bridge` / `nuvus_aou::bridge` | static or shared | `AxiOverUcieBridge` and its public headers |
| `ucie_experiments`, `ucie_sim`, studies, `oca_profile_sim` | standalone | unchanged experiment infrastructure (own `sc_main`) |
| `nuvus_aou_minimal_bridge`, `nuvus_aou_fault_injection` | examples | COSIDE integration examples |

## CMake options

| Option | Default | |
|---|---|---|
| `NUVUS_AOU_CXX_STANDARD` | 17 | must equal the standard SystemC was built with |
| `NUVUS_AOU_BUILD_STANDALONE` | ON | standalone simulator, experiments, studies |
| `NUVUS_AOU_BUILD_TESTS` | ON | regression + integration tests |
| `NUVUS_AOU_BUILD_EXAMPLES` | ON | examples |
| `NUVUS_AOU_SHARED` | OFF | build `nuvus_aou_bridge` as shared library (internals linked in) |
| `NUVUS_AOU_TLM_BUSWIDTH` | 32 | TLM socket `BUSWIDTH` |
| `NUVUS_AOU_SYSTEMC_ROOT` | `$SYSTEMC_HOME` | SystemC install prefix |
| `NUVUS_AOU_SYSTEMC_TARGET` | "" | existing SystemC target of a parent project |

Compiler, flags and build type are standard CMake (`CMAKE_CXX_COMPILER`,
`CMAKE_BUILD_TYPE`, `CMAKE_CXX_FLAGS`, ...).

## SystemC discovery: exactly one runtime

`cmake/NuvusSystemC.cmake` resolves SystemC once, in this order:
`NUVUS_AOU_SYSTEMC_TARGET` -> `NUVUS_AOU_SYSTEMC_ROOT`/`SYSTEMC_HOME` (looks in
`lib`, `lib64`, `lib-linux64`, `lib-macosx64`, ...) -> Accellera
`find_package(SystemCLanguage)` -> pkg-config `systemc`. Every target links
SystemC only through the `nuvus_aou_systemc` interface target. The installed
package records the resolved include directory and library and binds
consumers to them, so a consumer cannot accidentally link a second SystemC.

For COSIDE, point the build at the SystemC that COSIDE itself uses:

```bash
cmake -S . -B build -DNUVUS_AOU_SYSTEMC_ROOT=<COSIDE SystemC prefix> \
      -DCMAKE_CXX_COMPILER=<compiler COSIDE uses> -DNUVUS_AOU_BUILD_STANDALONE=OFF
```

## Install and package

```bash
cmake --install build --prefix <prefix>
```

installs `include/nuvus/aou/*.hpp` (the only public headers; no model-internal
header is needed by consumers), the libraries, `lib/cmake/nuvus_aou/`
(`nuvus_aouConfig.cmake`, version file, exported targets), the license, these
documents and the COSIDE package under `share/nuvus_aou/coside`.

```cmake
find_package(nuvus_aou 0.1 REQUIRED)
target_link_libraries(vp PRIVATE nuvus_aou::bridge)
```

Variables set by the package: `nuvus_aou_CXX_STANDARD`, `nuvus_aou_TLM_BUSWIDTH`,
`nuvus_aou_SYSTEMC_INCLUDE_DIR`, `nuvus_aou_SYSTEMC_LIBRARY`.

Without CMake: compile with `-I<prefix>/include -DNUVUS_AOU_TLM_BUSWIDTH=32`
and the SystemC include path, link `libnuvus_aou_bridge`, `libucie_system`,
`libucie_core` (in that order, static case) and the same `libsystemc`.

## Compatibility requirements

* **C++:** C++17. SystemC 3.x requires C++17; the library, the host and
  SystemC must use the same `-std` (SystemC enforces this at link time through
  the `sc_api_version_<ver>_cxx<std>` symbol).
* **SystemC:** verified with Accellera SystemC 3.0.2 (includes TLM-2.0). The
  existing model uses `SC_THREAD` without `SC_HAS_PROCESS`, which needs
  SystemC 3.0 or later; **SystemC 2.3.x is therefore not expected to compile
  the existing code** (from reading the code; not tested), contrary to an older remark in README.md. Vendor SystemC
  kernels (COSIDE's, Synopsys') are unverified.
* **ABI:** use one compiler family/version and one C++ standard library for
  SystemC, the bridge and the host; build type mixing is fine for the static
  library but `_GLIBCXX_DEBUG`-style ABI-changing flags must match. With
  `NUVUS_AOU_SHARED=ON` the shared library exports all symbols (default
  visibility) and depends on the shared `libsystemc`.
* **Time resolution:** the host should keep 1 ps (SystemC default) or finer;
  a coarser one triggers a warning because model cycle times would round.
* **Dynamic processes:** the bridge uses `sc_spawn` during elaboration;
  `bridge.cpp` defines `SC_INCLUDE_DYNAMIC_PROCESSES` itself.
* **Platforms:** verified on macOS 26 / arm64 / Apple clang 17. Linux with GCC
  is expected to work (standard C++17, no platform code) but is unverified;
  Windows/MSVC is unverified.
