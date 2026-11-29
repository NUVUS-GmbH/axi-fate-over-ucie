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

// The complete set of SystemC processes of one initiator chiplet, one link and
// one target chiplet, all operating on one World. A plain aggregate, not a
// module: its members become children of the module whose constructor builds
// it, so ChipletSystem keeps its historical hierarchy names
// (ucie.hypervisor, ucie.adapter_a, ...). Shared by the standalone
// ChipletSystem and the embeddable AxiOverUcieBridge.
struct ModelComponents {
  explicit ModelComponents(World& world);
  Hypervisor hypervisor;
  AxiInterconnect interconnect;
  AxiMaster axi;
  AouEndpoint aou;
  UcieAdapter adapter_a;
  UcieAdapter adapter_b;
  UcieLink link;
  AxiTarget target;
  LinkStateMachine lsm;
  Sideband sideband;
  SafetyManager safety;
  FaultInjector faults;
  TxnWatchdog txn_watchdog;
};

// Copy the observable outcome of a World into a RunResult. Pure read of the
// World; usable at any time (the standalone campaign calls it once at the end,
// an embedding may call it for snapshots).
void collect_run_result(const World& world, RunResult& result);

// Write trace.csv, trace.txt, occupancy.csv, link_state.csv, result.json (and
// aou08_wire.csv for the Basic Profile) into `dir`. No-op for an empty dir.
void write_run_outputs(const World& world, const RunResult& result, const Verdict& verdict,
                       const std::string& dir);

// Standalone experiment run: fixed workload from the RunSpec. It never stops the
// SystemC kernel itself. When the run is finished it notifies finished_event();
// the executable (src/main.cpp) owns the kernel and decides to call sc_stop().
class ChipletSystem : public sc_core::sc_module {
 public:
  ChipletSystem(sc_core::sc_module_name name, Config config, RunSpec run, std::string output);
  // Valid once finished() is true.
  const RunResult& result() const { return result_; }
  bool finished() const { return result_.finished; }
  // Notified (immediately) when result() becomes valid.
  const sc_core::sc_event& finished_event() const { return finished_ev_; }
  // Write result.json, traces and the console summary, with the experiment's verdict.
  void report(const RunResult& result, const Verdict& verdict) const;

 private:
  World world_;
  ModelComponents parts_;
  RunResult result_;
  std::string output_;
  sc_core::sc_event finished_ev_;
  void campaign();
  void watchdog();
};

}  // namespace ucie
