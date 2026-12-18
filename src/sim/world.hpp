#pragma once

// Default composition owns the channels, protocol state and service implementations.
// Classification uses only the permitted observer inputs.

#include "axi/target_model.hpp"
#include "sim/interfaces.hpp"
#include "sim/aou_runtime.hpp"
#include "common/config.hpp"
#include "common/queue.hpp"
#include "sim/run_spec.hpp"
#include "sim/wait_probe.hpp"
#include "faults/fault.hpp"
#include "ucie/credit_manager.hpp"
#include "ucie/flit.hpp"
#include "ucie/retry_buffer.hpp"
#include "axi_bridge/port.hpp"

#include <systemc>

#include <deque>
#include <functional>
#include <map>
#include <random>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace ucie {

struct TraceEvent {
  double time_ns = 0;
  std::string event;
  std::string component;
  std::uint64_t transaction_id = 0;
  std::uint32_t guest_id = 0;
  std::string state;
  std::string details;
};

struct QueueSample {
  double time_ns = 0;
  std::string name;
  std::size_t occupancy = 0;
};

struct StateSample {
  double time_ns = 0;
  std::string state;
};

// [MODEL] Implementation diagnostic/error log. Fields are study abstractions,
// not standardized UCIe register layouts.
struct ErrorLogEntry {
  double time_ns = -1;
  std::string kind;
  int retry_count = 0;
  std::size_t retry_occupancy = 0;
  std::size_t tx_occupancy = 0;
  std::size_t rx_occupancy = 0;
  int credit_available = 0;
  int credit_held = 0;
  std::uint64_t transaction_id = 0;
  std::string details;
};

// Snapshot of buffer/credit/AXI state taken immediately before a recovery
// transition. Used by the reference recovery-matrix experiment.
struct RecoverySnapshot {
  std::string transition;
  double time_ns = -1;
  std::size_t tx_fifo = 0;
  std::size_t rx_fifo = 0;
  std::size_t retry_buffer = 0;
  int credit_available = 0;
  int credit_held = 0;
  int outstanding_axi = 0;
  int outstanding_responses = 0;
  std::string classification;  // SPEC / MODEL / ASSUMPTION / POLICY
};

// Timed-simulator state of the AXI bridge profile (the policy reviewed against
// project draft V0.5). Only used when cfg.axi_bridge.enabled is set.
struct AxiBridgeState {
  axi_bridge::Port port;
  bool software_pending = false;
  bool software_spawned = false;
  // Forced target responses still to inject (RunSpec::axi_bridge_stimulus.force_resp_count).
  int forced_left = 0;
  bool quiesce_noted = false;
  int open_at_quiesce = -1;
  struct Template {
    OpKind op = OpKind::MemoryWrite;
    int data = 0;
    int guest = 0;
    int burst = 1;
    bool side_effecting = false;
    bool exclusive = false;
    std::uint32_t axi_id = 0;
    std::uint64_t address = 0;
    int extra_target_cycles = 0;
    int note_delay_cycles = 0;
    int ready_delay_cycles = -1;
  };
  std::map<int, Template> templates;
  std::vector<std::string> recovery_notes;
  std::string tie_applied;
};

// Optional far-side target for the AoU 0.8 Basic Profile binding. When a World
// has one, the architectural commit point hands the request exactly as it was
// decoded from the wire (tx.aou.received_request / received_writes) to this
// object instead of the built-in memory model. Used by the embedded TLM bridge.
struct ExternalTargetOutcome {
  // The target applied the access (ground truth). False for an error response
  // or a failed exclusive write; the commit counter is then not advanced.
  bool performed = false;
  // AXI response code: 0 OKAY, 1 EXOKAY, 2 SLVERR, 3 DECERR.
  unsigned response = 0;
  // Reads: bytes of the burst span [first byte address, last byte address],
  // in address order. Ignored for writes.
  std::vector<std::uint8_t> read_bytes;
  std::string note;
};

class ExternalTarget {
 public:
  virtual ~ExternalTarget() = default;
  // Called from the AxiTarget SC_THREAD; may wait().
  virtual ExternalTargetOutcome execute(Transaction& tx) = 0;
};

