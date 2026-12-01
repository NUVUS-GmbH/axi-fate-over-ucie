// Fault-handling draft V0.1 experiments (fh_*): local SLVERR, watchdog, late responses.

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

void setup_fh_clean_success(Config& config, Scenario& scenario) {
  // 1. Fault-free non-idempotent operation.
  scenario.policy = RecoveryPolicy::LocalSlverr;
  config.local_slverr_on_link_error = true;
  scenario.issues.push_back(mmio(0, 0, -1, 0, Criticality::SafetyCritical));
}

void setup_fh_loss_before_accept(Config& config, Scenario& scenario) {
  // 2. Provable loss before target accept → D may be NOT_COMPLETED.
  scenario.policy = RecoveryPolicy::LocalSlverr;
  config.local_slverr_on_link_error = true;
  scenario.issues.push_back(mmio(0, 0, -1, 0, Criticality::SafetyCritical));
  scenario.faults.push_back(corrupt_request());
}

// @test-ids: TEST_FH_COMMIT_THEN_LOCAL_SLVERR
void setup_fh_commit_then_local_slverr(Config& config, Scenario& scenario) {
  // 3. Target commit, response loss, then local SLVERR (ERR-05).
  scenario.policy = RecoveryPolicy::LocalSlverr;
  config.local_slverr_on_link_error = true;
  config.master_retry = MasterRetryPolicy::Abort;
  scenario.issues.push_back(mmio(0, 0, -1, 0, Criticality::SafetyCritical));
  scenario.faults.push_back(corrupt_response(true));
}

void setup_fh_no_commit_local_slverr(Config& config, Scenario& scenario) {
  // 4. No target commit, then local SLVERR.
  scenario.policy = RecoveryPolicy::LocalSlverr;
  config.local_slverr_on_link_error = true;
  scenario.issues.push_back(mmio(0, 0, -1, 0, Criticality::SafetyCritical));
  scenario.faults.push_back(corrupt_request());
}

// @test-ids: TEST_FH_WATCHDOG_THEN_LATE_OKAY
void setup_fh_watchdog_then_late_okay(Config& config, Scenario& scenario) {
  // 5. Local watchdog SLVERR, then late successful target response (WDT-03/04).
  scenario.policy = RecoveryPolicy::LocalSlverr;
  config.txn_watchdog_enabled = true;
  config.txn_watchdog_ns = 200;  // short for simulation
  config.txn_watchdog_during_recovery = true;
  config.discard_late_responses = true;
  config.master_retry = MasterRetryPolicy::Abort;
  // Stretch target path so watchdog fires before response returns.
  config.target_commit_cycles = 50;
  config.target_response_cycles = 50;
  scenario.issues.push_back(mmio(0, 0, -1, 0, Criticality::SafetyCritical));
  FaultSpec delay;
  delay.trigger = Trigger::Phase;
  delay.phase = Phase::ResponseTransmitting;
  delay.role = FlitRole::Response;
  delay.kind = FaultKind::DelayedFlit;
  delay.extra_delay_ns = 5000;
  scenario.faults.push_back(delay);
}

// @test-ids: TEST_FH_TIMEOUT_THEN_REMOTE_COMMIT
void setup_fh_timeout_then_remote_commit(Config& config, Scenario& scenario) {
  // 6. Local timeout first; remote commit may still occur afterward.
  scenario.policy = RecoveryPolicy::LocalSlverr;
  config.txn_watchdog_enabled = true;
  config.txn_watchdog_ns = 100;
  config.discard_late_responses = true;
  config.master_retry = MasterRetryPolicy::Abort;
  config.target_accept_cycles = 80;
  config.target_commit_cycles = 80;
  scenario.issues.push_back(mmio(0, 0, -1, 0, Criticality::SafetyCritical));
}

// @test-ids: TEST_FH_BLIND_RETRY_AFTER_SLVERR
void setup_fh_blind_retry_after_slverr(Config& config, Scenario& scenario) {
  // 7. Blind software retry after SLVERR when commit already happened.
  scenario.policy = RecoveryPolicy::LocalSlverr;
  config.local_slverr_on_link_error = true;
  config.master_retry = MasterRetryPolicy::BlindRetry;
  scenario.issues.push_back(mmio(0, 0, -1, 0, Criticality::SafetyCritical));
  scenario.faults.push_back(corrupt_response(true));
}

