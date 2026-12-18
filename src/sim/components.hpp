#pragma once

// SystemC modules for one initiator chiplet, one link, and one target chiplet.
//
// Cycle-quantized [MODEL] waits, aligned to clock_period_ns:
//   AXI handshake, AoU pack, arbitration, buffer, serialization, propagation,
//   target accept / commit / response, completion handshake.
// Timed abstractions, not claimed to be cycle-accurate:
//   replay timeout (spec flit count times the modeled flit time),
//   Retrain dwell, LinkReset dwell, LinkError residency, sideband latency,
//   reactivation. LinkError residency and the sideband timeout default to the
//   UCIe durations cited in config.hpp. Retrain and reactivation lengths are
//   configuration, not a universal specification number.

#include "sim/interfaces.hpp"
#include "common/queue.hpp"
#include "common/config.hpp"
#include "common/arbitration.hpp"
#include "ucie/credit_manager.hpp"
#include "ucie/retry_buffer.hpp"
#include "ucie/flit_format.hpp"
#include "aou08/fdi.hpp"

#include <systemc>

#include <deque>
#include <functional>
#include <utility>
#include <optional>
#include <string>

namespace ucie {

// State aggregates borrow the named configuration and protocol storage.
// The host owns that storage and all channels for the simulation lifetime.
// Profile ports are mandatory only when the corresponding Config option is enabled.
template <class IF>
using ProfilePort = sc_core::sc_port<IF, 1, sc_core::SC_ZERO_OR_MORE_BOUND>;

class Hypervisor : public sc_core::sc_module {
 public:
  struct State {
    const std::vector<int>& guest_outstanding;
    const std::vector<Issue>& issues;
    bool open_workload;
    bool& all_issued;
    const Config& cfg;
    double& origin_ns;
    sc_core::sc_event& progress;
    sc_core::sc_event& quiescent;
    sc_core::sc_event& up_ev;
  };
  sc_core::sc_port<LinkStatusIf> link_control{"link_control"};
  sc_core::sc_port<TransactionReadIf> transactions{"transactions"};
  sc_core::sc_port<QueueRead<std::uint32_t>> reissue{"reissue"};
  sc_core::sc_vector<sc_core::sc_port<QueueWrite<std::uint32_t>>> guest_q{"guest_q", 3};
  sc_core::sc_port<TimingIf> timing{"timing"};
  sc_core::sc_port<DiagnosticsIf> diagnostics{"diagnostics"};
  sc_core::sc_port<AdmissionIf> admission{"admission"};
  sc_core::sc_port<RemoteAccessIf> remote_access{"remote_access"};
  Hypervisor(sc_core::sc_module_name name, State state);

 private:
  void run();
  State state_;
};

class AxiInterconnect : public sc_core::sc_module {
 public:
  struct State {
    ArbPolicy arbitration;
    const std::vector<int>& guest_priority;
    const std::vector<int>& guest_weight;
    const Config& cfg;
    WaitProbe& waits;
  };
  sc_core::sc_port<TransactionReadIf> transactions{"transactions"};
  sc_core::sc_vector<sc_core::sc_port<QueueRead<std::uint32_t>>> guest_q{"guest_q", 3};
  sc_core::sc_port<QueueWrite<std::uint32_t>> axi_q{"axi_q"};
  sc_core::sc_port<TimingIf> timing{"timing"};
  AxiInterconnect(sc_core::sc_module_name name, State state);

 private:
  void run();
  Arbiter arbiter_;
  State state_;
};

class AxiMaster : public sc_core::sc_module {
 public:
  struct State {
    RecoveryPolicy policy;
    const Config& cfg;
    int& late_responses_discarded;
    sc_core::sc_event& progress;
  };
  sc_core::sc_port<LinkStatusIf> link_control{"link_control"};
  sc_core::sc_port<TransactionIf> transactions{"transactions"};
  sc_core::sc_port<QueueRead<std::uint32_t>> axi_q{"axi_q"};
  sc_core::sc_port<QueueWrite<std::uint32_t>> aou_q{"aou_q"};
  sc_core::sc_port<QueueRead<std::uint32_t>> completion_q{"completion_q"};
  sc_core::sc_port<TimingIf> timing{"timing"};
  sc_core::sc_port<DiagnosticsIf> diagnostics{"diagnostics"};
  sc_core::sc_port<ObservationIf> observation{"observation"};
  sc_core::sc_port<CompletionIf> completion{"completion"};
  sc_core::sc_port<RemoteAccessIf> remote_access{"remote_access"};
  ProfilePort<MasterBridgeIf> bridge{"bridge"};
  AxiMaster(sc_core::sc_module_name name, State state);

