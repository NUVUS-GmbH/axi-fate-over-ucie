#pragma once

// Phase 5 master policy. Discrete tests drive present_read / present_write.
// The legacy timed AXI master is not this policy. The separate profile
// v05_systemc_integrated calls issue / accept / advance_to and the same
// bridge handshake rules; it does not copy the decision logic.
// BlindRetry and AXI5-MM-P1 stay on their own profiles.

#include "axi_bridge/completion.hpp"
#include "ucie/slice_identity.hpp"

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <vector>

namespace ucie {
namespace axi_bridge {

inline constexpr const char* kMasterModelPath = "discrete_bridge_v05";
inline constexpr const char* kMasterIntegration = "discrete_only";
inline constexpr const char* kSystemCIntegration = "not_integrated";
inline constexpr int kOkay = 0;
inline constexpr int kSlverr = 2;
inline constexpr int kDecerr = 3;
// @need-ids: PROJECT_V05_MST_001
inline constexpr int kDraftRdRetryMax = 2;
// @need-ids: PROJECT_V05_MST_002
inline constexpr int kDraftWrRetryMax = 0;
// @need-ids: PROJECT_V05_MST_006
inline constexpr int kDraftConsecMax = 3;
inline constexpr int kCounterSat = 0xFFFF;
// Large enough that the Phase 4 timer does not fire during a policy step.
// This is not a watchdog setting and not WDT_MST_TIMEOUT.
inline constexpr long long kIdleWatchdogNs = 100000000000LL;

enum class Mechanism : std::uint8_t {
  InitialAttempt = 0,
  UcieTransportReplay,
  MasterReissue,
  SoftwareDirected,
};

enum class Act : std::uint8_t {
  Issue = 1,
  IssueRefused,
  Reissue,
  RetryQueued,
  RetryAborted,
  Report,
  Quiesce,
  Resume,
  DropIdState,
};

enum class LinkPhase : std::uint8_t { Active = 0, Retrain, LinkReset, LinkError, Down };

enum class WriteEnd : std::uint8_t { DataOnly = 0, LocalSlverr, TargetResp };

struct Request {
  int axi_id = 0;
  bool is_write = false;
  int beats = 1;
  std::uint64_t address = 0;
  std::uint64_t attributes = 0;
  bool side_effecting = false;
  bool exclusive = false;
};

struct AttemptRecord {
  int logical = -1;
  std::uint64_t slice_id = 0;
  int attempt = 0;
  Mechanism mechanism = Mechanism::InitialAttempt;
  std::uint64_t generation = 0;
  int bridge_index = -1;
  int axi_id = 0;
  bool is_write = false;
  int beats = 1;
  std::uint64_t address = 0;
  std::uint64_t attributes = 0;
  bool side_effecting = false;
  bool exclusive = false;
  int injected_resp = -1;
  int policy_resp = -1;
  int bridge_resp = -1;
  bool poison = false;
  bool data_discarded = false;
  bool decerr_terminal_absent = false;
  int target_bytes = 0;
  Knowledge knowledge = Knowledge::None;
  bool response_available = false;
  bool response_accepted = false;
  long long available_ns = -1;
  long long accepted_ns = -1;
  const char* origin = "none";
  const char* block_reason = "";
  bool counts_toward_consecutive = false;
};

struct LogicalRecord {
  int id = -1;
  std::uint64_t slice_id = 0;
  int software_of = -1;
  Request request;
  std::vector<int> attempts;
  bool reported = false;
  int final_resp = -1;
  int final_target_bytes = 0;
  Knowledge knowledge = Knowledge::None;
};

struct IdState {
  int axi_id = 0;
  bool present = false;
  bool fault = false;
  int last_resp = -1;
  std::uint64_t last_address = 0;
  bool last_write = false;
};

struct ErrLog {
  bool valid = false;
  std::uint64_t address = 0;
  int axi_id = -1;
  bool is_write = false;
  int resp = -1;
  const char* attempt_mechanism = "";
};

struct Observation {
  Mechanism mechanism = Mechanism::InitialAttempt;
  Act action = Act::Issue;
  bool is_write = false;
  bool side_effecting = false;
  int triggering_resp = -1;
  bool quiesced = false;
  int axi_id = 0;
  bool id_fault_was_recorded = false;
  bool id_state_present = true;
};

struct Trace {
  const char* mechanism = "";
  const char* action = "";
  int logical = -1;
  int attempt = -1;
  int axi_id = -1;
  int resp = -1;
};

struct PendingRetry {
  int logical = -1;
  long long due_ns = -1;
  bool live = false;
};

struct TimeoutCandidate {
  const char* name = "";
  long long ns = 0;
  bool exceeds_minimum_residency = false;
  bool exceeds_one_attempt_composition = false;
  bool exceeds_logical_read_lower_bound = false;
  bool proven_sufficient = false;
  const char* sufficiency = "";
};

struct TimeoutEvaluation {
  // Sum of a replay-limit parameter, a study retrain dwell, and the 16 ms
  // minimum LinkError residency. The residency term is not a completion time.
  const char* composition =
      "lower_bound_replay_span_plus_study_retrain_plus_minimum_residency_not_a_completion_time";
  // WDT-01: one open transaction, from address acceptance to BVALID or RLAST.
  const char* wdt01_scope = "one_open_transaction_address_accept_until_bvalid_or_rlast";
  bool wdt01_span_is_logical_operation = false;
  long long replay_span_ns = 0;
  long long retrain_model_ns = 0;
  long long residency_ns = 0;
  long long one_attempt_ns = 0;
  long long logical_read_lower_ns = 0;
  long long wdt02_retry_plus_study_retrain_ns = 0;
  int read_attempts_in_lower_bound = 0;
  bool delay_resolved = false;
  bool residency_is_minimum = true;
  bool minimum_residency_is_maximum_completion_bound = false;
  bool one_attempt_sum_is_completion_time = false;
  bool logical_read_lower_bound_is_wdt01_timeout = false;
  bool exceeds_flags_are_duration_comparisons_not_coverage = true;
  bool wdt02_longest_latency_measured = false;
  bool candidate_covers_recovery_completion = false;
  bool replay_limit_is_parameter = true;
  bool retrain_is_study_value = true;
  bool clock_known = false;
  const char* timer_stop = "response_available";
  bool acceptance_is_separate = true;
  bool any_proven_sufficient = false;
  bool exceeding_residency_is_sufficient = false;
  TimeoutCandidate proposed;
  TimeoutCandidate twice;
  TimeoutCandidate after_residency;
};

struct PoisonSite {
  const char* site = "";
  bool source_metadata = false;
  bool crc_gate_failed = false;
  bool crc_lfsr_executed = false;
  bool crc_evaluated = false;
  bool crc_flag_is_forced_label = false;
  bool physical_site_inferred_from_crc_flag = false;
  bool decode_called = false;
  bool mutation_after_validation = false;
  int mutated_flit_byte = -1;
  bool mutated_byte_is_crc = false;
  int poison_bits = 0;
  int unflipped_writes = -1;
  int flipped_writes = -1;
};

struct PoisonSiteReport {
  bool distinct = false;
  std::string reason;
  const char* phase4_late_poison_classification =
      "accepted_payload_byte_edited_then_decoded_crc_not_evaluated";
  PoisonSite source;
  PoisonSite protected_link;
  PoisonSite post_validation;
};

struct IntegratedConfig {
  const char* model_path = kMasterModelPath;
  const char* integration_level = kMasterIntegration;
  const char* systemc_integration = kSystemCIntegration;
  const char* systemc_write_accounting = "beats_accepted_assigned_from_burst_length_at_address_acceptance";
  const char* discrete_write_accounting = "address_handshake_and_each_w_handshake_including_wlast";
  int rd_retry_max = kDraftRdRetryMax;
  int wr_retry_max = kDraftWrRetryMax;
  int consec_max = kDraftConsecMax;
  const char* retry_delay = "unresolved";
  const char* retry_region = "unconfigured";
  const char* bounds_label = "draft_start_register_adjustable";
  bool bounds_are_confirmed_project_defaults = false;
  bool delay_is_project_default = false;
  bool region_is_project_map = false;
  bool compliance_claim = false;
  // @need-ids: AXI_ISSUE_L_AXI_007, AXI_ISSUE_L_AXI_009, PROJECT_V05_EXC_006, PROJECT_V08_EXC_007, PROJECT_V08_IDM_005
  bool exclusive_implemented = false;
  // @need-ids: PROJECT_V08_IDM_012
  bool ecc_modeled = false;
  bool interrupt_pin_implemented = false;
  // @need-ids: PROJECT_V08_IDM_011
  bool csr_implemented = false;
  bool addr_window_implemented = false;
  bool wdt_mst_implemented = false;
  const char* counter_scope = "experiment.counter_scope=each_accepted_attempt";
  const char* consec_scope = "draft_reading_final_logical_slverr_after_retries";
  const char* int_link_error = "experiment.sticky_until_software_clear";
  const char* resume = "experiment.software_clears_quiesce_not_consecutive_count";
};

struct Master {
  Bridge bridge;
  int rd_retry_max = kDraftRdRetryMax;
  int wr_retry_max = kDraftWrRetryMax;
  int consec_max = kDraftConsecMax;
  long long retry_delay_ns = -1;
  std::vector<std::pair<std::uint64_t, std::uint64_t>> regions;
  bool bounds_are_confirmed_project_defaults = false;
  bool delay_is_project_default = false;
  bool region_is_project_map = false;
  const char* bounds_label = "draft_start_register_adjustable";
  const char* counter_scope = "experiment.counter_scope=each_accepted_attempt";
  const char* consec_scope = "draft_reading_final_logical_slverr_after_retries";
  const char* int_link_error_policy = "experiment.sticky_until_software_clear";
  const char* resume_policy = "experiment.software_clears_quiesce_not_consecutive_count";

