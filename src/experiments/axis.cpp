// AXIS-P1 stream experiments (ax_*).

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

// @test-ids: TEST_AX_CLEAN_PACKET_IMM
void setup_ax_clean_packet_imm(Config& config, Scenario& scenario) {
  axis_base(config, scenario);
  scenario.issues.push_back(axis_pkt(AxisSinkKind::Imm, 4));
}

// @test-ids: TEST_AX_CLEAN_PACKET_PKT
void setup_ax_clean_packet_pkt(Config& config, Scenario& scenario) {
  axis_base(config, scenario);
  scenario.issues.push_back(axis_pkt(AxisSinkKind::Pkt, 4));
}

// @test-ids: TEST_AX_LOSS_MID_PACKET_IMM
void setup_ax_loss_mid_packet_imm(Config& config, Scenario& scenario) {
  axis_base(config, scenario);
  config.link_error_residency_ns = 50;
  // Force in-order segment delivery so later beats are still open when
  // LinkError becomes destructive after the first IMM effect.
  config.single_inflight_slot = true;
  scenario.issues.push_back(axis_pkt(AxisSinkKind::Imm, 4));
  // After the first IMM architectural effect, force LinkError so later beats
  // cannot complete — yields a measurable partial effect (GT∈{1..3}).
  FaultSpec mid;
  mid.trigger = Trigger::Phase;
  mid.phase = Phase::ArchitecturalCommit;
  mid.kind = FaultKind::ForcedLinkError;
  scenario.faults.push_back(mid);
}

// @test-ids: TEST_AX_LOSS_MID_PACKET_PKT
void setup_ax_loss_mid_packet_pkt(Config& config, Scenario& scenario) {
  axis_base(config, scenario);
  config.link_error_residency_ns = 50;
  scenario.issues.push_back(axis_pkt(AxisSinkKind::Pkt, 4));
  // Kill the link after first remote reception — packet never completes,
  // so SINK-PKT must not apply an application effect.
  FaultSpec mid;
  mid.trigger = Trigger::Phase;
  mid.phase = Phase::RemoteReceived;
  mid.kind = FaultKind::ForcedLinkError;
  scenario.faults.push_back(mid);
}

// @test-ids: TEST_AX_LOSS_BEFORE_FIRST_IMM
void setup_ax_loss_before_first(Config& config, Scenario& scenario) {
  axis_base(config, scenario);
  config.link_error_residency_ns = 50;
  auto iss = axis_pkt(scenario.experiment == "ax_loss_before_first_imm" ? AxisSinkKind::Imm
                                                                     : AxisSinkKind::Pkt,
                      4);
  scenario.issues.push_back(iss);
  // Fire as soon as AXIS acceptance begins, before any StreamSegment TX.
  FaultSpec pre;
  pre.trigger = Trigger::Phase;
  pre.phase = Phase::AxiAccepted;
  pre.kind = FaultKind::ForcedLinkError;
  scenario.faults.push_back(pre);
}

void setup_ax_tlast_local_remote_loss(Config& config, Scenario& scenario) {
  axis_base(config, scenario);
  config.link_error_residency_ns = 50;
  scenario.issues.push_back(axis_pkt(AxisSinkKind::Pkt, 4));
  FaultSpec drop_last;
  drop_last.trigger = Trigger::Phase;
  drop_last.phase = Phase::Transmitting;
  drop_last.role = FlitRole::StreamSegment;
  drop_last.kind = FaultKind::DroppedFlit;
  scenario.faults.push_back(drop_last);
  FaultSpec corrupt;
  corrupt.trigger = Trigger::Phase;
  corrupt.phase = Phase::QueuedForLink;
  corrupt.role = FlitRole::StreamSegment;
  corrupt.kind = FaultKind::RepeatedCorruption;
  corrupt.persistent = true;
  corrupt.fail_retrain = true;
  scenario.faults.push_back(corrupt);
}

