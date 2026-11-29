// Copyright (c) 2026 nuvus GmbH. Noncommercial Use - No Redistribution License; see LICENSE.
#pragma once

// Strongly typed configuration of one AxiOverUcieBridge instance.
//
// Unless stated otherwise, every value is ELABORATION-TIME: it is read when the
// bridge is constructed and cannot change afterwards. The few parameters that
// may change while the simulation runs are set through AxiOverUcieBridge
// methods (see "Runtime controls" in axi_over_ucie_bridge.hpp).
//
// The defaults reproduce the model defaults of the standalone simulator
// (ucie::Config{} plus the AoU 0.8 Basic Profile binding settings used by the
// aou08_* experiments), so an embedded bridge and a standalone run with the same
// workload produce the same transaction fates and timing. They are study
// values, not normative UCIe numbers; see README.md.
//
// Order of application when the bridge builds its model configuration:
//   1. model defaults
//   2. the typed fields below
//   3. `model_yaml` (optional; the standalone simulator's YAML format, for
//      experts who need a parameter that has no typed field)
//   4. the bridge's structural requirements (AoU 0.8 Basic Profile data path:
//      aou.basic08 on, single in-flight slot off, CRC and retry on). A YAML
//      value that contradicts them is overridden and reported.
//   5. validation (std::invalid_argument on error)

#include "nuvus/aou/types.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace nuvus::aou {

// Recovery policy applied to outstanding transactions when the link goes
// down destructively (LinkError, LinkReset, emergency shutdown).
enum class RecoveryPolicy : std::uint8_t {
  Discard,          // no AXI response (initiator sees Completion::NoResponse)
  PreserveLocal,    // deliver a response that already reached the local AoU
  ExplicitUnknown,  // no AXI response, flagged explicitly UNKNOWN
  AutoRetry,        // reissue after recovery (may duplicate writes; needs permit_unsafe_reissue)
  NoAutoRetry,      // same initiator-visible result as Discard
  LocalSlverr,      // complete outstanding AXI with a local SLVERR (ERR-05)
};

// Manager retry policy after a local/error completion (ERR-07).
enum class MasterRetryPolicy : std::uint8_t {
  Abort,                    // never reissue
  BlindRetry,               // reissue after SLVERR without commit knowledge (needs permit_unsafe_reissue)
  RetryOnlyIfNotCompleted,  // reissue only if classified NOT_COMPLETED and the old attempt cannot still execute
};

// What the bridge does when the model delivers the same transaction to the
// far-side target a second time (possible only with a reissuing policy).
enum class DuplicateCommitPolicy : std::uint8_t {
  Suppress,  // forward once; later deliveries are answered from the first result
  Forward,   // forward every delivery (reproduces the duplicate-write hazard)
};

// How transactions are admitted to the model.
enum class IssueMode : std::uint8_t {
  Pipelined,   // admit as soon as the initiator sends (multiple outstanding)
  Serialized,  // admit only after every earlier transaction is classified and the
               // link is idle (the standalone experiments' wait_for_previous)
};

enum class TraceLevel : std::uint8_t { None, Errors, Summary, Transactions, Full };

struct AxiPortConfig {
  unsigned data_bytes = 32;             // AXI data bus width in bytes: 32, 64 or 128
  unsigned resource_planes = 1;         // AoU resource planes, 1..4
  unsigned max_outstanding = 8;         // admitted but unfinished transactions
  unsigned request_queue_entries = 8;   // AXI / AoU request queues
  unsigned response_queue_entries = 8;  // completion queue
  std::uint32_t default_id = 0;         // AxID when the initiator gives none (0..1023)
  IssueMode issue_mode = IssueMode::Pipelined;
};