  int consec = 0;
  int slverr_cnt = 0;
  int decerr_cnt = 0;
  bool slverr_sat_sticky = false;
  bool decerr_sat_sticky = false;
  bool quiesced = false;
  bool symbolic_int_axi_err = false;
  bool symbolic_int_quiesce = false;
  bool interrupt_pin_implemented = false;
  bool csr_implemented = false;
  bool ecc_modeled = false;
  bool secded_validated = false;
  int ecc_events_injected = 0;
  bool exclusive_implemented = false;
  bool addr_window_implemented = false;
  bool wdt_mst_implemented = false;
  bool slverr_cause_visible = false;
  bool uses_generationless_key = false;
  bool suppressed_valid_attempt = false;
  int ucie_transport_replays = 0;
  int master_reissues = 0;
  int software_reissues = 0;
  int issues_accepted = 0;
  int issues_refused_quiesce = 0;
  int retries_aborted_link = 0;
  int retries_aborted_quiesce = 0;

  LinkPhase link = LinkPhase::Active;
  bool int_link_error = false;
  long long now = 0;

  std::vector<LogicalRecord> logicals;
  std::vector<AttemptRecord> attempts;
  std::map<int, IdState> per_id;
  ErrLog err_log;
  std::vector<Observation> observations;
  std::vector<Trace> trace;
  std::vector<PendingRetry> pending;
  std::set<std::tuple<std::uint64_t, int, int, int, std::uint64_t>> production_keys;