void setup_fh_no_retry_after_slverr(Config& config, Scenario& scenario) {
  // 8. No retry after SLVERR.
  scenario.policy = RecoveryPolicy::LocalSlverr;
  config.local_slverr_on_link_error = true;
  config.master_retry = MasterRetryPolicy::Abort;
  scenario.issues.push_back(mmio(0, 0, -1, 0, Criticality::SafetyCritical));
  scenario.faults.push_back(corrupt_response(true));
}

void setup_fh_axi_id_reuse_late_resp(Config& config, Scenario& scenario) {
  // 9. New transaction reuses AXI ID while a late old response may arrive.
  scenario.policy = RecoveryPolicy::LocalSlverr;
  config.txn_watchdog_enabled = true;
  config.txn_watchdog_ns = 150;
  config.discard_late_responses = true;
  config.target_commit_cycles = 40;
  config.target_response_cycles = 40;
  auto first = mmio(0, 0, -1, 0, Criticality::SafetyCritical);
  first.axi_id = 7;
  scenario.issues.push_back(first);
  FaultSpec delay;
  delay.trigger = Trigger::Phase;
  delay.phase = Phase::ResponseTransmitting;
  delay.role = FlitRole::Response;
  delay.kind = FaultKind::DelayedFlit;
  delay.extra_delay_ns = 8000;
  delay.issue_index = 0;
  scenario.faults.push_back(delay);
  auto second = mmio(0, 400, -1, 0, Criticality::SafetyCritical);
  second.axi_id = 7;
  second.wait_for_previous = true;
  second.counter_reset = -1;
  scenario.issues.push_back(second);
}

void setup_fh_multi_outstanding_backpressure(Config& config, Scenario& scenario) {
  // 10. Multiple outstanding + response backpressure.
  scenario.policy = RecoveryPolicy::LocalSlverr;
  config.single_inflight_slot = false;
  config.axi_resp_ready_delay_cycles = 8;
  config.credit_depth = 8;
  scenario.guest_outstanding = {4, 4, 4};
  for (int i = 0; i < 3; ++i) {
    scenario.issues.push_back(mmio(0, 0, -1, 0, Criticality::BestEffort));
  }
}

// @test-ids: TEST_FH_READ_BURST_ERROR_COMPLETION
void setup_fh_read_burst_error_completion(Config& config, Scenario& scenario) {
  // 11. Read-burst error completion with remaining beats under READY delay.
  scenario.policy = RecoveryPolicy::LocalSlverr;
  config.local_slverr_on_link_error = true;
  config.axi_resp_ready_delay_cycles = 4;
  auto rd = mmio(0, 0, -1, 0, Criticality::SafetyCritical);
  rd.op = OpKind::MemoryRead;
  rd.burst_len = 4;
  scenario.issues.push_back(rd);
  scenario.faults.push_back(corrupt_response(true));
}

void setup_fh_race_resp_before_timeout(Config& config, Scenario& scenario) {
  // 12a. Target/Bridge response path wins before watchdog.
  // Short LinkError residency so ERR-05 is not masked by the 16 ms spec wait.
  scenario.policy = RecoveryPolicy::LocalSlverr;
  config.txn_watchdog_enabled = true;
  config.txn_watchdog_ns = 50000;
  config.link_error_residency_ns = 50;
  config.local_slverr_on_link_error = true;
  config.axi_resp_ready_delay_cycles = 4;
  config.discard_late_responses = true;
  scenario.issues.push_back(mmio(0, 0, -1, 0, Criticality::SafetyCritical));
  // No delay: response/commit completes; LinkError after response is created
  // still yields a single local completion under backpressure before WDT.
  FaultSpec err;
  err.trigger = Trigger::Phase;
  err.phase = Phase::ResponseCreated;
  err.kind = FaultKind::ForcedLinkError;
  scenario.faults.push_back(err);
}

void setup_fh_race_resp_simultaneous(Config& config, Scenario& scenario) {
  // 12b. Response path and watchdog nearly simultaneous; LinkError + backpressure.
  scenario.policy = RecoveryPolicy::LocalSlverr;
  config.txn_watchdog_enabled = true;
  config.txn_watchdog_ns = 80;
  config.link_error_residency_ns = 50;
  config.local_slverr_on_link_error = true;
  config.axi_resp_ready_delay_cycles = 4;
  config.discard_late_responses = true;
  config.target_accept_cycles = 20;
  config.target_commit_cycles = 20;
  config.target_response_cycles = 20;
  scenario.issues.push_back(mmio(0, 0, -1, 0, Criticality::SafetyCritical));
  FaultSpec err;
  err.trigger = Trigger::Phase;
  err.phase = Phase::ArchitecturalCommit;
  err.kind = FaultKind::ForcedLinkError;
  scenario.faults.push_back(err);
}