 private:
  void end_of_elaboration() override {
    if (state_.cfg.axi_bridge.enabled && !bridge.size()) SC_REPORT_FATAL(name(), "unbound bridge port");
  }
  void arm_err07_after_local(Transaction& tx);
  bool axis_accept_packet(Transaction& tx, std::uint32_t slot, std::uint64_t epoch);
  void axis_wait_settle(Transaction& tx, std::uint64_t epoch);
  void accept();
  void complete();
  void policy();
  State state_;
};

class AouEndpoint : public sc_core::sc_module {
 public:
  struct State {
    const Config& cfg;
  };
  sc_core::sc_port<LinkStatusIf> link_control{"link_control"};
  sc_core::sc_port<TransactionIf> transactions{"transactions"};
  sc_core::sc_port<QueueRead<std::uint32_t>> aou_q{"aou_q"};
  sc_core::sc_port<QueueWrite<Flit>> send_q{"send_q"};
  sc_core::sc_port<TimingIf> timing{"timing"};
  sc_core::sc_port<DiagnosticsIf> diagnostics{"diagnostics"};
  sc_core::sc_port<ObservationIf> observation{"observation"};
  ProfilePort<AouRequestIf> aou08{"aou08"};
  AouEndpoint(sc_core::sc_module_name name, State state);

 private:
  void end_of_elaboration() override {
    if (state_.cfg.aou08_basic && !aou08.size()) SC_REPORT_FATAL(name(), "unbound aou08 port");
  }

  void run();
  void receive_a();
  void receive_b();
  State state_;
};

class UcieAdapter : public sc_core::sc_module {
 public:
  struct State {
    const TxQos& tx_qos;
    const Config& cfg;
    CreditManager& credit;
    int& credits_consumed;
    FormatStats& format_stats;
    int& reserved_countdown;
    ResourceStats& resources;
    RetryBuffer& retry;
    std::size_t& rx_peak;
    sc_core::sc_event& timer_ev;
    std::size_t& tx_peak;
    WaitProbe& waits;
  };
  sc_core::sc_port<AdapterLinkIf> link_control{"link_control"};
  sc_core::sc_port<TransactionIf> transactions{"transactions"};
  sc_core::sc_port<ReassemblyIf> reassembly{"reassembly"};
  sc_core::sc_port<QueueDuplex<Flit>> send_q{"send_q"};
  sc_core::sc_port<QueueDuplex<Flit>> replay_q{"replay_q"};
  sc_core::sc_port<QueueDuplex<Flit>> ctrl_q{"ctrl_q"};
  sc_core::sc_port<QueueWrite<Flit>> wire{"wire"};
  sc_core::sc_port<QueueRead<Flit>> arrive{"arrive"};
  sc_core::sc_port<QueueWrite<std::uint32_t>> completion_q{"completion_q"};
  sc_core::sc_port<QueueWrite<std::uint32_t>> target_q{"target_q"};
  sc_core::sc_vector<sc_core::sc_port<QueueStatus>> guest_q{"guest_q", 3};
  sc_core::sc_port<TimingIf> timing{"timing"};
  sc_core::sc_port<DiagnosticsIf> diagnostics{"diagnostics"};
  sc_core::sc_port<ObservationIf> observation{"observation"};
  sc_core::sc_port<RemoteAccessIf> remote_access{"remote_access"};
  sc_core::sc_port<RecoveryRequestIf> requests{"requests"};
  sc_core::sc_port<LinkFaultIf> faults{"faults"};
  sc_core::sc_port<LookupIf> lookup{"lookup"};
  sc_core::sc_port<TransportIf> transport{"transport"};
  sc_core::sc_port<SchedulingIf> scheduling{"scheduling"};
  sc_core::sc_port<DeliveryIf> delivery{"delivery"};
  ProfilePort<AouTransportIf> aou08{"aou08"};
  UcieAdapter(sc_core::sc_module_name name, State state, int side);

