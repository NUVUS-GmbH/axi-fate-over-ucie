#pragma once

// Phase 4 error completion and recovery on the Phase 3 transport and poison
// profile. v05_str_record_p3 and v05_axi4_mm_record_p2 stay the encodings they
// were. v05_str_record_p4 adds one RRESP byte per read beat after poison.

#include "axi_bridge/record_codec.hpp"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace ucie {
namespace axi_bridge {

inline constexpr const char* kEncodingP4 = "v05_str_record_p4";
inline constexpr const char* kWriteAbort = "experiment.write_abort=discard_then_slverr";
inline constexpr long long kFlitNs = 4;                        // 256 B at x16, 32 GT/s
// @need-ids: UCIE20_RTY_001
inline constexpr long long kReplayTimeoutNs = 375 * kFlitNs;  // 1500
inline constexpr long long kReplayLimitParameter = 3;          // not a restated UCIe integer
inline constexpr long long kRetrainModelNs = 5000;             // study dwell, not a UCIe constant
inline constexpr long long kLinkResetModelNs = 10000;
// @need-ids: UCIE20_LNK_002
inline constexpr long long kLinkErrorResidencyNs = 16000000;   // 16 ms, not shortened
inline constexpr long long kWdtProposedNs = 1000000;           // draft start, about 1 ms
inline constexpr long long kWdtAltTwiceNs = 2000000;           // experiment only
inline constexpr long long kWdtAltAfterResidencyNs = 17000000;

enum class PoisonDecision : std::uint8_t { Aggregated = 0, RejectedWithinBeat, RejectedAcrossBeats };

struct GranulePoison {
  std::uint64_t granule = 0;
  int retained_bytes = 0;
  int beats = 0;
  PoisonDecision decision = PoisonDecision::Aggregated;
  int value = -1;
  bool or_reduced = false;
};

struct PoisonReport {
  bool encode_allowed = false;
  std::string encode_reason;
  bool transport_entered = false;
  bool or_reduced = false;
  std::vector<GranulePoison> granules;
};

struct WirePoison {
  bool ok = false;
  std::string reason;
  std::string path;
  bool source_poison_consulted = false;
  bool transport_entered = false;
  int fragments = 0;
  bool poison_tail_deferred = false;
  int unflipped_writes = 0;
  int flipped_writes = 0;
  int fragment0_withheld_writes = 0;
  bool waited_for_remote_poison = false;
  bool paths_differ = false;
  int optional_ignored = 0;
  bool half_executed = false;
  // The edited byte is an accepted payload offset copied into a zeroed image.
  // CRC bytes are not written, and no CRC function runs on that image.
  int mutated_flit_byte = -1;
  bool mutated_byte_is_crc = false;
  bool crc_function_called = false;
};

struct Redelivery {
  const char* kind = "";
  bool retry_buffer = false;
  bool new_software_issue = false;
  bool sink_reinjection = false;
  bool attributed_to_ucie = false;
  bool suppression_implemented = false;
  const char* coverage = "";
  int target_writes = 0;
};

struct SliceRegression {
  bool same_generation_replay_suppressed = false;
  bool new_generation_allowed = false;
  bool defect_key_suppresses_retry = false;
  bool flush_clears_production_key = false;
  bool hardware_guarantee = false;
};

struct P4Capacity {
  std::string profile;
  int p2_write = 0;
  int p3_write = 0;
  int p4_write = 0;
  int p3_read = 0;
  int p4_read = 0;
  int p3_read_first_half = 0;
  int p4_read_first_half = 0;
  bool write_unchanged = false;
  bool read_smaller = false;
};

struct P4Roundtrip {
  bool ok = false;
  std::string reason;
  int p3_record_bytes = 0;
  int p4_record_bytes = 0;
  int beat_resp_bytes = 0;
  bool p3_rejects_tail = false;
  bool per_beat_restored = false;
  bool prefix_packet_resp_distinct = false;
  int fragments_over_max = 0;
};

enum class Ev : std::uint16_t {
  AwValid = 1,
  AwReady,
  AwHandshake,
  WValid,
  WReady,
  WHandshake,
  WLast,
  BValid,
  BReady,
  BHandshake,
  RValid,
  RReady,
  RHandshake,
  RLast,
  PrematureRefused,
  TimerArm,
  TimerFire,
  TimerWithheld,
  TimerSuppressed,
  ResponseHeldForOrder,
  DrainAccept,
  PoisonWaitAbandoned,
  LateDiscard,
  SecondResponseRejected,
};

enum class Origin : std::uint8_t { None = 0, Target, LocalAbort, Watchdog };
enum class Knowledge : std::uint8_t { None = 0, SureEffect, Indeterminate };
enum class Terminal : std::uint8_t {
  None = 0,
  ProtocolOkay,
  ProtocolSlverr,
  UnresolvedMasterData,
  UnresolvedMasterWlast,
  UnresolvedMasterReady,
  BlockedOnOlderSameId,
  ResetAbandoned,
  DiscardedLate,
};

struct BeatRec {
  int rresp = -1;
  bool data_valid = false;
  std::uint8_t data = 0;
  bool rlast = false;
  bool handshaked = false;
  // Set when RVALID is presented for this beat. The code is then sticky.
  bool offered = false;
};

// Architectural cell. applications is how many times a write was applied.
// value is the cell contents after those applications. A repeated store of the
// same value leaves value unchanged. An increment does not.
struct ArchCell {
  bool present = false;
  std::uint64_t value = 0;
  int applications = 0;
};

struct WriteEffect {
  bool enabled = false;
  std::uint64_t address = 0;
  bool store = false;
  std::uint64_t store_value = 0;
  bool increment = false;
};

struct Txn {
  int index = -1;
  int axi_id = 0;
  bool is_write = true;
  int ordinal = 0;
  int beats = 1;
  int data_accepted = 0;
  bool address_accepted = false;
  bool wlast_seen = false;
  bool final_data = false;
  long long arm_ns = -1;
  long long timeout_ns = kWdtProposedNs;
  long long available_ns = -1;
  long long handshake_ns = -1;
  long long fire_ns = -1;
  long long commit_ns = -1;
  bool response_valid = false;
  int resp = -1;
  Origin origin = Origin::None;
  Knowledge knowledge = Knowledge::None;
  // Names the rule that set knowledge. target_bytes is not an input.
  const char* knowledge_basis = "unset";
  int target_bytes = 0;
  bool local_closed = false;
  bool protocol_complete = false;
  bool timeout_latched = false;
  bool assumption_violated = false;
  bool internal_deadlock = false;
  Terminal terminal = Terminal::None;
  std::uint64_t token = 0;
  std::uint64_t generation = 1;
  std::string stop_mode = "response_available";
  std::vector<BeatRec> read_beats;
  int read_cursor = 0;
  std::vector<Ev> log;
};

struct Outcome {
  std::string local_protocol;
  std::string target_effect;
  int target_bytes = 0;
  std::string observer_knowledge;
  std::string terminal;
  std::string commit_relation;
  bool handshake_in_log = false;
  bool premature = false;
};

struct Bridge {
  std::vector<Txn> txns;
  std::map<std::uint64_t, ArchCell> arch;
  long long now = 0;
  bool during_recovery = true;
  bool in_recovery = false;
  bool wdt_mst_implemented = false;

