// AXI5-Stream profile experiments (ax5_*): wakeup, parity, backpressure, reset.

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

// @test-ids: TEST_AX5_WAKEUP_OK
void setup_ax5_wakeup_ok(Config& config, Scenario& scenario) {
  axis_base(config, scenario);
  config.axis5_profile_enabled = true;
  config.axis5_wakeup_signal = true;
  config.axis5_assert_wakeup = true;
  config.axis5_wakeup_lead_cycles = 1;
  config.axis5_ready_waits_for_wakeup = true;
  config.axis5_check_type = false;
  scenario.issues.push_back(axis_pkt(AxisSinkKind::Imm, 2));
}

// @test-ids: TEST_AX5_WAKEUP_BLOCKED
void setup_ax5_wakeup_blocked(Config& config, Scenario& scenario) {
  axis_base(config, scenario);
  config.axis5_profile_enabled = true;
  config.axis5_wakeup_signal = true;
  config.axis5_assert_wakeup = false;
  config.axis5_ready_waits_for_wakeup = true;
  config.axis_settle_grace_ns = 200;
  scenario.issues.push_back(axis_pkt(AxisSinkKind::Imm, 2));
}

// @test-ids: TEST_AX5_PARITY_REJECT
void setup_ax5_parity_reject(Config& config, Scenario& scenario) {
  axis_base(config, scenario);
  config.axis5_profile_enabled = true;
  config.axis5_wakeup_signal = true;
  config.axis5_assert_wakeup = true;
  config.axis5_check_type = true;
  config.axis5_parity_policy = "reject";
  config.axis5_inject_parity_error = true;
  config.axis5_parity_error_beat = 0;
  scenario.issues.push_back(axis_pkt(AxisSinkKind::Imm, 2));
}

// @test-ids: TEST_AX5_PARITY_PROPAGATE
void setup_ax5_parity_propagate(Config& config, Scenario& scenario) {
  axis_base(config, scenario);
  config.axis5_profile_enabled = true;
  config.axis5_wakeup_signal = true;
  config.axis5_assert_wakeup = true;
  config.axis5_check_type = true;
  config.axis5_parity_policy = "propagate";
  config.axis5_inject_parity_error = true;
  config.axis5_parity_error_beat = 0;
  scenario.issues.push_back(axis_pkt(AxisSinkKind::Imm, 2));
}

// @test-ids: TEST_AX5_BACKPRESSURE
void setup_ax5_backpressure(Config& config, Scenario& scenario) {
  axis_base(config, scenario);
  config.axis5_profile_enabled = true;
  config.axis5_wakeup_signal = true;
  config.axis5_assert_wakeup = true;
  config.axis_tready_delay_cycles = 5;
  scenario.issues.push_back(axis_pkt(AxisSinkKind::Imm, 3));
}

// @test-ids: TEST_AX5_RESET_PARTIAL
void setup_ax5_reset_partial(Config& config, Scenario& scenario) {
  axis_base(config, scenario);
  config.axis5_profile_enabled = true;
  config.axis5_wakeup_signal = true;
  config.axis5_assert_wakeup = true;
  config.link_error_residency_ns = 50;
  // Classified stream plus link reactivation does not return this model to
  // quiescent. The checked evidence is recorded before this bound.
  config.sim_timeout_ns = 50000;
  scenario.issues.push_back(axis_pkt(AxisSinkKind::Imm, 4));
  FaultSpec mid;
  mid.trigger = Trigger::Phase;
  mid.phase = Phase::RemoteReceived;
  mid.kind = FaultKind::ForcedLinkReset;
  scenario.faults.push_back(mid);
}

// @test-ids: TEST_AX5_WAKEUP_OK
void check_ax5_wakeup_ok(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "ax5 wakeup missing");
  if (!txs.empty()) {
    require(verdict, txs[0].axis.axis5, "AXI5-Stream profile not enabled");
    require(verdict, txs[0].axis.twakeup, "TWAKEUP was not asserted");
    require(verdict, txs[0].axis.t_wakeup_ns >= 0, "wakeup time missing");
    require(verdict, txs[0].axis.local_beats_accepted == 2, "wakeup profile did not accept both beats");
    require(verdict, txs[0].axis.app_effects == 2, "wakeup profile did not commit both beats");
    require(verdict, txs[0].visible.fate_a != Fate::Completed, "AXI5-Stream must not invent COMPLETED");
  }
}

