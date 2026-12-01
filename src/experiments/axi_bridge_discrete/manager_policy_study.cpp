#include "axi_bridge/manager_policy.hpp"

#include <fstream>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

namespace {

int fails = 0;
std::vector<std::string> unexpected;
std::vector<std::string> expected_counterexamples;

struct Scenario {
  std::string name;
  bool pass = false;
  std::string fields;
};
std::vector<Scenario> scenarios;

struct MatrixRow {
  std::string name;
  std::string cls;
  std::string delay;
  std::string region;
  std::string note;
};
std::vector<MatrixRow> matrix;

void expect(bool cond, const char* text, int line) {
  if (!cond) {
    std::cerr << "FAIL " << line << " " << text << "\n";
    ++fails;
  }
}

#define EXPECT(c) expect((c), #c, __LINE__)

void keep(const std::string& name, bool pass, const std::string& specific) {
  const std::string fields =
      std::string("\"model_path\": \"discrete_bridge_v05\", \"integration_level\": \"discrete_only\", "
                  "\"systemc_path\": \"not_integrated\", ") +
      specific;
  scenarios.push_back(Scenario{name, pass, fields});
  if (!pass) {
    std::cerr << "FAIL scenario " << name << "\n";
    ++fails;
  }
}

void note(const char* name, const char* cls, const char* delay, const char* region, const char* text) {
  matrix.push_back(MatrixRow{name, cls, delay, region, text});
}

bool policy_clean(const ucie::axi_bridge::Master& master, const char* name) {
  const auto found = ucie::axi_bridge::detect_violations(master.observations);
  if (found.empty()) return true;
  for (const char* code : found) unexpected.push_back(std::string(name) + ":" + code);
  return false;
}

ucie::axi_bridge::Request read_req(int axi_id, std::uint64_t address, bool side = false) {
  ucie::axi_bridge::Request req;
  req.axi_id = axi_id;
  req.address = address;
  req.attributes = 0x11;
  req.side_effecting = side;
  req.beats = 1;
  return req;
}

ucie::axi_bridge::Request write_req(int axi_id, std::uint64_t address) {
  ucie::axi_bridge::Request req = read_req(axi_id, address);
  req.is_write = true;
  req.attributes = 0x22;
  return req;
}

ucie::axi_bridge::Master experimental() {
  ucie::axi_bridge::Master master;
  master.retry_delay_ns = 250;
  master.regions.push_back({0x1000ull, 0x1fffull});
  return master;
}

const ucie::axi_bridge::AttemptRecord& last_of(const ucie::axi_bridge::Master& master, int logical) {
  return master.attempts[static_cast<std::size_t>(master.logicals[static_cast<std::size_t>(logical)].attempts.back())];
}

bool trace_has(const ucie::axi_bridge::Master& master, const char* mechanism, const char* action) {
  for (const auto& row : master.trace) {
    if (std::string(row.mechanism) == mechanism && std::string(row.action) == action) return true;
  }
  return false;
}

void test_writes() {
  using namespace ucie::axi_bridge;
  Master lost;
  const int committed = lost.issue(write_req(1, 0x42));
  const bool lost_ok = lost.present_write(committed, true, WriteEnd::LocalSlverr, kOkay) && lost.accept(committed);
  const auto& lost_attempt = last_of(lost, committed);
  const bool lost_pass = lost_ok && lost.master_reissues == 0 && lost.software_reissues == 0 &&
                         lost.ucie_transport_replays == 0 && lost.logicals[0].final_resp == kSlverr &&
                         lost.logicals[0].final_target_bytes == 1 &&
                         lost.logicals[0].knowledge == Knowledge::Indeterminate &&
                         std::string(lost_attempt.block_reason) == "mst_wr_retry_max" &&
                         std::string(lost_attempt.origin) == "local_abort" && !lost.slverr_cause_visible &&
                         lost.attempts.size() == 1 && policy_clean(lost, "write_committed");
  keep("write_committed_response_lost_no_automatic_retry", lost_pass,
       "\"automatic_writes\": 1, \"target_bytes\": 1, \"observer_knowledge\": \"INDETERMINATE\", "
       "\"local_protocol\": \"SLVERR\", \"mechanism\": \"initial_attempt\", \"ucie_transport_replays\": 0");
  note("write_committed_response_lost_no_automatic_retry", "policy", "unresolved", "unconfigured",
       "Committed write, lost response, local SLVERR, no master reissue.");

  Master missed;
  const int never = missed.issue(write_req(1, 0x42));
  const bool never_ok = missed.present_write(never, false, WriteEnd::LocalSlverr, kOkay) && missed.accept(never);
  const bool never_pass = never_ok && missed.master_reissues == 0 && missed.logicals[0].final_resp == kSlverr &&
                          missed.logicals[0].final_target_bytes == 0 &&
                          missed.logicals[0].knowledge == Knowledge::Indeterminate &&
                          missed.attempts.size() == 1 && policy_clean(missed, "write_never");
  keep("write_never_reaches_no_automatic_retry", never_pass,
       "\"automatic_writes\": 1, \"target_bytes\": 0, \"observer_knowledge\": \"INDETERMINATE\", "
       "\"local_protocol\": \"SLVERR\", \"mechanism\": \"initial_attempt\"");
  note("write_never_reaches_no_automatic_retry", "policy", "unresolved", "unconfigured",
       "Write data discarded before the target. Local SLVERR. No master reissue.");

  Master target;
  const int seen = target.issue(write_req(1, 0x42));
  const bool seen_ok = target.present_write(seen, true, WriteEnd::TargetResp, kSlverr) && target.accept(seen);
  const bool classification_equal = lost.logicals[0].final_resp == missed.logicals[0].final_resp &&
                                    lost.logicals[0].final_resp == target.logicals[0].final_resp &&
                                    lost.logicals[0].knowledge == missed.logicals[0].knowledge &&
                                    lost.logicals[0].knowledge == target.logicals[0].knowledge;
  const auto hist_lost = ucie::axi_bridge::axi_visible_events(*lost.bridge.get(last_of(lost, committed).bridge_index));
  const auto hist_missed = ucie::axi_bridge::axi_visible_events(*missed.bridge.get(last_of(missed, never).bridge_index));
  const auto hist_target = ucie::axi_bridge::axi_visible_events(*target.bridge.get(last_of(target, seen).bridge_index));
  const bool histories_equal = hist_lost == hist_missed && hist_lost == hist_target && !hist_lost.empty();
  auto hist_mutated = hist_lost;
  hist_mutated.push_back(ucie::axi_bridge::Ev::BValid);
  const bool history_compare_detects_a_difference = hist_lost != hist_mutated;
  const bool origins_differ =
      std::string(last_of(lost, committed).origin) == "local_abort" &&
      std::string(last_of(missed, never).origin) == "local_abort" &&
      std::string(last_of(target, seen).origin) == "target_response";
  const bool knowledge_ignores_bytes =
      ucie::axi_bridge::effect_knowledge(kSlverr, Origin::LocalAbort) == Knowledge::Indeterminate &&
      ucie::axi_bridge::effect_knowledge(kSlverr, Origin::Target) == Knowledge::Indeterminate &&
      std::string(ucie::axi_bridge::effect_knowledge_basis(kSlverr, Origin::LocalAbort))
          .find("byte_count_not_consulted") != std::string::npos;
  const bool bytes_differ = lost.logicals[0].final_target_bytes != missed.logicals[0].final_target_bytes;
  const bool no_second_issue = lost.master_reissues + missed.master_reissues + target.master_reissues == 0;
  // No automatic issue is not any of the four retry-safety conditions.
  const bool confirmed_prior_execution = false;
  const bool proven_non_execution_and_no_future_effect = false;
  const bool idempotent_operation_contract = false;
  const bool target_duplicate_suppression = false;
  const bool uncertainty = seen_ok && classification_equal && histories_equal &&
                           history_compare_detects_a_difference && origins_differ && knowledge_ignores_bytes &&
                           bytes_differ && target.logicals[0].final_target_bytes == 1 && no_second_issue &&
                           !lost.slverr_cause_visible && !confirmed_prior_execution &&
                           !proven_non_execution_and_no_future_effect && !idempotent_operation_contract &&
                           !target_duplicate_suppression && policy_clean(target, "write_uncertainty");
  keep("write_uncertainty_not_distinguished", uncertainty,
       "\"comparison\": \"axi_visible_handshake_histories\", \"histories_equal\": true, "
       "\"classification_equal\": true, \"classification_equality_is_not_the_history_comparison\": true, "
       "\"ground_bytes_committed_lost\": 1, \"ground_bytes_never\": 0, \"ground_bytes_target_slverr\": 1, "
       "\"observer_distinguishes\": false, \"automatic_second_issue\": false, "
       "\"confirmed_prior_execution\": false, \"proven_non_execution_and_no_future_effect\": false, "
       "\"idempotent_operation_contract\": false, \"target_duplicate_suppression\": false, "
       "\"outcome_reconstructed\": false");
  note("write_uncertainty_not_distinguished", "policy", "unresolved", "unconfigured",
       "AXI-visible histories match. Classification equality is a separate check. "
       "No second issue is not confirmed execution, proven non-execution, idempotence, or duplicate suppression.");
}

void test_read_policy() {
  using namespace ucie::axi_bridge;
  Master plain;
  const int blocked = plain.issue(read_req(4, 0x1000));
  bool plain_ok = plain.present_read(blocked, kSlverr, false) && plain.accept(blocked);
  plain_ok = plain_ok && plain.master_reissues == 0 && plain.logicals[0].reported &&
             std::string(last_of(plain, blocked).block_reason) == "outside_side_effect_free_region";
  Master region_only;
  region_only.regions.push_back({0x1000ull, 0x1fffull});
  const int delayed = region_only.issue(read_req(4, 0x1000));
  bool delay_ok = region_only.present_read(delayed, kSlverr, false) && region_only.accept(delayed);
  delay_ok = delay_ok && region_only.master_reissues == 0 &&
             std::string(last_of(region_only, delayed).block_reason) == "mst_retry_delay_unresolved";
  Master delay_only;
  delay_only.retry_delay_ns = 250;
  const int unmapped = delay_only.issue(read_req(4, 0x1000));
  bool map_ok = delay_only.present_read(unmapped, kSlverr, false) && delay_only.accept(unmapped);
  map_ok = map_ok && delay_only.master_reissues == 0 &&
           std::string(last_of(delay_only, unmapped).block_reason) == "outside_side_effect_free_region" &&
           !plain.delay_is_project_default && !plain.region_is_project_map &&
           !plain.bounds_are_confirmed_project_defaults && policy_clean(plain, "defaults") &&
           policy_clean(region_only, "delay_unresolved") && policy_clean(delay_only, "region_empty");
  keep("integrated_defaults_block_read_retry", plain_ok && delay_ok && map_ok,
       "\"rd_retry_max\": 2, \"wr_retry_max\": 0, \"consec_max\": 3, \"bounds_label\": "
       "\"draft_start_register_adjustable\", \"delay\": \"unresolved\", \"region\": \"unconfigured\", "
       "\"experimental_delay_ns\": 250, \"experimental_delay_is_project_default\": false");
  note("integrated_defaults_block_read_retry", "policy", "unresolved", "unconfigured",
       "Draft bounds are present. Empty region and unresolved delay each block a read retry.");

  Master okm = experimental();
  EXPECT(okm.retry_delay_ns != kRetrainModelNs);
  EXPECT(okm.retry_delay_ns != kLinkErrorResidencyNs);
  EXPECT(okm.retry_delay_ns != kReplayTimeoutNs);
  const int ok_id = okm.issue(read_req(4, 0x1000));
  bool ok = okm.present_read(ok_id, kSlverr, false) && okm.accept(ok_id);
  ok = ok && okm.has_live_retry() && !okm.logicals[0].reported && okm.slverr_cnt == 1 && okm.consec == 0;
  okm.advance_to(okm.retry_delay_ns);
  ok = ok && okm.master_reissues == 1 && okm.attempts.size() == 2;
  const auto& first = okm.attempts[0];
  const auto& second = okm.attempts[1];
  ok = ok && second.mechanism == Mechanism::MasterReissue && second.address == first.address &&
       second.axi_id == first.axi_id && second.attributes == first.attributes &&
       second.generation != first.generation &&
       okm.present_read(ok_id, kOkay, false) && okm.accept(ok_id);
  ok = ok && okm.logicals[0].final_resp == kOkay && okm.consec == 0 && okm.slverr_cnt == 1 &&
       first.data_discarded && !okm.attempts[1].data_discarded && trace_has(okm, "master_reissue", "reissue") &&
       !trace_has(okm, "ucie_transport_replay", "reissue") && okm.ucie_transport_replays == 0 &&
       policy_clean(okm, "read_retry_succeeds");
  keep("read_retry_succeeds", ok,
       "\"experimental_delay_ns\": 250, \"experimental_region\": \"0x1000-0x1fff\", \"master_reissues\": 1, "
       "\"final_resp\": \"OKAY\", \"discarded_failed_read_data\": true, \"ucie_transport_replays\": 0, "
       "\"delay_equals_retrain_or_residency\": false");
  note("read_retry_succeeds", "policy", "experiment_250ns", "experiment_0x1000_0x1fff",
       "One master reissue of the same address, ID, and attributes. Second attempt returns OKAY.");

  Master bound = experimental();
  const int bound_id = bound.issue(read_req(4, 0x1800));
  bool bound_ok = true;
  for (int i = 0; i < 2; ++i) {
    bound_ok = bound_ok && bound.present_read(bound_id, kSlverr, false) && bound.accept(bound_id);
    bound.advance_to(bound.now + bound.retry_delay_ns);
  }
  bound_ok = bound_ok && bound.present_read(bound_id, kSlverr, false) && bound.accept(bound_id);
  bound_ok = bound_ok && bound.master_reissues == 2 && bound.attempts.size() == 3 && bound.slverr_cnt == 3 &&
             bound.consec == 1 && !bound.quiesced && bound.logicals[0].reported &&
             bound.logicals[0].final_resp == kSlverr &&
             std::string(bound.err_log.attempt_mechanism) == "master_reissue" && !bound.has_live_retry() &&
             policy_clean(bound, "read_retry_bound");
  keep("read_retry_bound", bound_ok,
       "\"rd_retry_max\": 2, \"attempts\": 3, \"master_reissues\": 2, \"slverr_cnt\": 3, \"consec\": 1, "
       "\"counter_scope\": \"each_accepted_attempt\", \"consec_scope\": \"final_logical_slverr\"");
  note("read_retry_bound", "policy", "experiment_250ns", "experiment_0x1000_0x1fff",
       "Two retries then the error is reported. Three SLVERR attempts increment the counter by three and "
       "the consecutive count by one.");

  Master side = experimental();
  const int outside = side.issue(read_req(5, 0x2000));
  bool side_ok = side.present_read(outside, kSlverr, false) && side.accept(outside);
  const int flagged = side.issue(read_req(6, 0x1000, true));
  side_ok = side_ok && side.present_read(flagged, kSlverr, false) && side.accept(flagged);
  side_ok = side_ok && side.master_reissues == 0 && side.logicals[0].reported && side.logicals[1].reported &&
            std::string(last_of(side, outside).block_reason) == "outside_side_effect_free_region" &&
            std::string(last_of(side, flagged).block_reason) == "outside_side_effect_free_region" &&
            policy_clean(side, "side_effecting_read");
  keep("side_effecting_read_not_retried", side_ok,
       "\"outside_region_retries\": 0, \"flagged_side_effect_retries\": 0, \"region_is_project_map\": false");
  note("side_effecting_read_not_retried", "policy", "experiment_250ns", "experiment_0x1000_0x1fff",
       "An address outside the experimental region and a side-effecting flag inside it are both final SLVERRs.");

  Master dec = experimental();
  const int warm = dec.issue(write_req(1, 0x1000));
  bool dec_ok = dec.present_write(warm, true, WriteEnd::LocalSlverr, kSlverr) && dec.accept(warm) && dec.consec == 1;
  const int dread = dec.issue(read_req(2, 0x1000));
  dec_ok = dec_ok && dec.present_read(dread, kDecerr, false) && dec.accept(dread);
  const int dwrite = dec.issue(write_req(3, 0x1000));
  dec_ok = dec_ok && dec.present_write(dwrite, true, WriteEnd::TargetResp, kDecerr) && dec.accept(dwrite);
  dec_ok = dec_ok && dec.master_reissues == 0 && dec.decerr_cnt == 2 && dec.consec == 0 && !dec.quiesced &&
           dec.logicals[1].final_resp == kDecerr && dec.logicals[2].final_resp == kDecerr &&
           last_of(dec, dread).bridge_resp == kSlverr && last_of(dec, dread).decerr_terminal_absent &&
           !dec.addr_window_implemented && std::string(last_of(dec, dread).block_reason) == "decerr_retry_bound_0" &&
           policy_clean(dec, "decerr");
  keep("decerr_not_retried", dec_ok,
       "\"policy_resp\": 3, \"bridge_terminal_has_decerr\": false, \"addr_window\": false, "
       "\"consistent_decerr\": false, \"retries\": 0, \"consec_after_decerr\": 0");
  note("decerr_not_retried", "policy", "experiment_250ns", "experiment_0x1000_0x1fff",
       "Injected DECERR is not retried. ADDR_WINDOW and Consistent_DECERR are not implemented.");
}

void test_link_and_time() {
  using namespace ucie::axi_bridge;
  Master blocked = experimental();
  const int id = blocked.issue(read_req(1, 0x1000));
  bool block_ok = blocked.present_read(id, kSlverr, false) && blocked.accept(id) && blocked.has_live_retry();
  blocked.set_now(10);
  blocked.set_link(LinkPhase::LinkError);
  blocked.advance_to(250);
  block_ok = block_ok && blocked.master_reissues == 0 && blocked.retries_aborted_link == 1 &&
             blocked.attempts.size() == 1 && blocked.logicals[0].reported &&
             blocked.logicals[0].final_resp == kSlverr && blocked.int_link_error &&
             policy_clean(blocked, "linkerror_blocks");
  keep("linkerror_blocks_queued_retry", block_ok,
       "\"queued_while_active\": true, \"link_at_due\": \"link_error\", \"master_reissues\": 0, "
       "\"int_link_error\": true");
  note("linkerror_blocks_queued_retry", "policy", "experiment_250ns", "experiment_0x1000_0x1fff",
       "A retry queued on an active link is aborted when LinkError is the state at the due time.");

  Master sticky = experimental();
  const int sticky_id = sticky.issue(read_req(1, 0x1000));
  bool sticky_ok = sticky.present_read(sticky_id, kSlverr, false) && sticky.accept(sticky_id);
  sticky.advance_to(40);
  sticky.set_link(LinkPhase::LinkError);
  sticky.advance_to(80);
  sticky.set_link(LinkPhase::Active);
  sticky.advance_to(250);
  sticky_ok = sticky_ok && sticky.link == LinkPhase::Active && sticky.int_link_error &&
              sticky.master_reissues == 0 && sticky.retries_aborted_link == 1 && sticky.logicals[0].reported;

  Master cleared = experimental();
  const int cleared_id = cleared.issue(read_req(1, 0x1000));
  bool cleared_ok = cleared.present_read(cleared_id, kSlverr, false) && cleared.accept(cleared_id);
  cleared.advance_to(40);
  cleared.set_link(LinkPhase::LinkError);
  cleared.advance_to(80);
  cleared.set_link(LinkPhase::Active);
  cleared.clear_int_link_error();
  cleared.advance_to(250);
  cleared_ok = cleared_ok && cleared.master_reissues == 1 && !cleared.logicals[0].reported &&
               cleared.present_read(cleared_id, kOkay, false) && cleared.accept(cleared_id) &&
               cleared.logicals[0].final_resp == kOkay && policy_clean(sticky, "link_sticky") &&
               policy_clean(cleared, "link_cleared");
  keep("link_change_during_delay", sticky_ok && cleared_ok,
       "\"check_time\": \"due\", \"sticky_interrupt_blocks_after_return_to_active\": true, "
       "\"cleared_interrupt_and_active_link_issues\": true, \"int_link_error_policy\": "
       "\"experiment.sticky_until_software_clear\"");
  note("link_change_during_delay", "policy", "experiment_250ns", "experiment_0x1000_0x1fff",
       "The link check runs at the due time. Returning to Active leaves a sticky INT_LINK_ERROR set.");

  Master timed = experimental();
  timed.set_now(10);
  const int timed_id = timed.issue(read_req(1, 0x1100));
  bool time_ok = timed.present_read(timed_id, kSlverr, false);
  const long long available = last_of(timed, timed_id).available_ns;
  time_ok = time_ok && last_of(timed, timed_id).response_available && !last_of(timed, timed_id).response_accepted &&
            !timed.has_live_retry();
  timed.set_now(25);
  time_ok = time_ok && timed.accept(timed_id) && last_of(timed, timed_id).accepted_ns == 25 && available == 10 &&
            available != last_of(timed, timed_id).accepted_ns && timed.has_live_retry() &&
            timed.pending[0].due_ns == 275 && policy_clean(timed, "available_vs_accept");
  keep("response_available_is_not_acceptance", time_ok,
       "\"available_ns\": 10, \"accepted_ns\": 25, \"retry_armed_at\": \"acceptance\", "
       "\"watchdog_stop\": \"response_available\"");
  note("response_available_is_not_acceptance", "policy", "experiment_250ns", "experiment_0x1000_0x1fff",
       "A response can be available while READY is still low. The retry is armed at acceptance.");
}

void test_escalation() {
  using namespace ucie::axi_bridge;
  Master streak = experimental();
  const int many = streak.issue(read_req(1, 0x1000));
  bool streak_ok = true;
  for (int i = 0; i < 2; ++i) {
    streak_ok = streak_ok && streak.present_read(many, kSlverr, false) && streak.accept(many);
    streak.advance_to(streak.now + streak.retry_delay_ns);
  }
  streak_ok = streak_ok && streak.present_read(many, kSlverr, false) && streak.accept(many);
  streak_ok = streak_ok && streak.consec == 1 && streak.slverr_cnt == 3 && !streak.quiesced;
  Master finals = experimental();
  finals.rd_retry_max = 0;
  bool final_ok = true;
  const int first = finals.issue(read_req(1, 0x1000));
  final_ok = final_ok && finals.present_read(first, kSlverr, false) && finals.accept(first) && finals.consec == 1;
  const int mid = finals.issue(read_req(2, 0x1000));
  final_ok = final_ok && finals.present_read(mid, kOkay, false) && finals.accept(mid) && finals.consec == 0 &&
             finals.slverr_cnt == 1;
  for (int i = 0; i < 2; ++i) {
    const int id = finals.issue(read_req(3 + i, 0x1000));
    final_ok = final_ok && finals.present_read(id, kSlverr, false) && finals.accept(id);
  }
  final_ok = final_ok && finals.consec == 2 && !finals.quiesced;
  const int trip = finals.issue(read_req(8, 0x1000));
  final_ok = final_ok && finals.present_read(trip, kSlverr, false) && finals.accept(trip) && finals.consec == 3 &&
             finals.quiesced && policy_clean(streak, "streak") && policy_clean(finals, "finals");
  keep("consecutive_counts_final_logical_slverr", streak_ok && final_ok,
       "\"intermediate_attempts_increment_slverr_cnt\": true, \"intermediate_attempts_increment_consec\": false, "
       "\"okay_resets_consec\": true, \"okay_clears_slverr_cnt\": false, \"draft_consec_max\": 3");
  note("consecutive_counts_final_logical_slverr", "policy", "experiment_250ns", "experiment_0x1000_0x1fff",
       "Consecutive count is the final logical SLVERR. The saturating counter counts each accepted SLVERR.");

  Master quiet;
  bool quiet_ok = true;
  for (int i = 0; i < 3; ++i) {
    const int id = quiet.issue(write_req(1, 0x10));
    quiet_ok = quiet_ok && id >= 0 && quiet.present_write(id, true, WriteEnd::LocalSlverr, kSlverr) &&
               quiet.accept(id);
  }
  const int denied = quiet.issue(write_req(2, 0x10));
  const int consec_at_resume = quiet.consec;
  quiet.software_resume();
  const int resumed = quiet.issue(write_req(3, 0x10));
  quiet_ok = quiet_ok && quiet.master_reissues == 0 && denied < 0 && quiet.issues_refused_quiesce == 1 &&
             quiet.symbolic_int_quiesce && !quiet.interrupt_pin_implemented && consec_at_resume == 3 &&
             !quiet.quiesced && quiet.consec == 3 && resumed >= 0 &&
             quiet.present_write(resumed, false, WriteEnd::LocalSlverr, kSlverr) && quiet.accept(resumed) &&
             quiet.quiesced && quiet.consec == 4 && policy_clean(quiet, "escalation");
  keep("escalation_stops_new_issues", quiet_ok,
       "\"consec_max\": 3, \"quiesce_on_three_write_slverr\": true, \"new_issue_refused\": true, "
       "\"resume_clears_quiesce\": true, \"resume_clears_consec\": false, \"writes_retried\": 0, "
       "\"interrupt\": \"abstracted_symbolic\"");
  note("escalation_stops_new_issues", "policy", "unresolved", "unconfigured",
       "Three final write SLVERRs quiesce. Resume clears the quiesce flag and leaves the count.");

  Master open = experimental();
  open.rd_retry_max = 0;
  bool open_ok = true;
  for (int i = 0; i < 2; ++i) {
    const int id = open.issue(read_req(i + 1, 0x1000));
    open_ok = open_ok && open.present_read(id, kSlverr, false) && open.accept(id);
  }
  const int waiting = open.issue(read_req(3, 0x1000));
  open_ok = open_ok && open.present_read(waiting, kSlverr, false) && !last_of(open, waiting).response_accepted;
  const int newer = open.issue(read_req(4, 0x1100));
  open_ok = open_ok && open.present_read(newer, kSlverr, false) && open.accept(newer) && open.quiesced;
  open_ok = open_ok && open.accept(waiting) && open.logicals[static_cast<std::size_t>(waiting)].reported &&
            open.logicals[static_cast<std::size_t>(waiting)].final_resp == kSlverr && open.quiesced &&
            open.issue(read_req(5, 0x1000)) < 0 && policy_clean(open, "outstanding");
  keep("outstanding_completes_during_quiesce", open_ok,
       "\"outstanding_aborted\": false, \"outstanding_final_resp\": \"SLVERR\", \"quiesce_remains\": true, "
       "\"new_issue_during_quiesce\": false");
  note("outstanding_completes_during_quiesce", "policy", "experiment_250ns", "experiment_0x1000_0x1fff",
       "A read already presented completes after quiesce. A new issue is refused. rd_retry_max is 0 in this cell.");

  Master held = experimental();
  held.consec_max = 1;
  const int queued = held.issue(read_req(1, 0x1000));
  bool held_ok = held.present_read(queued, kSlverr, false) && held.accept(queued) && held.has_live_retry() &&
                 held.consec == 0;
  const int other = held.issue(read_req(2, 0x3000));
  held_ok = held_ok && held.present_read(other, kSlverr, false) && held.accept(other) && held.quiesced;
  held.advance_to(250);
  held_ok = held_ok && held.master_reissues == 0 && held.retries_aborted_quiesce == 1 &&
            held.logicals[0].reported && held.logicals[0].attempts.size() == 1 &&
            policy_clean(held, "queued_during_quiesce");
  keep("quiesce_blocks_unissued_retry", held_ok,
       "\"consec_max_override\": 1, \"queued_retry_issued\": false, \"reading\": "
       "\"experiment.quiesce_blocks_unissued_retry\"");
  note("quiesce_blocks_unissued_retry", "policy", "experiment_250ns", "experiment_0x1000_0x1fff",
       "A retry that has not been issued is a new issue and is dropped when quiesce is already set.");
}

void test_poison_identity_and_controls() {
  using namespace ucie::axi_bridge;
  Master poison = experimental();
  const int good = poison.issue(read_req(1, 0x1000));
  bool poison_ok = poison.present_read(good, kOkay, true) && poison.accept(good);
  poison_ok = poison_ok && poison.attempts[0].injected_resp == kOkay && poison.attempts[0].policy_resp == kSlverr &&
              poison.attempts[0].data_discarded && poison.attempts[0].poison && !poison.logicals[0].reported;
  poison.advance_to(poison.retry_delay_ns);
  poison_ok = poison_ok && poison.present_read(good, kOkay, false) && poison.accept(good) &&
              poison.logicals[0].final_resp == kOkay && poison.master_reissues == 1;
  const int bad = poison.issue(read_req(2, 0x3000));
  poison_ok = poison_ok && poison.present_read(bad, kOkay, true) && poison.accept(bad) &&
              poison.logicals[1].final_resp == kSlverr && poison.master_reissues == 1 &&
              policy_clean(poison, "poisoned_read");
  keep("poisoned_read_follows_retry_rules", poison_ok,
       "\"mapping\": \"MST-11 poison to SLVERR\", \"in_region_retried\": true, \"outside_region_retried\": false, "
       "\"ecc_event\": false, \"crc_fault\": false");
  note("poisoned_read_follows_retry_rules", "policy", "experiment_250ns", "experiment_0x1000_0x1fff",
       "A poisoned read is an SLVERR for the retry gates. The poison flag is not an ECC or CRC event.");

  Master ids = experimental();
  ids.rd_retry_max = 0;
  const int faulted = ids.issue(read_req(1, 0x1000));
  const int other = ids.issue(read_req(2, 0x1100));
  bool id_ok = ids.present_read(faulted, kSlverr, false) && ids.accept(faulted);
  id_ok = id_ok && ids.present_read(other, kOkay, false) && ids.accept(other);
  id_ok = id_ok && ids.per_id[1].present && ids.per_id[1].fault && ids.per_id[1].last_resp == kSlverr &&
          ids.per_id[2].present && !ids.per_id[2].fault && ids.per_id[2].last_resp == kOkay &&
          ids.logicals[0].reported && ids.logicals[1].reported && policy_clean(ids, "per_id");
  keep("per_id_fault_retained", id_ok,
       "\"id1_fault\": true, \"id2_fault\": false, \"other_id_aborted\": false");
  note("per_id_fault_retained", "policy", "experiment_250ns", "experiment_0x1000_0x1fff",
       "ID 2 completing OKAY leaves ID 1's fault record in place. rd_retry_max is 0 in this cell.");

  Master counts;
  counts.rd_retry_max = 0;
  counts.slverr_cnt = kCounterSat - 1;
  const int near = counts.issue(read_req(1, 0x10));
  const int over = counts.issue(read_req(2, 0x20));
  bool count_ok = counts.present_read(near, kSlverr, false) && counts.accept(near) &&
                  counts.slverr_cnt == kCounterSat && counts.slverr_sat_sticky;
  count_ok = count_ok && counts.present_read(over, kSlverr, false) && counts.accept(over) &&
             counts.slverr_cnt == kCounterSat && counts.slverr_sat_sticky && counts.err_log.valid &&
             counts.err_log.axi_id == 2 && counts.err_log.resp == kSlverr && !counts.err_log.is_write &&
             std::string(counts.err_log.attempt_mechanism) == "initial_attempt";
  counts.clear_counters();
  count_ok = count_ok && counts.slverr_cnt == 0 && counts.slverr_sat_sticky;
  counts.clear_saturation_flags();
  count_ok = count_ok && !counts.slverr_sat_sticky && !counts.csr_implemented && !counts.interrupt_pin_implemented &&
             counts.symbolic_int_axi_err && policy_clean(counts, "counters");
  keep("counters_log_symbolic", count_ok,
       "\"width\": 16, \"saturation\": 65535, \"sticky_survives_counter_clear\": true, "
       "\"csr_implemented\": false, \"interrupt_pin_implemented\": false, \"log\": \"last_accepted_error\"");
  note("counters_log_symbolic", "policy", "unresolved", "unconfigured",
       "Saturating counters and the last-error log are model state. They are not databook CSRs.");

  const TimeoutEvaluation timing = evaluate_timeouts();
  const bool timing_ok = timing.replay_span_ns == 4500 && timing.retrain_model_ns == 5000 &&
                         timing.residency_ns == 16000000 && timing.one_attempt_ns == 16009500 &&
                         timing.logical_read_lower_ns == 48028500 && timing.read_attempts_in_lower_bound == 3 &&
                         !timing.delay_resolved && timing.residency_is_minimum && timing.replay_limit_is_parameter &&
                         timing.retrain_is_study_value && !timing.clock_known && timing.acceptance_is_separate &&
                         std::string(timing.timer_stop) == "response_available" &&
                         std::string(timing.wdt01_scope).find("one_open_transaction") != std::string::npos &&
                         !timing.wdt01_span_is_logical_operation &&
                         !timing.minimum_residency_is_maximum_completion_bound &&
                         !timing.one_attempt_sum_is_completion_time &&
                         !timing.logical_read_lower_bound_is_wdt01_timeout &&
                         timing.exceeds_flags_are_duration_comparisons_not_coverage &&
                         timing.wdt02_retry_plus_study_retrain_ns == 9500 && !timing.wdt02_longest_latency_measured &&
                         !timing.candidate_covers_recovery_completion &&
                         !timing.proposed.exceeds_minimum_residency && !timing.twice.exceeds_minimum_residency &&
                         timing.after_residency.exceeds_minimum_residency &&
                         timing.after_residency.exceeds_one_attempt_composition &&
                         !timing.after_residency.exceeds_logical_read_lower_bound && !timing.any_proven_sufficient &&
                         !timing.exceeding_residency_is_sufficient && !timing.proposed.proven_sufficient &&
                         !timing.after_residency.proven_sufficient;
  keep("timeout_candidates_not_proven", timing_ok,
       "\"wdt01_scope\": \"one_open_transaction\", \"logical_operation_is_wdt01_span\": false, "
       "\"one_attempt_lower_ns\": 16009500, \"logical_read_lower_ns\": 48028500, "
       "\"minimum_residency_is_maximum_completion_bound\": false, "
       "\"one_attempt_sum_is_completion_time\": false, \"candidate_covers_recovery_completion\": false, "
       "\"exceeds_flags_are_duration_comparisons_not_coverage\": true, \"proposed_ns\": 1000000, "
       "\"alt_17ms_ns\": 17000000, \"any_proven_sufficient\": false, \"timer_stop\": \"response_available\"");
  note("timeout_candidates_not_proven", "policy", "not_a_retry_delay", "not_applicable",
       "WDT-01 is one open transaction. The 16 ms term is a minimum residency, not a completion bound. "
       "A duration above that sum is not a sufficient timeout.");

  const PoisonSiteReport sites = poison_sites();
  if (!sites.distinct) std::cerr << "poison sites " << sites.reason << "\n";
  const bool sites_ok = sites.distinct && sites.source.poison_bits == 8 && sites.source.source_metadata &&
                        sites.source.decode_called && !sites.source.crc_evaluated &&
                        !sites.source.crc_lfsr_executed && !sites.source.physical_site_inferred_from_crc_flag &&
                        sites.protected_link.crc_flag_is_forced_label && !sites.protected_link.crc_evaluated &&
                        !sites.protected_link.decode_called && !sites.protected_link.crc_lfsr_executed &&
                        !sites.protected_link.physical_site_inferred_from_crc_flag &&
                        !sites.post_validation.mutation_after_validation && sites.post_validation.decode_called &&
                        !sites.post_validation.crc_evaluated && !sites.post_validation.crc_lfsr_executed &&
                        !sites.post_validation.physical_site_inferred_from_crc_flag &&
                        !sites.post_validation.mutated_byte_is_crc && sites.post_validation.mutated_flit_byte >= 0 &&
                        sites.post_validation.flipped_writes != sites.post_validation.unflipped_writes;
  keep("poison_injection_sites", sites_ok,
       std::string("\"source\": \"source_generated_metadata\", \"protected_link\": "
                   "\"forced_crc_flag_not_a_computed_crc\", \"payload_edit\": "
                   "\"accepted_byte_then_second_decode\", \"crc_evaluated_on_edited_image\": false, "
                   "\"physical_site_inferred_from_crc_flag\": false, \"mutated_flit_byte\": ") +
           std::to_string(sites.post_validation.mutated_flit_byte) + ", \"mutated_byte_is_crc\": false, \"reason\": \"" +
           sites.reason + "\"");
  note("poison_injection_sites", "policy", "not_applicable", "not_applicable",
       "The edited byte is accepted payload. CRC is not evaluated, so a pass flag does not locate the edit.");

  Master gen = experimental();
  const int gen_id = gen.issue(read_req(9, 0x1000));
  bool gen_ok = gen.present_read(gen_id, kSlverr, false) && gen.accept(gen_id);
  gen.advance_to(gen.retry_delay_ns);
  gen_ok = gen_ok && gen.attempts.size() == 2 && gen.master_reissues == 1;
  if (gen.attempts.size() < 2) {
    keep("generationless_key_negative_control", false,
         "\"production_key_includes_generation\": true, \"new_attempt_created\": false");
    note("generationless_key_negative_control", "expected_counterexample", "experiment_250ns",
         "experiment_0x1000_0x1fff", "Retry attempt was not created.");
    return;
  }
  const auto& older = gen.attempts[0];
  const auto& newer = gen.attempts[1];
  const auto defect_older = ucie::delivered_slice_key_without_generation(older.slice_id, 0, 0, 0);
  const auto defect_newer = ucie::delivered_slice_key_without_generation(newer.slice_id, 0, 0, 0);
  gen_ok = gen_ok && gen.master_reissues == 1 && !gen.suppressed_valid_attempt && !gen.uses_generationless_key &&
           defect_older == defect_newer && older.generation != newer.generation &&
           gen.holds_production_key(older.slice_id, 0, 0, 0, older.generation) &&
           gen.holds_production_key(newer.slice_id, 0, 0, 0, newer.generation) &&
           policy_clean(gen, "generation");
  if (gen_ok) expected_counterexamples.push_back("generationless_key_would_suppress_new_generation");
  keep("generationless_key_negative_control", gen_ok,
       "\"production_key_includes_generation\": true, \"defect_keys_equal\": true, "
       "\"new_attempt_suppressed\": false, \"generation_is_hardware\": false, "
       "\"uses_generationless_key\": false");
  note("generationless_key_negative_control", "expected_counterexample", "experiment_250ns",
       "experiment_0x1000_0x1fff",
       "The generation-less key matches both attempts. The production path stores both and issues the retry.");

  std::vector<Observation> illegal(5);
  illegal[0].mechanism = Mechanism::MasterReissue;
  illegal[0].action = Act::Reissue;
  illegal[0].is_write = true;
  illegal[1].mechanism = Mechanism::MasterReissue;
  illegal[1].action = Act::Reissue;
  illegal[1].side_effecting = true;
  illegal[2].mechanism = Mechanism::MasterReissue;
  illegal[2].action = Act::Reissue;
  illegal[2].triggering_resp = kDecerr;
  illegal[3].action = Act::Issue;
  illegal[3].quiesced = true;
  illegal[4].action = Act::DropIdState;
  illegal[4].id_fault_was_recorded = true;
  illegal[4].id_state_present = false;
  const auto found = detect_violations(illegal);
  const bool detected = found.size() == 5 && std::string(found[0]) == "automatic_write_retry" &&
                        std::string(found[1]) == "automatic_side_effecting_read_retry" &&
                        std::string(found[2]) == "automatic_decerr_retry" &&
                        std::string(found[3]) == "issue_while_quiesced" &&
                        std::string(found[4]) == "lost_per_id_error_state";
  if (detected) {
    for (const char* code : found) expected_counterexamples.push_back(std::string("checker_detected_") + code);
  }
  keep("negative_controls_detected", detected,
       "\"automatic_write_retry\": true, \"automatic_side_effecting_read_retry\": true, "
       "\"automatic_decerr_retry\": true, \"issue_while_quiesced\": true, \"lost_per_id_error_state\": true");
  note("negative_controls_detected", "expected_counterexample", "not_applicable", "not_applicable",
       "Injected illegal actions. Detection is the expected result. The policy traces are separate.");

  Master committed = experimental();
  const int clost = committed.issue(write_req(1, 0x42));
  bool soft_ok = committed.present_write(clost, true, WriteEnd::LocalSlverr, kOkay) && committed.accept(clost);
  const int committed_bytes = committed.logicals[0].final_target_bytes;
  const Knowledge committed_knowledge = committed.logicals[0].knowledge;
  const int cretry = committed.software_reissue(clost);
  soft_ok = soft_ok && cretry >= 0 && committed.present_write(cretry, true, WriteEnd::TargetResp, kOkay) &&
            committed.accept(cretry);
  const int committed_total = committed_bytes + committed.logicals[static_cast<std::size_t>(cretry)].final_target_bytes;

  Master never;
  const int nlost = never.issue(write_req(1, 0x42));
  soft_ok = soft_ok && never.present_write(nlost, false, WriteEnd::LocalSlverr, kOkay) && never.accept(nlost);
  const int never_bytes = never.logicals[0].final_target_bytes;
  const Knowledge never_knowledge = never.logicals[0].knowledge;
  const int nretry = never.software_reissue(nlost);
  soft_ok = soft_ok && nretry >= 0 && never.present_write(nretry, true, WriteEnd::TargetResp, kOkay) &&
            never.accept(nretry);
  const int never_total = never_bytes + never.logicals[static_cast<std::size_t>(nretry)].final_target_bytes;

  Master silent;
  const int quiet_write = silent.issue(write_req(1, 0x42));
  soft_ok = soft_ok && silent.present_write(quiet_write, true, WriteEnd::DataOnly, kOkay);
  const int silent_bytes = last_of(silent, quiet_write).target_bytes;
  silent.set_link(LinkPhase::LinkError);
  silent.set_link(LinkPhase::Active);
  silent.clear_int_link_error();
  const int after_link = last_of(silent, quiet_write).target_bytes;
  const int sretry = silent.software_reissue(quiet_write);
  soft_ok = soft_ok && sretry >= 0;
  const bool retry_response_available =
      sretry >= 0 && silent.present_write(sretry, true, WriteEnd::TargetResp, kOkay);
  const auto defect_a = ucie::delivered_slice_key_without_generation(silent.logicals[0].slice_id, 1, 0, 0);
  const auto defect_b = ucie::delivered_slice_key_without_generation(silent.logicals[1].slice_id, 1, 0, 0);
  soft_ok = soft_ok && !retry_response_available;
  const int silent_retry_bytes = sretry >= 0 ? last_of(silent, sretry).target_bytes : -1;

  WriteEffect store;
  store.enabled = true;
  store.address = 0x42;
  store.store = true;
  store.store_value = 0xA5;
  Master idem;
  const int istore = idem.issue(write_req(3, 0x42));
  soft_ok = soft_ok && idem.present_write(istore, true, WriteEnd::LocalSlverr, kOkay, store) && idem.accept(istore);
  const int store_apps_1 = idem.bridge.arch[0x42].applications;
  const auto store_value_1 = idem.bridge.arch[0x42].value;
  const int istore2 = idem.software_reissue(istore);
  soft_ok = soft_ok && istore2 >= 0 && idem.present_write(istore2, true, WriteEnd::TargetResp, kOkay, store) &&
            idem.accept(istore2);
  const int store_apps_2 = idem.bridge.arch[0x42].applications;
  const auto store_value_2 = idem.bridge.arch[0x42].value;
  const bool repeated_store = store_apps_1 == 1 && store_apps_2 == 2;
  const bool store_state_unchanged = store_value_1 == 0xA5 && store_value_2 == 0xA5;

  WriteEffect inc;
  inc.enabled = true;
  inc.address = 0x43;
  inc.increment = true;
  Master bump;
  const int ibump = bump.issue(write_req(4, 0x43));
  soft_ok = soft_ok && bump.present_write(ibump, true, WriteEnd::LocalSlverr, kOkay, inc) && bump.accept(ibump);
  const int ibump2 = bump.software_reissue(ibump);
  soft_ok = soft_ok && ibump2 >= 0 && bump.present_write(ibump2, true, WriteEnd::TargetResp, kOkay, inc) &&
            bump.accept(ibump2);
  const bool increment_repeated = bump.bridge.arch[0x43].applications == 2 && bump.bridge.arch[0x43].value == 2;

  WriteEffect quiet_inc = inc;
  quiet_inc.address = 0x44;
  Master quiet_arch;
  const int iq = quiet_arch.issue(write_req(5, 0x44));
  soft_ok = soft_ok && quiet_arch.present_write(iq, true, WriteEnd::DataOnly, kOkay, quiet_inc);
  const int iq2 = quiet_arch.software_reissue(iq);
  const bool second_applied_before_response =
      iq2 >= 0 && quiet_arch.present_write(iq2, true, WriteEnd::TargetResp, kOkay, quiet_inc) == false;
  const bool quiet_effect =
      second_applied_before_response && quiet_arch.bridge.arch[0x44].applications == 2 &&
      quiet_arch.bridge.arch[0x44].value == 2 && !last_of(quiet_arch, iq).response_available;

  const bool byte_totals_are_not_the_distinction =
      repeated_store && store_state_unchanged && increment_repeated && quiet_effect;
  const bool software_pass =
      soft_ok && committed.master_reissues == 0 && never.master_reissues == 0 && silent.master_reissues == 0 &&
      idem.master_reissues == 0 && bump.master_reissues == 0 && quiet_arch.master_reissues == 0 &&
      committed.software_reissues == 1 && committed_bytes == 1 && never_bytes == 0 && committed_total == 2 &&
      never_total == 1 && committed_knowledge == Knowledge::Indeterminate &&
      never_knowledge == Knowledge::Indeterminate && committed.logicals[0].final_resp == kSlverr &&
      never.logicals[0].final_resp == kSlverr && silent_bytes == 1 && after_link == 1 && silent_retry_bytes == 1 &&
      byte_totals_are_not_the_distinction && defect_a == defect_b && !silent.uses_generationless_key &&
      !silent.suppressed_valid_attempt && policy_clean(committed, "software_committed") &&
      policy_clean(never, "software_never") && policy_clean(silent, "software_silent");
  if (software_pass) {
    expected_counterexamples.push_back("software_retry_repeats_execution");
    expected_counterexamples.push_back("software_retry_idempotent_store_does_not_change_architectural_state");
    expected_counterexamples.push_back("software_retry_increment_changes_architectural_state");
    expected_counterexamples.push_back("software_retry_executes_previously_unexecuted_write");
    expected_counterexamples.push_back("software_retry_second_effect_while_first_response_missing");
    expected_counterexamples.push_back("local_slverr_does_not_justify_software_retry");
    expected_counterexamples.push_back("missing_response_does_not_justify_software_retry");
    expected_counterexamples.push_back("link_recovery_does_not_justify_software_retry");
  }
  keep("software_retry_separate_experiment", software_pass,
       "\"experiment_class\": \"software_directed\", \"automatic_reissues\": 0, "
       "\"application_count_after_repeated_store\": 2, \"store_value_after_one\": 165, "
       "\"store_value_after_two\": 165, \"architectural_state_changed_by_second_store\": false, "
       "\"increment_applications\": 2, \"increment_value\": 2, \"architectural_state_changed_by_increment\": true, "
       "\"byte_count_is_not_the_distinction\": true, \"unexecuted_then_retried_applications_sum\": 1, "
       "\"observer_of_both_slverr_cases\": \"INDETERMINATE\", \"slverr_justifies_retry\": false, "
       "\"missing_response_justifies_retry\": false, \"link_recovery_justifies_retry\": false, "
       "\"second_effect_while_response_missing\": true, \"silent_retry_response_available\": false, "
       "\"generationless_key_applied\": false");
  note("software_retry_separate_experiment", "expected_counterexample", "experiment_250ns", "not_a_permission",
       "Repeated store leaves the cell unchanged. Repeated increment changes it. Byte totals are not that distinction.");

  Master related = experimental();
  Request exclusive = read_req(7, 0x1000);
  exclusive.exclusive = true;
  const int ex = related.issue(exclusive);
  bool related_ok = related.present_read(ex, kSlverr, false) && related.accept(ex);
  related_ok = related_ok && related.master_reissues == 0 && !related.exclusive_implemented &&
               std::string(last_of(related, ex).block_reason) == "exclusive_automatic_retry_disabled" &&
               !related.inject_ecc_event() && related.ecc_events_injected == 1 && !related.secded_validated &&
               !related.ecc_modeled && !related.interrupt_pin_implemented && !related.csr_implemented &&
               !related.addr_window_implemented && !related.wdt_mst_implemented &&
               policy_clean(related, "related_controls");
  keep("related_controls_absent", related_ok,
       "\"exclusive\": \"missing_exC06_open\", \"exclusive_automatic_retry\": false, \"ecc\": \"missing\", "
       "\"injected_ecc_is_secded_validation\": false, \"interrupt\": \"abstracted_symbolic\", "
       "\"counters\": \"abstracted_not_a_csr\", \"addr_window\": \"missing\", \"wdt_mst_timeout\": \"missing\"");
  note("related_controls_absent", "policy", "experiment_250ns", "experiment_0x1000_0x1fff",
       "Exclusive, ECC, CSR, interrupt pin, ADDR_WINDOW, and WDT_MST_TIMEOUT are not implemented here.");
}

}  // namespace