struct LinkConfig {
  double clock_period_ns = 1.0;      // model clock; all *_cycles values are multiples of it
  int serialization_cycles = 4;      // flit serialization time (sets link bandwidth)
  int propagation_cycles = 2;        // one-way propagation delay
  int buffer_cycles = 1;
  unsigned fdi_bytes = 64;           // FDI width in bytes: 32, 64, 128 or 256
  int fdi_stall_cycles = 0;
  unsigned tx_buffer_entries = 16;
  unsigned rx_buffer_entries = 16;
  unsigned retry_buffer_entries = 32;
  unsigned credit_granules = 64;     // AoU receive capacity per message-type pool (8..65535)
  bool early_credit_return = true;
  int credit_update_threshold = 1;
};

struct ProtocolTimingConfig {
  int axi_handshake_cycles = 1;
  int arbitration_cycles = 1;
  int aou_pack_cycles = 2;
  int target_accept_cycles = 2;    // added before the far-side TLM call
  int target_commit_cycles = 4;    // added before the far-side TLM call
  int target_response_cycles = 2;  // added after the far-side TLM call
  int completion_cycles = 1;
  int response_ready_delay_cycles = 0;  // manager BREADY/RREADY backpressure
  double activation_timeout_ns = 100000;
};

struct ReplayConfig {
  int replay_timeout_flits = 375;  // UCIe 2.0 replay timer in flits
  int replay_limit = 3;            // transparent replays before retrain
  int max_unacknowledged = 127;    // cap on MAX_UNACKNOWLEDGED_FLITS
};

struct RecoveryConfig {
  RecoveryPolicy policy = RecoveryPolicy::Discard;
  MasterRetryPolicy master_retry = MasterRetryPolicy::Abort;
  bool retrain_preserves_retry = true;
  double retrain_ns = 5000;
  double link_reset_ns = 10000;
  double reactivation_ns = 2000;
  double link_error_residency_ns = 16e6;  // UCIe 2.0 default (16 ms)
  double sideband_timeout_ns = 8e6;       // UCIe 2.0 default (8 ms)
  bool local_slverr_on_link_error = false;  // ERR-05 regardless of `policy`
  bool discard_late_responses = true;       // WDT-04
  bool cancel_remote_on_local_close = false;
  double cancel_latency_ns = 0;
  DuplicateCommitPolicy duplicate_commit = DuplicateCommitPolicy::Suppress;  // runtime-modifiable
  // AutoRetry and BlindRetry can execute a write twice. They are refused
  // unless this is set, so that no configuration introduces retries by accident.
  bool permit_unsafe_reissue = false;
};

struct TimeoutConfig {
  bool enabled = false;          // per-transaction watchdog (WDT-03)
  double timeout_ns = 1e6;       // runtime-modifiable
  int escalate_after = 3;        // consecutive timeouts before a LinkError is requested
  bool during_recovery = true;   // the watchdog may fire while the link recovers
};

struct FaultConfig {
  std::uint64_t seed = 1;                 // seeds the model's random number generator
  double random_fault_probability = 0.0;  // per-flit CRC corruption probability, 0..1
  // Optional fault scenario file (see integrations/coside/configuration/).
  std::string scenario_file;
};

struct DiagnosticsConfig {
  TraceLevel trace = TraceLevel::Summary;  // runtime-modifiable
  bool expose_bridge_diagnostics = false;
  bool use_diagnostics_in_classifier = false;
  // Transaction records are kept for the whole run (fate analysis needs the
  // history). The pool is reserved at elaboration; further transactions are
  // rejected with TLM_GENERIC_ERROR_RESPONSE and Completion::Rejected.
  std::size_t transaction_capacity = 4096;
  // When non-empty, write the standalone simulator's report files
  // (trace.csv, result.json, ...) here at end_of_simulation().
  std::string report_directory;
};

struct BridgeConfig {
  AxiPortConfig axi;
  LinkConfig link;
  ProtocolTimingConfig timing;
  ReplayConfig replay;
  RecoveryConfig recovery;
  TimeoutConfig timeout;
  FaultConfig faults;
  DiagnosticsConfig diagnostics;
  // Optional overlay in the standalone simulator's YAML format (configs/*.yaml).
  std::string model_yaml;

  // Problems with this configuration; empty when valid. The bridge
  // constructor throws std::invalid_argument listing them.
  std::vector<std::string> validate() const;
};

}  // namespace nuvus::aou