struct World : ReassemblyIf,
               TimingIf,
               DiagnosticsIf,
               ObservationIf,
               AdmissionIf,
               CompletionIf,
               RemoteAccessIf,
               RecoveryRequestIf,
               TimeoutIf,
               FaultScheduleIf,
               RecoveryIf,
               LookupIf,
               LinkFaultIf,
               TransportIf,
               SchedulingIf,
               DeliveryIf {
  Config cfg;
  RunSpec run;
  WaitProbe waits;
  TargetModel target;
  std::mt19937 rng;
  CorruptionArm arm;
  LinkCtrl link;
  AouRuntime aou08;

  std::vector<Transaction> txns;
  std::vector<Partial> partial;
  Partial& fragments(std::size_t slot) override { return partial.at(slot); }
  // At most one pending reissue per slot. Sized to the reserved pool.
  TimedQueue<std::uint32_t> reissue;
  // Accepted payload identity: (logical_id, role, beat_index).
  // beat_index distinguishes AXIS StreamSegments of the same transaction;
  // MM flits use beat_index 0 (or response beat when set).
  std::set<std::tuple<std::uint64_t, int, int>> accepted[2];
  // Transport flits are identified by sequence number. Two fragments of one
  // logical message share role and beat index, so the message key above would
  // drop the tail. Sequence numbers are 8-bit; this set is cleared on a
  // destructive flush. A run that accepts more than 256 transport flits
  // without a flush can alias a new sequence to an old one.
  std::set<std::uint8_t> accepted_transport_seq[2];
  std::map<std::pair<std::uint64_t, int>, int> storm_hits;

  CreditManager credit[2];
  RetryBuffer retry[2];

  TimedQueue<std::uint32_t> guest_q[3];
  TimedQueue<std::uint32_t> axi_q;
  TimedQueue<std::uint32_t> aou_q;
  TimedQueue<std::uint32_t> target_q;
  TimedQueue<std::uint32_t> completion_q;
  TimedQueue<Flit> send_q[2];
  TimedQueue<Flit> replay_q[2];
  TimedQueue<Flit> ctrl_q[2];
  TimedQueue<Flit> wire[2];
  TimedQueue<Flit> arrive[2];
  TimedQueue<SidebandRecord> sb_out;
  TimedQueue<SidebandRecord> sb_in;

  sc_core::sc_event up_ev;
  sc_core::sc_event progress;
  sc_core::sc_event quiescent;
  sc_core::sc_event watchdog_ev;
  sc_core::sc_event timer_ev[2];

  std::vector<TraceEvent> trace;
  std::vector<QueueSample> occupancy;
  std::vector<StateSample> states;
  std::vector<ErrorLogEntry> error_log;
  std::vector<RecoverySnapshot> recovery_snapshots;
  std::vector<std::string> credit_problems;
  std::vector<std::string> internal_errors;
  ResourceStats resources;
  WatchdogStats watchdog_stats;
  SafetyStats safety_stats;
  SidebandStats sideband_stats;
  FormatStats format_stats;

  // Pending early-credit returns awaiting the update threshold.
  int pending_credit_return[2] = {0, 0};
  int credits_issued[2] = {0, 0};
  int credits_consumed[2] = {0, 0};
  int credits_returned[2] = {0, 0};
  std::size_t tx_peak[2] = {0, 0};
  std::size_t rx_peak[2] = {0, 0};
  int l1_events = 0;
  bool in_l1 = false;

  bool all_issued = false;
  bool deadlock = false;
  bool finished = false;
  double origin_ns = 0;
  std::uint64_t next_logical_id = 1;
  int reserved_countdown = 0;
  // Per-guest outstanding payload count on the initiator TX path (side 0).
  int outstanding_by_guest[3] = {0, 0, 0};

  World(const Config& config, RunSpec run_in);

  // Embedding hooks. All are empty in standalone runs, which keeps their
  // behaviour and outputs unchanged.
  ExternalTarget* external_target = nullptr;
  // Called each time a transaction receives its fate labels (classify_now).
  std::function<void(Transaction&)> on_classified;
  // Called for every World::log() event, independent of cfg.trace.
  std::function<void(const TraceEvent&, const Transaction*)> on_event;
  // Execute an AbsoluteTime fault action now (shared by FaultInjector and the
  // embedded bridge's runtime fault scheduler).
  void apply_timed_fault(FaultSpec& spec) override;

  double now_ns() const override;
  sc_core::sc_time cycles(int n) const override;
  sc_core::sc_time serialization() const override;
  sc_core::sc_time propagation() const;
  int max_unacked() const override;

  Transaction& slot(std::uint32_t index);
  Transaction* find(std::uint64_t logical_id) override;

  void log(TraceLevel need, const char* event, const char* component, const Transaction* tx,
           const std::string& details) override;
  void note(Transaction& tx, Phase phase, const char* component, const std::string& sentence) override;
  void internal_error(const std::string& message) override { internal_errors.push_back(message); }
  void sample(const std::string& name, std::size_t occ) override;
  void set_state(LinkState state) override;

  bool retry_pending() const override {
    return axi_bridge.port.master.has_live_retry() || axi_bridge.software_pending;
  }
  void reset_counter(int value) override { target.counter = value; }
  std::uint32_t allocate(const Issue& issue, int issue_index) override;
  void on_phase(Transaction& tx, Phase phase);
  bool suppress_ack() override;
  void on_retry(const Transaction* tx) override;
  void clear_corruption() override;
  void apply_tx(Flit& flit) override;
  void note_detection() override;
  void request(RecoveryCmd cmd) override;
  void classify_now(Transaction& tx);
  void complete(Transaction& tx) override;
  // Complete AXI with an explicit response code/source (OKAY or SLVERR).
  void complete_resp(Transaction& tx, AxiResp resp, RespSource source) override;
  // ERR-05 / WDT-03: local SLVERR for an outstanding accepted transaction.
  void local_slverr(Transaction& tx, RespSource source, const std::string& reason) override;
  // AXIS: local stream lifecycle abort without inventing a BRESP (MODEL bridge).
  void stream_local_abort(Transaction& tx, RespSource source, const std::string& reason) override;
  // AXIS: settle/classify after local TLAST when no App-ACK is modeled.
  void stream_settle(Transaction& tx) override;
  // AXIS: record one remote segment acceptance and enqueue sink work.
  void accept_axis_segment(Transaction& tx, const Flit& flit) override;
  // WDT-04: decide whether an arriving response belongs to an open txn.
  LateDisposition handle_incoming_response(Transaction& tx, const Flit& flit) override;
  void abandon(Transaction& tx, bool fdi, bool explicit_unknown) override;
  void apply_policy() override;
  void observe_link_down() override;
  void flush_destructive() override;
  void arm_txn_watchdog(Transaction& tx) override;
  // Project an event into the observer histories allowed for each profile.
  // Prefix convention: AXI: / FDI: / STATUS: / DIAG: / DISP:
  void record_observer_event(Transaction& tx, const std::string& event) override;
  std::uint32_t slot_index(const Transaction& tx) const override;
  // Remote progress gate: respects instantaneous cancel and cancel_latency_ns.
  bool remote_may_continue(const Transaction& tx) const override;
  int late_responses_discarded = 0;
  AxiBridgeState axi_bridge;
  // Streaming Protocol Layer requests on FDI. Raw format is the only
  // format for which UCIe allows a Protocol Layer retrain request.
  // This counter is not the adapter's retry-threshold retrain.
  int fdi_protocol_retrain_requests = 0;
  // logical_id, role, beat, proto_offset, bridge_generation. The generation
  // keeps a software retry from being discarded as a duplicate of the attempt
  // that was flushed. A replay of the same generation is still suppressed.
  std::set<std::tuple<std::uint64_t, int, int, int, std::uint64_t>> delivered_slices;
  struct FormatStall {
    double start_ns = 0;
    double end_ns = 0;
    int side = 0;
    std::string reason;
  };
  std::vector<FormatStall> format_stalls;
  bool claim_slice(const ProtoSlice& slice) override;
  void stamp_format_times(Transaction& tx, const char* which) override;
  void audit_credits();
  void reinit_credits() override;
  bool already_accepted(int receiver, const Flit& flit) const override;
  void remember(int receiver, const Flit& flit) override;
  void arm_replay_deadline(int side, std::uint8_t seq) override;

  void acquire_tx_slot(int side, const Flit& flit) override;
  void release_tx_slot(int side, const Flit& flit, bool was_replay) override;
  bool tx_slot_blocks(int side, const Flit& candidate) const override;
  // Roles from run.roles. TX QoS protects the protected guest's flits.
  bool is_protected_guest(std::uint32_t guest) const override;
  bool is_interfering_guest(std::uint32_t guest) const override;
  bool protected_safety_waiting(int side) const;
  bool prefer_safety_now() const override;
  bool uses_per_guest_seq() const override;
  bool allow_slot_bypass(const Flit& candidate) const;

  void record_error(const std::string& kind, const Transaction* tx, const std::string& details) override;
  void note_credit_freed(int side) override;
  void add_format_stall(int side, const char* reason, double start_ns) override;
  void note_format_occupancy(int side) override;
  int take_credit_update(int side) override;
  int take_credit_update_force(int side);
  void capture_recovery_snapshot(const std::string& transition, const std::string& classification) override;
  bool mainband_active() const override;
};

}  // namespace ucie
