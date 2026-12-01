// Cross-guest fault-interference experiments and the TX QoS options that mitigate it.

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

// @test-ids: TEST_GUEST_A_STORM, TEST_SHARED_QUIET
void setup_shared_workload(Config& config, Scenario& scenario) {
  // Same guests, arbitration, and deadline as retry_storm. guest_a_storm
  // corrupts only Guest A. shared_quiet injects no fault, so B's latency
  // can be compared with the storm instead of being blamed on it.
  load_shared_ffi_workload(scenario, config, true);
  if (scenario.experiment == "guest_a_storm") arm_guest_storm(scenario, 0);
}

// @test-ids: TEST_GUEST_B_ISOLATED
void setup_guest_b_isolated(Config& config, Scenario& scenario) {
  // Run 1: Guest B alone, no Guest A traffic, no faults.
  scenario.policy = RecoveryPolicy::Discard;
  scenario.retrain_preserves_retry = true;
  scenario.arbitration = ArbPolicy::RoundRobin;
  config.replay_limit = 6;
  scenario.issues.push_back(mmio(1, 0, -1, 1, Criticality::SafetyCritical));
}

// @test-ids: TEST_GUEST_B_STORM
void setup_guest_b_storm(Config& config, Scenario& scenario) {
  // Run 4: same shared workload, faults confined to Guest B.
  load_shared_ffi_workload(scenario, config, false);
  arm_guest_storm(scenario, 1);
}

// @test-ids: TEST_MIT_SAFETY_PRIORITY
void setup_mit_safety_priority(Config& config, Scenario& scenario) {
  // Prefer Guest B at the shared AXI port. Link-level TX bypass is not
  // required for this mitigation and would need per-guest sequence spaces.
  load_shared_ffi_workload(scenario, config, false);
  arm_guest_storm(scenario, 0);
  scenario.arbitration = ArbPolicy::StrictPriority;
  scenario.guest_priority = {0, 10, 0};
}

// @test-ids: TEST_MIT_PER_GUEST_SLOTS
void setup_mit_per_guest_slots(Config& config, Scenario& scenario) {
  load_shared_ffi_workload(scenario, config, false);
  arm_guest_storm(scenario, 0);
  scenario.tx_qos.per_guest_tx_slots = true;
}

// @test-ids: TEST_MIT_REPLAY_BUDGET
void setup_mit_replay_budget(Config& config, Scenario& scenario) {
  // After Guest A begins recovery traffic, give Guest B a dedicated
  // outstanding slot (per-guest seq) so replay cannot monopolize the link.
  load_shared_ffi_workload(scenario, config, false);
  arm_guest_storm(scenario, 0);
  scenario.tx_qos.replay_yield_after = 1;
  scenario.tx_qos.per_guest_tx_slots = true;
}

// @test-ids: TEST_MIT_RESERVED_BW
void setup_mit_reserved_bw(Config& config, Scenario& scenario) {
  // Weighted arbitration reserves a larger share of issue opportunities
  // for the safety-critical guest; per-guest slots bound link occupancy.
  load_shared_ffi_workload(scenario, config, false);
  arm_guest_storm(scenario, 0);
  scenario.arbitration = ArbPolicy::WeightedRoundRobin;
  scenario.guest_weight = {1, 4, 1};
  scenario.tx_qos.per_guest_tx_slots = true;
}

// @test-ids: TEST_MIT_VIRTUAL_CHANNELS
void setup_mit_virtual_channels(Config& config, Scenario& scenario) {
  load_shared_ffi_workload(scenario, config, false);
  arm_guest_storm(scenario, 0);
  scenario.tx_qos.virtual_channels = true;
}

