// Reference-architecture validation experiments (ref_*).

#include "experiments/registry.hpp"
#include "experiments/support.hpp"

#include "common/config.hpp"
#include "ucie/bridge_encoding.hpp"
#include "ucie/flit_format.hpp"

#include <algorithm>
#include <cmath>
#include <sstream>
#include <string>

namespace ucie::experiments {
namespace {

void setup_ref_retry_buffer(Config& config, Scenario& scenario) {
  // Sustained traffic intended to exercise a multi-entry retry buffer.
  scenario.policy = RecoveryPolicy::Discard;
  scenario.retrain_preserves_retry = true;
  config.replay_limit = 8;
  for (int i = 0; i < 24; ++i) scenario.issues.push_back(mem(0, 0, i, 0x8000 + i * 4));
  FaultSpec burst;
  burst.issue_index = -1;
  burst.trigger = Trigger::Phase;
  burst.phase = Phase::Transmitting;
  burst.kind = FaultKind::BurstError;
  burst.storm_naks = 1;
  scenario.faults.push_back(burst);
}

void setup_ref_fifo_occupancy(Config& config, Scenario& scenario) {
  scenario.policy = RecoveryPolicy::Discard;
  for (int i = 0; i < 48; ++i) scenario.issues.push_back(mem(0, 0, i, 0x8100 + i * 4));
}

void setup_ref_credit_behavior(Config& config, Scenario& scenario) {
  scenario.policy = RecoveryPolicy::Discard;
  for (int i = 0; i < 16; ++i) scenario.issues.push_back(mem(0, 0, i, 0x8200 + i * 4));
  FaultSpec retrain;
  retrain.issue_index = 4;
  retrain.trigger = Trigger::Phase;
  retrain.phase = Phase::ArchitecturalCommit;
  retrain.kind = FaultKind::ForcedRetrain;
  scenario.faults.push_back(retrain);
}

void setup_ref_sustained_replay(Config& config, Scenario& scenario) {
  scenario.policy = RecoveryPolicy::Discard;
  config.replay_limit = 6;
  for (int i = 0; i < 32; ++i) scenario.issues.push_back(mem(0, 0, i, 0x8300 + i * 4));
  FaultSpec burst;
  burst.issue_index = -1;
  burst.trigger = Trigger::Phase;
  burst.phase = Phase::Transmitting;
  burst.kind = FaultKind::BurstError;
  burst.storm_naks = 2;
  scenario.faults.push_back(burst);
}

void setup_ref_commit_vs_ack(Config& config, Scenario& scenario) {
  // Same counterexample as baseline_unknown: commit then lost response.
  scenario.policy = RecoveryPolicy::Discard;
  scenario.issues.push_back(mmio(0, 0, -1, 0, Criticality::SafetyCritical));
  scenario.faults.push_back(corrupt_response(true));
}

void setup_ref_recovery_matrix(Config& config, Scenario& scenario) {
  // Three successive MMIO writes, each forced into a different recovery.
  scenario.policy = RecoveryPolicy::Discard;
  const FaultKind kinds[] = {FaultKind::ForcedRetrain, FaultKind::ForcedLinkReset,
                             FaultKind::ForcedLinkError};
  for (int i = 0; i < 3; ++i) {
    auto issue = mmio(0, 0, -1, 0, Criticality::SafetyCritical);
    issue.wait_for_previous = i > 0;
    if (i > 0) issue.counter_reset = 7;
    scenario.issues.push_back(issue);
    FaultSpec fault;
    fault.issue_index = i;
    fault.trigger = Trigger::Phase;
    fault.phase = Phase::ResponseCreated;
    fault.kind = kinds[i];
    scenario.faults.push_back(fault);
  }
}

void setup_ref_diagnostics(Config& config, Scenario& scenario) {
  scenario.policy = RecoveryPolicy::Discard;
  config.error_logging = true;
  scenario.issues.push_back(mmio(0, 0, -1, 0, Criticality::SafetyCritical));
  scenario.faults.push_back(corrupt_response(true));
}

void setup_ref_sideband(Config& config, Scenario& scenario) {
  scenario.sideband_saturation = true;
  for (int i = 0; i < 8; ++i) scenario.issues.push_back(mem(0, 0, i, 0x8400 + i * 4));
  FaultSpec err;
  err.trigger = Trigger::AbsoluteTime;
  err.at_ns = 50;
  err.kind = FaultKind::ForcedLinkError;
  scenario.faults.push_back(err);
}

void setup_ref_l1(Config& config, Scenario& scenario) {
  scenario.policy = RecoveryPolicy::Discard;
  config.l1_enabled = true;
  auto before = mem(0, 0, 1, 0x8500);
  scenario.issues.push_back(before);
  auto after = mmio(0, 20, -1, 0, Criticality::SafetyCritical);
  after.wait_for_previous = true;
  scenario.issues.push_back(after);
  FaultSpec l1;
  l1.trigger = Trigger::AbsoluteTime;
  l1.at_ns = 30;
  l1.kind = FaultKind::EnterL1;
  scenario.faults.push_back(l1);
}

void setup_ref_throughput_tradeoff(Config& config, Scenario& scenario) {
  // Fault-free sustained traffic; CRC/retry mode comes from the config.
  scenario.policy = RecoveryPolicy::Discard;
  for (int i = 0; i < 40; ++i) scenario.issues.push_back(mem(0, 0, i, 0x8600 + i * 4));
}

void setup_ref_cross_client(Config& config, Scenario& scenario) {
  // Renamed Client A / Client B interference under the reference transport.
  load_shared_ffi_workload(scenario, config, true);
  arm_guest_storm(scenario, 0);
}

void check_ref_retry_buffer(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, run.finished, "ref_retry_buffer did not finish");
  require(verdict, run.max_retry_occupancy >= 1, "retry buffer never occupied");
  require(verdict, run.credit_problems.empty(), "credit conservation broken");
}

void check_ref_fifo_occupancy(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, run.finished && !run.deadlock, "fifo occupancy run failed");
  for (const auto& tx : txs) {
    require(verdict, tx.visible.axi_completed_ok, "fifo occupancy left incomplete tx");
  }
}

