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

#include "sim/world.hpp"
#include "ucie/flit_format.hpp"
#include "aou08/fdi.hpp"

#include <systemc>

#include <deque>
#include <optional>
#include <string>

namespace ucie {

class Hypervisor : public sc_core::sc_module {
 public:
  Hypervisor(sc_core::sc_module_name name, World& world);
 private:
  void run();
  World& w_;
};

class AxiInterconnect : public sc_core::sc_module {
 public:
  AxiInterconnect(sc_core::sc_module_name name, World& world);
 private:
  void run();
  World& w_;
};

class AxiMaster : public sc_core::sc_module {
 public:
  AxiMaster(sc_core::sc_module_name name, World& world);
 private:
  void accept();
  void complete();
  void policy();
  World& w_;
};

class AouEndpoint : public sc_core::sc_module {
 public:
  AouEndpoint(sc_core::sc_module_name name, World& world);
 private:
  void run();
  void receive_a();
  void receive_b();
  World& w_;
};

class UcieAdapter : public sc_core::sc_module {
 public:
  UcieAdapter(sc_core::sc_module_name name, World& world, int side);
 private:
  void tx();
  void tx_format();
  void tx_aou08();
  void transmit_transport(Flit flit, bool replay, std::uint64_t epoch);
  bool take_transport(Flit& out, std::uint64_t epoch);
  void deliver_slice(const ProtoSlice& slice);
  void rx();
  void monitor();
  World& w_;
  int side_;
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
  UcieLink(sc_core::sc_module_name name, World& world);
 private:
  void forward_ab();
  void forward_ba();
  void forward(int from);
  World& w_;
};

class AxiTarget : public sc_core::sc_module {
 public:
  AxiTarget(sc_core::sc_module_name name, World& world);
 private:
  void run();
  World& w_;
};

class LinkStateMachine : public sc_core::sc_module {
 public:
  LinkStateMachine(sc_core::sc_module_name name, World& world);
 private:
  void run();
  void enter_link_error(const std::string& reason);
  void enter_link_reset();
  void do_retrain();
  void emergency();
  void reactivate();
  World& w_;
};

class Sideband : public sc_core::sc_module {
 public:
  Sideband(sc_core::sc_module_name name, World& world);
 private:
  void run();
  void deliver(SidebandRecord msg, int mainband_ahead);
  World& w_;
};

class SafetyManager : public sc_core::sc_module {
 public:
  SafetyManager(sc_core::sc_module_name name, World& world);
 private:
  void run();
  World& w_;
};

class FaultInjector : public sc_core::sc_module {
 public:
  FaultInjector(sc_core::sc_module_name name, World& world);
 private:
  void run();
  World& w_;
};

// Per-transaction AXI watchdog (WDT-03). Distinct from ChipletSystem::watchdog
// (global simulation timeout).
class TxnWatchdog : public sc_core::sc_module {
 public:
  TxnWatchdog(sc_core::sc_module_name name, World& world);
 private:
  void run();
  World& w_;
};

class ChipletSystem : public sc_core::sc_module {
 public:
  ChipletSystem(sc_core::sc_module_name name, Config config, RunSpec run, std::string output);
  // Valid once sc_start() returns.
  const RunResult& result() const { return result_; }
  // Write result.json, traces and the console summary, with the experiment's verdict.
  void report(const RunResult& result, const Verdict& verdict) const;

 private:
  World world_;
  Hypervisor hypervisor_;
  AxiInterconnect interconnect_;
  AxiMaster axi_;
  AouEndpoint aou_;
  UcieAdapter adapter_a_;
  UcieAdapter adapter_b_;
  UcieLink link_;
  AxiTarget target_;
  LinkStateMachine lsm_;
  Sideband sideband_;
  SafetyManager safety_;
  FaultInjector faults_;
  TxnWatchdog txn_watchdog_;
  RunResult result_;
  std::string output_;
  void campaign();
  void watchdog();
};

}  // namespace ucie