// @test-ids: TEST_FH_RACE_RESP_AFTER_TIMEOUT
void setup_fh_race_resp_after_timeout(Config& config, Scenario& scenario) {
  // 12c. Watchdog wins; late response discarded; LinkError + backpressure.
  scenario.policy = RecoveryPolicy::LocalSlverr;
  config.txn_watchdog_enabled = true;
  config.txn_watchdog_ns = 100;
  config.link_error_residency_ns = 50;
  config.local_slverr_on_link_error = true;
  config.axi_resp_ready_delay_cycles = 4;
  config.discard_late_responses = true;
  config.target_commit_cycles = 40;
  config.target_response_cycles = 40;
  scenario.issues.push_back(mmio(0, 0, -1, 0, Criticality::SafetyCritical));
  FaultSpec delay;
  delay.trigger = Trigger::Phase;
  delay.phase = Phase::ResponseTransmitting;
  delay.role = FlitRole::Response;
  delay.kind = FaultKind::DelayedFlit;
  delay.extra_delay_ns = 2000;
  scenario.faults.push_back(delay);
  FaultSpec err;
  err.trigger = Trigger::Phase;
  err.phase = Phase::ArchitecturalCommit;
  err.kind = FaultKind::ForcedLinkError;
  scenario.faults.push_back(err);
}

// @test-ids: TEST_FH_CLASSIFIER_DIAG_COMPARE
void setup_fh_classifier_diag_compare(Config& config, Scenario& scenario) {
  // 13. With/without diagnostic evaluation.
  // Tx0: commit then local SLVERR → C stays UNKNOWN (handed).
  // Tx1: LinkError before UCIe handoff → C NOT_COMPLETED only with diag.
  scenario.policy = RecoveryPolicy::LocalSlverr;
  config.local_slverr_on_link_error = true;
  config.expose_bridge_diagnostics = true;
  config.use_diag_in_classifier = true;
  config.link_error_residency_ns = 50;
  scenario.issues.push_back(mmio(0, 0, -1, 0, Criticality::SafetyCritical));
  auto after = corrupt_response(true);
  after.issue_index = 0;
  scenario.faults.push_back(after);
  auto never_handed = mmio(0, 0, -1, 0, Criticality::SafetyCritical);
  never_handed.wait_for_previous = true;
  never_handed.counter_reset = 7;
  scenario.issues.push_back(never_handed);
  FaultSpec pre_tx;
  pre_tx.trigger = Trigger::Phase;
  pre_tx.phase = Phase::AouPacked;
  pre_tx.kind = FaultKind::ForcedLinkError;
  pre_tx.issue_index = 1;
  scenario.faults.push_back(pre_tx);
}

// @test-ids: TEST_FH_DIAG_ACK_LOSS_AFTER_DELIVERY
void setup_fh_diag_ack_loss_after_delivery(Config& config, Scenario& scenario) {
  // Counterexample: request delivered to target, ACK suppressed, commit,
  // then local SLVERR. Missing ACK must NOT yield NOT_COMPLETED for C/D.
  // Use a read so a single request flit can be delivered without waiting on
  // a write-data ACK under single_inflight_slot.
  scenario.policy = RecoveryPolicy::LocalSlverr;
  config.txn_watchdog_enabled = true;
  config.txn_watchdog_ns = 400;
  config.discard_late_responses = true;
  config.expose_bridge_diagnostics = true;
  config.use_diag_in_classifier = true;
  config.master_retry = MasterRetryPolicy::Abort;
  config.single_inflight_slot = false;
  config.target_response_cycles = 100;
  auto rd = mmio(0, 0, -1, 0, Criticality::SafetyCritical);
  rd.op = OpKind::MemoryRead;
  scenario.issues.push_back(rd);
  FaultSpec ack_loss;
  ack_loss.trigger = Trigger::Phase;
  ack_loss.phase = Phase::RemoteReceived;
  ack_loss.kind = FaultKind::AckNakLoss;
  ack_loss.role = FlitRole::Ack;
  ack_loss.persistent = true;  // keep suppressing; missing ACK ≠ non-delivery
  scenario.faults.push_back(ack_loss);
  FaultSpec delay;
  delay.trigger = Trigger::Phase;
  delay.phase = Phase::ResponseTransmitting;
  delay.role = FlitRole::Response;
  delay.kind = FaultKind::DelayedFlit;
  delay.extra_delay_ns = 5000;
  scenario.faults.push_back(delay);
}

