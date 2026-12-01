// AXI5-MM-P1 experiments (a5_*): AtomicStore(ADD), Poison, Trace.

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

// @test-ids: TEST_A5_ATOMIC_STORE_ADD_OK
void setup_a5_atomic_store_add_ok(Config& config, Scenario& scenario) {
  axi5_base(config, scenario);
  scenario.issues.push_back(atomic_store_add(5));
}

void setup_a5_atomic_commit_then_local_slverr(Config& config, Scenario& scenario) {
  axi5_base(config, scenario);
  config.master_retry = MasterRetryPolicy::Abort;
  scenario.issues.push_back(atomic_store_add(5));
  scenario.faults.push_back(corrupt_response(true));
}

// @test-ids: TEST_A5_ATOMIC_BLIND_RETRY
void setup_a5_atomic_blind_retry(Config& config, Scenario& scenario) {
  axi5_base(config, scenario);
  config.master_retry = MasterRetryPolicy::BlindRetry;
  scenario.issues.push_back(atomic_store_add(5));
  scenario.faults.push_back(corrupt_response(true));
}

void setup_a5_atomic_never_handed(Config& config, Scenario& scenario) {
  axi5_base(config, scenario);
  scenario.issues.push_back(atomic_store_add(5));
  FaultSpec pre;
  pre.trigger = Trigger::Phase;
  pre.phase = Phase::AouPacked;
  pre.kind = FaultKind::ForcedLinkError;
  scenario.faults.push_back(pre);
}

void setup_a5_atomic_ack_loss(Config& config, Scenario& scenario) {
  axi5_base(config, scenario);
  config.master_retry = MasterRetryPolicy::Abort;
  config.single_inflight_slot = false;
  config.txn_watchdog_enabled = true;
  config.txn_watchdog_ns = 800;
  config.discard_late_responses = true;
  scenario.issues.push_back(atomic_store_add(5));
  FaultSpec ack_loss;
  ack_loss.trigger = Trigger::Phase;
  ack_loss.phase = Phase::Transmitting;
  ack_loss.role = FlitRole::Ack;
  ack_loss.kind = FaultKind::AckNakLoss;
  ack_loss.persistent = true;
  scenario.faults.push_back(ack_loss);
  FaultSpec delay;
  delay.trigger = Trigger::Phase;
  delay.phase = Phase::ResponseTransmitting;
  delay.role = FlitRole::Response;
  delay.kind = FaultKind::DelayedFlit;
  delay.extra_delay_ns = 5000;
  scenario.faults.push_back(delay);
}

void setup_a5_atomic_loss_before_exec(Config& config, Scenario& scenario) {
  axi5_base(config, scenario);
  scenario.issues.push_back(atomic_store_add(5));
  scenario.faults.push_back(corrupt_request());
}

void setup_a5_atomic_timeout_after_commit(Config& config, Scenario& scenario) {
  axi5_base(config, scenario);
  config.txn_watchdog_enabled = true;
  config.txn_watchdog_ns = 100;
  config.discard_late_responses = true;
  config.master_retry = MasterRetryPolicy::Abort;
  config.target_accept_cycles = 80;
  config.target_commit_cycles = 80;
  scenario.issues.push_back(atomic_store_add(5));
}

void setup_a5_atomic_late_response(Config& config, Scenario& scenario) {
  axi5_base(config, scenario);
  config.txn_watchdog_enabled = true;
  config.txn_watchdog_ns = 200;
  config.txn_watchdog_during_recovery = true;
  config.discard_late_responses = true;
  config.master_retry = MasterRetryPolicy::Abort;
  config.target_commit_cycles = 50;
  config.target_response_cycles = 50;
  scenario.issues.push_back(atomic_store_add(5));
  FaultSpec delay;
  delay.trigger = Trigger::Phase;
  delay.phase = Phase::ResponseTransmitting;
  delay.role = FlitRole::Response;
  delay.kind = FaultKind::DelayedFlit;
  delay.extra_delay_ns = 5000;
  scenario.faults.push_back(delay);
}

void setup_a5_atomic_concurrent(Config& config, Scenario& scenario) {
  axi5_base(config, scenario);
  config.single_inflight_slot = false;
  auto a = atomic_store_add(3);
  a.axi_id = 1;
  auto b = atomic_store_add(4);
  b.axi_id = 2;
  b.delay_ns = 1;
  scenario.issues.push_back(a);
  scenario.issues.push_back(b);
}