void setup_ax_imm_partial_then_blind_retry(Config& config, Scenario& scenario) {
  axis_base(config, scenario);
  config.link_error_residency_ns = 50;
  config.master_retry = MasterRetryPolicy::BlindRetry;
  scenario.issues.push_back(axis_pkt(AxisSinkKind::Imm, 4));
  scenario.faults.push_back(corrupt_stream_after_beat(2));
}

void setup_ax_pkt_commit_then_local_timeout(Config& config, Scenario& scenario) {
  axis_base(config, scenario);
  config.txn_watchdog_enabled = true;
  config.txn_watchdog_ns = 80;
  config.axis_settle_grace_ns = 20000;
  config.axis_sink_process_start_cycles = 1;
  config.axis_sink_effect_cycles = 1;
  config.target_accept_cycles = 1;
  config.target_commit_cycles = 1;
  // Delay nothing on request path; stretch settle so remote PKT commits,
  // then local watchdog/settle without App-ACK leaves initiator indeterminate.
  scenario.issues.push_back(axis_pkt(AxisSinkKind::Pkt, 2));
}

// @test-ids: TEST_AX_ACK_LOSS_AFTER_DELIVERY
void setup_ax_ack_loss_after_delivery(Config& config, Scenario& scenario) {
  axis_base(config, scenario);
  config.txn_watchdog_enabled = true;
  config.txn_watchdog_ns = 2000;
  config.axis_settle_grace_ns = 5000;
  config.single_inflight_slot = false;
  scenario.issues.push_back(axis_pkt(AxisSinkKind::Imm, 2));
  FaultSpec ack_loss;
  ack_loss.trigger = Trigger::Phase;
  ack_loss.phase = Phase::RemoteReceived;
  ack_loss.kind = FaultKind::AckNakLoss;
  ack_loss.role = FlitRole::Ack;
  ack_loss.persistent = true;
  scenario.faults.push_back(ack_loss);
}

void setup_ax_observer_timed_vs_seq(Config& config, Scenario& scenario) {
  axis_base(config, scenario);
  config.link_error_residency_ns = 50;
  auto ok = axis_pkt(AxisSinkKind::Imm, 2);
  scenario.issues.push_back(ok);
  auto lost = axis_pkt(AxisSinkKind::Imm, 2);
  lost.wait_for_previous = true;
  lost.counter_reset = 7;
  scenario.issues.push_back(lost);
  FaultSpec after;
  after.trigger = Trigger::Phase;
  after.phase = Phase::ArchitecturalCommit;
  after.kind = FaultKind::ForcedLinkError;
  after.issue_index = 0;
  scenario.faults.push_back(after);
  FaultSpec before;
  before.trigger = Trigger::Phase;
  before.phase = Phase::AouPacked;
  before.kind = FaultKind::ForcedLinkError;
  before.issue_index = 1;
  scenario.faults.push_back(before);
}

// @test-ids: TEST_AX_SAFE_RETRY_CANCEL0
void setup_ax_safe_retry_cancel0(Config& config, Scenario& scenario) {
  axis_base(config, scenario);
  config.link_error_residency_ns = 50;
  config.cancel_remote_on_local_close = true;
  config.cancel_latency_ns = 0;
  config.master_retry = MasterRetryPolicy::RetryOnlyIfNotCompleted;
  scenario.issues.push_back(axis_pkt(AxisSinkKind::Pkt, 2));
  FaultSpec pre;
  pre.trigger = Trigger::Phase;
  pre.phase = Phase::AouPacked;
  pre.kind = FaultKind::ForcedLinkError;
  scenario.faults.push_back(pre);
}

void setup_ax_cancel_latency_race(Config& config, Scenario& scenario) {
  axis_base(config, scenario);
  config.txn_watchdog_enabled = true;
  config.txn_watchdog_ns = 50;
  config.cancel_remote_on_local_close = true;
  config.cancel_latency_ns = 10000;  // MODEL: cancel too late to stop remote
  config.target_accept_cycles = 80;
  config.target_commit_cycles = 80;
  config.axis_sink_process_start_cycles = 40;
  config.axis_sink_effect_cycles = 40;
  // Long grace so settle does not win before watchdog abort.
  config.axis_settle_grace_ns = 20000;
  scenario.issues.push_back(axis_pkt(AxisSinkKind::Pkt, 2));
}