// @test-ids: TEST_FH_OBSERVER_HISTORY_COMPARE
void setup_fh_observer_history_compare(Config& config, Scenario& scenario) {
  // 14. Commit vs no-commit under ERR-05; histories compared with and without time.
  scenario.policy = RecoveryPolicy::LocalSlverr;
  config.local_slverr_on_link_error = true;
  config.expose_bridge_diagnostics = true;
  config.use_diag_in_classifier = true;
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

// @test-ids: TEST_FH_SAFE_RETRY_CANCEL_REMOTE
void setup_fh_safe_retry_cancel_remote(Config& config, Scenario& scenario) {
  // 15. Safe retry under instantaneous shared-state cancel (MODEL ASSUMPTION).
  scenario.policy = RecoveryPolicy::LocalSlverr;
  config.local_slverr_on_link_error = true;
  config.cancel_remote_on_local_close = true;
  config.cancel_latency_ns = 0;  // instantaneous — not a wire cancel protocol
  config.expose_bridge_diagnostics = true;
  config.use_diag_in_classifier = true;
  config.master_retry = MasterRetryPolicy::RetryOnlyIfNotCompleted;
  scenario.issues.push_back(mmio(0, 0, -1, 0, Criticality::SafetyCritical));
  scenario.faults.push_back(corrupt_request());
}

// @test-ids: TEST_FH_CANCEL_LATENCY_RACE
void setup_fh_cancel_latency_race(Config& config, Scenario& scenario) {
  // 16. Like timeout-then-remote-commit, but cancel is *requested* on local
  // close with large cancel_latency_ns. Remote still commits — proving that
  // instantaneous shared-state cancel is a MODEL ASSUMPTION.
  scenario.policy = RecoveryPolicy::LocalSlverr;
  config.txn_watchdog_enabled = true;
  config.txn_watchdog_ns = 100;
  config.discard_late_responses = true;
  config.cancel_remote_on_local_close = true;
  config.cancel_latency_ns = 10000;  // effective only long after commit
  config.target_accept_cycles = 80;
  config.target_commit_cycles = 80;
  config.master_retry = MasterRetryPolicy::Abort;
  scenario.issues.push_back(mmio(0, 0, -1, 0, Criticality::SafetyCritical));
}

void check_fh_clean_success(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, txs.size() == 1, "fh_clean_success expected one tx");
  if (!txs.empty()) {
    require(verdict, txs[0].ground.architectural_commit_count == 1, "clean commit != 1");
    require(verdict, txs[0].visible.axi_completed_ok, "clean missing OKAY");
    require(verdict, txs[0].visible.fate_a == Fate::Completed, "clean A != COMPLETED");
    require(verdict, txs[0].proto.state == AxiProtoState::CompletedOk, "proto not COMPLETED_OK");
  }
}

void check_fh_loss_before_accept(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "fh_loss_before_accept missing tx");
  if (!txs.empty()) {
    require(verdict, txs[0].ground.architectural_commit_count == 0, "unexpected commit");
    require(verdict, txs[0].visible.axi_completed_err || !txs[0].visible.axi_completed_ok,
            "expected error or no OKAY");
    // Effect knowledge: A remains UNKNOWN or D may separate; do not force equality.
    require(verdict, txs[0].visible.fate_a != Fate::Completed, "A must not claim COMPLETED");
  }
}

// @test-ids: TEST_FH_COMMIT_THEN_LOCAL_SLVERR
void check_fh_commit_then_local_slverr(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "fh_commit_then_local_slverr missing tx");
  if (!txs.empty()) {
    require(verdict, txs[0].ground.architectural_commit_count == 1, "expected commit=1");
    require(verdict, txs[0].visible.axi_completed_err, "expected local SLVERR");
    require(verdict, txs[0].visible.axi_resp == AxiResp::Slverr, "resp != SLVERR");
    require(verdict, txs[0].visible.axi_resp_source == RespSource::Bridge, "source != BRIDGE");
    require(verdict, txs[0].visible.fate_a == Fate::Unknown,
            "SLVERR must not yield sure effect knowledge");
    require(verdict, txs[0].visible.knowledge_a == EffectKnowledge::Indeterminate,
            "knowledge_a != INDETERMINATE");
    require(verdict, !txs[0].visible.axi_completed_ok, "OKAY must not accompany SLVERR");
  }
}