 private:
  void end_of_elaboration() override {
    if (state_.cfg.aou08_basic && !aou08.size()) SC_REPORT_FATAL(name(), "unbound aou08 port");
  }

  void tx();
  void tx_format();
  void tx_aou08();
  void transmit_transport(Flit flit, bool replay, std::uint64_t epoch);
  bool take_transport(Flit& out, std::uint64_t epoch);
  void deliver_slice(const ProtoSlice& slice);
  void rx();
  void monitor();
  State state_;
  int side_;
  sc_core::sc_event ack_ev_, nak_ev_, credit_ev_;
  DensePacker packer_{[] {
    FormatLayout layout;
    streaming_layout(6, layout);
    return layout;
  }()};
  bool packer_ready_ = false;
  std::deque<Flit> ready_;
  double packer_hold_since_ns_ = -1;
};

class UcieLink : public sc_core::sc_module {
 public:
  struct State {
    std::function<sc_core::sc_time()> propagation;
    std::function<void(std::uint64_t)> on_drop{};
  };
  sc_core::sc_port<LinkStatusIf> link_control{"link_control"};
  sc_core::sc_vector<sc_core::sc_port<QueueRead<Flit>>> wire{"wire", 2};
  sc_core::sc_vector<sc_core::sc_port<QueueWrite<Flit>>> arrive{"arrive", 2};
  UcieLink(sc_core::sc_module_name name, State state);

 private:
  void forward_ab();
  void forward_ba();
  void forward(int from);
  State state_;
};

class AxiTarget : public sc_core::sc_module {
 public:
  struct State {
    const Config& cfg;
    bool sync_abort_at_commit = false;
  };
  sc_core::sc_port<LinkStatusIf> link_control{"link_control"};
  sc_core::sc_port<DeviceIf> device{"device"};
  sc_core::sc_port<TransactionIf> transactions{"transactions"};
  sc_core::sc_port<QueueRead<std::uint32_t>> target_q{"target_q"};
  sc_core::sc_port<QueueWrite<Flit>> send_q{"send_q"};
  sc_core::sc_port<TimingIf> timing{"timing"};
  sc_core::sc_port<DiagnosticsIf> diagnostics{"diagnostics"};
  sc_core::sc_port<ObservationIf> observation{"observation"};
  sc_core::sc_port<RemoteAccessIf> remote_access{"remote_access"};
  ProfilePort<AouTargetIf> aou08{"aou08"};
  ProfilePort<TargetBridgeIf> bridge{"bridge"};
  AxiTarget(sc_core::sc_module_name name, State state);

 private:
  void end_of_elaboration() override {
    if (state_.cfg.axi_bridge.enabled && !bridge.size()) SC_REPORT_FATAL(name(), "unbound bridge port");
    if (state_.cfg.aou08_basic && !aou08.size()) SC_REPORT_FATAL(name(), "unbound aou08 port");
  }
  void handle_axis_sink(Transaction& tx, std::uint64_t epoch);
  void run();
  State state_;
};

class LinkStateMachine : public sc_core::sc_module {
 public:
  struct State {
    const Config& cfg;
    bool& deadlock;
    bool& in_l1;
    int& l1_events;
    LinkCtrl& link;
    sc_core::sc_event& progress;
    RetryBuffer (&retry)[2];
    SidebandStats& sideband_stats;
    sc_core::sc_event& up_ev;
    sc_core::sc_event& watchdog_ev;
  };
  sc_core::sc_port<DeviceResetIf> device{"device"};
  sc_core::sc_port<TransactionIf> transactions{"transactions"};
  sc_core::sc_port<QueueWrite<std::uint32_t>> reissue{"reissue"};
  sc_core::sc_port<ReassemblyIf> reassembly{"reassembly"};
  sc_core::sc_vector<sc_core::sc_port<QueueReset>> wire{"wire", 2};
  sc_core::sc_vector<sc_core::sc_port<QueueReset>> arrive{"arrive", 2};
  sc_core::sc_vector<sc_core::sc_port<QueueReset>> replay_q{"replay_q", 2};
  sc_core::sc_port<QueueWrite<SidebandRecord>> sb_out{"sb_out"};
  sc_core::sc_port<TimingIf> timing{"timing"};
  sc_core::sc_port<DiagnosticsIf> diagnostics{"diagnostics"};
  sc_core::sc_port<RecoveryIf> recovery{"recovery"};
  sc_core::sc_port<LinkFaultIf> faults{"faults"};
  sc_core::sc_port<LookupIf> lookup{"lookup"};
  ProfilePort<AouActivationIf> aou08{"aou08"};
  LinkStateMachine(sc_core::sc_module_name name, State state);