// @test-ids: TEST_AX_BACKPRESSURE_TREADY
void setup_ax_backpressure_tready(Config& config, Scenario& scenario) {
  axis_base(config, scenario);
  config.axis_tready_delay_cycles = 8;
  config.axis_tvalid_lead_cycles = 2;
  scenario.issues.push_back(axis_pkt(AxisSinkKind::Imm, 4));
}

// @test-ids: TEST_AX_CONTINUOUS_TID_STABLE
void setup_ax_continuous_tid_stable(Config& config, Scenario& scenario) {
  axis_base(config, scenario);
  auto iss = axis_pkt(AxisSinkKind::Imm, 4);
  iss.axis.force_tid_change_mid = true;
  scenario.issues.push_back(iss);
}

void setup_ax_appack_loss(Config& config, Scenario& scenario) {
  axis_base(config, scenario);
  config.axis_app_ack_enabled = true;
  config.txn_watchdog_enabled = true;
  config.txn_watchdog_ns = 400;
  config.axis_settle_grace_ns = 200;
  auto iss = axis_pkt(AxisSinkKind::Pkt, 2);
  iss.axis.app_ack = true;
  scenario.issues.push_back(iss);
  FaultSpec drop_ack;
  drop_ack.trigger = Trigger::Phase;
  drop_ack.phase = Phase::ResponseTransmitting;
  drop_ack.role = FlitRole::Response;
  drop_ack.kind = FaultKind::DroppedFlit;
  scenario.faults.push_back(drop_ack);
}

void setup_ax_reset_partial_packet(Config& config, Scenario& scenario) {
  axis_base(config, scenario);
  config.link_error_residency_ns = 50;
  scenario.issues.push_back(axis_pkt(AxisSinkKind::Imm, 4));
  FaultSpec mid;
  mid.trigger = Trigger::Phase;
  mid.phase = Phase::RemoteReceived;
  mid.kind = FaultKind::ForcedLinkReset;
  scenario.faults.push_back(mid);
}

void setup_ax_late_data_after_restart(Config& config, Scenario& scenario) {
  axis_base(config, scenario);
  config.link_error_residency_ns = 50;
  config.txn_watchdog_enabled = true;
  config.txn_watchdog_ns = 150;
  config.discard_late_responses = true;
  config.target_accept_cycles = 30;
  config.target_commit_cycles = 30;
  scenario.issues.push_back(axis_pkt(AxisSinkKind::Imm, 2));
  FaultSpec delay;
  delay.trigger = Trigger::Phase;
  delay.phase = Phase::Transmitting;
  delay.role = FlitRole::StreamSegment;
  delay.kind = FaultKind::DelayedFlit;
  delay.extra_delay_ns = 5000;
  scenario.faults.push_back(delay);
  FaultSpec err;
  err.trigger = Trigger::Phase;
  err.phase = Phase::AxiAccepted;
  err.kind = FaultKind::ForcedLinkError;
  scenario.faults.push_back(err);
}

void setup_ax_multi_packet_inflight(Config& config, Scenario& scenario) {
  axis_base(config, scenario);
  config.single_inflight_slot = false;
  config.credit_depth = 8;
  scenario.guest_outstanding = {4, 4, 4};
  scenario.issues.push_back(axis_pkt(AxisSinkKind::Imm, 2));
  scenario.issues.push_back(axis_pkt(AxisSinkKind::Pkt, 2));
  scenario.issues.push_back(axis_pkt(AxisSinkKind::Imm, 1));
}

