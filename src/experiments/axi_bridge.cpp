#include "experiments/scenario.hpp"

#include "experiments/registry.hpp"
#include "experiments/support.hpp"

#include "common/config.hpp"
#include "axi_bridge/port.hpp"

#include <cmath>
#include <string>

namespace ucie {
namespace {

Issue write_issue(std::uint64_t address, int data, int axi_id, double delay_ns) {
  Issue issue;
  issue.op = OpKind::MemoryWrite;
  issue.address = address;
  issue.data = data;
  issue.axi_id = axi_id;
  issue.delay_ns = delay_ns;
  issue.burst_len = 1;
  return issue;
}

Issue read_issue(std::uint64_t address, int axi_id, double delay_ns) {
  Issue issue = write_issue(address, 0, axi_id, delay_ns);
  issue.op = OpKind::MemoryRead;
  return issue;
}

FaultSpec at_phase(int issue, Phase phase, FaultKind kind) {
  FaultSpec fault;
  fault.issue_index = issue;
  fault.trigger = Trigger::Phase;
  fault.phase = phase;
  fault.kind = kind;
  fault.role = FlitRole::Request;
  return fault;
}

void profile(Config& config, Scenario& scenario) {
  config.axi_bridge.enabled = true;
  config.executable_flit_format = true;
  config.format_number = 6;
  config.format_optional_bytes = "zero";
  config.format_bridge_encoding = "v05_axi4_mm_record_p2";
  config.format_delivery = "full";
  config.format_profile_name = axi_bridge::kIntegratedProfile;
  config.format_mapping = "separate";
  config.format_single_inflight = false;
  config.format_outstanding = 4;
  config.master_retry = MasterRetryPolicy::Abort;
  config.txn_watchdog_enabled = false;
  config.cycle_mode = true;
  config.clock_period_ns = 1;
  config.discard_late_responses = true;
  config.local_slverr_on_link_error = true;
  config.single_inflight_slot = false;
  // Accelerated event-order deviation. Not the UCIe 16 ms LinkError minimum.
  config.link_error_residency_ns = 2000;
  config.link_reset_ns = 2000;
  config.retrain_ns = 2000;
  config.sim_timeout_ns = 800000;
  config.axi_bridge.timing_profile = "accelerated_event_order";
  config.completion_cycles = 1;
  scenario.policy = RecoveryPolicy::LocalSlverr;
  scenario.retrain_preserves_retry = true;
  scenario.guest_outstanding = {16, 16, 16};
  scenario.format_outstanding = 4;
}

bool known(const std::string& cell) {
  for (const auto& name : axi_bridge_cells()) {
    if (name == cell) return true;
  }
  return false;
}

const Transaction* issue_tx(const RunResult& run, int index) {
  for (const auto& tx : run.transactions) {
    if (tx.issue_index == index) return &tx;
  }
  return nullptr;
}

bool logged(const Transaction& tx, const char* key) {
  for (const auto& line : tx.axi_bridge.axi_log) {
    if (line.find(key) != std::string::npos) return true;
  }
  return false;
}

bool logged_name(const Transaction& tx, const char* key) {
  const std::string needle = std::string(" ") + key;
  for (const auto& line : tx.axi_bridge.axi_log) {
    const auto pos = line.rfind(needle);
    if (pos != std::string::npos && pos + needle.size() == line.size()) return true;
  }
  return false;
}

int commits(const RunResult& run) {
  int n = 0;
  for (const auto& tx : run.transactions) n += tx.ground.architectural_commit_count;
  return n;
}

void need(Verdict& verdict, bool cond, const std::string& why) {
  if (!cond) verdict.failures.push_back(why);
}

bool slverr(const Transaction& tx) {
  return tx.visible.resp_accepted && tx.visible.axi_completed_err && tx.visible.axi_resp == AxiResp::Slverr;
}
bool okay(const Transaction& tx) {
  return tx.visible.resp_accepted && tx.visible.axi_completed_ok && tx.visible.axi_resp == AxiResp::Okay;
}

void use_min_residency(Config& config) {
  config.link_error_residency_ns = static_cast<double>(axi_bridge::kLinkErrorResidencyNs);
  config.sim_timeout_ns = 50000000;
  config.axi_bridge.timing_profile = "linkerror_min_residency";
}

bool no_transport_cell(const std::string& cell) { return cell == "partial_write_link"; }

}  // namespace

const std::vector<std::string>& axi_bridge_cells() {
  static const std::vector<std::string> cells = {
      "clean_write",
      "clean_read",
      "aw_w_delay",
      "w_backpressure",
      "bready_backpressure",
      "rready_backpressure",
      "partial_write_link",
      "partial_read_beats",
      "commit_before",
      "commit_at",
      "commit_after",
      "resp_before_wdt",
      "resp_tie_watchdog_first",
      "resp_tie_offer_first",
      "resp_after_wdt",
      "same_id_order",
      "different_id",
      "late_id_reuse",
      "read_retry_in",
      "read_retry_out",
      "read_side_effect",
      "decerr_no_retry",
      "retry_sticky_block",
      "retry_link_down",
      "quiesce_drops_retry",
      "escalation_outstanding",
      "no_rewrite_committed",
      "no_rewrite_unreached",
      "software_store",
      "software_increment",
      "recovery_retrain",
      "recovery_linkreset",
      "recovery_linkerror",
      "missing_wlast",
      "missing_final_beat",
      "wlast_ready_low",
      "delayed_final_beat",
      "older_incomplete_same_id",
      "different_id_while_stalled",
      "slverr_offered_held",
      "partial_read_held",
      "offer_held_through_wdt",
      "offer_replace_probe",
      "withheld_ready",
      "min_commit_lost_resp",
      "min_discard_before_commit",
      "min_retry_during_linkerror",
      "min_retry_sticky",
      "min_same_id_recovery",
      "min_late_after_close",
      "min_recovery_occupied",
      "commit_after_min_cfg",
      "defaults_no_retry",
      "exclusive_no_retry",
      "per_id_fault",
      "sens_delay_100",
      "sens_delay_1000",
      "sens_wdt_long",
      "sens_outstanding",
      "premature_guard",
      "duplicate_probe"};
  return cells;
}

void prepare_axi_bridge(Config& config, Scenario& scenario) {
  profile(config, scenario);
  std::string cell = config.axi_bridge.cell.empty() ? "clean_write" : config.axi_bridge.cell;
  if (!scenario.axi_bridge_cell.empty()) cell = scenario.axi_bridge_cell;
  config.axi_bridge.cell = cell;
  scenario.axi_bridge_cell = cell;
  scenario.name = std::string("axi_bridge_") + cell;
  scenario.experiment = "axi_bridge";
  if (!known(cell)) return;

  auto wr = [](std::uint64_t addr, int data, int id, double delay) {
    return write_issue(addr, data, id, delay);
  };
  auto rd = [](std::uint64_t addr, int id, double delay) { return read_issue(addr, id, delay); };

  if (cell == "clean_write" || cell == "premature_guard" || cell == "duplicate_probe" || cell == "sens_wdt_long") {
    scenario.issues.push_back(wr(0x1000, 0x11, 1, 0));
    if (cell == "premature_guard") scenario.axi_bridge_stimulus.premature_probe = true;
    if (cell == "duplicate_probe") scenario.axi_bridge_stimulus.duplicate_probe = true;
    if (cell == "sens_wdt_long") scenario.axi_bridge_stimulus.subject_watchdog_ns = 1000000;
  } else if (cell == "clean_read") {
    scenario.issues.push_back(rd(0x1000, 2, 0));
  } else if (cell == "aw_w_delay") {
    config.axi_bridge.aw_ready_delay_cycles = 5;
    config.axi_bridge.w_ready_delay_cycles = 1;
    scenario.issues.push_back(wr(0x1000, 0x22, 3, 0));
  } else if (cell == "w_backpressure") {
    config.axi_bridge.w_ready_delay_cycles = 8;
    Issue issue = wr(0x1000, 0x33, 4, 0);
    issue.burst_len = 2;
    scenario.issues.push_back(issue);
  } else if (cell == "bready_backpressure") {
    Issue issue = wr(0x1000, 0x44, 5, 0);
    issue.axi_bridge.ready_delay_cycles = 6;
    scenario.issues.push_back(issue);
  } else if (cell == "rready_backpressure" || cell == "partial_read_beats") {
    Issue issue = rd(0x1000, 6, 0);
    issue.burst_len = cell == "partial_read_beats" ? 4 : 2;
    issue.axi_bridge.ready_delay_cycles = cell == "partial_read_beats" ? 0 : 4;
    scenario.issues.push_back(issue);
    if (cell == "partial_read_beats") scenario.axi_bridge_stimulus.abort_after_rbeats = 1;
  } else if (cell == "partial_write_link") {
    Issue issue = wr(0x1000, 0x55, 7, 0);
    issue.burst_len = 4;
    scenario.issues.push_back(issue);
    scenario.axi_bridge_stimulus.abort_after_wbeats = 1;
  } else if (cell == "commit_before" || cell == "no_rewrite_committed") {
    Issue issue;
    issue.op = OpKind::IncrementCounter;
    issue.address = 0x1000;
    issue.data = 1;
    issue.axi_id = 8;
    scenario.counter_start = cell == "no_rewrite_committed" ? 7 : 3;
    scenario.issues.push_back(issue);
    scenario.faults.push_back(at_phase(0, Phase::ArchitecturalCommit, FaultKind::ForcedLinkError));
  } else if (cell == "commit_at") {
    scenario.axi_bridge_stimulus.sync_abort_at_commit = true;
    config.completion_cycles = 0;
    scenario.issues.push_back(wr(0x1400, 0x66, 9, 0));
  } else if (cell == "commit_after") {
    scenario.axi_bridge_stimulus.subject_watchdog_ns = 200;
    Issue issue = wr(0x1000, 0x67, 10, 0);
    issue.axi_bridge.extra_target_cycles = 10000;
    scenario.issues.push_back(issue);
  } else if (cell == "resp_before_wdt") {
    scenario.axi_bridge_stimulus.subject_watchdog_ns = 1000000;
    scenario.issues.push_back(wr(0x1000, 0x68, 11, 0));
  } else if (cell == "resp_tie_watchdog_first" || cell == "resp_tie_offer_first") {
    config.axi_bridge.tie_break = cell == "resp_tie_watchdog_first" ? "watchdog_then_offer" : "offer_then_watchdog";
    config.completion_cycles = 0;
    scenario.issues.push_back(wr(0x1000, 0x69, 12, 0));
  } else if (cell == "resp_after_wdt" || cell == "late_id_reuse") {
    scenario.axi_bridge_stimulus.subject_watchdog_ns = 200;
    config.target_response_cycles = 3000;
    scenario.issues.push_back(wr(0x1000, 0x70, 13, 0));
    if (cell == "late_id_reuse") {
      Issue again = wr(0x1000, 0x71, -1, 0);
      again.wait_for_previous = true;
      again.reuse_prior_axi_id = true;
      scenario.issues.push_back(again);
    }
  } else if (cell == "same_id_order") {
    Issue older = wr(0x1000, 0x72, 14, 0);
    older.axi_bridge.note_delay_cycles = 80;
    Issue younger = wr(0x1004, 0x73, 14, 20);
    scenario.issues.push_back(older);
    scenario.issues.push_back(younger);
  } else if (cell == "different_id") {
    Issue slow = wr(0x1000, 1, 15, 0);
    slow.axi_bridge.ready_delay_cycles = 40;
    Issue fast = wr(0x1004, 2, 16, 10);
    fast.axi_bridge.ready_delay_cycles = 0;
    scenario.issues.push_back(slow);
    scenario.issues.push_back(fast);
  } else if (cell == "read_retry_in" || cell == "sens_delay_100" || cell == "sens_delay_1000" ||
             cell == "read_retry_out" || cell == "read_side_effect" || cell == "defaults_no_retry" ||
             cell == "exclusive_no_retry" || cell == "retry_sticky_block" || cell == "retry_link_down" ||
             cell == "quiesce_drops_retry") {
    scenario.axi_bridge_stimulus.force_resp = "slverr";
    scenario.axi_bridge_stimulus.force_resp_count = cell == "quiesce_drops_retry" ? 2 : 1;
    const bool region = cell != "defaults_no_retry" && cell != "read_retry_out";
    config.axi_bridge.region_enable = region;
    if (cell == "defaults_no_retry") config.axi_bridge.retry_delay_ns = -1;
    else if (cell == "sens_delay_100") config.axi_bridge.retry_delay_ns = 100;
    else if (cell == "sens_delay_1000") config.axi_bridge.retry_delay_ns = 1000;
    else if (cell == "retry_sticky_block") config.axi_bridge.retry_delay_ns = 30000;
    else if (cell == "retry_link_down") config.axi_bridge.retry_delay_ns = 15000;
    else if (cell == "quiesce_drops_retry") config.axi_bridge.retry_delay_ns = 40000;
    else config.axi_bridge.retry_delay_ns = 250;
    if (cell == "quiesce_drops_retry") config.axi_bridge.consec_max = 1;
    if (cell == "retry_link_down") config.link_error_residency_ns = 80000;
    const std::uint64_t addr = cell == "read_retry_out" ? 0x3000 : 0x1000;
    Issue issue = rd(addr, 20, 0);
    issue.axi_bridge.side_effecting = cell == "read_side_effect";
    issue.axi_bridge.exclusive = cell == "exclusive_no_retry";
    scenario.issues.push_back(issue);
    if (cell == "retry_sticky_block" || cell == "retry_link_down") {
      scenario.issues.push_back(wr(0x1100, 1, 21, 4000));
      scenario.faults.push_back(at_phase(1, Phase::AxiAccepted, FaultKind::ForcedLinkError));
    }
    if (cell == "quiesce_drops_retry") scenario.issues.push_back(wr(0x1100, 1, 22, 3000));
  } else if (cell == "decerr_no_retry") {
    scenario.axi_bridge_stimulus.force_resp = "decerr";
    scenario.axi_bridge_stimulus.force_resp_count = 1;
    config.axi_bridge.region_enable = true;
    config.axi_bridge.retry_delay_ns = 250;
    scenario.issues.push_back(rd(0x1000, 23, 0));
  } else if (cell == "escalation_outstanding") {
    scenario.axi_bridge_stimulus.force_resp = "slverr";
    scenario.axi_bridge_stimulus.force_resp_count = 3;
    scenario.axi_bridge_stimulus.force_writes_only = true;
    config.axi_bridge.consec_max = 3;
    scenario.issues.push_back(wr(0x1000, 1, 30, 0));
    scenario.issues.push_back(wr(0x1004, 1, 31, 50));
    Issue third = wr(0x1008, 1, 32, 100);
    third.axi_bridge.ready_delay_cycles = 20000;
    scenario.issues.push_back(third);
    Issue slow = rd(0x1800, 33, 400);
    slow.axi_bridge.extra_target_cycles = 50000;
    scenario.issues.push_back(slow);
    scenario.issues.push_back(wr(0x100c, 1, 34, 35000));
  } else if (cell == "no_rewrite_unreached") {
    scenario.issues.push_back(wr(0x1000, 0x81, 40, 0));
    scenario.faults.push_back(at_phase(0, Phase::Transmitting, FaultKind::ForcedLinkError));
  } else if (cell == "software_store") {
    config.axi_bridge.software_reissue = true;
    scenario.issues.push_back(wr(0x1800, 0xA5, 41, 0));
  } else if (cell == "software_increment") {
    config.axi_bridge.software_reissue = true;
    config.axi_bridge.software_overlap = true;
    scenario.counter_start = 0;
    Issue issue;
    issue.op = OpKind::IncrementCounter;
    issue.address = 0x1000;
    issue.data = 1;
    issue.axi_id = 42;
    scenario.issues.push_back(issue);
  } else if (cell == "recovery_retrain" || cell == "recovery_linkreset" || cell == "recovery_linkerror") {
    scenario.issues.push_back(wr(0x1000, 0x91, 50, 0));
    Issue second = wr(0x1004, 0x92, 51, 0);
    second.burst_len = 2;
    scenario.issues.push_back(second);
    FaultKind kind = FaultKind::ForcedRetrain;
    if (cell == "recovery_linkreset") kind = FaultKind::ForcedLinkReset;
    if (cell == "recovery_linkerror") kind = FaultKind::ForcedLinkError;
    scenario.faults.push_back(at_phase(0, Phase::Transmitting, kind));
    scenario.retrain_preserves_retry = true;
  } else if (cell == "missing_wlast") {
    scenario.axi_bridge_stimulus.accept_without_wlast = true;
    scenario.issues.push_back(wr(0x1000, 1, 60, 0));
    scenario.issues.push_back(wr(0x1800, 3, 90, 20));
  } else if (cell == "missing_final_beat") {
    scenario.axi_bridge_stimulus.omit_final_beat = true;
    scenario.issues.push_back(wr(0x1000, 1, 61, 0));
    scenario.issues.push_back(wr(0x1804, 3, 91, 20));
  } else if (cell == "wlast_ready_low") {
    scenario.axi_bridge_stimulus.wlast_ready_low = true;
    scenario.issues.push_back(wr(0x1000, 1, 62, 0));
    scenario.issues.push_back(wr(0x1808, 3, 92, 20));
  } else if (cell == "delayed_final_beat") {
    config.axi_bridge.final_w_delay_cycles = 25;
    scenario.issues.push_back(wr(0x1000, 1, 63, 0));
  } else if (cell == "older_incomplete_same_id" || cell == "withheld_ready") {
    if (cell == "older_incomplete_same_id") scenario.axi_bridge_stimulus.omit_final_beat = true;
    else scenario.axi_bridge_stimulus.withhold_ready = true;
    scenario.issues.push_back(wr(0x1000, 1, 60, 0));
    scenario.issues.push_back(wr(0x1004, 2, 60, 30));
  } else if (cell == "different_id_while_stalled") {
    scenario.axi_bridge_stimulus.omit_final_beat = true;
    scenario.issues.push_back(wr(0x1000, 1, 64, 0));
    scenario.issues.push_back(wr(0x1004, 2, 65, 30));
  } else if (cell == "slverr_offered_held") {
    scenario.axi_bridge_stimulus.force_resp = "slverr";
    scenario.axi_bridge_stimulus.force_resp_count = 1;
    scenario.axi_bridge_stimulus.force_writes_only = true;
    scenario.axi_bridge_stimulus.withhold_ready = true;
    scenario.issues.push_back(wr(0x1000, 1, 66, 0));
  } else if (cell == "partial_read_held") {
    Issue issue = rd(0x1000, 67, 0);
    issue.burst_len = 4;
    scenario.issues.push_back(issue);
    scenario.axi_bridge_stimulus.withhold_after_rbeats = 1;
  } else if (cell == "offer_held_through_wdt") {
    scenario.axi_bridge_stimulus.subject_watchdog_ns = 200;
    Issue issue = wr(0x1000, 1, 68, 0);
    issue.axi_bridge.ready_delay_cycles = 800;
    scenario.issues.push_back(issue);
  } else if (cell == "offer_replace_probe") {
    scenario.axi_bridge_stimulus.replace_offer_probe = true;
    scenario.issues.push_back(wr(0x1000, 1, 69, 0));
  } else if (cell == "min_commit_lost_resp") {
    use_min_residency(config);
    Issue issue;
    issue.op = OpKind::IncrementCounter;
    issue.address = 0x1000;
    issue.data = 1;
    issue.axi_id = 8;
    scenario.counter_start = 7;
    scenario.issues.push_back(issue);
    scenario.faults.push_back(at_phase(0, Phase::ArchitecturalCommit, FaultKind::ForcedLinkError));
  } else if (cell == "min_discard_before_commit") {
    use_min_residency(config);
    scenario.issues.push_back(wr(0x1000, 0x81, 40, 0));
    scenario.faults.push_back(at_phase(0, Phase::Transmitting, FaultKind::ForcedLinkError));
  } else if (cell == "min_retry_during_linkerror" || cell == "min_retry_sticky") {
    use_min_residency(config);
    scenario.axi_bridge_stimulus.force_resp = "slverr";
    scenario.axi_bridge_stimulus.force_resp_count = 1;
    config.axi_bridge.region_enable = true;
    config.axi_bridge.retry_delay_ns = cell == "min_retry_sticky" ? 20000000 : 15000;
    if (cell == "min_retry_sticky") config.sim_timeout_ns = 80000000;
    Issue issue = rd(0x1000, 20, 0);
    scenario.issues.push_back(issue);
    scenario.issues.push_back(wr(0x1100, 1, 21, 4000));
    scenario.faults.push_back(at_phase(1, Phase::AxiAccepted, FaultKind::ForcedLinkError));
  } else if (cell == "min_same_id_recovery") {
    use_min_residency(config);
    // Both accepts finish before the older write reaches the target. The
    // LinkError then closes both, so the response order can be observed.
    scenario.issues.push_back(wr(0x1000, 1, 14, 0));
    scenario.issues.push_back(wr(0x1004, 2, 14, 0));
    scenario.faults.push_back(at_phase(0, Phase::ArchitecturalCommit, FaultKind::ForcedLinkError));
  } else if (cell == "min_late_after_close") {
    use_min_residency(config);
    // Created after LinkError has flushed and returned to Active, so the
    // response reaches the initiator and is discarded as late. A response
    // queued during the residency is removed by the flush instead.
    config.target_response_cycles = 17000000;
    config.axi_bridge.post_close_grace_ns = 21000000;
    scenario.issues.push_back(wr(0x1000, 0x67, 10, 0));
    scenario.faults.push_back(at_phase(0, Phase::ArchitecturalCommit, FaultKind::ForcedLinkError));
  } else if (cell == "min_recovery_occupied") {
    use_min_residency(config);
    scenario.issues.push_back(wr(0x1000, 0x91, 50, 0));
    Issue second = wr(0x1004, 0x92, 51, 0);
    second.burst_len = 2;
    scenario.issues.push_back(second);
    scenario.faults.push_back(at_phase(0, Phase::Transmitting, FaultKind::ForcedLinkError));
    scenario.retrain_preserves_retry = true;
  } else if (cell == "commit_after_min_cfg") {
    config.link_error_residency_ns = static_cast<double>(axi_bridge::kLinkErrorResidencyNs);
    config.axi_bridge.timing_profile = "minimum_residency_configured_not_entered";
    scenario.axi_bridge_stimulus.subject_watchdog_ns = 200;
    Issue issue = wr(0x1000, 0x67, 10, 0);
    issue.axi_bridge.extra_target_cycles = 10000;
    scenario.issues.push_back(issue);
  } else if (cell == "per_id_fault") {
    scenario.axi_bridge_stimulus.force_resp = "slverr";
    scenario.axi_bridge_stimulus.force_resp_count = 1;
    scenario.axi_bridge_stimulus.force_writes_only = true;
    scenario.issues.push_back(wr(0x1000, 1, 70, 0));
    scenario.issues.push_back(wr(0x1004, 2, 71, 20));
  } else if (cell == "sens_outstanding") {
    scenario.guest_outstanding = {1, 1, 1};
    scenario.issues.push_back(wr(0x1000, 1, 80, 0));
    scenario.issues.push_back(wr(0x1004, 2, 81, 0));
  }
}

void check_axi_bridge(const Scenario& scenario, const RunResult& run, Verdict& verdict) {
  const std::string& cell = run.axi_bridge.cell.empty() ? scenario.axi_bridge_cell : run.axi_bridge.cell;
  need(verdict, run.finished, "simulation did not finish");
  need(verdict, !run.deadlock, "simulation timeout treated as deadlock");
  need(verdict, run.internal_errors.empty(), "internal error recorded");
  need(verdict, run.credit_problems.empty(), "credit audit reported a problem");
  need(verdict, run.axi_bridge.profile == axi_bridge::kIntegratedProfile, "profile is not v05_systemc_integrated");
  need(verdict, !run.axi_bridge.addr_window, "injected DECERR was promoted to address-window decoding");
  need(verdict, !run.axi_bridge.exclusive_implemented, "exclusive tag was promoted to Exclusive Access");
  need(verdict, !run.axi_bridge.wdt_mst, "experimental timer was promoted to WDT_MST_TIMEOUT");
  need(verdict, !run.axi_bridge.generationless_key, "generation-less delivered-slice key is on the normal path");
  need(verdict, run.axi_bridge.policy_transport_replays == 0, "policy counted a transport replay as a master retry");
  if (no_transport_cell(cell)) {
    need(verdict, run.axi_bridge.level == axi_bridge::kLevelTimedMaster, "cell did not stay timed_master_no_transport");
  } else if (known(cell)) {
    need(verdict, run.axi_bridge.level == axi_bridge::kLevelIntegrated, "cell did not traverse the timed transport");
  } else {
    need(verdict, false, "unknown v05 cell");
    return;
  }
  for (const auto& tx : run.transactions) {
    need(verdict, !axi_bridge::ground_truth_leaked(tx.axi_bridge.block_reason), "policy block reason contains ground truth");
    need(verdict, !axi_bridge::ground_truth_leaked(tx.axi_bridge.origin), "policy origin contains ground truth");
    need(verdict, !axi_bridge::ground_truth_leaked(tx.axi_bridge.knowledge_basis), "knowledge basis contains ground truth");
    if (!tx.visible.resp_accepted) {
      need(verdict, tx.visible.axi_resp == AxiResp::None, "unresolved transaction presented an OKAY initializer");
      need(verdict, !tx.visible.axi_completed_ok && !tx.visible.axi_completed_err,
           "an unaccepted response was counted as a completion");
    }
    if (tx.visible.axi_completed_ok) {
      need(verdict, tx.visible.resp_accepted && tx.visible.axi_resp == AxiResp::Okay,
           "successful completion without an accepted OKAY");
    }
    if (tx.visible.axi_completed_err) {
      need(verdict, tx.visible.resp_accepted && tx.visible.axi_resp != AxiResp::Okay &&
                       tx.visible.axi_resp != AxiResp::None,
           "error completion was reported as OKAY or as no response");
      need(verdict, !tx.visible.axi_completed_ok, "error completion was counted as success");
    }
    if (tx.is_write && tx.visible.resp_offered && tx.visible.resp_offer_valid && tx.visible.resp_accepted) {
      need(verdict, tx.visible.offered_resp == tx.visible.axi_resp,
           "an accepted write response replaced the offered code");
    }
    if (tx.is_write && tx.axi_bridge.transport_entered) {
      need(verdict, tx.t_aw_hs_ns >= 0 && tx.t_w_last_hs_ns >= 0 && tx.axi_bridge.wlast_accepted,
           "packed write entered transport before address and final W handshake");
      need(verdict, tx.t_aou_packed_ns + 1e-3 >= tx.t_w_last_hs_ns, "packed write was enqueued before accepted WLAST");
    }
    if (tx.is_write && tx.ground.architectural_commit_count > 0) {
      need(verdict, tx.axi_bridge.transport_entered && tx.axi_bridge.wlast_accepted,
           "target commit had no valid write attempt at the target");
    }
  }
  if (run.linkerror_events > 0) {
    need(verdict, run.axi_bridge.linkerror_enter_ns >= 0 &&
                     run.axi_bridge.linkerror_exit_ns >= run.axi_bridge.linkerror_enter_ns,
         "LinkError entry and exit were not both recorded");
    const double observed = run.axi_bridge.linkerror_exit_ns - run.axi_bridge.linkerror_enter_ns;
    need(verdict, observed + 1.0 >= run.axi_bridge.configured_linkerror_residency_ns,
         "observed LinkError residency was shorter than the configured value");
    if (run.axi_bridge.timing_profile == "accelerated_event_order") {
      need(verdict, run.axi_bridge.configured_linkerror_residency_ns < static_cast<double>(axi_bridge::kLinkErrorResidencyNs),
           "an accelerated cell used the selected LinkError minimum");
    }
    if (run.axi_bridge.timing_profile == "linkerror_min_residency") {
      need(verdict, run.axi_bridge.configured_linkerror_residency_ns >= static_cast<double>(axi_bridge::kLinkErrorResidencyNs),
           "minimum-residency cell was not configured with the selected minimum");
      need(verdict, observed + 1.0 >= static_cast<double>(axi_bridge::kLinkErrorResidencyNs),
           "observed LinkError residency was shorter than the selected minimum");
    }
  }

  const Transaction* t0 = issue_tx(run, 0);
  const Transaction* t1 = issue_tx(run, 1);
  need(verdict, t0 != nullptr, "first issue missing");
  if (t0 == nullptr) return;

  if (cell == "clean_write" || cell == "sens_wdt_long" || cell == "resp_before_wdt" || cell == "aw_w_delay" ||
      cell == "w_backpressure" || cell == "bready_backpressure" || cell == "premature_guard" ||
      cell == "duplicate_probe" || cell == "delayed_final_beat" || cell == "offer_replace_probe" ||
      cell == "offer_held_through_wdt") {
    need(verdict, okay(*t0), "write did not complete OKAY");
    need(verdict, commits(run) == 1, "write effect count is not one");
    need(verdict, run.axi_bridge.master_reissues == 0, "clean write armed a master reissue");
    need(verdict, t0->axi_bridge.knowledge == static_cast<int>(axi_bridge::Knowledge::SureEffect),
         "target OKAY knowledge missing");
    need(verdict, t0->axi_bridge.knowledge_basis.find("not_exactly_once") != std::string::npos,
         "OKAY basis must keep the not-exactly-once assumption");
    need(verdict, logged(*t0, "AW_VALID") && logged(*t0, "AW_HS") && logged(*t0, "W_LAST") && logged(*t0, "B_VALID") &&
                     logged(*t0, "B_HS"),
         "write handshake trace incomplete");
    need(verdict, t0->t_aw_hs_ns >= 0 && t0->t_w_last_hs_ns > t0->t_aw_hs_ns, "AW and W were not separately timed");
    need(verdict, t0->t_resp_valid_ns >= 0 && t0->t_completion_ns >= t0->t_resp_valid_ns,
         "completion is not at the response handshake");
  }
  if (cell == "aw_w_delay") {
    need(verdict, t0->t_w_last_hs_ns >= t0->t_aw_hs_ns + 1, "independent AW/W delay did not separate the handshakes");
  }
  if (cell == "w_backpressure") {
    need(verdict, t0->proto.beats_accepted == 2, "backpressured write dropped a beat");
    need(verdict, t0->proto.resp_backpressured || t0->t_w_last_hs_ns > t0->t_w_valid_ns, "W delay was not visible");
  }
  if (cell == "bready_backpressure") {
    need(verdict, t0->proto.resp_backpressured, "BREADY backpressure was not recorded");
    need(verdict, t0->t_completion_ns > t0->t_resp_valid_ns, "B handshake collapsed onto BVALID");
  }
  if (cell == "premature_guard") {
    need(verdict, logged(*t0, "PREMATURE_BVALID_REFUSED"), "premature BVALID was not refused");
    need(verdict, !logged(*t0, "PREMATURE_BVALID_ESCAPED"), "premature BVALID escaped");
  }
  if (cell == "duplicate_probe") {
    need(verdict, logged(*t0, "DUPLICATE_RESPONSE_REFUSED"), "duplicate response was not refused");
    need(verdict, !logged(*t0, "DUPLICATE_RESPONSE_ESCAPED"), "duplicate response escaped");
    need(verdict, okay(*t0), "duplicate probe changed the completed response");
  }
  if (cell == "clean_read" || cell == "rready_backpressure") {
    need(verdict, okay(*t0), "read did not complete OKAY");
    need(verdict, run.axi_bridge.read_applies == 1, "read effect count is not one");
    need(verdict, logged(*t0, "AR_HS") && logged(*t0, "R_LAST"), "read final marker missing");
    need(verdict, t0->proto.rlast_seen, "RLAST was not recorded");
    const int beats = cell == "rready_backpressure" ? 2 : 1;
    need(verdict, static_cast<int>(t0->axi_bridge.rresp.size()) == beats, "read beat count mismatch");
    for (int code : t0->axi_bridge.rresp) need(verdict, code == 0, "per-beat RRESP is not OKAY");
  }
  if (cell == "partial_read_beats") {
    need(verdict, static_cast<int>(t0->axi_bridge.rresp.size()) == 4, "partial read did not account for every beat");
    need(verdict, !t0->axi_bridge.rresp.empty() && t0->axi_bridge.rresp.front() == 0, "already accepted read beat was rewritten");
    if (t0->axi_bridge.rresp.size() == 4) {
      need(verdict, t0->axi_bridge.rresp[1] == 2 && t0->axi_bridge.rresp[2] == 2 && t0->axi_bridge.rresp[3] == 2,
           "unread beats did not complete with SLVERR");
    }
    need(verdict, t0->proto.rlast_seen, "partial read omitted RLAST");
    need(verdict, run.axi_bridge.master_reissues == 0, "partial read armed a master reissue");
  }
  if (cell == "partial_write_link") {
    need(verdict, t0->axi_bridge.drain_beats > 0, "source write beats were not drained");
    need(verdict, commits(run) == 0, "a pre-transport abort still committed");
    need(verdict, run.axi_bridge.master_reissues == 0, "drained write was retried");
    need(verdict, run.linkerror_events >= 1, "link-failure cell did not enter LinkError");
    need(verdict, !t0->axi_bridge.internal_deadlock, "drain was reported as an internal deadlock");
  }
  if (cell == "commit_before" || cell == "no_rewrite_committed") {
    need(verdict, commits(run) == 1, "committed write was lost or repeated");
    need(verdict, run.axi_bridge.master_reissues == 0, "committed write with a lost response was reissued");
    need(verdict, slverr(*t0), "local outcome was not SLVERR");
    need(verdict, t0->axi_bridge.knowledge == static_cast<int>(axi_bridge::Knowledge::Indeterminate),
         "SLVERR was treated as proof about the effect");
    need(verdict, t0->ground.commit_time_ns >= 0 && t0->t_completion_ns > t0->ground.commit_time_ns,
         "commit was not before local completion");
    if (cell == "no_rewrite_committed") need(verdict, run.counter == 8, "counter effect was not exactly one increment");
  }
  if (cell == "commit_at") {
    need(verdict, commits(run) == 1, "same-delta abort lost or repeated the effect");
    need(verdict, slverr(*t0), "same-delta abort did not complete SLVERR");
    need(verdict, run.axi_bridge.master_reissues == 0, "same-delta abort reissued the write");
    need(verdict, t0->ground.commit_time_ns >= 0 && t0->t_completion_ns >= 0, "commit-at times missing");
  }
  if (cell == "delayed_final_beat") {
    need(verdict, t0->t_w_last_hs_ns >= t0->t_w_valid_ns + 25, "final write beat was not delayed");
  }
  if (cell == "offer_replace_probe") {
    need(verdict, logged(*t0, "OFFER_REPLACEMENT_REFUSED"), "a later offer replaced the first response");
    need(verdict, !logged(*t0, "OFFER_REPLACEMENT_ESCAPED"), "response replacement escaped");
  }
  if (cell == "offer_held_through_wdt") {
    need(verdict, t0->axi_bridge.origin.find("watchdog") == std::string::npos, "backpressured OKAY was replaced by the watchdog");
    need(verdict, t0->visible.offered_resp == AxiResp::Okay && t0->visible.resp_offer_valid, "offered code was not OKAY");
    need(verdict, t0->t_completion_ns > t0->t_aw_hs_ns + 200, "handshake did not stay pending across the watchdog instant");
  }
  if (cell == "commit_after" || cell == "commit_after_min_cfg") {
    need(verdict, slverr(*t0), "early local completion was not SLVERR");
    need(verdict, commits(run) >= 1, "remote commit after local SLVERR did not occur");
    need(verdict, t0->ground.commit_time_ns > t0->t_completion_ns, "commit was not after local completion");
    need(verdict, run.axi_bridge.master_reissues == 0, "local SLVERR before commit reissued the write");
    need(verdict, t0->axi_bridge.knowledge == static_cast<int>(axi_bridge::Knowledge::Indeterminate),
         "early SLVERR was treated as non-execution");
    need(verdict, t0->visible.resp_accepted, "local SLVERR was only offered");
    if (cell == "commit_after_min_cfg") {
      need(verdict, run.linkerror_events == 0, "independence control entered LinkError");
      need(verdict, run.axi_bridge.timing_profile == "minimum_residency_configured_not_entered",
           "independence control was not labeled");
      need(verdict, run.axi_bridge.configured_linkerror_residency_ns >= static_cast<double>(axi_bridge::kLinkErrorResidencyNs),
           "independence control did not configure the selected minimum");
      need(verdict, run.axi_bridge.linkerror_enter_ns < 0, "independence control recorded a LinkError entry");
      need(verdict, t0->t_completion_ns < 1000000, "local completion waited for the unused LinkError residency");
    }
  }
  if (cell == "resp_before_wdt" || cell == "sens_wdt_long") {
    need(verdict, t0->axi_bridge.origin.find("watchdog") == std::string::npos, "long experimental timer fired before the response");
  }
  if (cell == "resp_tie_watchdog_first") {
    need(verdict, run.axi_bridge.tie_applied == "watchdog_then_offer", "watchdog-first tie was not applied");
    need(verdict, slverr(*t0), "watchdog-first tie did not produce the local SLVERR");
    need(verdict, t0->axi_bridge.origin.find("watchdog") != std::string::npos, "watchdog-first tie kept a target response");
  }
  if (cell == "resp_tie_offer_first") {
    need(verdict, run.axi_bridge.tie_applied == "offer_then_watchdog", "offer-first tie was not applied");
    need(verdict, okay(*t0), "offer-first tie replaced the target response");
    need(verdict, t0->axi_bridge.origin.find("watchdog") == std::string::npos, "offer-first tie still fired a second response");
  }
  if (cell == "resp_after_wdt") {
    need(verdict, slverr(*t0) && t0->axi_bridge.origin.find("watchdog") != std::string::npos, "watchdog did not complete first");
    need(verdict, run.late_responses_discarded >= 1, "late target response was not discarded");
    need(verdict, run.axi_bridge.master_reissues == 0, "watchdog SLVERR reissued a write");
  }
  if (cell == "same_id_order") {
    need(verdict, t1 != nullptr, "younger same-id request missing");
    if (t1 != nullptr) {
      need(verdict, logged(*t1, "HELD_SAME_ID"), "younger same-id response was not held");
      need(verdict, okay(*t0) && okay(*t1), "same-id pair did not both complete");
      need(verdict, t0->t_completion_ns <= t1->t_completion_ns, "younger same-id response overtook the older one");
    }
  }
  if (cell == "different_id") {
    need(verdict, t1 != nullptr && okay(*t0) && okay(*t1), "different-id pair did not complete");
    if (t1 != nullptr) {
      need(verdict, t1->t_completion_ns < t0->t_completion_ns, "unrelated id did not pass a backpressured id");
    }
  }
  if (cell == "late_id_reuse") {
    need(verdict, t1 != nullptr, "reused-id request missing");
    need(verdict, t0->axi_bridge.origin.find("watchdog") != std::string::npos, "first attempt was not the timed-out one");
    need(verdict, run.late_responses_discarded >= 1, "late response after id reuse was not discarded");
    if (t1 != nullptr) {
      need(verdict, okay(*t1), "the new attempt was completed by the old response or did not complete");
      need(verdict, t1->axi_bridge.logical != t0->axi_bridge.logical, "id reuse reused the policy logical identity");
    }
    need(verdict, run.axi_bridge.master_reissues == 0, "id reuse became an automatic write retry");
  }
  if (cell == "read_retry_in" || cell == "sens_delay_100" || cell == "sens_delay_1000") {
    need(verdict, run.axi_bridge.master_reissues == 1, "repeatable read did not reissue once");
    need(verdict, run.axi_bridge.read_applies == 2, "read retry did not execute twice");
    need(verdict, run.axi_bridge.software_reissues == 0, "automatic read retry was counted as software");
    bool saw_okay = false;
    for (const auto& tx : run.transactions) {
      if (okay(tx)) saw_okay = true;
    }
    need(verdict, saw_okay, "read retry did not finish OKAY");
  }
  if (cell == "read_retry_out" || cell == "read_side_effect" || cell == "defaults_no_retry" ||
      cell == "exclusive_no_retry" || cell == "decerr_no_retry") {
    need(verdict, run.axi_bridge.master_reissues == 0, "forbidden automatic retry was issued");
    need(verdict, run.axi_bridge.read_applies == 1, "blocked read still executed twice");
  }
  if (cell == "read_retry_out" || cell == "read_side_effect" || cell == "defaults_no_retry") {
    need(verdict, std::string(t0->axi_bridge.block_reason).find("outside_side_effect_free_region") != std::string::npos,
         "read block reason was not the region rule");
  }
  if (cell == "exclusive_no_retry") {
    need(verdict, std::string(t0->axi_bridge.block_reason).find("exclusive") != std::string::npos,
         "exclusive read was not blocked from automatic retry");
  }
  if (cell == "decerr_no_retry") {
    need(verdict, std::string(t0->axi_bridge.block_reason).find("decerr") != std::string::npos, "DECERR was not blocked");
    need(verdict, t0->axi_bridge.knowledge == static_cast<int>(axi_bridge::Knowledge::Indeterminate), "DECERR knowledge was not indeterminate");
  }
  if (cell == "retry_sticky_block" || cell == "retry_link_down") {
    need(verdict, run.axi_bridge.master_reissues == 0, "a blocked queued retry was still issued");
    need(verdict, run.axi_bridge.retries_aborted_link >= 1, "queued retry was not aborted by link state");
  }
  if (cell == "quiesce_drops_retry") {
    need(verdict, run.axi_bridge.quiesced, "experimental consec_max 1 did not quiesce");
    need(verdict, run.axi_bridge.retries_aborted_quiesce >= 1, "queued retry was not dropped at quiesce");
    need(verdict, run.axi_bridge.master_reissues == 0, "quiesce still issued the retry");
  }
  if (cell == "escalation_outstanding") {
    need(verdict, run.axi_bridge.quiesced, "three write errors did not quiesce");
    need(verdict, run.axi_bridge.issues_refused >= 1, "a new issue during quiesce was accepted");
    need(verdict, run.axi_bridge.open_at_quiesce >= 1, "quiesce happened with nothing else outstanding");
    need(verdict, run.axi_bridge.master_reissues == 0, "escalation reissued a write");
    need(verdict, t1 != nullptr, "later issue missing");
  }
  if (cell == "no_rewrite_unreached") {
    need(verdict, commits(run) == 0, "an unreached write still committed");
    need(verdict, run.axi_bridge.master_reissues == 0, "an unreached write was automatically reissued");
    need(verdict, slverr(*t0), "unreached write did not end in local SLVERR");
  }
  if (cell == "software_store") {
    need(verdict, run.axi_bridge.software_reissues == 1, "explicit software reissue did not run");
    need(verdict, run.axi_bridge.master_reissues == 0, "software reissue was also an automatic master reissue");
    need(verdict, run.axi_bridge.mem_value == 0xA5, "idempotent store changed the final value");
    need(verdict, run.axi_bridge.write_apps == 2, "idempotent store was not applied twice");
  }
  if (cell == "software_increment") {
    need(verdict, run.axi_bridge.software_reissues == 1, "overlapping software reissue did not run");
    need(verdict, run.axi_bridge.master_reissues == 0, "software increment used automatic master retry");
    need(verdict, run.counter == 2, "second increment did not change the counter");
  }
  if (cell == "recovery_retrain") {
    need(verdict, run.retrain_events >= 1, "Retrain did not occur");
    need(verdict, run.linkerror_events == 0, "Retrain was reported as LinkError");
    need(verdict, run.axi_bridge.master_reissues == 0, "Retrain became a master reissue");
    bool entered = false;
    for (const auto& note : run.axi_bridge.recovery_notes) {
      if (note.find("\"when\":\"enter\"") != std::string::npos) entered = true;
    }
    need(verdict, entered, "Retrain produced no recovery snapshot");
    need(verdict, run.axi_bridge.retrain_exit_ns > run.axi_bridge.retrain_enter_ns, "Retrain entry/exit missing");
    need(verdict, run.axi_bridge.retrain_exit_ns - run.axi_bridge.retrain_enter_ns <
                     static_cast<double>(axi_bridge::kLinkErrorResidencyNs),
         "LinkError residency was applied to Retrain");
  }
  if (cell == "recovery_linkreset") {
    need(verdict, run.linkreset_events >= 1, "LinkReset did not occur");
    need(verdict, run.axi_bridge.master_reissues == 0, "LinkReset became a master reissue");
    need(verdict, run.axi_bridge.linkreset_exit_ns > run.axi_bridge.linkreset_enter_ns, "LinkReset entry/exit missing");
    need(verdict, run.axi_bridge.linkreset_exit_ns - run.axi_bridge.linkreset_enter_ns <
                     static_cast<double>(axi_bridge::kLinkErrorResidencyNs),
         "LinkError residency was applied to LinkReset");
  }
  if (cell == "recovery_linkerror") {
    need(verdict, run.linkerror_events >= 1, "LinkError did not occur");
    need(verdict, run.axi_bridge.master_reissues == 0, "LinkError became a master reissue");
    bool flushed = false;
    bool credits_not_reinited = false;
    for (const auto& note : run.axi_bridge.recovery_notes) {
      if (note.find("\"when\":\"after\"") != std::string::npos && note.find("\"retry0\":0") != std::string::npos) {
        flushed = true;
      }
      if (note.find("\"reinit_credits\":false") != std::string::npos) credits_not_reinited = true;
    }
    need(verdict, flushed, "LinkError flush did not record an empty retry buffer");
    need(verdict, credits_not_reinited, "flush claimed a credit reinitialization");
  }
  if (cell == "missing_wlast" || cell == "missing_final_beat" || cell == "wlast_ready_low" ||
      cell == "older_incomplete_same_id" || cell == "withheld_ready" || cell == "slverr_offered_held" ||
      cell == "partial_read_held") {
    need(verdict, t0->axi_bridge.assumption_violated, "missing progress was not reported as an assumption violation");
    need(verdict, !t0->axi_bridge.internal_deadlock && !run.deadlock,
         "missing progress was turned into an internal deadlock");
    need(verdict, !t0->visible.resp_accepted && t0->visible.axi_resp == AxiResp::None,
         "a stalled transaction was reported as an accepted response");
  }
  if (cell == "missing_wlast") {
    need(verdict, logged_name(*t0, "W_HS_0") && logged_name(*t0, "WLAST_ABSENT") && !logged_name(*t0, "W_LAST"),
         "missing WLAST did not accept the beat without WLAST");
    need(verdict, t0->axi_bridge.terminal == "UnresolvedMasterWlast", "missing WLAST terminal was not UnresolvedMasterWlast");
    need(verdict, !t0->axi_bridge.transport_entered && t0->ground.architectural_commit_count == 0,
         "the write without WLAST was transported or committed");
    need(verdict, !t0->visible.resp_offered, "a response was offered for a write that never finished its data");
    need(verdict, t1 != nullptr && okay(*t1) && t1->axi_id != t0->axi_id, "a different id did not continue");
  }
  if (cell == "missing_final_beat") {
    need(verdict, logged(*t0, "FINAL_BEAT_ABSENT") && !logged(*t0, "W_VALID_0") && !logged(*t0, "W_LAST"),
         "the final beat was offered");
    need(verdict, t0->axi_bridge.terminal == "UnresolvedMasterData", "missing final beat terminal mismatch");
    need(verdict, !t0->axi_bridge.transport_entered && t0->ground.architectural_commit_count == 0,
         "a missing final beat was transported or committed");
    need(verdict, t1 != nullptr && okay(*t1), "a different id did not continue past a missing final beat");
  }
  if (cell == "wlast_ready_low") {
    need(verdict, logged_name(*t0, "W_LAST_OFFERED") && logged_name(*t0, "W_READY_LOW") &&
                     !logged_name(*t0, "W_LAST") && !logged_name(*t0, "W_HS_0"),
         "WLAST offered with WREADY low still handshaked");
    need(verdict, !t0->axi_bridge.transport_entered && t0->ground.architectural_commit_count == 0,
         "a beat with WREADY low was transported or committed");
    need(verdict, t1 != nullptr && okay(*t1), "a different id did not continue while WREADY stayed low");
  }
  if (cell == "older_incomplete_same_id") {
    need(verdict, t1 != nullptr, "younger same-id write missing");
    need(verdict, logged(*t0, "FINAL_BEAT_ABSENT") && !t0->axi_bridge.transport_entered &&
                     t0->ground.architectural_commit_count == 0,
         "the older incomplete write was transported or committed");
    if (t1 != nullptr) {
      need(verdict, t1->axi_id == t0->axi_id && t1->axi_bridge.logical != t0->axi_bridge.logical,
           "same-id pair was not two logical operations");
      need(verdict, t1->axi_bridge.wlast_accepted && t1->axi_bridge.transport_entered && t1->ground.architectural_commit_count == 1,
           "the younger completed write did not commit on its own attempt");
      need(verdict, !t1->visible.resp_accepted &&
                       (logged(*t1, "HELD_SAME_ID") || t1->axi_bridge.terminal == "BlockedOnOlderSameId"),
           "the younger response was not held by same-id ordering");
      need(verdict, t0->ground.architectural_commit_count == 0, "the commit was attributed to the older write");
    }
  }
  if (cell == "different_id_while_stalled") {
    need(verdict, !t0->axi_bridge.transport_entered && t0->ground.architectural_commit_count == 0, "stalled id made progress");
    need(verdict, t1 != nullptr && t1->axi_id != t0->axi_id && okay(*t1) && t1->ground.architectural_commit_count == 1,
         "the other id did not complete");
  }
  if (cell == "withheld_ready") {
    need(verdict, t1 != nullptr && t1->visible.classified, "the later same-id request was not classified");
    need(verdict, logged(*t0, "B_VALID") && !logged(*t0, "B_HS"), "withheld BREADY still handshaked");
    need(verdict, t0->visible.resp_offered && t0->visible.resp_offer_valid && t0->visible.offered_resp == AxiResp::Okay,
         "withheld BREADY did not keep an offered OKAY");
    need(verdict, !t0->visible.resp_accepted, "withheld BREADY was counted as accepted");
  }
  if (cell == "slverr_offered_held") {
    need(verdict, t0->visible.resp_offered && t0->visible.offered_resp == AxiResp::Slverr,
         "SLVERR was not the offered code");
    need(verdict, !t0->visible.resp_accepted && !t0->visible.axi_completed_err && !t0->visible.axi_completed_ok,
         "an unaccepted SLVERR was counted as a completion");
  }
  if (cell == "partial_read_held") {
    need(verdict, !t0->axi_bridge.read_beats.empty() && t0->axi_bridge.read_beats.front().accepted &&
                     t0->axi_bridge.read_beats.front().accepted_code == 0,
         "the first read beat was not accepted as OKAY");
    bool later_open = false;
    for (std::size_t i = 1; i < t0->axi_bridge.read_beats.size(); ++i) {
      if (t0->axi_bridge.read_beats[i].offered && !t0->axi_bridge.read_beats[i].accepted) later_open = true;
    }
    need(verdict, later_open, "no later read beat stayed offered and unaccepted");
    need(verdict, !t0->visible.resp_accepted && !okay(*t0), "a partial read was counted as a completed OKAY");
  }
  if (cell == "min_commit_lost_resp") {
    need(verdict, commits(run) == 1 && run.counter == 8, "committed write effect was not one increment");
    need(verdict, slverr(*t0) && run.axi_bridge.master_reissues == 0, "lost response was not one local SLVERR without reissue");
    need(verdict, t0->t_completion_ns >= 0 && run.axi_bridge.transport_permitted_ns > t0->t_completion_ns,
         "local SLVERR waited for recovery to permit transport");
    need(verdict, t0->axi_bridge.knowledge == static_cast<int>(axi_bridge::Knowledge::Indeterminate),
         "local SLVERR was treated as proof about the effect");
  }
  if (cell == "min_discard_before_commit") {
    need(verdict, commits(run) == 0 && slverr(*t0) && run.axi_bridge.master_reissues == 0,
         "a discarded request was committed or reissued");
  }
  if (cell == "min_retry_during_linkerror" || cell == "min_retry_sticky") {
    need(verdict, run.axi_bridge.master_reissues == 0, "a gated read retry was issued");
    need(verdict, run.axi_bridge.retries_aborted_link >= 1, "the queued retry was not aborted by link state");
  }
  if (cell == "min_same_id_recovery") {
    need(verdict, t1 != nullptr && t0->axi_id == t1->axi_id, "same-id recovery pair missing");
    need(verdict, run.axi_bridge.master_reissues == 0 && run.retrain_events == 0, "same-id recovery changed mechanism");
    need(verdict, t1 != nullptr && slverr(*t0) && slverr(*t1), "same-id recovery did not close both writes with an accepted SLVERR");
    if (t1 != nullptr) {
      need(verdict, t0->t_completion_ns <= t1->t_completion_ns, "younger same-id response overtook the older one");
    }
  }
  if (cell == "min_late_after_close") {
    need(verdict, slverr(*t0) && run.late_responses_discarded >= 1 && run.axi_bridge.master_reissues == 0,
         "late response after local closure was not discarded");
    need(verdict, t0->t_completion_ns >= 0 && run.axi_bridge.transport_permitted_ns > t0->t_completion_ns,
         "local error completion waited for recovery");
    need(verdict, t0->ground.commit_time_ns >= 0 && t0->ground.commit_time_ns <= t0->t_completion_ns,
         "this late-response cell was not a commit-then-local-SLVERR case");
  }
  if (cell == "min_recovery_occupied") {
    need(verdict, run.linkerror_events >= 1 && run.retrain_events == 0 && run.linkreset_events == 0,
         "occupied recovery did not stay a LinkError");
    need(verdict, run.axi_bridge.master_reissues == 0, "occupied recovery reissued a write");
    bool flushed = false;
    for (const auto& note : run.axi_bridge.recovery_notes) {
      if (note.find("\"when\":\"enter\"") != std::string::npos && note.find("\"retry0\":1") != std::string::npos) {
        flushed = true;
      }
    }
    need(verdict, flushed, "LinkError entry did not show an occupied retry buffer");
  }
  if (cell == "per_id_fault") {
    need(verdict, t0->axi_bridge.id_fault, "the SLVERR id did not record a fault");
    need(verdict, t1 != nullptr && okay(*t1) && !t1->axi_bridge.id_fault, "a different id inherited the fault or failed");
  }
  if (cell == "sens_outstanding") {
    need(verdict, t1 != nullptr && okay(*t0) && okay(*t1), "outstanding-depth pair did not complete");
    need(verdict, run.axi_bridge.master_reissues == 0, "outstanding depth caused a master reissue");
  }
  (void)std::fabs(0);
}

namespace experiments {

void register_axi_bridge(Registry& r) {
  r.add(
      "axi_bridge",
      [](Config& config, Scenario& scenario) {
        prepare_axi_bridge(config, scenario);
        apply_format_resources(config);
      },
      check_axi_bridge);
}

}  // namespace experiments

}  // namespace ucie