void check_fh_no_commit_local_slverr(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "fh_no_commit_local_slverr missing tx");
  if (!txs.empty()) {
    require(verdict, txs[0].ground.architectural_commit_count == 0, "expected commit=0");
    require(verdict, txs[0].visible.axi_completed_err || txs[0].visible.classified,
            "expected local close");
    // Critically: SLVERR + commit=0 must NOT force classifier to NOT_COMPLETED
    // unless disposition evidence exists (observer D).
    if (txs[0].visible.axi_completed_err) {
      require(verdict, txs[0].visible.fate_a == Fate::Unknown ||
                          txs[0].visible.fate_a == Fate::NotCompleted,
              "A fate unexpected");
      // False certainty check: A must not say COMPLETED.
      require(verdict, txs[0].visible.fate_a != Fate::Completed, "false COMPLETED");
    }
  }
}

// @test-ids: TEST_FH_WATCHDOG_THEN_LATE_OKAY
void check_fh_watchdog_then_late_okay(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "fh_watchdog_then_late_okay missing tx");
  if (!txs.empty()) {
    require(verdict, txs[0].visible.txn_watchdog_fired ||
                        txs[0].visible.axi_resp_source == RespSource::Watchdog,
            "watchdog did not fire");
    require(verdict, txs[0].visible.axi_completed_err, "expected watchdog SLVERR");
    require(verdict, txs[0].ground.architectural_commit_count == 1, "expected remote commit");
    require(verdict, txs[0].bridge.late_responses_discarded >= 1 || run.late_responses_discarded >= 1,
            "expected WDT-04 late-response discard");
    require(verdict, txs[0].visible.fate_a == Fate::Unknown, "watchdog SLVERR => UNKNOWN effect");
    require(verdict, !txs[0].visible.axi_completed_ok, "late OKAY must not complete AXI");
  }
}

// @test-ids: TEST_FH_TIMEOUT_THEN_REMOTE_COMMIT
void check_fh_timeout_then_remote_commit(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "fh_timeout_then_remote_commit missing tx");
  if (!txs.empty()) {
    require(verdict, txs[0].visible.axi_completed_err, "expected local timeout SLVERR");
    require(verdict, txs[0].visible.axi_resp_source == RespSource::Watchdog, "source != WATCHDOG");
    // Measured under this model: remote commit can still occur after local SLVERR.
    require(verdict, txs[0].ground.architectural_commit_count == 1,
            "expected remote commit after local timeout");
    require(verdict, txs[0].visible.fate_a == Fate::Unknown, "timeout SLVERR => UNKNOWN");
  }
}

// @test-ids: TEST_FH_BLIND_RETRY_AFTER_SLVERR
void check_fh_blind_retry_after_slverr(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "fh_blind_retry_after_slverr missing tx");
  if (!txs.empty()) {
    require(verdict, txs[0].software_retry_count >= 1, "blind retry did not run");
    require(verdict, txs[0].ground.architectural_commit_count >= 2 ||
                        has_flag(verdict, "AT_MOST_ONCE"),
            "expected double commit or AT_MOST_ONCE flag");
  }
}

void check_fh_no_retry_after_slverr(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "fh_no_retry_after_slverr missing tx");
  if (!txs.empty()) {
    require(verdict, txs[0].software_retry_count == 0, "unexpected retry");
    require(verdict, txs[0].visible.axi_completed_err, "expected SLVERR");
    require(verdict, txs[0].ground.architectural_commit_count == 1, "expected single commit");
  }
}

void check_fh_axi_id_reuse_late_resp(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, txs.size() >= 2, "axi id reuse expected >=2 txs");
  if (txs.size() >= 2) {
    require(verdict, txs[0].axi_id == txs[1].axi_id, "AXI IDs were not reused");
    require(verdict, txs[0].bridge.token != txs[1].bridge.token,
            "bridge tokens must differ when AXI IDs reuse");
    // Unique response assignment: any accepted completion must match the
    // open txn's bridge token (not merely "source == Target").
    if (txs[1].visible.axi_completed_ok) {
      require(verdict, txs[1].visible.axi_resp_source == RespSource::Target,
              "second OKAY not from target");
      require(verdict, txs[1].bridge.completing_token_set,
              "second OKAY missing matched bridge token");
      require(verdict, txs[1].bridge.completing_token == txs[1].bridge.token,
              "second OKAY matched wrong bridge token (possible ID-reuse aliasing)");
      require(verdict, txs[1].ground.architectural_commit_count == 1,
              "second OKAY without its own commit");
    }
    // First txn's late response must not complete the second lifecycle.
    require(verdict, txs[0].bridge.late_responses_discarded >= 1 ||
                        run.late_responses_discarded >= 1 ||
                        txs[1].visible.axi_completed_err,
            "expected late-response discard or second local error under ID reuse");
  }
}

