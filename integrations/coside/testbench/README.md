# Standalone adapter testbench

This SystemC host supplies its own `sc_main` and uses the installed public
library and the example initiators and memory in `../examples`. It runs
without the standalone simulator, Python or a COSIDE installation.

After installing the model, build this directory as a separate CMake project.
Set `prefix` to the installation directory. Keep the adjacent `examples` and
`configuration` directories in place.

```sh
prefix=/absolute/path/to/installation
cmake -S "$prefix/share/nuvus_aou/coside/testbench" -B build-adapter-test \
  -DCMAKE_PREFIX_PATH="$prefix"
cmake --build build-adapter-test
ctest --test-dir build-adapter-test --output-on-failure
```

The repository build also registers these cases when `NUVUS_AOU_BUILD_TESTS=ON`.
Run `ctest --test-dir build -R coside_adapter --output-on-failure`.
Each case runs with its own SystemC kernel and returns nonzero on failure.

| Executable arguments | Checks |
|---|---|
| `transport` (default) | Two independent instances, blocking readback, concurrent nonblocking writes, backward responses, payload release, debug access and DMI denial |
| `watchdog` | A slow memory triggers a local watchdog SLVERR before the target finishes |
| `faults <overlay> <scenario>` | The supplied bridge overlay and LinkError scenario exercise CRC replay, a committed write with unknown initiator fate, and recovery. CTest passes both paths. |
| `invalid` | A negative watchdog interval is rejected at construction |

For a schematic, use the same outer socket bindings as `connect()` in
[adapter_testbench.cpp](adapter_testbench.cpp). Let the COSIDE host own the
kernel. Exclude the standalone testbench translation unit if the host supplies
`sc_main`. The [symbol interface](../import/module_interface.md) lists the
parameters and socket types. Successful CTest runs demonstrate SystemC/TLM
behavior outside COSIDE. Native import and GUI operation remain unverified.
