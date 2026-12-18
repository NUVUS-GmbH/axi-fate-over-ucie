#pragma once

#include "sim/run_spec.hpp"
#include "aou08/protocol.hpp"
#include "ucie/flit.hpp"
#include <systemc>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace ucie {

struct FormatStats {
  int format_flits_sent = 0;
  int format_protocol_bytes = 0;
  int format_pad_bytes = 0;
  int format_optional_ignored_bytes = 0;
  int format_metadata_bytes = 0;
};

struct SidebandStats {
  std::vector<SidebandRecord> sideband_log;
  std::size_t sideband_peak = 0;
  double sideband_max_latency_ns = -1;
  double priority_sideband_ns = -1;
  double normal_sideband_ns = -1;
};

struct SafetyStats {
  double safe_notify_ns = -1;
  double safe_entry_ns = -1;
  bool safe_entered = false;
};

struct WatchdogStats {
  int txn_timeout_streak = 0;
  int txn_watchdog_fires = 0;
  bool txn_watchdog_escalated = false;
};

struct Partial {
  bool request = false;
  bool data = false;
  bool queued = false;
};

// The state machine controls the link. Ordinary consumers observe status
// and wait for transitions. Adapters also maintain the sequence spaces.
struct LinkStatus {
  LinkState state = LinkState::Reset;
  AouState aou_a = AouState::Disabled;
  AouState aou_b = AouState::Disabled;
  bool busy = false;
  // Set for LinkError, LinkReset, and Emergency Shutdown. Retrain leaves this
  // false so a transaction already delivered to the target can still commit.
  bool destructive = false;
  std::uint64_t epoch = 1;
  std::uint64_t wire_gen = 1;
  double rate_scale = 1;
  sc_core::sc_event idle_ev;
  sc_core::sc_event state_ev;
  sc_core::sc_event flushed;
};
struct SequenceState {
  int crc_failures = 0;
  int transparent_retries = 0;
  int streak[2] = {0, 0};
  std::uint8_t next_seq[2] = {0, 0};
  std::uint8_t expected_seq[2] = {0, 0};
  // Per-guest sequence spaces used by the virtual-channel / per-guest-slot TX QoS options.
  // Indexed [direction][guest].
  std::uint8_t next_seq_guest[2][3] = {{0, 0, 0}, {0, 0, 0}};
  std::uint8_t expected_seq_guest[2][3] = {{0, 0, 0}, {0, 0, 0}};
  bool resend[2] = {false, false};
};
struct LinkStatusIf : virtual sc_core::sc_interface {
  virtual const LinkStatus& status() const = 0;
};
struct AdapterLinkIf : LinkStatusIf {
  virtual SequenceState& sequence() = 0;
};
struct ThrottleIf : virtual sc_core::sc_interface {
  virtual void degrade() = 0;
};
struct LinkCtrl : LinkStatus, SequenceState, AdapterLinkIf, ThrottleIf {
  const LinkStatus& status() const override { return *this; }
  SequenceState& sequence() override { return *this; }
  void degrade() override { rate_scale *= 2; }

  bool cmd_pending = false;
  RecoveryCmd cmd = RecoveryCmd::None;
  bool fail_retrain = false;
  bool preserve_retry = true;
  bool remote_recovers = true;
  int retrain_events = 0;
  int linkreset_events = 0;
  int linkerror_events = 0;
  bool fault_time_set = false;
  double fault_time_ns = -1;
  bool detection_set = false;
  double detection_time_ns = -1;
  double link_error_time_ns = -1;
  double link_error_enter_ns = -1;
  double link_error_exit_ns = -1;
  double retrain_enter_ns = -1;
  double retrain_exit_ns = -1;
  double link_reset_enter_ns = -1;
  double link_reset_exit_ns = -1;
  double recovery_time_ns = -1;
  bool recovery_set = false;
  bool fast_throttle = false;
  bool emergency = false;
  bool converged = false;
  sc_core::sc_event cmd_ev;
};

enum class LateDisposition : std::uint8_t { Accept, DiscardLate, DiscardWrongTxn };

