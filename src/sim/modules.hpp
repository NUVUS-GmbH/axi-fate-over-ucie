#pragma once

#include "sim/components.hpp"
#include "sim/world.hpp"

namespace ucie {

// Keep the built-in device model usable in plain C++ as well as SystemC.
class DeviceChannel : public DeviceIf, public DeviceResetIf {
 public:
  explicit DeviceChannel(TargetModel& model) : model_(model) {}
  std::string commit(Transaction& tx) override { return model_.commit(tx); }
  std::string axis_commit_imm_beat(Transaction& tx, int beat, double ns) override {
    return model_.axis_commit_imm_beat(tx, beat, ns);
  }
  std::string axis_commit_pkt_effect(Transaction& tx, double ns) override {
    return model_.axis_commit_pkt_effect(tx, ns);
  }
  void axis_dup_on_reset() override { model_.axis_dup_on_reset(); }

 private:
  TargetModel& model_;
};

// Default implementation of the optional AXI bridge policy.
class BridgePolicy : public MasterBridgeIf, public TargetBridgeIf {
 public:
  explicit BridgePolicy(World& world) : world_(world) {}
  void accept(Transaction&, std::uint32_t slot, std::uint64_t epoch) override;
  void complete(Transaction&) override;
  void policy_tick() override;
  void service_abort(Transaction&, bool timed) override;
  void arm_target_response(Transaction&, Flit&) override;

 private:
  World& world_;
};

// The complete set of SystemC processes of one initiator chiplet, one link and
// one target chiplet, bound to the default host. A plain aggregate, not a
// module: its members become children of the module whose constructor builds
// it, so ChipletSystem keeps its historical hierarchy names
// (ucie.hypervisor, ucie.adapter_a, ...). Shared by the standalone
// ChipletSystem and the embeddable AxiOverUcieBridge.
struct ModelComponents {
  explicit ModelComponents(World& world);
  TransactionTable transactions;
  DeviceChannel device;
  BridgePolicy policy;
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