void check_fh_multi_outstanding_backpressure(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, txs.size() >= 3, "expected multiple outstanding txs");
  int ok = 0;
  int backpressured = 0;
  for (const auto& tx : txs) {
    if (tx.visible.axi_completed_ok) ++ok;
    if (tx.proto.resp_backpressured) ++backpressured;
  }
  require(verdict, ok == static_cast<int>(txs.size()), "not all multi-outstanding completed");
  require(verdict, backpressured >= 1, "READY backpressure was not exercised");
}

// @test-ids: TEST_FH_READ_BURST_ERROR_COMPLETION
void check_fh_read_burst_error_completion(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "read burst missing tx");
  if (!txs.empty()) {
    require(verdict, txs[0].proto.burst_len == 4, "burst_len != 4");
    require(verdict, txs[0].visible.axi_completed_err || txs[0].visible.classified,
            "read burst not closed");
    if (txs[0].visible.axi_completed_err) {
      require(verdict, txs[0].proto.beats_responded == txs[0].proto.burst_len,
              "remaining read beats not completed");
      require(verdict, txs[0].proto.rlast_seen, "RLAST not recorded");
      require(verdict, txs[0].proto.resp_backpressured, "error response bypassed READY delay");
      require(verdict, txs[0].proto.beat_handshake_count >= txs[0].proto.burst_len,
              "read beats filled without per-beat handshakes");
      require(verdict, txs[0].proto.resp_ready_to_handshake_ns >= 0,
              "missing ready-to-handshake timing");
    }
  }
}

// @test-ids: TEST_FH_RACE_RESP_AFTER_TIMEOUT
void check_fh_race_resp(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "race experiment missing tx");
  if (!txs.empty()) {
    require(verdict, txs[0].visible.classified, "race left txn open");
    require(verdict, !has_flag(verdict, "DUPLICATE_COMPLETION"), "duplicate local response");
    require(verdict, txs[0].visible.axi_completed_err || txs[0].visible.axi_completed_ok ||
                        txs[0].visible.stopped,
            "no terminal AXI outcome");
    require(verdict, txs[0].proto.resp_backpressured || txs[0].visible.stopped,
            "race variant did not exercise READY backpressure");
    if (scenario.experiment == "fh_race_resp_after_timeout") {
      require(verdict, txs[0].visible.txn_watchdog_fired ||
                          txs[0].visible.axi_resp_source == RespSource::Watchdog,
              "after-timeout expected watchdog to win");
      require(verdict, txs[0].visible.axi_completed_err, "after-timeout expected local error");
    }
    if (scenario.experiment == "fh_race_resp_before_timeout") {
      require(verdict, !txs[0].visible.txn_watchdog_fired,
              "before-timeout: watchdog must not win the race");
      require(verdict,
              txs[0].visible.axi_resp_source == RespSource::Target ||
                  txs[0].visible.axi_resp_source == RespSource::Bridge,
              "before-timeout: expected target or bridge completion");
    }
    if (scenario.experiment == "fh_race_resp_simultaneous") {
      // Either local source may win; exactly one completion under backpressure.
      require(verdict, txs[0].visible.axi_completed_err || txs[0].visible.axi_completed_ok,
              "simultaneous race left no AXI completion");
    }
  }
}