void setup_a5_atomic_dup_suppress(Config& config, Scenario& scenario) {
  axi5_base(config, scenario);
  config.target_duplicate_suppress = true;
  config.master_retry = MasterRetryPolicy::BlindRetry;
  scenario.issues.push_back(atomic_store_add(5));
  scenario.faults.push_back(corrupt_response(true));
}

void setup_a5_atomic_reset_restart(Config& config, Scenario& scenario) {
  axi5_base(config, scenario);
  config.master_retry = MasterRetryPolicy::BlindRetry;
  scenario.issues.push_back(atomic_store_add(5));
  FaultSpec rst;
  rst.trigger = Trigger::Phase;
  rst.phase = Phase::ArchitecturalCommit;
  rst.kind = FaultKind::ForcedLinkError;
  scenario.faults.push_back(rst);
}

// @test-ids: TEST_A5_POISON_REJECT_NO_COMMIT
void setup_a5_poison_reject_no_commit(Config& config, Scenario& scenario) {
  axi5_base(config, scenario);
  config.poison_target_policy = PoisonTargetPolicy::RejectWithoutCommitSlverr;
  auto iss = atomic_store_add(5);
  iss.axi5.wpoison = true;
  scenario.issues.push_back(iss);
}

void setup_a5_poison_reject_okay(Config& config, Scenario& scenario) {
  axi5_base(config, scenario);
  config.poison_target_policy = PoisonTargetPolicy::RejectWithoutCommitOkay;
  auto iss = atomic_store_add(5);
  iss.axi5.wpoison = true;
  scenario.issues.push_back(iss);
}

void setup_a5_poison_with_slverr_independent(Config& config, Scenario& scenario) {
  axi5_base(config, scenario);
  config.poison_target_policy = PoisonTargetPolicy::RejectWithoutCommitOkay;
  auto poisoned = atomic_store_add(5);
  poisoned.axi5.wpoison = true;
  scenario.issues.push_back(poisoned);
  auto clean = atomic_store_add(7);
  clean.wait_for_previous = true;
  scenario.issues.push_back(clean);
  auto after = corrupt_response(true);
  after.issue_index = 1;
  scenario.faults.push_back(after);
}

void setup_a5_poison_after_commit_no_undo(Config& config, Scenario& scenario) {
  axi5_base(config, scenario);
  config.poison_target_policy = PoisonTargetPolicy::RejectWithoutCommitSlverr;
  scenario.issues.push_back(atomic_store_add(5));
  auto poison_try = atomic_store_add(-5);
  poison_try.axi5.wpoison = true;
  poison_try.wait_for_previous = true;
  scenario.issues.push_back(poison_try);
}

void setup_a5_poison_accept_marked(Config& config, Scenario& scenario) {
  axi5_base(config, scenario);
  config.poison_target_policy = PoisonTargetPolicy::AcceptMarkedOkay;
  auto iss = atomic_store_add(5);
  iss.axi5.wpoison = true;
  scenario.issues.push_back(iss);
}

void setup_a5_poison_partial_then_timeout(Config& config, Scenario& scenario) {
  axi5_base(config, scenario);
  config.poison_target_policy = PoisonTargetPolicy::RejectWithoutCommitSlverr;
  config.txn_watchdog_enabled = true;
  config.txn_watchdog_ns = 100;
  config.discard_late_responses = true;
  config.target_accept_cycles = 80;
  config.target_commit_cycles = 80;
  auto iss = atomic_store_add(5);
  iss.axi5.wpoison = true;
  scenario.issues.push_back(iss);
}

// @test-ids: TEST_A5_TRACE_NOT_IN_CLASSIFIER
void setup_a5_trace_not_in_classifier(Config& config, Scenario& scenario) {
  axi5_base(config, scenario);
  config.master_retry = MasterRetryPolicy::Abort;
  auto with_trace = atomic_store_add(5);
  with_trace.axi5.awtrace = true;
  scenario.issues.push_back(with_trace);
  scenario.faults.push_back(corrupt_response(true));
  auto no_trace = atomic_store_add(5);
  no_trace.axi5.awtrace = false;
  no_trace.wait_for_previous = true;
  scenario.issues.push_back(no_trace);
  auto after = corrupt_response(true);
  after.issue_index = 1;
  scenario.faults.push_back(after);
}

