// Executable flit-format study (fmt_study).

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

// @test-ids: TEST_FMT_STUDY
void setup_fmt_study(Config& config, Scenario& scenario) {
  apply_format_resources(config);
  arm_format_fault(config, scenario);
  scenario.format_fault = config.format_fault;
  scenario.format_budget_ok = config.format_budget_ok;
  scenario.format_expect_pressure = config.format_expect_pressure;
  scenario.format_outstanding = std::max(1, config.format_outstanding);
  scenario.format_effective_slots = config.format_effective_slots;
  if (!config.format_budget_ok) return;
  if (!scenario.guest_outstanding.empty()) {
    scenario.guest_outstanding[0] = std::max(1, config.format_outstanding);
  }
  const int n = std::max(1, config.format_outstanding);
  if (config.format_kind == "axis4" || config.format_kind == "axis5") {
    axis_base(config, scenario);
    if (config.format_kind == "axis5") {
      config.axis5_profile_enabled = true;
      config.axis5_wakeup_signal = true;
      config.axis5_assert_wakeup = true;
      config.axis5_check_type = true;
      config.axis5_parity_policy = "reject";
    }
    for (int i = 0; i < n; ++i) scenario.issues.push_back(format_stream_issue(config));
  } else if (config.format_kind == "atomic") {
    axi5_base(config, scenario);
    scenario.issues.push_back(atomic_store_add(5));
  } else if (config.format_kind == "mm_read") {
    config.format_response_bytes = std::max(config.format_response_bytes, config.format_data_bytes);
    for (int i = 0; i < n; ++i) {
      Issue issue;
      issue.guest = 0;
      issue.op = OpKind::MemoryRead;
      issue.address = 0x2000 + static_cast<std::uint64_t>(i) * 4;
      scenario.issues.push_back(issue);
    }
  } else {
    for (int i = 0; i < n; ++i) {
      scenario.issues.push_back(mmio(0, 0, -1, 0, Criticality::BestEffort));
    }
  }
}