// @test-ids: TEST_FH_CLASSIFIER_DIAG_COMPARE
void check_fh_classifier_diag_compare(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, txs.size() >= 2, "diag compare expected commit + never-handed txs");
  if (txs.size() >= 2) {
    require(verdict, txs[0].ground.architectural_commit_count == 1, "tx0 expected commit=1");
    require(verdict, txs[1].ground.architectural_commit_count == 0, "tx1 expected commit=0");
    require(verdict, txs[0].visible.axi_completed_err && txs[1].visible.axi_completed_err,
            "expected SLVERR on both diag-compare txs");
    require(verdict, txs[0].visible.fate_a == Fate::Unknown, "diag must not invent fate for A (tx0)");
    require(verdict, txs[1].visible.fate_a == Fate::Unknown, "diag must not invent fate for A (tx1)");
    // Handed path: diag must not invent NOT_COMPLETED.
    require(verdict, txs[0].visible.fate_c == Fate::Unknown,
            "diag must not claim NOT_COMPLETED after commit-path SLVERR for C");
    // Never handed: only with diag evaluation may C become NOT_COMPLETED.
    require(verdict, !txs[1].visible.handed_to_ucie, "tx1 should never have been handed to UCIe");
    require(verdict, txs[1].visible.fate_c == Fate::NotCompleted,
            "diag rule should yield NOT_COMPLETED for never-handed C");
    require(verdict, txs[1].visible.fate_c_without_diag == Fate::Unknown,
            "without diag evaluation C must remain UNKNOWN for never-handed tx1");
    require(verdict, txs[0].visible.fate_c_without_diag == Fate::Unknown,
            "without diag evaluation C must remain UNKNOWN for tx0");
    require(verdict, txs[1].visible.fate_d == Fate::NotCompleted, "D should be NOT_COMPLETED for tx1");
  }
}

// @test-ids: TEST_FH_DIAG_ACK_LOSS_AFTER_DELIVERY
void check_fh_diag_ack_loss_after_delivery(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "ack-loss counterexample missing tx");
  if (!txs.empty()) {
    require(verdict, txs[0].ground.architectural_commit_count == 1,
            "ack-loss counterexample expected remote commit");
    require(verdict, txs[0].visible.handed_to_ucie, "request should have been handed");
    require(verdict, !txs[0].visible.request_ack, "ACK should be missing/suppressed");
    require(verdict, txs[0].visible.axi_completed_err, "expected local SLVERR");
    // Missing ACK must not invent non-execution for C or D.
    require(verdict, txs[0].visible.fate_c == Fate::Unknown,
            "missing ACK must not yield NOT_COMPLETED for C");
    require(verdict, txs[0].visible.fate_d == Fate::Unknown,
            "missing ACK must not yield NOT_COMPLETED for D");
    require(verdict, txs[0].visible.fate_a == Fate::Unknown, "A must remain UNKNOWN");
    require(verdict, txs[0].visible.diag_missing_ack, "diag_missing_ack should be set");
    require(verdict, !txs[0].visible.diag_never_handed, "diag_never_handed must be false");
  }
}

// @test-ids: TEST_FH_OBSERVER_HISTORY_COMPARE
void check_fh_observer_history_compare(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, txs.size() == 2, "observer history compare expected two txs");
  if (txs.size() < 2) return;
  require(verdict, txs[0].ground.architectural_commit_count == 1, "commit trace commit != 1");
  require(verdict, txs[1].ground.architectural_commit_count == 0, "no-commit trace commit != 0");
  // Fate labels for A/B/C may match (both UNKNOWN) — that is not history equality.
  const bool fate_equal_abc =
      txs[0].visible.fate_a == txs[1].visible.fate_a &&
      txs[0].visible.fate_b == txs[1].visible.fate_b &&
      txs[0].visible.fate_c == txs[1].visible.fate_c;
  verdict.fate_label_collision_abc = fate_equal_abc && txs[0].visible.fate_a == Fate::Unknown;
  verdict.fate_label_collision_d = txs[0].visible.fate_d == txs[1].visible.fate_d;
  // Projected histories must differ for D (disposition / diag); A may match.
  require(verdict, txs[0].observer_trace_a.size() >= 1 && txs[1].observer_trace_a.size() >= 1,
          "missing observer A histories");
  require(verdict, txs[0].observer_trace_d != txs[1].observer_trace_d,
          "observer D histories unexpectedly identical across commit/no-commit");
  // Strip timestamps for event-only equality check on A.
  auto events_only = [](const std::vector<std::string>& rows) {
    std::vector<std::string> out;
    out.reserve(rows.size());
    for (const auto& r : rows) {
      const auto bar = r.find('|');
      out.push_back(bar == std::string::npos ? r : r.substr(bar + 1));
    }
    return out;
  };
  const auto a0 = events_only(txs[0].observer_trace_a);
  const auto a1 = events_only(txs[1].observer_trace_a);
  // A may be observationally equal (both SLVERR codes) — record, don't force.
  require(verdict, !verdict.fate_label_collision_d || a0 != a1 || fate_equal_abc,
          "history compare inconsistent");
  require(verdict, !verdict.fate_label_collision_d,
          "observer D fate should separate commit vs no-commit");
}

