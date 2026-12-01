// Fate classification and link-recovery experiments (baseline, retry, sideband, shutdown).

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

// @test-ids: TEST_BASELINE_UNKNOWN
void setup_baseline_unknown(Config& config, Scenario& scenario) {
  scenario.policy = RecoveryPolicy::Discard;
  scenario.issues.push_back(mmio(0, 0, -1, 0, Criticality::SafetyCritical));
  scenario.faults.push_back(corrupt_response(true));
}

// @test-ids: TEST_PRECOMMIT
void setup_precommit(Config& config, Scenario& scenario) {
  scenario.policy = RecoveryPolicy::Discard;
  scenario.issues.push_back(mmio(0, 0, -1, 0, Criticality::SafetyCritical));
  scenario.faults.push_back(corrupt_request());
}

// @test-ids: TEST_BLIND_RETRY
void setup_blind_retry(Config& config, Scenario& scenario) {
  scenario.policy = RecoveryPolicy::AutoRetry;
  scenario.issues.push_back(mmio(0, 0, -1, 0, Criticality::SafetyCritical));
  scenario.faults.push_back(corrupt_response(true));
}

// @test-ids: TEST_FATE_LABEL_COLLISION
void setup_fate_label_collision(Config& config, Scenario& scenario) {
  scenario.policy = RecoveryPolicy::Discard;
  auto committed = mmio(0, 0, -1, 0, Criticality::SafetyCritical);
  scenario.issues.push_back(committed);
  auto missed = mmio(0, 0, -1, 0, Criticality::SafetyCritical);
  missed.wait_for_previous = true;
  missed.counter_reset = 7;
  scenario.issues.push_back(missed);
  auto after = corrupt_response(true);
  after.issue_index = 0;
  scenario.faults.push_back(after);
  auto before = corrupt_request();
  before.issue_index = 1;
  scenario.faults.push_back(before);
}

// @test-ids: TEST_MULTI_GUEST
void setup_multi_guest(Config& config, Scenario& scenario) {
  scenario.policy = RecoveryPolicy::Discard;
  scenario.arbitration = ArbPolicy::StrictPriority;
  scenario.on_link_error = SafetyAction::SafeState;
  scenario.guest_priority = {0, 10, 0};
  scenario.guest_outstanding = {8, 1, 1};
  // Best-effort guest A is queued with the safety-critical guest. The
  // fault is a shared-link LinkError armed at B's commit, so recovery is
  // not confined to the guest that was in the commit window.
  for (int i = 0; i < 4; ++i) scenario.issues.push_back(mem(0, 0, i + 1, 0x2000 + i * 4));
  auto critical = mmio(1, 0, clean_write_ns(config) * 2.0, 10, Criticality::SafetyCritical);
  scenario.issues.push_back(critical);
  FaultSpec fault;
  fault.issue_index = 4;
  fault.trigger = Trigger::Phase;
  fault.phase = Phase::ArchitecturalCommit;
  fault.kind = FaultKind::ForcedLinkError;
  scenario.faults.push_back(fault);
}

// @test-ids: TEST_RETRY_STORM
void setup_retry_storm(Config& config, Scenario& scenario) {
  scenario.policy = RecoveryPolicy::Discard;
  scenario.retrain_preserves_retry = true;
  scenario.arbitration = ArbPolicy::RoundRobin;
  config.replay_limit = 6;
  for (int i = 0; i < 6; ++i) scenario.issues.push_back(mem(0, 0, i, 0x3000 + i * 4));
  auto critical = mmio(1, 0, clean_write_ns(config) * 1.2, 1, Criticality::SafetyCritical);
  scenario.issues.push_back(critical);
  FaultSpec storm;
  storm.issue_index = -1;
  storm.trigger = Trigger::Phase;
  storm.phase = Phase::Transmitting;
  storm.kind = FaultKind::BurstError;
  storm.storm_naks = 2;
  scenario.faults.push_back(storm);
}

// @test-ids: TEST_PRIORITY_SIDEBAND
void setup_priority_sideband(Config& config, Scenario& scenario) {
  scenario.sideband_saturation = true;
  config.serialization_cycles = 40;
  for (int i = 0; i < 12; ++i) scenario.issues.push_back(mem(0, 0, i, 0x4000 + i * 4));
}

