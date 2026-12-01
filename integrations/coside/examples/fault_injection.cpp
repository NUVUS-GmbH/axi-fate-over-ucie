// Copyright (c) 2026 nuvus GmbH. Noncommercial Use - No Redistribution License; see LICENSE.
//
// Fault injection and transaction-fate monitoring from a host application.
//
// usage: nuvus_aou_fault_injection [scenario.yaml]
//   Without an argument a built-in scenario is used: a CRC error on the first
//   write (link-level replay, transparent to AXI) and a forced LinkError at the
//   architectural commit of the third transaction (the classic UNKNOWN case:
//   the target executed the write, the initiator cannot know).
//
// The host observes every failure through callbacks and records; the bridge
// never stops the simulation.

#include "nuvus/aou/axi_over_ucie_bridge.hpp"
#include "nuvus_example_components.hpp"

#include <iostream>

using namespace nuvus::aou;

// @test-ids: TEST_COSIDE_EXAMPLE_FAULT_INJECTION
int sc_main(int argc, char* argv[]) {
  sc_core::sc_set_time_resolution(1, sc_core::SC_PS);

  BridgeConfig config;
  config.recovery.policy = RecoveryPolicy::LocalSlverr;
  config.axi.issue_mode = IssueMode::Serialized;
  config.faults.seed = 7;

  std::vector<examples::Operation> ops;
  for (int i = 0; i < 6; ++i) ops.push_back(examples::write_op(0x3000 + 0x40 * i, examples::bytes_le(i + 1, 4)));
  examples::ExampleInitiator cpu("cpu", ops);
  AxiOverUcieBridge bridge("aou_bridge", config);
  examples::ExampleMemory memory("memory");
  cpu.socket.bind(bridge.target_socket);
  bridge.initiator_socket.bind(memory.socket);

  if (argc > 1) {
    std::cout << "loaded " << bridge.load_fault_scenario(argv[1]) << " faults from " << argv[1] << "\n";
  } else {
    FaultRequest crc;
    crc.kind = FaultKind::SingleBitError;
    crc.transaction_index = 0;
    crc.phase = TransactionPhase::Transmitting;
    crc.role = FlitRole::Request;
    bridge.schedule_fault(crc);
    FaultRequest link_error;
    link_error.kind = FaultKind::ForcedLinkError;
    link_error.transaction_index = 2;
    link_error.phase = TransactionPhase::ArchitecturalCommit;
    bridge.schedule_fault(link_error);
  }

  bridge.on_event([](const BridgeEvent& e) {
    switch (e.kind) {
      case EventKind::FaultInjected:
      case EventKind::LinkStateChanged:
      case EventKind::LocalErrorResponse:
      case EventKind::RecoveryCompleted:
        std::cout << e.time << "  " << to_string(e.kind) << "  " << e.message << "\n";
        break;
      default:
        break;
    }
  });
  bridge.on_transaction_complete([](const TransactionRecord& r) {
    std::cout << "T" << r.index << " " << to_string(r.completion) << " " << to_string(r.resp) << " fate A/D "
              << to_string(r.fate_for(Observer::A)) << "/" << to_string(r.fate_for(Observer::D))
              << "  [ground truth commits=" << r.target_commit_count << "]\n";
  });

  sc_core::sc_start(40, sc_core::SC_MS);  // LinkError residency is 16 ms by default

  const BridgeStatistics s = bridge.statistics();
  std::cout << "crc_failures=" << s.crc_failures << " replays=" << s.transparent_retries
            << " linkerror_events=" << s.linkerror_events << " local_errors=" << s.local_error_responses
            << " okay=" << s.completed_okay << " fate_a_unknown=" << s.fate_a[static_cast<int>(Fate::Unknown)] << "\n";
  bridge.write_report("nuvus_fault_injection_report");
  std::cout << "report: nuvus_fault_injection_report/result.json\n";
  return cpu.done() ? 0 : 1;
}