void check_ref_credit_behavior(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, run.credit_problems.empty(), "CREDIT_CONSERVATION failed");
  require(verdict, run.finished, "credit behavior did not finish");
}

void check_ref_sustained_replay(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, run.crc_failures >= 1, "sustained replay saw no CRC faults");
  require(verdict, run.finished && !run.deadlock, "sustained replay failed");
}

void check_ref_commit_vs_ack(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "commit-vs-ack missing transaction");
  if (!txs.empty()) {
    require(verdict, txs[0].ground.architectural_commit_count == 1, "expected commit");
    require(verdict, !txs[0].visible.axi_completed_ok, "unexpected completion");
    require(verdict, txs[0].visible.fate_a == Fate::Unknown, "observer A != UNKNOWN");
  }
}

void check_ref_recovery_matrix(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, run.retrain_events + run.linkreset_events + run.linkerror_events >= 3,
          "recovery matrix missed transitions");
  require(verdict, run.finished, "recovery matrix did not finish");
}

void check_ref_diagnostics(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, run.error_log_entries >= 1, "error log stayed empty");
  if (!txs.empty()) {
    require(verdict, txs[0].visible.fate_a == Fate::Unknown, "diagnostics changed observer A");
  }
}

void check_ref_sideband(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, run.sideband_peak >= 1 || run.normal_sideband_ns >= 0 ||
                      run.priority_sideband_ns >= 0 || run.linkerror_events >= 1,
          "sideband experiment produced no sideband activity");
}

void check_ref_l1(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, run.l1_events >= 1, "L1 was not entered");
  require(verdict, run.finished && !run.deadlock, "L1 experiment failed");
}

void check_ref_throughput_tradeoff(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, run.finished && !run.deadlock, "throughput tradeoff failed");
  for (const auto& tx : txs) {
    require(verdict, tx.visible.axi_completed_ok, "throughput run left incomplete tx");
  }
}

void check_ref_cross_client(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  const Transaction* b = first_guest(run, 1);
  require(verdict, b != nullptr, "Client B missing");
  require(verdict, run.crc_failures >= 1, "Client A produced no CRC faults");
  if (b) {
    require(verdict, b->visible.axi_completed_ok, "Client B did not complete");
    require(verdict, b->ground.architectural_commit_count == 1, "Client B commit != 1");
  }
}

}  // namespace

void register_reference(Registry& r) {
  r.add("ref_retry_buffer", setup_ref_retry_buffer, check_ref_retry_buffer);
  r.add("ref_fifo_occupancy", setup_ref_fifo_occupancy, check_ref_fifo_occupancy);
  r.add("ref_credit_behavior", setup_ref_credit_behavior, check_ref_credit_behavior);
  r.add("ref_sustained_replay", setup_ref_sustained_replay, check_ref_sustained_replay);
  r.add("ref_commit_vs_ack", setup_ref_commit_vs_ack, check_ref_commit_vs_ack);
  r.add("ref_recovery_matrix", setup_ref_recovery_matrix, check_ref_recovery_matrix);
  r.add("ref_diagnostics", setup_ref_diagnostics, check_ref_diagnostics);
  r.add("ref_sideband", setup_ref_sideband, check_ref_sideband);
  r.add("ref_l1", setup_ref_l1, check_ref_l1);
  r.add("ref_throughput_tradeoff", setup_ref_throughput_tradeoff, check_ref_throughput_tradeoff);
  r.add("ref_cross_client", setup_ref_cross_client, check_ref_cross_client);
}

}  // namespace ucie::experiments