// @test-ids: TEST_FAST_THROTTLE
void setup_fast_throttle(Config& config, Scenario& scenario) {
  config.serialization_cycles = 16;
  scenario.issues.push_back(mem(0, 0, 1, 0x5000));
  auto second = mmio(1, 0, -1, 1, Criticality::SafetyCritical);
  second.wait_for_previous = true;
  // Filled in after the first transaction by a phase fault on the second
  // issue. Deadline is set from the unthrottled estimate; the throttle
  // multiplies link hops and is expected to miss it.
  second.deadline_ns = clean_write_ns(config) * 2.0;
  scenario.issues.push_back(second);
  FaultSpec throttle;
  throttle.issue_index = 1;
  throttle.trigger = Trigger::Phase;
  throttle.phase = Phase::AxiAccepted;
  throttle.kind = FaultKind::FastThrottle;
  throttle.throttle_factor = 8;
  scenario.faults.push_back(throttle);
}

// @test-ids: TEST_EMERGENCY_SHUTDOWN
void setup_emergency_shutdown(Config& config, Scenario& scenario) {
  scenario.policy = RecoveryPolicy::Discard;
  const Phase points[] = {Phase::AxiAccepted, Phase::TargetAccepted, Phase::ArchitecturalCommit,
                          Phase::ResponseCreated};
  for (int i = 0; i < 4; ++i) {
    auto issue = mmio(0, 0, -1, 0, Criticality::SafetyCritical);
    issue.wait_for_previous = i > 0;
    scenario.issues.push_back(issue);
    FaultSpec fault;
    fault.issue_index = i;
    fault.trigger = Trigger::Phase;
    fault.phase = points[i];
    fault.kind = FaultKind::EmergencyShutdown;
    scenario.faults.push_back(fault);
  }
}

// @test-ids: TEST_DEGRADED_LINK
void setup_degraded_link(Config& config, Scenario& scenario) {
  config.serialization_cycles = 12;
  for (int i = 0; i < 3; ++i) {
    auto baseline = mem(0, 0, i, 0x6000 + i * 4);
    baseline.wait_for_previous = i > 0;
    scenario.issues.push_back(baseline);
  }
  auto after = mmio(1, 0, -1, 1, Criticality::SafetyCritical);
  after.wait_for_previous = true;
  after.deadline_ns = clean_write_ns(config) * 2.0;
  scenario.issues.push_back(after);
  for (int i = 0; i < 3; ++i) {
    auto extra = mem(0, 0, 10 + i, 0x6100 + i * 4);
    extra.wait_for_previous = false;
    scenario.issues.push_back(extra);
  }
  FaultSpec degrade;
  degrade.issue_index = 3;
  degrade.trigger = Trigger::Phase;
  degrade.phase = Phase::AxiAccepted;
  degrade.kind = FaultKind::RateReduction;
  degrade.bandwidth_factor = 0.25;
  scenario.faults.push_back(degrade);
}

// @test-ids: TEST_RANDOM_CAMPAIGN
void setup_random_campaign(Config& config, Scenario& scenario) {
  scenario.random_faults = true;
  config.random_fault_probability = 0.08;
  config.replay_limit = 8;
  for (int i = 0; i < 24; ++i) scenario.issues.push_back(mem(i % 3, 0, i, 0x7000 + i * 4));
}

// @test-ids: TEST_BASELINE_UNKNOWN
void check_baseline_unknown(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, txs.size() == 1, "expected one transaction");
  if (txs.empty()) return;
  require(verdict, txs[0].ground.architectural_commit_count == 1, "COMMIT_COUNT != 1");
  require(verdict, run.counter == 8, "counter != 8");
  require(verdict, !txs[0].visible.axi_completed_ok, "initiator received a completion");
  require(verdict, txs[0].visible.fate_a == Fate::Unknown, "observer A != UNKNOWN");
  require(verdict, txs[0].visible.fate_b == Fate::Unknown, "observer B != UNKNOWN");
  require(verdict, txs[0].visible.fate_c == Fate::Unknown, "observer C != UNKNOWN");
  require(verdict, txs[0].visible.fate_d == Fate::Unknown, "observer D != UNKNOWN");
  require(verdict, run.linkerror_events >= 1, "LinkError was not entered");
  require(verdict, run.converged, "link did not return to Active");
  require(verdict, !run.deadlock, "deadlock");
  require(verdict, !has_flag(verdict, "AT_MOST_ONCE"), "unexpected duplicate commit");
}