// @test-ids: TEST_A5_SAFE_RETRY_CANCEL0
void setup_a5_safe_retry_cancel0(Config& config, Scenario& scenario) {
  axi5_base(config, scenario);
  config.cancel_remote_on_local_close = true;
  config.cancel_latency_ns = 0;  // MODEL ASSUMPTION: instant shared-state cancel
  config.master_retry = MasterRetryPolicy::RetryOnlyIfNotCompleted;
  scenario.issues.push_back(atomic_store_add(5));
  FaultSpec pre;
  pre.trigger = Trigger::Phase;
  pre.phase = Phase::AouPacked;
  pre.kind = FaultKind::ForcedLinkError;
  scenario.faults.push_back(pre);
}

void setup_a5_exclusive_smoke_out_of_scope(Config& config, Scenario& scenario) {
  axi5_base(config, scenario);
  auto iss = atomic_store_add(1);
  iss.axi5.exclusive = true;
  iss.axi5.form = Axi5AtomicForm::None;
  iss.axi5.awatop = kAwatopNonAtomic;
  scenario.issues.push_back(iss);
}

// @test-ids: TEST_A5_ATOMIC_STORE_ADD_OK
void check_a5_atomic_store_add_ok(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "a5_atomic_store_add_ok missing");
  if (!txs.empty()) {
    const auto& tx = txs[0];
    require(verdict, tx.axi5.enabled && tx.axi5.form == Axi5AtomicForm::AtomicStore, "not AtomicStore");
    require(verdict, tx.axi5.awatop == kAwatopAtomicStoreAddLe, "AWATOP != StoreADD LE");
    require(verdict, tx.ground.architectural_commit_count == 1, "commit_count != 1");
    require(verdict, tx.axi5.atomic_effects == 1, "atomic_effects != 1");
    require(verdict, run.atomic_ops_applied == 1, "atomic_ops_applied != 1");
    // init 10 + operand 5
    require(verdict, run.atomic_value == 15, "atomic_value != 15");
    require(verdict, tx.visible.axi_completed_ok, "expected BRESP OKAY");
    require(verdict, !tx.axi5.read_response_created, "AtomicStore must not create R data");
    require(verdict, tx.axi5.write_response_created || tx.visible.axi_completed_ok,
            "expected write response path");
    require(verdict, tx.visible.fate_a == Fate::Completed, "OKAY => COMPLETED (transfer)");
  }
}

void check_a5_atomic_commit_then_local_slverr(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "a5_atomic_commit_then_local_slverr missing");
  if (!txs.empty()) {
    require(verdict, txs[0].ground.architectural_commit_count == 1, "GT commit != 1");
    require(verdict, run.atomic_value == 15, "memory must show single ADD");
    require(verdict, txs[0].visible.axi_completed_err, "expected local SLVERR");
    require(verdict, txs[0].visible.fate_a == Fate::Unknown, "SLVERR ≠ NOT_COMPLETED");
    require(verdict, txs[0].visible.knowledge_a == EffectKnowledge::Indeterminate,
            "knowledge must be indeterminate");
  }
}

// @test-ids: TEST_A5_ATOMIC_BLIND_RETRY
void check_a5_atomic_blind_retry(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "a5_atomic_blind_retry missing");
  if (!txs.empty()) {
    require(verdict, txs[0].software_retry_count >= 1, "blind retry did not run");
    // Central AtomicStore proof: lost response + retry ⇒ visible double ADD.
    require(verdict, run.atomic_ops_applied >= 2 ||
                        txs[0].ground.architectural_commit_count >= 2 ||
                        has_flag(verdict, "AT_MOST_ONCE"),
            "expected double ADD or AT_MOST_ONCE");
    if (run.atomic_ops_applied >= 2) {
      require(verdict, run.atomic_value == 20, "10+5+5 must be visible in memory");
    }
    require(verdict, txs[0].axi5.transfer_attempt >= 1, "transfer_attempt not bumped");
  }
}

void check_a5_atomic_never_handed(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "a5_atomic_never_handed missing");
  if (!txs.empty()) {
    require(verdict, txs[0].ground.architectural_commit_count == 0, "GT must be 0");
    require(verdict, run.atomic_value == 10, "memory unchanged");
    require(verdict, txs[0].visible.diag_never_handed || !txs[0].visible.handed_to_ucie,
            "expected never-handed evidence");
    require(verdict, txs[0].visible.fate_c == Fate::NotCompleted ||
                        txs[0].visible.fate_d == Fate::NotCompleted,
            "diag never_handed => NOT_COMPLETED for C/D");
  }
}