// @test-ids: TEST_AXI_BRIDGE_MANAGER_POLICY_STUDY
int main(int argc, char** argv) {
  std::string out;
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "--out" && i + 1 < argc) out = argv[++i];
  }
  test_writes();
  test_read_policy();
  test_link_and_time();
  test_escalation();
  test_poison_identity_and_controls();
  if (!unexpected.empty()) {
    for (const auto& item : unexpected) std::cerr << "UNEXPECTED " << item << "\n";
    ++fails;
  }
  const auto config = ucie::axi_bridge::integrated_config();
  if (!out.empty()) {
    std::ofstream file(out + "/summary.json");
    file << "{\n  \"profile\": \"v05_master_discrete\",\n";
    file << "  \"model_path\": \"" << config.model_path << "\",\n";
    file << "  \"integration_level\": \"" << config.integration_level << "\",\n";
    file << "  \"systemc_integration\": \"" << config.systemc_integration << "\",\n";
    file << "  \"systemc_write_accounting\": \"" << config.systemc_write_accounting << "\",\n";
    file << "  \"discrete_write_accounting\": \"" << config.discrete_write_accounting << "\",\n";
    file << "  \"blind_retry_profile\": \"separate_not_executed\",\n";
    file << "  \"axi5_mm_p1_profile\": \"separate_not_executed\",\n";
    file << "  \"generation_identity\": \"simulator_abstraction_not_a_hardware_mechanism\",\n";
    file << "  \"compliance_claim\": false,\n";
    file << "  \"rd_retry_max\": " << config.rd_retry_max << ",\n";
    file << "  \"wr_retry_max\": " << config.wr_retry_max << ",\n";
    file << "  \"consec_max\": " << config.consec_max << ",\n";
    file << "  \"retry_delay\": \"" << config.retry_delay << "\",\n";
    file << "  \"retry_region\": \"" << config.retry_region << "\",\n";
    file << "  \"bounds_label\": \"" << config.bounds_label << "\",\n";
    file << "  \"fails\": " << fails << ",\n";
    file << "  \"unexpected_violations\": [";
    for (std::size_t i = 0; i < unexpected.size(); ++i) {
      if (i) file << ", ";
      file << "\"" << unexpected[i] << "\"";
    }
    file << "],\n  \"expected_counterexamples\": [";
    for (std::size_t i = 0; i < expected_counterexamples.size(); ++i) {
      if (i) file << ", ";
      file << "\"" << expected_counterexamples[i] << "\"";
    }
    file << "],\n  \"experiment_matrix\": [\n";
    for (std::size_t i = 0; i < matrix.size(); ++i) {
      const auto& row = matrix[i];
      file << "    {\"name\": \"" << row.name << "\", \"class\": \"" << row.cls << "\", \"delay\": \"" << row.delay
           << "\", \"region\": \"" << row.region << "\", \"integration_level\": \"discrete_only\", \"note\": \""
           << row.note << "\"}" << (i + 1 == matrix.size() ? "\n" : ",\n");
    }
    file << "  ],\n  \"scenarios\": [\n";
    for (std::size_t i = 0; i < scenarios.size(); ++i) {
      const auto& scenario = scenarios[i];
      file << "    {\"name\": \"" << scenario.name << "\", \"pass\": " << (scenario.pass ? "true" : "false");
      if (!scenario.fields.empty()) file << ", " << scenario.fields;
      file << "}" << (i + 1 == scenarios.size() ? "\n" : ",\n");
    }
    file << "  ]\n}\n";
  }
  if (fails) {
    std::cerr << fails << " failure(s)\n";
    return 1;
  }
  std::cout << "v05 master tests passed (" << scenarios.size() << " scenarios)\n";
  return 0;
}