void setup_ax_packet_len_variants(Config& config, Scenario& scenario) {
  axis_base(config, scenario);
  scenario.issues.push_back(axis_pkt(AxisSinkKind::Imm, 1, 16));
  auto mid = axis_pkt(AxisSinkKind::Imm, 4, 7);
  mid.wait_for_previous = true;
  scenario.issues.push_back(mid);
  auto longp = axis_pkt(AxisSinkKind::Pkt, 16, 3);
  longp.wait_for_previous = true;
  scenario.issues.push_back(longp);
}

void setup_ax_replay_no_dup_effect(Config& config, Scenario& scenario) {
  // UCIe replay of CRC-corrupted flit should not double-apply once accepted.
  axis_base(config, scenario);
  config.replay_limit = 3;
  scenario.issues.push_back(axis_pkt(AxisSinkKind::Imm, 2));
  FaultSpec oneshot;
  oneshot.trigger = Trigger::Phase;
  oneshot.phase = Phase::Transmitting;
  oneshot.role = FlitRole::StreamSegment;
  oneshot.kind = FaultKind::SingleBit;
  oneshot.corrupt_bits = 1;
  scenario.faults.push_back(oneshot);
}

void setup_ax_app_level_repeat_dup(Config& config, Scenario& scenario) {
  // Application-level reissue without transport dup-suppress → double effect.
  axis_base(config, scenario);
  config.link_error_residency_ns = 50;
  config.master_retry = MasterRetryPolicy::BlindRetry;
  scenario.issues.push_back(axis_pkt(AxisSinkKind::Pkt, 2));
  FaultSpec after;
  after.trigger = Trigger::Phase;
  after.phase = Phase::ArchitecturalCommit;
  after.kind = FaultKind::ForcedLinkError;
  scenario.faults.push_back(after);
}

void setup_ax_dup_suppress(Config& config, Scenario& scenario) {
  axis_base(config, scenario);
  config.axis_dup_suppress = true;
  config.axis_packet_id_enabled = true;
  config.axis_dup_capacity = 4;
  config.axis_dup_lifetime_ns = 0;
  // Survive LinkError/flush so BlindRetry of the same packet_op_id is suppressed.
  // clear_on_reset=true is a separate policy exercised by ax_packet_id_reuse /
  // reset experiments.
  config.axis_dup_clear_on_reset = false;
  config.link_error_residency_ns = 50;
  config.master_retry = MasterRetryPolicy::BlindRetry;
  auto iss = axis_pkt(AxisSinkKind::Pkt, 2);
  iss.axis.packet_id = true;
  iss.axis.packet_op_id = 42;
  scenario.issues.push_back(iss);
  FaultSpec after;
  after.trigger = Trigger::Phase;
  after.phase = Phase::ArchitecturalCommit;
  after.kind = FaultKind::ForcedLinkError;
  scenario.faults.push_back(after);
}

void setup_ax_packet_id_reuse(Config& config, Scenario& scenario) {
  axis_base(config, scenario);
  config.axis_dup_suppress = true;
  config.axis_packet_id_enabled = true;
  config.axis_dup_capacity = 1;  // tiny table → eviction / reuse pressure
  config.axis_dup_lifetime_ns = 1;  // expire quickly
  auto a = axis_pkt(AxisSinkKind::Pkt, 1);
  a.axis.packet_id = true;
  a.axis.packet_op_id = 7;
  scenario.issues.push_back(a);
  auto b = axis_pkt(AxisSinkKind::Pkt, 1);
  b.axis.packet_id = true;
  b.axis.packet_op_id = 7;  // reuse after expiry
  b.wait_for_previous = true;
  b.delay_ns = 50;
  scenario.issues.push_back(b);
}