// @test-ids: TEST_PRECOMMIT
void check_precommit(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, txs.size() == 1, "expected one transaction");
  if (txs.empty()) return;
  require(verdict, txs[0].ground.architectural_commit_count == 0, "COMMIT_COUNT != 0");
  require(verdict, !txs[0].ground.target_accepted, "target accepted");
  require(verdict, run.counter == 7, "counter != 7");
  require(verdict, !txs[0].visible.axi_completed_ok, "initiator received a completion");
  require(verdict, txs[0].visible.fate_a == Fate::Unknown, "observer A != UNKNOWN");
  require(verdict, txs[0].visible.fate_d == Fate::NotCompleted, "observer D != NOT_COMPLETED");
  require(verdict, run.converged, "link did not return to Active");
}

// @test-ids: TEST_BLIND_RETRY
void check_blind_retry(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, txs.size() == 1, "expected one logical transaction");
  if (txs.empty()) return;
  require(verdict, txs[0].ground.architectural_commit_count == 2, "COMMIT_COUNT != 2");
  require(verdict, run.counter == 9, "counter != 9");
  require(verdict, txs[0].software_retry_count >= 1, "no automatic retry");
  require(verdict, has_flag(verdict, "AT_MOST_ONCE_VIOLATION"), "missing AT_MOST_ONCE_VIOLATION");
  require(verdict, has_flag(verdict, "FALSE_SAFE_RETRY"), "missing FALSE_SAFE_RETRY");
}

// @need-ids: NUVUS_MODEL_FAT_005
// @test-ids: TEST_FATE_LABEL_COLLISION
void check_fate_label_collision(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, txs.size() == 2, "expected two traces");
  if (txs.size() < 2) return;
  require(verdict, txs[0].ground.architectural_commit_count == 1, "trace A commit != 1");
  require(verdict, txs[1].ground.architectural_commit_count == 0, "trace B commit != 0");
  require(verdict, txs[0].visible.fate_a == Fate::Unknown && txs[1].visible.fate_a == Fate::Unknown,
          "observer A fates differ or are not UNKNOWN");
  require(verdict, txs[0].visible.axi_completed_ok == txs[1].visible.axi_completed_ok,
          "AXI completion bit differs");
  require(verdict, !txs[0].visible.axi_completed_ok && !txs[1].visible.axi_completed_ok,
          "a completion was observed");
  verdict.fate_label_collision_abc =
      txs[0].visible.fate_a == txs[1].visible.fate_a && txs[0].visible.fate_b == txs[1].visible.fate_b &&
      txs[0].visible.fate_c == txs[1].visible.fate_c && txs[0].visible.fate_a == Fate::Unknown;
  verdict.fate_label_collision_d = txs[0].visible.fate_d == txs[1].visible.fate_d;
  require(verdict, verdict.fate_label_collision_abc, "FATE_LABEL_COLLISION is false for A/B/C");
  require(verdict, !verdict.fate_label_collision_d, "observer D should assign different fate labels");
}

// @test-ids: TEST_MULTI_GUEST
void check_multi_guest(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  const Transaction* a = first_guest(run, 0);
  const Transaction* b = first_guest(run, 1);
  require(verdict, a != nullptr && b != nullptr, "both guests did not issue");
  if (!b) return;
  require(verdict, b->ground.architectural_commit_count == 1, "guest B did not commit");
  require(verdict, b->visible.fate_a == Fate::Unknown, "guest B fate != UNKNOWN");
  require(verdict, b->visible.deadline_violated, "guest B deadline was met during recovery");
  require(verdict, run.linkerror_events >= 1, "no shared LinkError");
  bool other_unknown = false;
  for (const auto& tx : txs) {
    if (tx.guest_id == 0 && tx.visible.axi_accepted && tx.visible.fate_a == Fate::Unknown) {
      other_unknown = true;
    }
  }
  require(verdict, other_unknown, "guest A had no UNKNOWN transaction after shared recovery");
  require(verdict, run.safe_notify_time_ns >= 0, "safety manager was not notified");
  require(verdict, run.safe_entry_time_ns >= 0, "safe state was not entered");
}

// @test-ids: TEST_RETRY_STORM
void check_retry_storm(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  const Transaction* b = first_guest(run, 1);
  require(verdict, b != nullptr, "guest B missing");
  require(verdict, run.max_retry_occupancy >= 1, "retry buffer stayed empty");
  require(verdict, run.crc_failures >= 2, "storm produced fewer than 2 CRC failures");
  if (b) {
    require(verdict, b->visible.axi_completed_ok, "guest B did not complete after a recoverable storm");
    require(verdict, b->ground.architectural_commit_count == 1, "storm double-committed B");
    require(verdict, b->visible.deadline_violated, "storm did not push B past its deadline");
  }
  require(verdict, !has_flag(verdict, "AT_MOST_ONCE"), "storm duplicated a commit");
}