 private:
  void end_of_elaboration() override {
    if (state_.cfg.aou08_basic && !aou08.size()) SC_REPORT_FATAL(name(), "unbound aou08 port");
  }

  void run();
  void enter_link_error(const std::string& reason);
  void enter_link_reset();
  void do_retrain();
  void emergency();
  void reactivate();
  State state_;
};

class Sideband : public sc_core::sc_module {
 public:
  struct State {
    bool sideband_saturation;
    const Config& cfg;
    SidebandStats& sideband_stats;
    sc_core::sc_event& progress;
  };
  sc_core::sc_port<LinkStatusIf> link_control{"link_control"};
  sc_core::sc_port<TransactionIf> transactions{"transactions"};
  sc_core::sc_port<QueueRead<SidebandRecord>> sb_out{"sb_out"};
  sc_core::sc_port<QueueWrite<SidebandRecord>> sb_in{"sb_in"};
  sc_core::sc_port<QueueStatus> send_q{"send_q"};
  sc_core::sc_port<QueueStatus> replay_q{"replay_q"};
  sc_core::sc_port<TimingIf> timing{"timing"};
  sc_core::sc_port<DiagnosticsIf> diagnostics{"diagnostics"};
  Sideband(sc_core::sc_module_name name, State state);

 private:
  void run();
  void deliver(SidebandRecord msg, int mainband_ahead);
  State state_;
};

class SafetyManager : public sc_core::sc_module {
 public:
  struct State {
    SafetyAction on_deadline;
    SafetyAction on_link_error;
    SafetyAction on_shutdown;
    SafetyAction on_thermal;
    SafetyStats& safety_stats;
  };
  sc_core::sc_port<ThrottleIf> link_control{"link_control"};
  sc_core::sc_port<QueueRead<SidebandRecord>> sb_in{"sb_in"};
  sc_core::sc_port<TimingIf> timing{"timing"};
  sc_core::sc_port<DiagnosticsIf> diagnostics{"diagnostics"};
  SafetyManager(sc_core::sc_module_name name, State state);

 private:
  void run();
  State state_;
};

class FaultInjector : public sc_core::sc_module {
 public:
  struct State {
    std::vector<FaultSpec>& faults;
    const double& origin_ns;
    sc_core::sc_event& up_ev;
  };
  sc_core::sc_port<TimingIf> timing{"timing"};
  sc_core::sc_port<FaultScheduleIf> fault_schedule{"fault_schedule"};
  FaultInjector(sc_core::sc_module_name name, State state);

 private:
  void run();
  State state_;
};

// Per-transaction AXI watchdog (WDT-03). Distinct from ChipletSystem::watchdog
// (global simulation timeout).
class TxnWatchdog : public sc_core::sc_module {
 public:
  struct State {
    const Config& cfg;
    sc_core::sc_event& progress;
    WatchdogStats& watchdog_stats;
  };
  sc_core::sc_port<LinkStatusIf> link_control{"link_control"};
  sc_core::sc_port<TransactionIf> transactions{"transactions"};
  sc_core::sc_port<TimingIf> timing{"timing"};
  sc_core::sc_port<DiagnosticsIf> diagnostics{"diagnostics"};
  sc_core::sc_port<RecoveryRequestIf> requests{"requests"};
  sc_core::sc_port<TimeoutIf> timeout{"timeout"};
  TxnWatchdog(sc_core::sc_module_name name, State state);

 private:
  void run();
  State state_;
};

}  // namespace ucie