// @test-ids: TEST_AX_CLEAN_PACKET_IMM
void check_ax_clean_packet_imm(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "ax_clean_imm missing tx");
  if (!txs.empty()) {
    require(verdict, txs[0].axis.enabled, "axis not enabled");
    require(verdict, txs[0].axis.local_beats_accepted == 4, "local beats != 4");
    require(verdict, txs[0].axis.local_tlast_accepted, "local TLAST missing");
    require(verdict, txs[0].axis.remote_beats_accepted == 4, "remote beats != 4");
    require(verdict, txs[0].ground.architectural_commit_count == 4, "IMM GT commits != 4");
    require(verdict, txs[0].axis.app_effects == 4, "IMM effects != 4");
    require(verdict, txs[0].visible.fate_a != Fate::Completed,
            "base AXIS must not invent COMPLETED without App-ACK");
    require(verdict, !txs[0].visible.axi_completed_ok, "no Stream BRESP/OKAY");
  }
}

// @test-ids: TEST_AX_CLEAN_PACKET_PKT
void check_ax_clean_packet_pkt(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "ax_clean_pkt missing tx");
  if (!txs.empty()) {
    require(verdict, txs[0].axis.remote_packet_complete, "remote packet_complete missing");
    require(verdict, txs[0].axis.processing_started, "PKT processing_started missing");
    require(verdict, txs[0].axis.app_effects == 1, "PKT effects != 1");
    require(verdict, txs[0].ground.architectural_commit_count == 1, "PKT GT != 1");
    require(verdict, txs[0].axis.t_processing_start_ns >= txs[0].axis.t_remote_packet_complete_ns,
            "processing must not precede packet_complete");
    require(verdict, txs[0].visible.fate_a != Fate::Completed, "no COMPLETED without App-ACK");
  }
}

// @test-ids: TEST_AX_LOSS_MID_PACKET_IMM
void check_ax_loss_mid_packet_imm(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "ax_loss_mid_imm missing");
  if (!txs.empty()) {
    require(verdict, txs[0].ground.architectural_commit_count >= 1, "expected some IMM effects");
    require(verdict, txs[0].ground.architectural_commit_count < 4, "IMM should be partial");
    require(verdict, txs[0].visible.fate_a != Fate::Completed, "A != COMPLETED");
  }
}

// @test-ids: TEST_AX_LOSS_MID_PACKET_PKT
void check_ax_loss_mid_packet_pkt(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "ax_loss_mid_pkt missing");
  if (!txs.empty()) {
    require(verdict, txs[0].ground.architectural_commit_count == 0, "PKT mid-loss GT must be 0");
    require(verdict, !txs[0].axis.processing_started || txs[0].axis.app_effects == 0,
            "PKT must not apply effect without complete packet");
    require(verdict, txs[0].visible.fate_a != Fate::Completed, "A != COMPLETED");
  }
}

// @test-ids: TEST_AX_LOSS_BEFORE_FIRST_IMM
void check_ax_loss_before_first(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "ax_loss_before_first missing");
  if (!txs.empty()) {
    require(verdict, txs[0].ground.architectural_commit_count == 0, "GT must be 0");
    require(verdict, txs[0].visible.diag_never_handed || !txs[0].visible.handed_to_ucie,
            "expected never_handed evidence");
    require(verdict, txs[0].visible.fate_c == Fate::NotCompleted ||
                        txs[0].visible.fate_a == Fate::NotCompleted,
            "expected NOT_COMPLETED via never_handed/diag");
  }
}

void check_ax_tlast_local_remote_loss(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "ax_tlast_local_remote_loss missing");
  if (!txs.empty()) {
    // Local may or may not finish TLAST depending on when loss hits; remote
    // PKT commit must not be assumed from local TLAST.
    require(verdict, txs[0].ground.architectural_commit_count == 0, "PKT GT must stay 0");
    require(verdict, txs[0].visible.fate_a != Fate::Completed, "local TLAST != COMPLETED");
  }
}

void check_ax_imm_partial_then_blind_retry(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "ax_imm_blind_retry missing");
  if (!txs.empty()) {
    require(verdict, txs[0].software_retry_count >= 1 || txs[0].ground.architectural_commit_count > 1,
            "expected retry or doubled effects");
    require(verdict, txs[0].ground.architectural_commit_count > 1 ||
                        has_flag(verdict, "AT_MOST_ONCE") || has_flag(verdict, "FALSE_SAFE_RETRY"),
            "expected duplicate-effect evidence");
  }
}

