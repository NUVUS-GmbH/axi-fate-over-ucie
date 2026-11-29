#pragma once

// Input and output of one simulator run. The simulator (src/sim, src/ucie,
// src/axi, ...) depends on this header only; it never sees experiments.

#include "axi/axis_types.hpp"
#include "axi/axi5_types.hpp"
#include "common/enums.hpp"
#include "common/transaction.hpp"
#include "faults/fault.hpp"
#include "sim/wait_probe.hpp"

#include <string>
#include <vector>

namespace ucie {

// AXI bridge profile attributes of one issued transaction.
struct AxiBridgeIssue {
  bool side_effecting = false;
  bool exclusive = false;
  int extra_target_cycles = 0;
  int note_delay_cycles = 0;
  int ready_delay_cycles = -1;  // <0 uses Config::axi_resp_ready_delay_cycles
};

// One transaction the workload asks a guest to issue, and when.
struct Issue {
  aou08::AxiTransfer aou;
  int guest = 0;
  OpKind op = OpKind::IncrementCounter;
  std::uint64_t address = 0x1000;
  int data = 1;
  double delay_ns = 0;
  double deadline_ns = -1;
  Criticality criticality = Criticality::BestEffort;
  int priority = 0;
  bool wait_for_previous = false;
  int counter_reset = -1;
  int burst_len = 1;           // AXI beats (ARLEN/AWLEN+1); MODEL default 1
  int axi_id = -1;             // <0 => assign from logical_id
  bool reuse_prior_axi_id = false;
  // Protocol-specific attributes. Each protocol reads only its own record.
  AxisIssue axis;
  Axi5Issue axi5;
  AxiBridgeIssue axi_bridge;
};

// Which guest the TX QoS options protect, which guest's replays they may
// defer, and which guest the wait probe watches. The defaults are the roles
// the cross-guest interference study uses.
struct GuestRoles {
  int protected_guest = 1;
  int interfering_guest = 0;
};

// Optional TX scheduling on the shared link that protects the protected
// guest's traffic from the interfering guest's traffic and replays. All off
// by default, which keeps one shared in-flight payload slot. Enable at most one.
struct TxQos {
  bool safety_priority_on_replay = false;
  bool per_guest_tx_slots = false;
  int replay_yield_after = -1;  // <0 disables; else yield after N interfering-guest replays
  bool reserved_safety_bandwidth = false;
  bool virtual_channels = false;
};

struct ResourceStats {
  std::size_t retry_buffer_peak = 0;
  double tx_slot_hold_ns[3] = {0, 0, 0};
  double tx_slot_hold_replay_ns[3] = {0, 0, 0};
  int tx_slot_owner = -1;
  bool tx_slot_is_replay = false;
  double tx_slot_acquired_ns = -1;
  int interfering_replay_attempts = 0;
  int reserved_slots_granted = 0;
  int yield_events = 0;
  double stall_credit_ns = 0;
  double stall_retry_cap_ns = 0;
  double stall_tx_slot_ns = 0;
  int stall_events = 0;
  int peak_credits_held = 0;
  int peak_retry_slots = 0;
  int peak_occupied_protocol_bytes = 0;
  int peak_occupied_application_bytes = 0;
  int peak_allocated_protocol_bytes = 0;
  int peak_allocated_raw_protocol_bytes = 0;
  int peak_allocated_wire_bytes = 0;
  int peak_occupied_metadata_bytes = 0;
  int peak_occupied_optional_ignored_bytes = 0;
};

// Deliberate deviations from a well-behaved AXI bridge master or target that an
// experiment uses to provoke one case. None of them is protocol behaviour, and
// all are off by default. Fields marked "subject" act only on the transaction
// made from issues[subject_issue]; the others act on every transaction.
struct AxiBridgeStimulus {
  int subject_issue = 0;
  double subject_watchdog_ns = -1;    // subject: arm the bridge watchdog after this long
  bool withhold_wlast = false;        // subject: never assert WLAST
  bool accept_without_wlast = false;  // subject: final beat handshakes with WLAST low
  bool omit_final_beat = false;       // subject: never offer the final write beat
  bool wlast_ready_low = false;       // subject: offer WLAST while WREADY stays low
  bool withhold_ready = false;        // never assert BREADY/RREADY
  int withhold_after_rbeats = -1;     // stop RREADY after this many read beats
  int abort_after_wbeats = -1;        // force LinkError after this many write beats
  int abort_after_rbeats = -1;        // source-abort a read after this many beats
  bool sync_abort_at_commit = false;  // run the link abort at the target's commit
  std::string force_resp;             // target answers "slverr" or "decerr" ...
  int force_resp_count = 0;           // ... for this many responses
  bool force_writes_only = false;     // ... counting writes only
  // Negative probes: offer an illegal response and record whether the bridge refused it.
  bool premature_probe = false;       // B before the write is complete
  bool replace_offer_probe = false;   // a second, different B for the same write
  bool duplicate_probe = false;       // B again after it was accepted
};

// Everything the simulator needs to run: the label written to result.json,
// the workload, the faults, and the run-level policies. It carries no
// experiment identity and no expected outcome.
struct RunSpec {
  std::string name;
  std::vector<Issue> issues;
  std::vector<FaultSpec> faults;
  RecoveryPolicy policy = RecoveryPolicy::Discard;
  bool retrain_preserves_retry = true;
  bool sideband_saturation = false;
  SafetyAction on_link_error = SafetyAction::Record;
  SafetyAction on_deadline = SafetyAction::Record;
  SafetyAction on_thermal = SafetyAction::Record;
  SafetyAction on_shutdown = SafetyAction::Shutdown;
  int counter_start = 7;
  ArbPolicy arbitration = ArbPolicy::RoundRobin;
  std::vector<int> guest_priority{0, 1, 0};
  std::vector<int> guest_weight{1, 1, 1};
  std::vector<int> guest_outstanding{8, 4, 4};
  bool random_faults = false;
  // Embedded (open-workload) operation. When set, the workload is not a fixed
  // list: an external component appends to `issues` while the simulation runs,
  // and the hypervisor never declares the run quiescent. Standalone
  // experiments leave this false.
  bool open_workload = false;
  // Minimum number of transaction records reserved up front. Records are kept
  // for the whole run (fate analysis needs the history) and the pool cannot
  // grow while modules hold references into it. 0 keeps the historical size.
  std::size_t transaction_capacity = 0;
  AxiBridgeStimulus axi_bridge_stimulus;
  GuestRoles roles;
  TxQos tx_qos;
};

struct SidebandRecord {
  bool priority = false;
  std::string reason;
  double t_gen_ns = -1;
  double t_rx_ns = -1;
  double latency_ns = -1;
};

// Outcome counters and timestamps of the AXI bridge profile. Defaults
// mean the profile was not in use (level is then "not_this_profile").
struct AxiBridgeRunStats {
  std::string level;
  std::string cell;
  std::string profile;
  int master_reissues = 0;
  int software_reissues = 0;
  int policy_transport_replays = 0;
  int link_transparent_retries = 0;
  bool quiesced = false;
  int consec = 0;
  int issues_refused = 0;
  int retries_aborted_link = 0;
  int retries_aborted_quiesce = 0;
  bool addr_window = false;
  bool exclusive_implemented = false;
  bool wdt_mst = false;
  bool generationless_key = false;
  bool transport_traversed = false;
  int open_at_quiesce = -1;
  int read_applies = 0;
  int mem_value = -1;
  int write_apps = 0;
  std::string tie_applied;
  std::vector<std::string> recovery_notes;
  std::string timing_profile;
  double configured_linkerror_residency_ns = -1;
  double linkerror_enter_ns = -1;
  double linkerror_exit_ns = -1;
  double retrain_enter_ns = -1;
  double retrain_exit_ns = -1;
  double linkreset_enter_ns = -1;
  double linkreset_exit_ns = -1;
  double transport_permitted_ns = -1;
};

struct RunResult {
  std::string experiment;
  std::vector<Transaction> transactions;
  int counter = 0;
  int atomic_value = 0;
  int atomic_ops_applied = 0;
  int axi5_commit_watermark = 0;
  int fifo_depth = 0;
  int dma_starts = 0;
  bool converged = false;
  bool deadlock = false;
  bool finished = false;
  int crc_failures = 0;
  int retrain_events = 0;
  int linkreset_events = 0;
  int linkerror_events = 0;
  int transparent_retries = 0;
  std::uint64_t aou08_activations = 0, aou08_frames_tx = 0;
  std::size_t max_retry_occupancy = 0;
  ResourceStats resources;
  // From the wait probe: per transaction (indexed like transactions) and the
  // protected guest's total.
  std::vector<WaitBreakdown> tx_waits;
  WaitBreakdown watched_guest_waits;
  double fault_time_ns = -1;
  double detection_time_ns = -1;
  double link_error_time_ns = -1;
  double recovery_time_ns = -1;
  double safe_notify_time_ns = -1;
  double safe_entry_time_ns = -1;
  double priority_sideband_ns = -1;
  double normal_sideband_ns = -1;
  double rate_scale = 1;
  std::vector<std::string> credit_problems;
  std::vector<std::string> violations;
  std::vector<std::string> internal_errors;
  std::vector<SidebandRecord> sideband;
  std::size_t tx_peak = 0;
  std::size_t rx_peak = 0;
  std::size_t sideband_peak = 0;
  double sideband_max_latency_ns = -1;
  int credits_consumed = 0;
  int credits_returned = 0;
  int l1_events = 0;
  int error_log_entries = 0;
  int txn_watchdog_fires = 0;
  int late_responses_discarded = 0;
  bool txn_watchdog_escalated = false;
  // AXI bridge profile only (sim/bridge_runtime.cpp fills it).
  AxiBridgeRunStats axi_bridge;
};

// The experiment's judgement of a RunResult. The simulator never computes it;
// it only writes it into result.json and the console summary.
struct Verdict {
  bool pass = false;
  std::vector<std::string> failures;
  // Invariant breaches found in the run's transactions.
  std::vector<std::string> violations;
  // Equality of classifier labels only; not observer-history equivalence.
  bool fate_label_collision_abc = false;
  bool fate_label_collision_d = false;
};

}  // namespace ucie