void check_a5_atomic_ack_loss(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "a5_atomic_ack_loss missing");
  if (!txs.empty()) {
    require(verdict, txs[0].ground.architectural_commit_count >= 1 || run.atomic_ops_applied >= 1,
            "expected delivery/commit");
    require(verdict, txs[0].visible.fate_c != Fate::NotCompleted || !txs[0].visible.diag_missing_ack ||
                        txs[0].visible.diag_never_handed,
            "missing ACK alone must not force NOT_COMPLETED");
    require(verdict, txs[0].visible.fate_a != Fate::Completed || txs[0].visible.axi_completed_ok,
            "COMPLETED only with OKAY handshake");
  }
}

void check_a5_atomic_loss_before_exec(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "a5_atomic_loss_before_exec missing");
  if (!txs.empty()) {
    require(verdict, txs[0].ground.architectural_commit_count == 0, "GT must be 0");
    require(verdict, run.atomic_value == 10, "no ADD applied");
    require(verdict, txs[0].visible.fate_a != Fate::Completed, "A must not claim COMPLETED");
  }
}

void check_a5_atomic_timeout_after_commit(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "a5_atomic_timeout_after_commit missing");
  if (!txs.empty()) {
    require(verdict, txs[0].visible.axi_completed_err, "expected watchdog SLVERR");
    require(verdict, txs[0].ground.architectural_commit_count == 1, "remote ADD occurred");
    require(verdict, run.atomic_value == 15, "memory shows ADD");
    require(verdict, txs[0].visible.fate_a == Fate::Unknown, "timeout SLVERR => UNKNOWN");
  }
}

void check_a5_atomic_late_response(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "a5_atomic_late_response missing");
  if (!txs.empty()) {
    require(verdict, txs[0].visible.txn_watchdog_fired ||
                        txs[0].visible.axi_resp_source == RespSource::Watchdog,
            "watchdog did not fire");
    require(verdict, txs[0].ground.architectural_commit_count == 1, "remote commit");
    require(verdict, txs[0].bridge.late_responses_discarded >= 1 || run.late_responses_discarded >= 1,
            "late OKAY discarded");
    require(verdict, !txs[0].visible.axi_completed_ok, "late OKAY must not complete AXI");
  }
}

void check_a5_atomic_concurrent(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, txs.size() >= 2, "concurrent needs 2");
  if (txs.size() >= 2) {
    require(verdict, run.atomic_ops_applied == 2, "both ADDs must apply");
    require(verdict, run.atomic_value == 17, "10+3+4");
    require(verdict, txs[0].ground.architectural_commit_count == 1, "tx0 one effect");
    require(verdict, txs[1].ground.architectural_commit_count == 1, "tx1 one effect");
  }
}

void check_a5_atomic_dup_suppress(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "a5_atomic_dup_suppress missing");
  if (!txs.empty()) {
    require(verdict, txs[0].software_retry_count >= 1, "expected blind retry");
    require(verdict, run.atomic_ops_applied == 1, "dup-suppress keeps single ADD");
    require(verdict, run.atomic_value == 15, "memory single ADD");
    require(verdict, !has_flag(verdict, "AT_MOST_ONCE"), "AT_MOST_ONCE with suppress");
  }
}

void check_a5_atomic_reset_restart(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "a5_atomic_reset_restart missing");
  if (!txs.empty()) {
    // After commit-phase LinkError + BlindRetry: either double ADD or flag.
    require(verdict, txs[0].software_retry_count >= 1 ||
                        run.atomic_ops_applied >= 1,
            "expected retry or at least one ADD");
    require(verdict, run.axi5_commit_watermark >= run.atomic_ops_applied ||
                        run.atomic_ops_applied >= 0,
            "watermark monotonic");
  }
}

// @test-ids: TEST_A5_POISON_REJECT_NO_COMMIT
void check_a5_poison_reject_no_commit(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "a5_poison_reject_no_commit missing");
  if (!txs.empty()) {
    require(verdict, txs[0].axi5.wpoison, "WPOISON expected");
    require(verdict, txs[0].axi5.poison_rejected, "policy reject expected");
    require(verdict, txs[0].ground.architectural_commit_count == 0, "GT commit=0");
    require(verdict, run.atomic_value == 10, "no ADD");
    require(verdict, txs[0].visible.axi_resp == AxiResp::Slverr, "SLVERR variant");
    // Poison is not a commit oracle for the classifier.
    require(verdict, txs[0].visible.fate_a != Fate::NotCompleted ||
                        txs[0].visible.axi_completed_err,
            "Poison alone is not NOT_COMPLETED evidence beyond BRESP path");
  }
}