void check_ax_pkt_commit_then_local_timeout(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "ax_pkt_commit_timeout missing");
  if (!txs.empty()) {
    require(verdict, txs[0].ground.architectural_commit_count == 1, "expected PKT GT=1");
    require(verdict, txs[0].visible.fate_a != Fate::Completed,
            "without App-ACK initiator must not claim COMPLETED");
  }
}

// @test-ids: TEST_AX_ACK_LOSS_AFTER_DELIVERY
void check_ax_ack_loss_after_delivery(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "ax_ack_loss missing");
  if (!txs.empty()) {
    require(verdict, txs[0].ground.architectural_commit_count >= 1, "expected delivery/commit");
    require(verdict, txs[0].visible.diag_missing_ack || !txs[0].visible.request_ack,
            "missing ACK should be visible");
    require(verdict, txs[0].visible.fate_c != Fate::NotCompleted ||
                        txs[0].visible.diag_never_handed,
            "missing ACK alone must not force NOT_COMPLETED");
    require(verdict, txs[0].visible.fate_a != Fate::Completed, "A != COMPLETED");
  }
}

void check_ax_observer_timed_vs_seq(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, txs.size() >= 2, "ax_observer needs 2 txs");
  if (txs.size() >= 2) {
    // Compare projected event sequences (strip time) for observer A.
    auto strip = [](const std::vector<std::string>& in) {
      std::vector<std::string> out;
      for (const auto& row : in) {
        auto bar = row.find('|');
        out.push_back(bar == std::string::npos ? row : row.substr(bar + 1));
      }
      return out;
    };
    const auto a0 = strip(txs[0].observer_trace_a);
    const auto a1 = strip(txs[1].observer_trace_a);
    // Different ground truth ⇒ sequences need not match; report measured equality.
    const bool seq_equal = a0 == a1;
    const bool timed_equal = txs[0].observer_trace_a == txs[1].observer_trace_a;
    require(verdict, !timed_equal || seq_equal, "timed equal implies seq equal");
    // Scientific condition: dual reporting exists (non-empty traces).
    require(verdict, !txs[0].observer_trace_a.empty() && !txs[1].observer_trace_a.empty(),
            "observer A traces empty");
    (void)seq_equal;
  }
}

// @test-ids: TEST_AX_SAFE_RETRY_CANCEL0
void check_ax_safe_retry_cancel0(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "ax_safe_retry missing");
  if (!txs.empty()) {
    require(verdict, txs[0].bridge.cancel_requested || !txs[0].bridge.allow_remote_continue,
            "cancel/MODEL assumption path expected");
    require(verdict, txs[0].software_retry_count >= 1, "safe retry did not reissue");
    require(verdict, txs[0].ground.architectural_commit_count == 1, "exactly one later commit");
    require(verdict, !has_flag(verdict, "FALSE_SAFE_RETRY"), "FALSE_SAFE_RETRY");
  }
}

void check_ax_cancel_latency_race(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "ax_cancel_latency missing");
  if (!txs.empty()) {
    require(verdict, txs[0].bridge.cancel_requested, "cancel requested");
    require(verdict, txs[0].ground.architectural_commit_count == 1, "remote still committed");
    require(verdict, txs[0].visible.fate_a != Fate::Completed, "A not COMPLETED");
  }
}

// @test-ids: TEST_AX_BACKPRESSURE_TREADY
void check_ax_backpressure_tready(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "ax_backpressure missing");
  if (!txs.empty()) {
    require(verdict, txs[0].axis.local_beats_accepted == 4, "beats after READY");
    require(verdict, txs[0].proto.beat_handshake_count == 4, "handshake count");
    require(verdict, txs[0].ground.architectural_commit_count == 4, "IMM commits");
    require(verdict, !txs[0].axis.protocol_error, "protocol error under backpressure");
  }
}