// A slot identifies the same transaction for the whole run. References
// must remain valid across waits. Only the admission service grows the pool.
struct TransactionReadIf : virtual sc_core::sc_interface {
  virtual std::size_t size() const = 0;
  virtual const Transaction& read(std::size_t slot) const = 0;
};
struct TransactionIf : TransactionReadIf {
  virtual Transaction& at(std::size_t slot) = 0;
};
class TransactionTable final : public TransactionIf {
 public:
  explicit TransactionTable(std::vector<Transaction>& records) : records_(records) {}
  std::size_t size() const override { return records_.size(); }
  const Transaction& read(std::size_t slot) const override { return records_.at(slot); }
  Transaction& at(std::size_t slot) override { return records_.at(slot); }

 private:
  std::vector<Transaction>& records_;
};

struct ReassemblyIf : virtual sc_core::sc_interface {
  virtual Partial& fragments(std::size_t slot) = 0;
};

struct TimingIf : virtual sc_core::sc_interface {
  virtual ~TimingIf() = default;
  virtual double now_ns() const = 0;
  virtual sc_core::sc_time cycles(int n) const = 0;
  virtual sc_core::sc_time serialization() const = 0;
};

struct DiagnosticsIf : virtual sc_core::sc_interface {
  virtual ~DiagnosticsIf() = default;
  virtual void log(TraceLevel need, const char* event, const char* component, const Transaction* tx,
                   const std::string& details) = 0;
  virtual void internal_error(const std::string& message) = 0;
  virtual void sample(const std::string& name, std::size_t occ) = 0;
  virtual void record_error(const std::string& kind, const Transaction* tx, const std::string& details) = 0;
};

struct ObservationIf : virtual sc_core::sc_interface {
  virtual ~ObservationIf() = default;
  virtual void note(Transaction& tx, Phase phase, const char* component, const std::string& sentence) = 0;
  virtual void record_observer_event(Transaction& tx, const std::string& event) = 0;
};

struct AdmissionIf : virtual sc_core::sc_interface {
  virtual ~AdmissionIf() = default;
  virtual bool retry_pending() const = 0;
  virtual void reset_counter(int value) = 0;
  virtual std::uint32_t allocate(const Issue& issue, int issue_index) = 0;
};

struct CompletionIf : virtual sc_core::sc_interface {
  virtual ~CompletionIf() = default;
  virtual void arm_txn_watchdog(Transaction& tx) = 0;
  virtual void stream_local_abort(Transaction& tx, RespSource source, const std::string& reason) = 0;
  virtual void stream_settle(Transaction& tx) = 0;
  virtual void complete(Transaction& tx) = 0;
  virtual void complete_resp(Transaction& tx, AxiResp resp, RespSource source) = 0;
};

struct RemoteAccessIf : virtual sc_core::sc_interface {
  virtual ~RemoteAccessIf() = default;
  virtual bool remote_may_continue(const Transaction& tx) const = 0;
  virtual std::uint32_t slot_index(const Transaction& tx) const = 0;
};

struct RecoveryRequestIf : virtual sc_core::sc_interface {
  virtual ~RecoveryRequestIf() = default;
  virtual void request(RecoveryCmd cmd) = 0;
};

struct TimeoutIf : virtual sc_core::sc_interface {
  virtual ~TimeoutIf() = default;
  virtual void local_slverr(Transaction& tx, RespSource source, const std::string& reason) = 0;
};

struct FaultScheduleIf : virtual sc_core::sc_interface {
  virtual ~FaultScheduleIf() = default;
  virtual void apply_timed_fault(FaultSpec& spec) = 0;
};

struct RecoveryIf : virtual sc_core::sc_interface {
  virtual ~RecoveryIf() = default;
  virtual void capture_recovery_snapshot(const std::string& transition, const std::string& classification) = 0;
  virtual void observe_link_down() = 0;
  virtual void flush_destructive() = 0;
  virtual void apply_policy() = 0;
  virtual void abandon(Transaction& tx, bool fdi, bool explicit_unknown) = 0;
  virtual void set_state(LinkState state) = 0;
  virtual void reinit_credits() = 0;
};

struct LookupIf : virtual sc_core::sc_interface {
  virtual ~LookupIf() = default;
  virtual Transaction* find(std::uint64_t logical_id) = 0;
};

struct LinkFaultIf : virtual sc_core::sc_interface {
  virtual bool suppress_ack() = 0;
  virtual void on_retry(const Transaction* tx) = 0;
  virtual void clear_corruption() = 0;
};