// @test-ids: TEST_AX5_WAKEUP_BLOCKED
void check_ax5_wakeup_blocked(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "ax5 wakeup block missing");
  if (!txs.empty()) {
    require(verdict, txs[0].axis.wakeup_blocked, "receiver did not record the wakeup wait");
    require(verdict, txs[0].axis.local_beats_accepted == 0, "blocked wakeup must not handshake");
    require(verdict, txs[0].axis.remote_beats_accepted == 0, "blocked wakeup must not be sent");
    require(verdict, txs[0].axis.app_effects == 0, "blocked wakeup must have no effect");
  }
}

// @test-ids: TEST_AX5_PARITY_REJECT
void check_ax5_parity_reject(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "ax5 parity reject missing");
  if (!txs.empty()) {
    require(verdict, txs[0].axis.parity_error, "parity error not detected");
    require(verdict, txs[0].axis.local_beats_accepted == 0, "reject policy must withhold the handshake");
    require(verdict, txs[0].axis.remote_beats_accepted == 0, "reject policy must not forward the beat");
    require(verdict, txs[0].axis.app_effects == 0, "reject policy must have no effect");
  }
}

// @test-ids: TEST_AX5_PARITY_PROPAGATE
void check_ax5_parity_propagate(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "ax5 parity propagate missing");
  if (!txs.empty()) {
    require(verdict, txs[0].axis.parity_error, "parity error not detected");
    require(verdict, txs[0].axis.local_beats_accepted == 2, "propagate policy still handshakes");
    require(verdict, txs[0].axis.remote_beats_accepted >= 1, "propagate policy reaches the sink");
    require(verdict, txs[0].axis.app_effects == 1, "only the unmarked beat may commit");
    require(verdict, txs[0].ground.architectural_commit_count == 1, "GT commit must be the clean beat only");
  }
}

// @test-ids: TEST_AX5_BACKPRESSURE
void check_ax5_backpressure(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "ax5 backpressure missing");
  if (!txs.empty()) {
    require(verdict, txs[0].axis.twakeup, "wakeup missing under backpressure");
    require(verdict, txs[0].axis.local_beats_accepted == 3, "backpressure dropped a beat");
    require(verdict, txs[0].axis.app_effects == 3, "backpressure lost an effect");
    require(verdict, txs[0].axis.local_tlast_accepted, "TLAST missing under backpressure");
  }
}

// @test-ids: TEST_AX5_RESET_PARTIAL
void check_ax5_reset_partial(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  require(verdict, !txs.empty(), "ax5 reset partial missing");
  if (!txs.empty()) {
    require(verdict, txs[0].axis.twakeup, "wakeup missing before reset");
    require(verdict, txs[0].axis.remote_beats_accepted >= 1, "reset cell never reached the remote sink");
    require(verdict, txs[0].axis.remote_beats_accepted < txs[0].axis.beat_count,
            "reset did not cut the packet short");
    require(verdict, txs[0].axis.app_effects < txs[0].axis.beat_count,
            "reset after remote reception must not commit the whole packet");
  }
}

}  // namespace

void register_axis5(Registry& r) {
  r.add("ax5_wakeup_ok", setup_ax5_wakeup_ok, check_ax5_wakeup_ok);
  r.add("ax5_wakeup_blocked", setup_ax5_wakeup_blocked, check_ax5_wakeup_blocked);
  r.add("ax5_parity_reject", setup_ax5_parity_reject, check_ax5_parity_reject);
  r.add("ax5_parity_propagate", setup_ax5_parity_propagate, check_ax5_parity_propagate);
  r.add("ax5_backpressure", setup_ax5_backpressure, check_ax5_backpressure);
  r.add("ax5_reset_partial", setup_ax5_reset_partial, check_ax5_reset_partial);
}

}  // namespace ucie::experiments
