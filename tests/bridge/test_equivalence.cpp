// Copyright (c) 2026 nuvus GmbH. Noncommercial Use - No Redistribution License; see LICENSE.
//
// Standalone vs. embedded equivalence. For each AoU 0.8 experiment below, the
// same workload and faults run twice in ONE simulation:
//   * standalone: ucie::ChipletSystem with the experiment's RunSpec (the path
//     ucie_sim uses), with the built-in target memory;
//   * embedded:  AxiOverUcieBridge driven over TLM by an initiator issuing the
//     same transactions, with an external TLM memory as far-side target.
// Every transaction must get the same fate labels (A..D), AXI response,
// response source, ground-truth commit count, creation and completion time,
// and the link-level counters must match.

#include "bridge/bridge_internal.hpp"
#include "common/config.hpp"
#include "experiments/registry.hpp"
#include "experiments/scenario.hpp"
#include "nuvus/aou/axi_over_ucie_bridge.hpp"
#include "nuvus_example_components.hpp"
#include "sim/modules.hpp"

#include <iostream>
#include <memory>
#include <sstream>
#include <string>

using namespace nuvus::aou;
using namespace nuvus::aou::examples;

namespace {

int failures = 0;
void check(bool ok, const std::string& what) {
  if (!ok) {
    ++failures;
    std::cerr << "FAIL: " << what << "\n";
  }
}

FaultKind public_kind(ucie::FaultKind k) {
  switch (k) {
    case ucie::FaultKind::SingleBit: return FaultKind::SingleBitError;
    case ucie::FaultKind::DuplicatedFlit: return FaultKind::DuplicatedFlit;
    case ucie::FaultKind::AckNakLoss: return FaultKind::AckNakLoss;
    case ucie::FaultKind::ForcedRetrain: return FaultKind::ForcedRetrain;
    case ucie::FaultKind::ForcedLinkError: return FaultKind::ForcedLinkError;
    default: throw std::logic_error("fault kind not mapped in the equivalence test");
  }
}

FlitRole public_role(ucie::FlitRole r) {
  switch (r) {
    case ucie::FlitRole::Request: return FlitRole::Request;
    case ucie::FlitRole::WriteData: return FlitRole::WriteData;
    default: return FlitRole::Response;
  }
}

struct Pair {
  std::string experiment;
  ucie::Scenario scenario;
  std::unique_ptr<ucie::ChipletSystem> standalone;
  std::unique_ptr<ExampleInitiator> cpu;
  std::unique_ptr<AxiOverUcieBridge> bridge;
  std::unique_ptr<ExampleMemory> memory;
};

std::unique_ptr<Pair> make_pair(const std::string& experiment) {
  const std::string yaml = std::string(NUVUS_AOU_SOURCE_DIR) + "/configs/automotive.yaml";
  auto p = std::make_unique<Pair>();
  p->experiment = experiment;
  const auto* def = ucie::experiments::registry().find(experiment);
  if (def == nullptr) throw std::logic_error("unknown experiment " + experiment);
  ucie::Config config = ucie::Config::defaults();
  config.overlay_yaml(yaml);
  p->scenario = ucie::make_scenario(*def, config);
  p->standalone = std::make_unique<ucie::ChipletSystem>(("sa_" + experiment).c_str(), config,
                                                        static_cast<const ucie::RunSpec&>(p->scenario), "");

  BridgeConfig b;
  b.model_yaml = yaml;
  b.axi.issue_mode = IssueMode::Serialized;  // the experiments' wait_for_previous
  b.axi.max_outstanding = 8;
  b.diagnostics.trace = TraceLevel::Transactions;
  std::vector<Operation> ops;
  for (const auto& issue : p->scenario.issues) {
    if (issue.op != ucie::OpKind::MemoryWrite && issue.op != ucie::OpKind::MemoryRead)
      throw std::logic_error("equivalence workload must be memory reads/writes");
    Operation op = issue.op == ucie::OpKind::MemoryWrite
                       ? write_op(issue.address, bytes_le(static_cast<std::uint32_t>(issue.data), 4))
                       : read_op(issue.address, 4);
    op.request.id_valid = true;
    op.request.id = static_cast<std::uint32_t>(issue.axi_id);
    ops.push_back(op);
  }
  p->cpu = std::make_unique<ExampleInitiator>(("cpu_" + experiment).c_str(), ops);
  p->bridge = std::make_unique<AxiOverUcieBridge>(("br_" + experiment).c_str(), b);
  p->memory = std::make_unique<ExampleMemory>(("mem_" + experiment).c_str());
  p->cpu->socket.bind(p->bridge->target_socket);
  p->bridge->initiator_socket.bind(p->memory->socket);
  for (const auto& f : p->scenario.faults) {
    FaultRequest r;
    r.kind = public_kind(f.kind);
    r.trigger = FaultTrigger::OnPhase;
    r.transaction_index = f.issue_index;
    r.phase = static_cast<TransactionPhase>(static_cast<int>(f.phase));
    r.role = public_role(f.role);
    r.persistent = f.persistent;
    r.fail_retrain = f.fail_retrain;
    p->bridge->schedule_fault(r);
  }
  return p;
}

void compare(Pair& p) {
  const std::string& e = p.experiment;
  check(p.standalone->finished(), e + ": standalone finished");
  check(p.cpu->done(), e + ": embedded initiator finished");
  const ucie::RunResult& sa = p.standalone->result();
  const ucie::World& w = BridgeTestAccess::world(*p.bridge);
  check(sa.transactions.size() == w.txns.size(), e + ": transaction count " +
                                                     std::to_string(sa.transactions.size()) + " vs " +
                                                     std::to_string(w.txns.size()));
  const std::size_t n = std::min(sa.transactions.size(), w.txns.size());
  std::size_t mismatches = 0;
  for (std::size_t i = 0; i < n; ++i) {
    const auto& a = sa.transactions[i];
    const auto& b = w.txns[i];
    std::ostringstream where;
    where << e << " T" << i << ": ";
    const bool same = a.visible.fate_a == b.visible.fate_a && a.visible.fate_b == b.visible.fate_b &&
                      a.visible.fate_c == b.visible.fate_c && a.visible.fate_d == b.visible.fate_d &&
                      a.visible.axi_resp == b.visible.axi_resp &&
                      a.visible.axi_resp_source == b.visible.axi_resp_source &&
                      a.ground.architectural_commit_count == b.ground.architectural_commit_count &&
                      a.t_created_ns == b.t_created_ns && a.t_completion_ns == b.t_completion_ns &&
                      a.phase == b.phase && a.software_retry_count == b.software_retry_count;
    if (!same) {
      ++mismatches;
      where << "fate A " << ucie::to_string(a.visible.fate_a) << "/" << ucie::to_string(b.visible.fate_a)
            << " D " << ucie::to_string(a.visible.fate_d) << "/" << ucie::to_string(b.visible.fate_d) << " resp "
            << ucie::to_string(a.visible.axi_resp) << "/" << ucie::to_string(b.visible.axi_resp) << " commits "
            << a.ground.architectural_commit_count << "/" << b.ground.architectural_commit_count << " created "
            << a.t_created_ns << "/" << b.t_created_ns << " completed " << a.t_completion_ns << "/"
            << b.t_completion_ns;
      check(false, where.str());
    }
    // Read data: the standalone model keeps the scalar read value in tx.data.
    if (!a.is_write && a.visible.axi_completed_ok) {
      std::uint32_t got = 0;
      const auto& data = p.cpu->results()[i].data;
      for (unsigned k = 0; k < 4; ++k) got |= std::uint32_t(data[k]) << (8 * k);
      check(got == static_cast<std::uint32_t>(a.data), where.str() + "read data equals standalone read value");
    }
  }
  check(sa.crc_failures == w.link.crc_failures, e + ": crc_failures");
  check(sa.transparent_retries == w.link.transparent_retries, e + ": transparent_retries");
  check(sa.retrain_events == w.link.retrain_events, e + ": retrain_events");
  check(sa.linkerror_events == w.link.linkerror_events, e + ": linkerror_events");
  check(sa.internal_errors.empty() && w.internal_errors.empty(), e + ": no internal errors");
  std::cout << e << ": " << n << " transactions compared, " << mismatches << " mismatches, crc="
            << w.link.crc_failures << " retries=" << w.link.transparent_retries
            << " linkerrors=" << w.link.linkerror_events << "\n";
}

}  // namespace

// @test-ids: TEST_BRIDGE_STANDALONE_EQUIVALENCE
int sc_main(int, char*[]) {
  sc_core::sc_set_time_resolution(1, sc_core::SC_PS);
  std::vector<std::unique_ptr<Pair>> pairs;
  for (const char* experiment :
       {"aou08_clean", "aou08_replay", "aou08_duplicate", "aou08_ack_loss", "aou08_retrain", "aou08_recovery"})
    pairs.push_back(make_pair(experiment));
  sc_core::sc_start(100, sc_core::SC_MS);
  for (auto& p : pairs) compare(*p);
  // The standalone path's own verdicts still hold when it is embedded.
  for (auto& p : pairs) {
    const ucie::Verdict v = ucie::evaluate(p->scenario, p->standalone->result());
    check(v.pass, p->experiment + ": standalone experiment verdict PASS inside the shared simulation");
  }
  std::cout << (failures == 0 ? "PASS" : "FAIL") << " standalone/embedded equivalence\n";
  return failures == 0 ? 0 : 1;
}
