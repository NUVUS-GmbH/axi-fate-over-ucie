// Copyright (c) 2026 nuvus GmbH. Noncommercial Use - No Redistribution License; see LICENSE.
//
// Minimal external SystemC application that instantiates and connects the
// NUVUS AXI-over-UCIe bridge. The application, not the bridge, owns sc_main,
// the time resolution and sc_start()/sc_stop().
//
//   ExampleInitiator --TLM--> AxiOverUcieBridge --TLM--> ExampleMemory

#include "nuvus/aou/axi_over_ucie_bridge.hpp"
#include "nuvus_example_components.hpp"

#include <iostream>

using namespace nuvus::aou;

// @test-ids: TEST_COSIDE_EXAMPLE_MINIMAL
int sc_main(int, char*[]) {
  sc_core::sc_set_time_resolution(1, sc_core::SC_PS);  // host's decision

  BridgeConfig config;                // model defaults (see bridge_config.hpp)
  config.axi.data_bytes = 32;         // 256-bit AXI data bus
  config.timeout.enabled = true;      // per-transaction watchdog (WDT-03) ...
  config.timeout.timeout_ns = 50000;  // ... so no transaction can hang the initiator
  config.recovery.policy = RecoveryPolicy::LocalSlverr;  // ERR-05: always answer the initiator

  examples::ExampleInitiator cpu("cpu", {
      examples::write_op(0x1000, examples::bytes_le(0x1122334455667788ull, 8)),
      examples::read_op(0x1000, 8),
      examples::write_op(0x2000, std::vector<unsigned char>(64, 0xa5)),  // 2-beat burst
      examples::read_op(0x2000, 64),
  });
  AxiOverUcieBridge bridge("aou_bridge", config);
  examples::ExampleMemory memory("memory");

  cpu.socket.bind(bridge.target_socket);
  bridge.initiator_socket.bind(memory.socket);

  bridge.on_event([](const BridgeEvent& e) {
    if (e.kind == EventKind::LinkUp || e.kind == EventKind::TransactionCompleted)
      std::cout << e.time << "  " << to_string(e.kind) << "  " << e.message << "\n";
  });

  sc_core::sc_start(1, sc_core::SC_MS);  // the host decides how long to run

  int failures = 0;
  for (const auto& r : cpu.results()) {
    std::cout << (r.op.write ? "write" : "read ") << " 0x" << std::hex << r.op.address << std::dec << " -> "
              << r.status << " resp=" << to_string(r.outcome.resp)
              << " fate(A)=" << to_string(r.outcome.fate_for(Observer::A)) << "\n";
    if (r.status != tlm::TLM_OK_RESPONSE) ++failures;
  }
  if (cpu.results()[1].data != cpu.results()[0].op.data) ++failures;
  const BridgeStatistics s = bridge.statistics();
  std::cout << "admitted=" << s.admitted << " okay=" << s.completed_okay << " crc_failures=" << s.crc_failures
            << "\n";
  std::cout << (failures == 0 && cpu.done() ? "PASS" : "FAIL") << "\n";
  return failures == 0 && cpu.done() ? 0 : 1;
}