// @test-ids: TEST_FMT_STUDY
void check_fmt_study(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const auto& txs = run.transactions;
  if (!scenario.format_budget_ok) {
    require(verdict, !run.deadlock, "budget refusal deadlocked");
    require(verdict, txs.empty(), "refused budget still issued traffic");
    require(verdict, scenario.format_effective_slots == 0, "refused budget allocated a slot");
    return;
  }
  const bool stream = !txs.empty() && txs[0].axis.enabled;
  // AXI-Stream without an App-ACK settles and then does not wake the
  // campaign loop. That watchdog is the existing AXIS-P1 quiescent gap.
  // A memory-mapped cell must finish on its own completion.
  if (!stream) require(verdict, !run.deadlock, "format study deadlock");
  require(verdict, !txs.empty(), "format study produced no transaction");
  if (txs.empty()) return;
  const std::string& fmt_fault = scenario.format_fault;
  const bool atomic_case = fmt_fault.find("atomic_") == 0;
  if (atomic_case) {
    const bool blind = fmt_fault.find("atomic_blind") == 0;
    const bool persistent = fmt_fault.find("persistent") != std::string::npos;
    require(verdict, txs[0].axi5.logical_op_id != 0, "logical op id missing");
    require(verdict, txs[0].axi5.value_before == 10 || run.atomic_ops_applied >= 1,
            "atomic initial value was not 10");
    if (!blind) {
      require(verdict, txs[0].software_retry_count == 0, "no-retry control issued a software retry");
      require(verdict, run.atomic_ops_applied == 1, "no-retry control applied ADD more than once");
      require(verdict, run.atomic_value == 15, "no-retry memory must stay 10+5");
      require(verdict, txs[0].visible.axi_completed_err, "no-retry control must end on local SLVERR");
      require(verdict, !txs[0].visible.axi_completed_ok, "no-retry control must not complete OKAY");
      require(verdict, txs[0].visible.fate_d == Fate::Unknown, "SLVERR fate must stay UNKNOWN");
      require(verdict, txs[0].visible.knowledge_d == EffectKnowledge::Indeterminate,
              "SLVERR knowledge must stay INDETERMINATE");
      require(verdict, run.linkerror_events >= 1, "response loss did not reach LinkError");
    } else if (!persistent) {
      // One response-loss episode, then a clean retry. Two ADDs are the
      // measured effect. They are not evidence that the retry was safe.
      require(verdict, txs[0].software_retry_count == 1, "one-shot blind retry did not run once");
      require(verdict, txs[0].axi5.transfer_attempt >= 1, "attempt index did not advance");
      require(verdict, run.atomic_ops_applied == 2, "one-shot blind retry must execute ADD twice");
      require(verdict, txs[0].axi5.atomic_effects == 2, "atomic_effects must match both executions");
      require(verdict, run.atomic_value == 20, "memory must be 10+5+5");
      require(verdict, txs[0].visible.axi_completed_ok, "clean retry response must complete OKAY");
      require(verdict, txs[0].visible.fate_d == Fate::Completed, "final OKAY fate is COMPLETED");
      require(verdict, txs[0].visible.knowledge_d == EffectKnowledge::SureEffect,
              "unpoisoned OKAY is SURE_EFFECT and is not exactly-once");
      require(verdict, run.linkerror_events == 1, "one-shot loss must not fault the retry response");
      require(verdict, run.crc_failures == 3, "fault leaked onto a later attempt or ended early");
      require(verdict, has_flag(verdict, "FALSE_SAFE_RETRY"), "blind retry after commit must record FALSE_SAFE_RETRY");
      require(verdict, has_flag(verdict, "AT_MOST_ONCE"), "two ADDs must record AT_MOST_ONCE");
    } else {
      // Continuing response loss. One software retry is the bound. The
      // terminal SLVERR is not protocol success and not a retry-safety proof.
      require(verdict, txs[0].software_retry_count == 1, "persistent case must take the one allowed retry");
      require(verdict, run.atomic_ops_applied == 2, "both attempts must execute ADD before the responses are lost");
      require(verdict, run.atomic_value == 20, "memory must show both ADDs");
      require(verdict, txs[0].visible.axi_completed_err, "persistent loss must end on local SLVERR");
      require(verdict, !txs[0].visible.axi_completed_ok, "persistent loss must not be reported as OKAY completion");
      require(verdict, txs[0].visible.fate_d == Fate::Unknown, "terminal fate stays UNKNOWN");
      require(verdict, txs[0].visible.knowledge_d == EffectKnowledge::Indeterminate,
              "terminal knowledge stays INDETERMINATE");
      require(verdict, run.linkerror_events >= 2, "second attempt's response was not lost");
      require(verdict, run.crc_failures >= 6, "persistent corruption did not cover both attempts");
      require(verdict, has_flag(verdict, "FALSE_SAFE_RETRY"), "expected FALSE_SAFE_RETRY counterexample");
      require(verdict, has_flag(verdict, "AT_MOST_ONCE"), "expected AT_MOST_ONCE counterexample");
    }
  }
  if (scenario.format_expect_pressure) {
    const double stalled = run.resources.stall_credit_ns + run.resources.stall_retry_cap_ns +
                           run.resources.stall_tx_slot_ns;
    require(verdict, stalled > 0, "buffer pressure was not reached");
    require(verdict, run.resources.peak_credits_held >= scenario.format_effective_slots ||
                        run.resources.peak_retry_slots >= scenario.format_effective_slots,
            "peak occupancy stayed below the provisioned slots");
    require(verdict, run.credits_consumed == run.credits_returned, "credits were not conserved");
  }
  const std::string& fault = scenario.faults.empty() ? std::string("none") : std::string("fault");
  (void)fault;
  int commits = 0;
  int effects = 0;
  int flits = 0;
  for (const auto& tx : txs) {
    commits += tx.ground.architectural_commit_count;
    effects += tx.axis.app_effects + tx.axi5.atomic_effects;
    flits += tx.transport_flits;
    if (tx.t_tx_start_ns >= 0 && tx.t_tx_half_ns >= 0) {
      require(verdict, tx.t_tx_half_ns + 1e-6 >= tx.t_tx_start_ns, "tx half before tx start");
    }
    if (tx.t_tx_half_ns >= 0 && tx.t_tx_finish_ns >= 0) {
      require(verdict, tx.t_tx_finish_ns + 1e-6 >= tx.t_tx_half_ns, "tx finish before tx half");
    }
  }
  require(verdict, flits >= 1, "no transport flit was stamped");
  require(verdict, !has_flag(verdict, "FALSE_SURE_NO_EFFECT"), "FALSE_SURE_NO_EFFECT");
  require(verdict, !has_flag(verdict, "FALSE_SURE_EFFECT"), "FALSE_SURE_EFFECT");
  if (scenario.faults.empty()) {
    require(verdict, commits + effects > 0, "clean format cell produced no effect");
  } else {
    require(verdict, run.crc_failures + run.transparent_retries + txs[0].replay_count > 0 ||
                        commits + effects > 0,
            "fault cell produced neither recovery nor an effect");
    // A oneshot CRC or drop must not apply the write twice. Blind retry of
    // AtomicStore is the exception and is checked above against the real
    // memory value, not by deleting this assertion for every corruption.
    const bool atomic_blind = scenario.format_fault.find("atomic_blind") == 0;
    if (!atomic_blind) {
      require(verdict, commits <= static_cast<int>(txs.size()),
              "format fault doubled an architectural commit");
    }
  }
}

}  // namespace

void register_format_study(Registry& r) {
  r.add("fmt_study", setup_fmt_study, check_fmt_study);
}

}  // namespace ucie::experiments