struct TransportIf : virtual sc_core::sc_interface {
  virtual ~TransportIf() = default;
  virtual int max_unacked() const = 0;
  virtual bool mainband_active() const = 0;
  virtual void apply_tx(Flit& flit) = 0;
  virtual void note_detection() = 0;
  virtual void arm_replay_deadline(int side, std::uint8_t seq) = 0;
  virtual bool already_accepted(int receiver, const Flit& flit) const = 0;
  virtual void remember(int receiver, const Flit& flit) = 0;
  virtual void note_credit_freed(int side) = 0;
  virtual int take_credit_update(int side) = 0;
};

struct SchedulingIf : virtual sc_core::sc_interface {
  virtual ~SchedulingIf() = default;
  virtual void acquire_tx_slot(int side, const Flit& flit) = 0;
  virtual void release_tx_slot(int side, const Flit& flit, bool was_replay) = 0;
  virtual bool tx_slot_blocks(int side, const Flit& candidate) const = 0;
  virtual bool is_protected_guest(std::uint32_t guest) const = 0;
  virtual bool is_interfering_guest(std::uint32_t guest) const = 0;
  virtual bool prefer_safety_now() const = 0;
  virtual bool uses_per_guest_seq() const = 0;
};

struct DeliveryIf : virtual sc_core::sc_interface {
  virtual ~DeliveryIf() = default;
  virtual void accept_axis_segment(Transaction& tx, const Flit& flit) = 0;
  virtual LateDisposition handle_incoming_response(Transaction& tx, const Flit& flit) = 0;
  virtual bool claim_slice(const ProtoSlice& slice) = 0;
  virtual void stamp_format_times(Transaction& tx, const char* which) = 0;
  virtual void add_format_stall(int side, const char* reason, double start_ns) = 0;
  virtual void note_format_occupancy(int side) = 0;
};

// Optional profile logic is supplied by the embedding. These calls may
// block in the caller's SC_THREAD, just like the corresponding bus operation.
struct MasterBridgeIf : virtual sc_core::sc_interface {
  virtual ~MasterBridgeIf() = default;
  virtual void accept(Transaction&, std::uint32_t slot, std::uint64_t epoch) = 0;
  virtual void complete(Transaction&) = 0;
  virtual void policy_tick() = 0;
};
struct TargetBridgeIf : virtual sc_core::sc_interface {
  virtual ~TargetBridgeIf() = default;
  virtual void service_abort(Transaction&, bool timed) = 0;
  virtual void complete(Transaction&) = 0;
  virtual void arm_target_response(Transaction&, Flit&) = 0;
};

struct AouRequestIf : virtual sc_core::sc_interface {
  virtual ~AouRequestIf() = default;
  virtual void submit(std::uint32_t slot) = 0;
  virtual void dispatch(int side) = 0;
};
struct DeviceIf : virtual sc_core::sc_interface {
  virtual std::string commit(Transaction& tx) = 0;
  virtual std::string axis_commit_imm_beat(Transaction& tx, int beat, double ns) = 0;
  virtual std::string axis_commit_pkt_effect(Transaction& tx, double ns) = 0;
};
struct DeviceResetIf : virtual sc_core::sc_interface {
  virtual void axis_dup_on_reset() = 0;
};

struct AouTargetIf : virtual sc_core::sc_interface {
  virtual ~AouTargetIf() = default;
  virtual std::string commit(std::uint32_t slot) = 0;
  virtual void respond(std::uint32_t slot) = 0;
};
struct AouActivationIf : virtual sc_core::sc_interface {
  virtual ~AouActivationIf() = default;
  virtual bool start() = 0;
};
struct AouTransportIf : virtual sc_core::sc_interface {
  virtual ~AouTransportIf() = default;
  virtual bool transport_active() const = 0;
  virtual bool next(int side, Flit& flit) = 0;
  virtual void receive(int side, const aou08::Wire& wire) = 0;
  virtual const sc_core::sc_event& changed_event() const = 0;
  virtual void record_tx_beat() {}
  virtual void record_rx_beat(bool /*cancel*/) {}
  virtual void record_frame() {}
  virtual void record_wire(double /*ns*/, int /*side*/, const Flit&) {}
};

struct AouTransportStats {
  std::uint64_t fdi_tx_beats = 0, fdi_rx_beats = 0, fdi_cancels = 0, frames_tx = 0;
  struct WireRecord {
    double time_ns;
    int side;
    Flit flit;
  };
  std::vector<WireRecord> wire_trace;
};

}  // namespace ucie
