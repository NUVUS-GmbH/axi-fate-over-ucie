// Copyright (c) 2026 nuvus GmbH. Noncommercial Use - No Redistribution License; see LICENSE.
#pragma once

// Fault-injection requests, diagnostic events, transaction records and
// statistics of the NUVUS AXI-over-UCIe bridge.

#include "nuvus/aou/types.hpp"

#include <systemc>

#include <cstdint>
#include <string>

namespace nuvus::aou {

// ---------------------------------------------------------------------------
// Fault injection
// ---------------------------------------------------------------------------

// Fault kinds of the existing model that the bridge exposes. The comment says
// which triggers accept the kind.
enum class FaultKind : std::uint8_t {
  SingleBitError,      // OnPhase: one CRC-failing flit of the matched transaction (replay)
  RepeatedCorruption,  // OnPhase: every flit of `role` of the transaction fails CRC
  CorruptedRequest,    // OnPhase: as RepeatedCorruption, conventionally role Request
  CorruptedResponse,   // OnPhase: as RepeatedCorruption, conventionally role Response
  BurstError,          // OnPhase: `storm_naks` NAKs
  DroppedFlit,         // OnPhase: one flit of `role` is lost
  DuplicatedFlit,      // OnPhase: one flit of `role` is delivered twice
  DelayedFlit,         // OnPhase: one flit of `role` is delayed by extra_delay_ns
  AckNakLoss,          // OnPhase: ACK/NAK suppressed (persistent optional)
  RetryTimeout,        // OnPhase: as AckNakLoss
  RetryExhaustion,     // OnPhase: retrain request (fail_retrain optional)
  ForcedRetrain,       // OnPhase, AtTime
  ForcedLinkReset,     // OnPhase, AtTime
  ForcedLinkError,     // OnPhase, AtTime
  EndpointReset,       // OnPhase: as ForcedLinkError
  RemoteUnresponsive,  // OnPhase: remote never recovers; local side enters LinkError
  EmergencyShutdown,   // OnPhase, AtTime
  FastThrottle,        // OnPhase, AtTime: link rate scaled by throttle_factor
  RateReduction,       // OnPhase, AtTime: link rate scaled by 1/bandwidth_factor
  CreditLoss,          // OnPhase: one credit lost
  TargetSlowdown,      // OnPhase: +20 target commit cycles from now on
  EnterL1,             // OnPhase, AtTime
  ExitL1,              // OnPhase, AtTime
};

enum class FaultTrigger : std::uint8_t {
  AtTime,   // at an absolute simulation time
  OnPhase,  // when a transaction reaches `phase`
};

enum class FlitRole : std::uint8_t { Request, WriteData, Response };

struct FaultRequest {
  FaultKind kind = FaultKind::ForcedLinkError;
  FaultTrigger trigger = FaultTrigger::OnPhase;
  // AtTime: absolute simulation time. A time in the past fires at once.
  sc_core::sc_time at = sc_core::SC_ZERO_TIME;
  // OnPhase: bridge transaction index (AxiExtension::transaction_index); -1
  // matches every transaction (the fault then fires once, on the first match,
  // unless rearm_each_attempt is set).
  std::int64_t transaction_index = -1;
  TransactionPhase phase = TransactionPhase::Transmitting;
  FlitRole role = FlitRole::Response;
  int corrupt_bits = 1;
  bool persistent = false;
  bool fail_retrain = false;
  bool rearm_each_attempt = false;
  int storm_naks = 0;
  double extra_delay_ns = 0;
  double throttle_factor = 4;
  double bandwidth_factor = 0.25;
};

const char* to_string(FaultKind kind);

// ---------------------------------------------------------------------------
// Diagnostic events
// ---------------------------------------------------------------------------

enum class EventKind : std::uint8_t {
  TransactionAccepted,        // admitted to the model
  TransactionRejected,        // not admitted (see message)
  TransactionCompleted,       // finished towards the initiator
  TargetAccess,               // far-side target called
  DuplicateCommitSuppressed,  // second delivery answered without calling the target
  DuplicateCommitForwarded,   // second delivery forwarded (DuplicateCommitPolicy::Forward)
  LateTargetAccess,           // target called after the initiator already got its response
  LinkUp,                     // first activation complete
  LinkStateChanged,
  RecoveryCompleted,          // link Active again after recovery
  FaultInjected,
  TransactionTimeout,         // WDT-03 fired
  TimeoutEscalation,          // repeated timeouts requested a LinkError
  LocalErrorResponse,         // local SLVERR staged (ERR-05 / WDT-03)
  TransactionAbandoned,       // classified without an AXI response
  RetryScheduled,             // model manager policy will reissue a transaction
  LateResponseDiscarded,      // WDT-04
  InternalError,              // model invariant broken; simulation continues
  Trace,                      // any other model trace event (opt-in)
};

struct BridgeEvent {
  EventKind kind = EventKind::Trace;
  sc_core::sc_time time;
  bool has_transaction = false;
  std::uint64_t transaction_index = 0;
  std::string name;     // model event name, e.g. "link_state", "txn_watchdog_fire"
  std::string message;  // human-readable details
};

const char* to_string(EventKind kind);

// ---------------------------------------------------------------------------
// Transaction records and statistics
// ---------------------------------------------------------------------------

struct TransactionRecord {
  std::uint64_t index = 0;
  bool is_write = false;
  std::uint64_t address = 0;
  std::uint32_t id = 0;
  unsigned beats = 0;
  unsigned size = 0;
  bool allocated = false;            // the model has created its transaction
  bool finished = false;             // the initiator has its response
  Completion completion = Completion::Pending;
  AxiResp resp = AxiResp::None;
  ResponseSource resp_source = ResponseSource::None;
  TransactionPhase phase = TransactionPhase::Created;
  Fate fate[4] = {Fate::Unknown, Fate::Unknown, Fate::Unknown, Fate::Unknown};
  // Evaluation-only ground truth: number of times the target applied the
  // access. Not available to a real initiator; never used for classification.
  int target_commit_count = 0;
  int target_accesses = 0;           // far-side TLM calls made for this transaction
  int duplicate_commits_suppressed = 0;
  int software_retries = 0;
  bool watchdog_fired = false;
  int late_responses_discarded = 0;
  double created_ns = -1;
  double accepted_ns = -1;
  double completed_ns = -1;
  std::string reject_reason;