// @test-ids: TEST_GUEST_A_STORM
void check_guest_a_storm(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  const Transaction* b = first_guest(run, 1);
  require(verdict, run.linkerror_events == 0, "guest-scoped storm entered LinkError");
  require(verdict, run.crc_failures >= 2, "guest A produced fewer than 2 CRC failures");
  bool a_retried = false;
  for (const auto& tx : txs) {
    if (tx.guest_id != 0) continue;
    require(verdict, tx.visible.axi_completed_ok, "guest A did not complete");
    require(verdict, tx.ground.architectural_commit_count == 1, "guest A commit != 1");
    if (tx.retry_count > 0) a_retried = true;
  }
  require(verdict, a_retried, "guest A was not retried");
  require_guest_b_clean(run, verdict, b);
  require(verdict, !has_flag(verdict, "AT_MOST_ONCE"), "guest-scoped storm duplicated a commit");
}

// @test-ids: TEST_SHARED_QUIET
void check_shared_quiet(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  const Transaction* b = first_guest(run, 1);
  require(verdict, b != nullptr, "guest B missing");
  require(verdict, run.crc_failures == 0, "quiet shared link saw a CRC failure");
  require(verdict, run.linkerror_events == 0, "quiet shared link entered LinkError");
  for (const auto& tx : txs) {
    require(verdict, tx.visible.axi_completed_ok, "quiet shared link left a transaction incomplete");
    require(verdict, tx.ground.architectural_commit_count == 1, "quiet shared link commit != 1");
    require(verdict, tx.retry_count == 0, "quiet shared link retried a transaction");
  }
}

// @test-ids: TEST_GUEST_B_ISOLATED
void check_guest_b_isolated(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, txs.size() == 1, "isolated Guest B expected one transaction");
  const Transaction* b = first_guest(run, 1);
  require_guest_b_clean(run, verdict, b);
  require(verdict, run.crc_failures == 0, "isolated Guest B saw CRC failures");
}

// @test-ids: TEST_GUEST_B_STORM
void check_guest_b_storm(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  const Transaction* b = first_guest(run, 1);
  require(verdict, b != nullptr, "guest B missing");
  require(verdict, run.crc_failures >= 2, "guest B storm produced too few CRC failures");
  if (b) {
    require(verdict, b->retry_count > 0, "guest B was not retried");
    require(verdict, b->visible.axi_completed_ok, "guest B did not complete after self-faults");
    require(verdict, b->ground.architectural_commit_count == 1, "guest B commit != 1 after self-faults");
  }
  bool a_clean = true;
  for (const auto& tx : txs) {
    if (tx.guest_id != 0) continue;
    if (tx.retry_count > 0) a_clean = false;
  }
  require(verdict, a_clean, "guest A was corrupted during guest-B-only storm");
}

// @test-ids: TEST_MIT_PER_GUEST_SLOTS, TEST_MIT_REPLAY_BUDGET, TEST_MIT_RESERVED_BW, TEST_MIT_SAFETY_PRIORITY, TEST_MIT_VIRTUAL_CHANNELS
void check_mitigation(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  const Transaction* b = first_guest(run, 1);
  require(verdict, run.linkerror_events == 0, "mitigation run entered LinkError");
  require(verdict, run.crc_failures >= 2, "mitigation run missing Guest A CRC faults");
  require_guest_b_clean(run, verdict, b);
  require(verdict, !has_flag(verdict, "AT_MOST_ONCE"), "mitigation duplicated a commit");
}

}  // namespace

void register_cross_guest(Registry& r) {
  r.add("guest_a_storm", setup_shared_workload, check_guest_a_storm);
  r.add("shared_quiet", setup_shared_workload, check_shared_quiet);
  r.add("guest_b_isolated", setup_guest_b_isolated, check_guest_b_isolated);
  r.add("guest_b_storm", setup_guest_b_storm, check_guest_b_storm);
  r.add("mit_safety_priority", setup_mit_safety_priority, check_mitigation);
  r.add("mit_per_guest_slots", setup_mit_per_guest_slots, check_mitigation);
  r.add("mit_replay_budget", setup_mit_replay_budget, check_mitigation);
  r.add("mit_reserved_bw", setup_mit_reserved_bw, check_mitigation);
  r.add("mit_virtual_channels", setup_mit_virtual_channels, check_mitigation);
}

}  // namespace ucie::experiments