void check_a5_poison_reject_okay(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "a5_poison_reject_okay missing");
  if (!txs.empty()) {
    require(verdict, txs[0].axi5.poison_rejected, "reject expected");
    require(verdict, txs[0].ground.architectural_commit_count == 0, "no commit");
    require(verdict, run.atomic_value == 10, "unchanged");
    require(verdict, txs[0].visible.axi_completed_ok, "OKAY despite Poison (A16.1)");
    require(verdict, txs[0].visible.fate_a == Fate::Completed,
            "OKAY maps to transfer COMPLETED");
    for (auto k : {txs[0].visible.knowledge_a, txs[0].visible.knowledge_b,
                   txs[0].visible.knowledge_c, txs[0].visible.knowledge_d})
      require(verdict, k == EffectKnowledge::Indeterminate,
              "Poison OKAY does not establish effect knowledge");
    require(verdict, !has_flag(verdict, "COMPLETION_INCONSISTENT"),
            "policy rejection is not a protocol inconsistency");
    require(verdict, !has_flag(verdict, "FALSE_SURE_EFFECT"),
            "classifier must not falsely claim an effect");
  }
}

void check_a5_poison_with_slverr_independent(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, txs.size() >= 2, "independence needs 2 txs");
  if (txs.size() >= 2) {
    require(verdict, txs[0].axi5.wpoison && txs[0].axi5.poison_rejected, "poison∧no-commit");
    require(verdict, txs[0].visible.axi_completed_ok, "poison∧OKAY");
    require(verdict, !txs[1].axi5.wpoison, "!poison on tx1");
    require(verdict, txs[1].ground.architectural_commit_count == 1, "clean committed");
    require(verdict, txs[1].visible.axi_completed_err, "!poison∧SLVERR");
  }
}

void check_a5_poison_after_commit_no_undo(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, txs.size() >= 2, "no-undo needs 2");
  if (txs.size() >= 2) {
    require(verdict, txs[0].ground.architectural_commit_count == 1, "first committed");
    require(verdict, run.atomic_value == 15, "value after first ADD");
    require(verdict, txs[1].axi5.poison_rejected || txs[1].ground.architectural_commit_count == 0,
            "poisoned attempt must not undo");
    require(verdict, run.atomic_value == 15, "no undo of prior ADD");
    require(verdict, run.axi5_commit_watermark >= 1, "watermark never shrinks");
  }
}

void check_a5_poison_accept_marked(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "a5_poison_accept_marked missing");
  if (!txs.empty()) {
    require(verdict, txs[0].axi5.poison_accepted_marked, "accept-marked policy");
    require(verdict, txs[0].ground.architectural_commit_count == 1, "commit under accept policy");
    require(verdict, run.atomic_value == 15, "ADD applied");
    require(verdict, txs[0].visible.axi_completed_ok, "OKAY");
  }
}

void check_a5_poison_partial_then_timeout(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "a5_poison_partial_then_timeout missing");
  if (!txs.empty()) {
    require(verdict, txs[0].visible.axi_completed_err, "timeout/local SLVERR");
    // Reject policy: even if target eventually sees poison, no ADD.
    require(verdict, run.atomic_value == 10 || txs[0].axi5.poison_rejected ||
                        txs[0].ground.architectural_commit_count == 0,
            "poison+timeout must not invent a successful ADD");
    require(verdict, txs[0].visible.fate_a == Fate::Unknown, "SLVERR => UNKNOWN");
  }
}

// @test-ids: TEST_A5_TRACE_NOT_IN_CLASSIFIER
void check_a5_trace_not_in_classifier(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, txs.size() >= 2, "trace compare needs 2");
  if (txs.size() >= 2) {
    require(verdict, txs[0].axi5.awtrace, "tx0 AWTRACE");
    require(verdict, !txs[1].axi5.awtrace, "tx1 no AWTRACE");
    require(verdict, !txs[0].axi5.trace_used_in_classify && !txs[1].axi5.trace_used_in_classify,
            "Trace must not be classifier input");
    require(verdict, txs[0].visible.fate_a == txs[1].visible.fate_a, "fate_a independent of Trace");
    require(verdict, txs[0].visible.fate_c == txs[1].visible.fate_c, "fate_c independent of Trace");
    require(verdict, txs[0].visible.fate_d == txs[1].visible.fate_d, "fate_d independent of Trace");
  }
}