  Fate fate_for(Observer o) const { return fate[static_cast<int>(o)]; }
};

struct BridgeStatistics {
  std::uint64_t admitted = 0;
  std::uint64_t rejected = 0;
  std::uint64_t outstanding = 0;
  std::uint64_t completed_okay = 0;
  std::uint64_t completed_exokay = 0;
  std::uint64_t completed_slverr = 0;   // from the target
  std::uint64_t completed_decerr = 0;   // from the target
  std::uint64_t local_error_responses = 0;
  std::uint64_t no_response = 0;
  std::uint64_t fate_a[3] = {0, 0, 0};  // indexed by Fate
  std::uint64_t fate_d[3] = {0, 0, 0};
  std::uint64_t target_accesses = 0;
  std::uint64_t duplicate_commits_suppressed = 0;
  std::uint64_t duplicate_commits_forwarded = 0;
  std::uint64_t late_target_accesses = 0;
  std::uint64_t faults_scheduled = 0;
  int crc_failures = 0;
  int transparent_retries = 0;  // link-level replays
  int retrain_events = 0;
  int linkreset_events = 0;
  int linkerror_events = 0;
  int watchdog_fires = 0;
  int late_responses_discarded = 0;
  std::size_t internal_errors = 0;
  std::size_t credit_problems = 0;
  LinkState link_state = LinkState::Reset;
};

}  // namespace nuvus::aou