// @test-ids: TEST_PRIORITY_SIDEBAND
void check_priority_sideband(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, run.priority_sideband_ns >= 0 && run.normal_sideband_ns >= 0,
          "sideband latencies were not measured");
  require(verdict, run.priority_sideband_ns < run.normal_sideband_ns,
          "priority sideband was not faster than best-effort signaling");
  require(verdict, run.linkerror_events == 0, "sideband experiment entered LinkError");
}

// @test-ids: TEST_FAST_THROTTLE
void check_fast_throttle(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, txs.size() >= 2, "expected two transactions");
  if (txs.size() < 2) return;
  require(verdict, txs[0].visible.axi_completed_ok && txs[1].visible.axi_completed_ok,
          "throttle stopped a transaction");
  require(verdict, txs[0].ground.architectural_commit_count == 1, "baseline commit");
  require(verdict, txs[1].ground.architectural_commit_count == 1, "throttled commit");
  const double a = txs[0].latency_ns();
  const double b = txs[1].latency_ns();
  require(verdict, a > 0 && b > a * 1.5, "throttled latency did not rise");
  require(verdict, txs[1].visible.deadline_violated, "throttled transaction met its deadline");
  require(verdict, run.linkerror_events == 0, "throttle entered LinkError");
}

// @test-ids: TEST_EMERGENCY_SHUTDOWN
void check_emergency_shutdown(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, txs.size() == 4, "expected four shutdown points");
  if (txs.size() < 4) return;
  require(verdict, txs[0].ground.architectural_commit_count == 0, "pre-accept committed");
  require(verdict, txs[1].ground.architectural_commit_count == 0, "post-accept pre-commit committed");
  require(verdict, txs[1].ground.target_accepted, "post-accept was not accepted");
  require(verdict, txs[2].ground.architectural_commit_count == 1, "post-commit did not commit");
  require(verdict, txs[3].ground.architectural_commit_count == 1, "post-response did not commit");
  require(verdict, txs[3].ground.response_created, "response was not created");
  for (int i = 0; i < 4; ++i) {
    require(verdict, !txs[i].visible.axi_completed_ok, "shutdown delivered a completion");
    require(verdict, txs[i].visible.axi_accepted, "shutdown before AXI accept");
    require(verdict, txs[i].visible.fate_a == Fate::Unknown, "shutdown fate != UNKNOWN");
  }
  require(verdict, run.counter == 9, "counter != 9 after two commits");
}

// @test-ids: TEST_DEGRADED_LINK
void check_degraded_link(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, txs.size() >= 4, "expected traffic before and after degradation");
  if (txs.size() < 4) return;
  require(verdict, txs[3].visible.axi_completed_ok, "degraded transaction did not complete");
  require(verdict, txs[3].ground.architectural_commit_count == 1, "degraded commit count");
  require(verdict, txs[3].visible.deadline_violated, "degraded transaction met its deadline");
  double before = 0;
  int n = 0;
  for (int i = 0; i < 3; ++i) {
    if (txs[i].latency_ns() > 0) {
      before += txs[i].latency_ns();
      ++n;
    }
  }
  require(verdict, n == 3 && txs[3].latency_ns() > (before / n) * 1.4, "degraded latency did not rise");
}

// @test-ids: TEST_RANDOM_CAMPAIGN
void check_random_campaign(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "random campaign issued nothing");
  for (const auto& tx : txs) {
    require(verdict, tx.visible.axi_completed_ok, "random fault left a transaction incomplete");
    require(verdict, tx.ground.architectural_commit_count == 1, "random fault duplicated or dropped a commit");
  }
  require(verdict, !run.deadlock, "random campaign deadlocked");
}

}  // namespace

void register_fate_recovery(Registry& r) {
  r.add("baseline_unknown", setup_baseline_unknown, check_baseline_unknown);
  r.add("precommit", setup_precommit, check_precommit);
  r.add("blind_retry", setup_blind_retry, check_blind_retry);
  r.add("fate_label_collision", setup_fate_label_collision, check_fate_label_collision);
  r.add("multi_guest", setup_multi_guest, check_multi_guest);
  r.add("retry_storm", setup_retry_storm, check_retry_storm);
  r.add("priority_sideband", setup_priority_sideband, check_priority_sideband);
  r.add("fast_throttle", setup_fast_throttle, check_fast_throttle);
  r.add("emergency_shutdown", setup_emergency_shutdown, check_emergency_shutdown);
  r.add("degraded_link", setup_degraded_link, check_degraded_link);
  r.add("random_campaign", setup_random_campaign, check_random_campaign);
}

}  // namespace ucie::experiments