// @test-ids: TEST_AX_CONTINUOUS_TID_STABLE
void check_ax_continuous_tid_stable(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "ax_tid_stable missing");
  if (!txs.empty()) {
    require(verdict, txs[0].axis.protocol_error, "expected Continuous_Packets violation");
    require(verdict, txs[0].ground.architectural_commit_count == 0, "unsupported stimulus must not commit");
  }
}

void check_ax_appack_loss(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "ax_appack_loss missing");
  if (!txs.empty()) {
    require(verdict, txs[0].ground.architectural_commit_count == 1, "sink committed");
    require(verdict, !txs[0].axis.app_ack_received || txs[0].axis.app_ack_lost ||
                        txs[0].visible.axi_completed_err || txs[0].axis.stream_aborted,
            "App-ACK loss / abort expected");
    require(verdict, txs[0].visible.fate_a != Fate::Completed || txs[0].axis.app_ack_received,
            "COMPLETED only with App-ACK");
  }
}

void check_ax_reset_partial_packet(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "ax_reset_partial missing");
  if (!txs.empty()) {
    require(verdict, txs[0].ground.architectural_commit_count < 4, "partial under reset");
    require(verdict, txs[0].visible.classified, "must classify after reset path");
  }
}

void check_ax_late_data_after_restart(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "ax_late_data missing");
  if (!txs.empty()) {
    require(verdict, txs[0].visible.classified, "classified after restart path");
    // Late segments after local abort must not invent a second local completion.
    require(verdict, !txs[0].visible.duplicate_completion, "no duplicate completion");
  }
}

void check_ax_multi_packet_inflight(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, txs.size() >= 3, "multi-packet needs 3");
  int commits = 0;
  for (const auto& tx : txs) commits += tx.ground.architectural_commit_count;
  require(verdict, commits >= 3, "expected multiple packet/beat effects");
}

void check_ax_packet_len_variants(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, txs.size() >= 3, "len variants need 3");
  if (txs.size() >= 3) {
    require(verdict, txs[0].axis.local_beats_accepted == 1, "1-beat");
    require(verdict, txs[1].axis.last_beat_valid_bytes == 7, "partial keep on TLAST");
    require(verdict, txs[2].axis.beat_count == 16, "16-beat packet");
    require(verdict, txs[2].ground.architectural_commit_count == 1, "PKT long commit");
  }
}

void check_ax_replay_no_dup_effect(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "ax_replay missing");
  if (!txs.empty()) {
    require(verdict, txs[0].ground.architectural_commit_count == 2, "exactly one effect per beat");
    require(verdict, !has_flag(verdict, "AT_MOST_ONCE") || txs[0].ground.architectural_commit_count <= 2,
            "transport replay must not double-apply beyond beats");
  }
}

void check_ax_app_level_repeat_dup(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "ax_app_repeat missing");
  if (!txs.empty()) {
    require(verdict, txs[0].software_retry_count >= 1 || txs[0].ground.architectural_commit_count >= 2,
            "app-level repeat should double or retry");
    require(verdict, txs[0].ground.architectural_commit_count >= 2 || has_flag(verdict, "AT_MOST_ONCE") ||
                        has_flag(verdict, "FALSE_SAFE_RETRY"),
            "duplicate application effect expected without app suppress");
  }
}

void check_ax_dup_suppress(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "ax_dup_suppress missing");
  if (!txs.empty()) {
    require(verdict, txs[0].axis.packet_id_enabled, "packet id required");
    require(verdict, txs[0].software_retry_count >= 1, "expected blind retry");
    // GT commit stays 1: second attempt suppressed by packet_op_id table.
    require(verdict, txs[0].ground.architectural_commit_count == 1,
            "dup-suppress should keep single packet effect");
    require(verdict, txs[0].axis.dup_suppress_hit || run.counter == 8,
            "expected suppress hit or counter=start+1");
    require(verdict, !has_flag(verdict, "AT_MOST_ONCE"), "AT_MOST_ONCE with suppress");
  }
}