  int add_write(int axi_id, int beats, long long timeout_ns = kWdtProposedNs);
  int add_read(int axi_id, int beats, long long timeout_ns = kWdtProposedNs);
  bool address(int index, bool valid, bool ready);
  bool write_beat(int index, bool valid, bool ready, bool wlast, bool discard,
                  const WriteEffect& effect = {});
  bool offer_target(int index, int resp, int target_bytes, long long commit_ns);
  bool begin_local_abort(int index);
  void tick_watchdog();
  bool handshake_response(int index, bool ready);
  void load_read(int index, const std::vector<BeatRec>& beats, int already_done);
  bool conclude_stalled_master(int index);
  Txn* txn(int index);
  const Txn* get(int index) const;
};

struct Identity {
  std::uint32_t axi_id = 0;
  std::uint64_t token = 0;
  std::uint64_t generation = 0;
  bool local_closed = false;
};

struct IdentityMatch {
  bool id_only_accepts = false;
  bool generation_accepts = false;
  bool applied_to_new = false;
  bool hardware_guarantee = false;
  Knowledge knowledge_if_id_only = Knowledge::None;
  Knowledge knowledge_if_generation = Knowledge::None;
};

struct HalfCancel {
  bool first_consumed = false;
  bool first_applied = false;
  bool second_crc_ok = false;
  bool cancel = false;
  int consume_count = 0;
  int effect_count = 0;
  bool replay_consumed_again = false;
  bool half_timing_executed = false;
  const char* coverage = "";
};

struct Occupied {
  int retry_flits = 2;
  int reassembly_bytes = 40;
  int duplicate_entries = 1;
  int study_credits_held = 1;
  bool retimer_present = false;
  int target_bytes = 0;
  bool queued_okay = false;
};

struct RecoveryView {
  const char* event = "";
  const char* retry_basis = "";
  const char* sequence_basis = "";
  const char* duplicate_basis = "";
  const char* credit_basis = "";
  const char* response_basis = "";
  int retry_flits = 0;
  int reassembly_bytes = 0;
  int duplicate_entries = 0;
  int study_credits_held = 0;
  bool study_credit_reinit = false;
  bool retimer_credit_reset = false;
  bool sequence_zeroed = false;
  bool local_slverr = false;
  bool waited_for_poison = false;
  bool queued_okay_delivered = false;
  bool destructive_flush_same_as_retrain = false;
  int fdi_protocol_retrain_requests = 0;
  long long residency_ns = 0;
  std::string observer_knowledge;
  std::string local_protocol;
  int target_bytes_preserved = 0;
};

struct WatchComparison {
  long long proposed_ns = kWdtProposedNs;
  long long replay_timeout_ns = kReplayTimeoutNs;
  long long replay_limit_span_ns = 0;
  long long retrain_model_ns = kRetrainModelNs;
  long long linkerror_residency_ns = kLinkErrorResidencyNs;
  long long alt_twice_ns = kWdtAltTwiceNs;
  long long alt_after_residency_ns = kWdtAltAfterResidencyNs;
  bool proposed_exceeds_replay = false;
  bool proposed_exceeds_retrain_model = false;
  bool proposed_exceeds_linkerror_residency = false;
  bool twice_exceeds_linkerror_residency = false;
  bool after_residency_exceeds = false;
  bool proposed_value_changed = false;
  bool residency_changed = false;
  bool fires_during_residency_if_timer_keeps_running = false;
  const char* clock_cycles = "";
};

struct ProgressSplit {
  bool completed_when_master_progresses = false;
  bool unresolved_when_data_never_arrives = false;
  bool unresolved_when_ready_never_rises = false;
  bool internal_deadlock_when_progress_holds = false;
  bool poison_wait_used = false;
  bool negative_control_would_deadlock = false;
};

struct Phase5Hooks {
  const char* write_abort = kWriteAbort;
  const char* wdt_stop = "experiment.wdt_stop=response_available";
  const char* wdt_start = "experiment.wdt_start=address_handshake";
  const char* wdt_mst_timeout = "unresolved.WDT_MST_TIMEOUT";
  const char* ordering = "same_channel_same_id_handshake_order";
  bool global_id_serialization = false;
  bool decerr_implemented = false;
  const char* effect_on_slverr = "INDETERMINATE";
  const char* terminals =
      "ProtocolOkay,ProtocolSlverr,UnresolvedMasterData,UnresolvedMasterWlast,"
      "UnresolvedMasterReady,BlockedOnOlderSameId,ResetAbandoned,DiscardedLate";
};

const char* poison_decision_name(PoisonDecision decision);
const char* terminal_name(Terminal terminal);
const char* origin_name(Origin origin);
const char* knowledge_name(Knowledge knowledge);
// Response code and origin only. There is no target_bytes parameter.
Knowledge effect_knowledge(int resp, Origin origin);
const char* effect_knowledge_basis(int resp, Origin origin);
std::vector<Ev> axi_visible_events(const Txn& txn);
const char* event_name(Ev ev);

PoisonReport classify_poison(const MappedBurst& mapped);
WirePoison late_poison_on_wire(int format, const std::string& policy);
std::vector<Redelivery> redelivery_cases();
SliceRegression slice_generation_regression();
// P2/P3/P4 capacity of one Format/optional-byte geometry. `profile` is only a label.
P4Capacity p4_capacity(const std::string& profile, int format, const std::string& policy);
P4Roundtrip p4_read_roundtrip(int format, const std::string& policy);
HalfCancel cancel_unapplied_half();
HalfCancel cancel_applied_half();
RecoveryView recover(const char* event, const Occupied& occupied);
WatchComparison compare_watchdog();
IdentityMatch match_late_after_reuse();
ProgressSplit progress_split();
Phase5Hooks phase5_hooks();
Outcome outcome_of(const Txn& txn);
bool log_has(const Txn& txn, Ev ev);
bool handshake_proven(const Txn& txn, bool is_write);

}  // namespace axi_bridge
}  // namespace ucie