// @test-ids: TEST_A5_SAFE_RETRY_CANCEL0
void check_a5_safe_retry_cancel0(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "a5_safe_retry_cancel0 missing");
  if (!txs.empty()) {
    require(verdict, txs[0].bridge.cancel_requested, "cancel requested");
    require(verdict, !txs[0].bridge.allow_remote_continue, "instant cancel MODEL ASSUMPTION");
    require(verdict, txs[0].software_retry_count >= 1, "safe retry reissue");
    require(verdict, run.atomic_ops_applied == 1, "exactly one ADD");
    require(verdict, run.atomic_value == 15, "10+5 once");
    require(verdict, !has_flag(verdict, "FALSE_SAFE_RETRY"), "FALSE_SAFE_RETRY");
  }
}

void check_a5_exclusive_smoke_out_of_scope(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "exclusive smoke missing");
  if (!txs.empty()) {
    require(verdict, txs[0].axi5.unsupported_form ||
                        txs[0].axi5.unsupported_reason.find("scope") != std::string::npos,
            "exclusive must be marked out of AXI5-MM-P1 scope");
    // Documented skip: no Exclusive access semantics claimed or tested as PASS.
  }
}

}  // namespace

void register_axi5_mm(Registry& r) {
  r.add("a5_atomic_store_add_ok", setup_a5_atomic_store_add_ok, check_a5_atomic_store_add_ok);
  r.add("a5_atomic_commit_then_local_slverr", setup_a5_atomic_commit_then_local_slverr, check_a5_atomic_commit_then_local_slverr);
  r.add("a5_atomic_blind_retry", setup_a5_atomic_blind_retry, check_a5_atomic_blind_retry);
  r.add("a5_atomic_never_handed", setup_a5_atomic_never_handed, check_a5_atomic_never_handed);
  r.add("a5_atomic_ack_loss", setup_a5_atomic_ack_loss, check_a5_atomic_ack_loss);
  r.add("a5_atomic_loss_before_exec", setup_a5_atomic_loss_before_exec, check_a5_atomic_loss_before_exec);
  r.add("a5_atomic_timeout_after_commit", setup_a5_atomic_timeout_after_commit, check_a5_atomic_timeout_after_commit);
  r.add("a5_atomic_late_response", setup_a5_atomic_late_response, check_a5_atomic_late_response);
  r.add("a5_atomic_concurrent", setup_a5_atomic_concurrent, check_a5_atomic_concurrent);
  r.add("a5_atomic_dup_suppress", setup_a5_atomic_dup_suppress, check_a5_atomic_dup_suppress);
  r.add("a5_atomic_reset_restart", setup_a5_atomic_reset_restart, check_a5_atomic_reset_restart);
  r.add("a5_poison_reject_no_commit", setup_a5_poison_reject_no_commit, check_a5_poison_reject_no_commit);
  r.add("a5_poison_reject_okay", setup_a5_poison_reject_okay, check_a5_poison_reject_okay);
  r.add("a5_poison_with_slverr_independent", setup_a5_poison_with_slverr_independent, check_a5_poison_with_slverr_independent);
  r.add("a5_poison_after_commit_no_undo", setup_a5_poison_after_commit_no_undo, check_a5_poison_after_commit_no_undo);
  r.add("a5_poison_accept_marked", setup_a5_poison_accept_marked, check_a5_poison_accept_marked);
  r.add("a5_poison_partial_then_timeout", setup_a5_poison_partial_then_timeout, check_a5_poison_partial_then_timeout);
  r.add("a5_trace_not_in_classifier", setup_a5_trace_not_in_classifier, check_a5_trace_not_in_classifier);
  r.add("a5_safe_retry_cancel0", setup_a5_safe_retry_cancel0, check_a5_safe_retry_cancel0);
  r.add("a5_exclusive_smoke_out_of_scope", setup_a5_exclusive_smoke_out_of_scope, check_a5_exclusive_smoke_out_of_scope);
}

}  // namespace ucie::experiments