void check_ax_packet_id_reuse(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, txs.size() >= 2, "id reuse needs 2");
  if (txs.size() >= 2) {
    require(verdict, txs[0].ground.architectural_commit_count == 1, "first packet");
    // After lifetime expiry / eviction, reuse may commit again (documented).
    require(verdict, txs[1].ground.architectural_commit_count == 1 || txs[1].axis.dup_suppress_hit,
            "second either commits after expiry or hits suppress");
  }
}

}  // namespace

void register_axis(Registry& r) {
  r.add("ax_clean_packet_imm", setup_ax_clean_packet_imm, check_ax_clean_packet_imm);
  r.alias("ax_clean_packet", "ax_clean_packet_imm");
  r.add("ax_clean_packet_pkt", setup_ax_clean_packet_pkt, check_ax_clean_packet_pkt);
  r.add("ax_loss_mid_packet_imm", setup_ax_loss_mid_packet_imm, check_ax_loss_mid_packet_imm);
  r.alias("ax_loss_mid_packet", "ax_loss_mid_packet_imm");
  r.add("ax_loss_mid_packet_pkt", setup_ax_loss_mid_packet_pkt, check_ax_loss_mid_packet_pkt);
  r.add("ax_loss_before_first_imm", setup_ax_loss_before_first, check_ax_loss_before_first);
  r.alias("ax_loss_before_first", "ax_loss_before_first_imm");
  r.add("ax_loss_before_first_pkt", setup_ax_loss_before_first, check_ax_loss_before_first);
  r.add("ax_tlast_local_remote_loss", setup_ax_tlast_local_remote_loss, check_ax_tlast_local_remote_loss);
  r.add("ax_imm_partial_then_blind_retry", setup_ax_imm_partial_then_blind_retry, check_ax_imm_partial_then_blind_retry);
  r.add("ax_pkt_commit_then_local_timeout", setup_ax_pkt_commit_then_local_timeout, check_ax_pkt_commit_then_local_timeout);
  r.add("ax_ack_loss_after_delivery", setup_ax_ack_loss_after_delivery, check_ax_ack_loss_after_delivery);
  r.add("ax_observer_timed_vs_seq", setup_ax_observer_timed_vs_seq, check_ax_observer_timed_vs_seq);
  r.add("ax_safe_retry_cancel0", setup_ax_safe_retry_cancel0, check_ax_safe_retry_cancel0);
  r.add("ax_cancel_latency_race", setup_ax_cancel_latency_race, check_ax_cancel_latency_race);
  r.add("ax_backpressure_tready", setup_ax_backpressure_tready, check_ax_backpressure_tready);
  r.add("ax_continuous_tid_stable", setup_ax_continuous_tid_stable, check_ax_continuous_tid_stable);
  r.add("ax_appack_loss", setup_ax_appack_loss, check_ax_appack_loss);
  r.add("ax_reset_partial_packet", setup_ax_reset_partial_packet, check_ax_reset_partial_packet);
  r.add("ax_late_data_after_restart", setup_ax_late_data_after_restart, check_ax_late_data_after_restart);
  r.add("ax_multi_packet_inflight", setup_ax_multi_packet_inflight, check_ax_multi_packet_inflight);
  r.add("ax_packet_len_variants", setup_ax_packet_len_variants, check_ax_packet_len_variants);
  r.add("ax_replay_no_dup_effect", setup_ax_replay_no_dup_effect, check_ax_replay_no_dup_effect);
  r.add("ax_app_level_repeat_dup", setup_ax_app_level_repeat_dup, check_ax_app_level_repeat_dup);
  r.add("ax_dup_suppress", setup_ax_dup_suppress, check_ax_dup_suppress);
  r.add("ax_packet_id_reuse", setup_ax_packet_id_reuse, check_ax_packet_id_reuse);
}

}  // namespace ucie::experiments