// @test-ids: TEST_FH_SAFE_RETRY_CANCEL_REMOTE
void check_fh_safe_retry_cancel_remote(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "safe retry missing tx");
  if (!txs.empty()) {
    // Under instantaneous shared-state cancel (MODEL ASSUMPTION).
    require(verdict, txs[0].bridge.cancel_requested, "cancel was not requested");
    require(verdict, !txs[0].bridge.allow_remote_continue,
            "instant cancel should clear allow_remote_continue");
    require(verdict, txs[0].software_retry_count >= 1, "safe retry did not reissue");
    require(verdict, txs[0].ground.architectural_commit_count == 1, "safe retry commit != 1");
    require(verdict, txs[0].visible.axi_completed_ok, "safe retry final OKAY missing");
    require(verdict, !has_flag(verdict, "FALSE_SAFE_RETRY"), "FALSE_SAFE_RETRY raised");
    require(verdict, !has_flag(verdict, "AT_MOST_ONCE"), "AT_MOST_ONCE raised");
  }
}

// @test-ids: TEST_FH_CANCEL_LATENCY_RACE
void check_fh_cancel_latency_race(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "cancel latency race missing tx");
  if (!txs.empty()) {
    require(verdict, txs[0].bridge.cancel_requested, "cancel should have been requested");
    require(verdict, txs[0].visible.axi_completed_err, "expected local timeout SLVERR");
    // With non-zero cancel latency, remote may still commit after local close.
    require(verdict, txs[0].ground.architectural_commit_count == 1,
            "cancel latency race expected remote commit before cancel effective");
    require(verdict, txs[0].visible.fate_a == Fate::Unknown, "A remains UNKNOWN");
  }
}

}  // namespace

void register_fault_handling(Registry& r) {
  r.add("fh_clean_success", setup_fh_clean_success, check_fh_clean_success);
  r.add("fh_loss_before_accept", setup_fh_loss_before_accept, check_fh_loss_before_accept);
  r.add("fh_commit_then_local_slverr", setup_fh_commit_then_local_slverr, check_fh_commit_then_local_slverr);
  r.add("fh_no_commit_local_slverr", setup_fh_no_commit_local_slverr, check_fh_no_commit_local_slverr);
  r.add("fh_watchdog_then_late_okay", setup_fh_watchdog_then_late_okay, check_fh_watchdog_then_late_okay);
  r.add("fh_timeout_then_remote_commit", setup_fh_timeout_then_remote_commit, check_fh_timeout_then_remote_commit);
  r.add("fh_blind_retry_after_slverr", setup_fh_blind_retry_after_slverr, check_fh_blind_retry_after_slverr);
  r.add("fh_no_retry_after_slverr", setup_fh_no_retry_after_slverr, check_fh_no_retry_after_slverr);
  r.add("fh_axi_id_reuse_late_resp", setup_fh_axi_id_reuse_late_resp, check_fh_axi_id_reuse_late_resp);
  r.add("fh_multi_outstanding_backpressure", setup_fh_multi_outstanding_backpressure, check_fh_multi_outstanding_backpressure);
  r.add("fh_read_burst_error_completion", setup_fh_read_burst_error_completion, check_fh_read_burst_error_completion);
  r.add("fh_race_resp_before_timeout", setup_fh_race_resp_before_timeout, check_fh_race_resp);
  r.add("fh_race_resp_simultaneous", setup_fh_race_resp_simultaneous, check_fh_race_resp);
  r.add("fh_race_resp_after_timeout", setup_fh_race_resp_after_timeout, check_fh_race_resp);
  r.alias("fh_race_resp_timeout_linkerror", "fh_race_resp_after_timeout");
  r.add("fh_classifier_diag_compare", setup_fh_classifier_diag_compare, check_fh_classifier_diag_compare);
  r.add("fh_diag_ack_loss_after_delivery", setup_fh_diag_ack_loss_after_delivery, check_fh_diag_ack_loss_after_delivery);
  r.add("fh_observer_history_compare", setup_fh_observer_history_compare, check_fh_observer_history_compare);
  r.add("fh_safe_retry_cancel_remote", setup_fh_safe_retry_cancel_remote, check_fh_safe_retry_cancel_remote);
  r.add("fh_cancel_latency_race", setup_fh_cancel_latency_race, check_fh_cancel_latency_race);
}

}  // namespace ucie::experiments