  int issue(const Request& req, Mechanism mechanism = Mechanism::InitialAttempt);
  int software_reissue(int prior_logical);
  bool present_read(int logical, int policy_resp, bool poison);
  bool present_write(int logical, bool reach_target, WriteEnd end, int policy_resp,
                     const WriteEffect& effect = {});
  bool accept(int logical);
  void set_now(long long t);
  void advance_to(long long t);
  // Experimental timer length for one attempt. Negative leaves the idle value.
  // This is not WDT_MST_TIMEOUT and not a stored project default.
  void arm_attempt_timeout(int logical, long long timeout_ns);
  void set_link(LinkPhase phase);
  void clear_int_link_error();
  void software_resume();
  void clear_consecutive();
  void clear_counters();
  void clear_saturation_flags();
  bool inject_ecc_event();
  bool in_region(std::uint64_t address) const;
  bool has_live_retry() const;
  bool holds_production_key(std::uint64_t slice, int role, int beat, int offset,
                            std::uint64_t generation) const;

  std::uint64_t next_generation = 1;
  std::uint64_t next_slice = 1;

  int append_attempt(int logical, Mechanism mechanism);
  int open_index(int logical) const;
  int reissues_of(int logical) const;
  const char* retry_block_reason(int index) const;
  bool should_queue_retry(int index) const;
  void decide(int index);
  void finalize(int index);
  void launch_due();
  void bump(int& counter, bool& sticky);
  void remember(const Observation& obs, int logical, int attempt, int resp);
};

const char* mechanism_name(Mechanism mechanism);
const char* act_name(Act action);
const char* link_phase_name(LinkPhase phase);
IntegratedConfig integrated_config();
TimeoutEvaluation evaluate_timeouts();
PoisonSiteReport poison_sites();
std::vector<const char*> detect_violations(const std::vector<Observation>& log);

}  // namespace axi_bridge
}  // namespace ucie
