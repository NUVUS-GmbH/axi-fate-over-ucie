# Testbench

The integration testbench is the repository's own test suite, which uses only
the public API plus the example components in `../examples/`:

* `tests/bridge/test_bridge.cpp`: one case per process (`nuvus_aou_bridge_tests <case>`),
  covering reads, writes, bursts, strobes, outstanding/ordering, AT transport,
  exclusives, target errors, replay, LinkError recovery, timeouts, duplicate-write
  prevention, multiple instances, external kernel control, fault files, seeded random faults.
* `tests/bridge/test_equivalence.cpp`: standalone vs. embedded comparison.
* `tests/bridge/test_axi_mapping.cpp`: TLM <-> AXI mapping unit test.

Run: `ctest --test-dir <build> -R "bridge_|coside" --output-on-failure`.
A COSIDE testbench can reuse `ExampleInitiator` / `ExampleNbInitiator` /
`ExampleMemory` from `../examples/nuvus_example_components.hpp` as stand-ins
for Hyperstone's models.
