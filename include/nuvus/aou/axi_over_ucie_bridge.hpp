// Copyright (c) 2026 nuvus GmbH. Noncommercial Use - No Redistribution License; see LICENSE.
#pragma once

// AxiOverUcieBridge: the NUVUS AXI-over-UCIe transaction-fate model as an
// externally instantiable SystemC/TLM-2.0 module.
//
//   initiator --TLM--> target_socket [ AXI adapter | AoU 0.8 endpoint A |
//                      UCIe adapter/link/retry | AoU endpoint B ]
//                      initiator_socket --TLM--> far-side target
//
// Transactions entering `target_socket` are mapped to AXI bursts, encoded by
// the AoU 0.8 Basic Profile, carried over the modeled UCIe link (CRC, replay,
// credits, retrain/LinkError recovery, fault injection) and decoded on the far
// side. At the model's architectural-commit point the decoded request is
// executed on `initiator_socket` (blocking transport). The response travels
// back over the link and completes the incoming transaction. Every transaction
// is classified by the model's fate classifier (observers A..D).
//
// Kernel ownership: the bridge never calls sc_start(), sc_stop(), sc_pause(),
// sc_set_time_resolution() or exit(), and defines no sc_main(). It creates
// processes only during elaboration. Instances share no mutable state.
//
// Requirements on the host: the SystemC time resolution should be 1 ps or
// finer (a coarser resolution is reported with SC_REPORT_WARNING because the
// model's cycle timing would be rounded). Both sockets must be bound.

#include "nuvus/aou/axi_extension.hpp"
#include "nuvus/aou/bridge_config.hpp"
#include "nuvus/aou/diagnostics.hpp"
#include "nuvus/aou/types.hpp"

#include <systemc>
#include <tlm>

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

// TLM socket bus width (bits). Must match the sockets the bridge binds to; set
// by the CMake option NUVUS_AOU_TLM_BUSWIDTH and exported with the target.
#ifndef NUVUS_AOU_TLM_BUSWIDTH
#define NUVUS_AOU_TLM_BUSWIDTH 32
#endif

namespace nuvus::aou {

inline constexpr const char* kVersion = "0.1.0";

class BridgeTestAccess;  // white-box access for the repository's own tests

class AxiOverUcieBridge : public sc_core::sc_module,
                          public tlm::tlm_fw_transport_if<>,
                          public tlm::tlm_bw_transport_if<> {
 public:
  static constexpr unsigned kBusWidth = NUVUS_AOU_TLM_BUSWIDTH;

  // Incoming AXI/TLM transactions (b_transport, nb_transport_fw, transport_dbg).
  tlm::tlm_target_socket<kBusWidth> target_socket;
  // Outgoing transactions to the far-side target (b_transport, transport_dbg).
  tlm::tlm_initiator_socket<kBusWidth> initiator_socket;

  // Throws std::invalid_argument if `config` is invalid.
  AxiOverUcieBridge(sc_core::sc_module_name name, const BridgeConfig& config = BridgeConfig{});
  ~AxiOverUcieBridge() override;

  AxiOverUcieBridge(const AxiOverUcieBridge&) = delete;
  AxiOverUcieBridge& operator=(const AxiOverUcieBridge&) = delete;

  const char* kind() const override { return "nuvus::aou::AxiOverUcieBridge"; }

  // ---- Configuration --------------------------------------------------------
  const BridgeConfig& config() const;
  // Notes produced while the configuration was applied (e.g. a YAML value
  // overridden by a structural requirement).
  const std::vector<std::string>& configuration_notes() const;

  // ---- Runtime controls (safe at any time) ----------------------------------
  void set_trace_level(TraceLevel level);
  void set_duplicate_commit_policy(DuplicateCommitPolicy policy);
  // Applies to watchdog checks from now on; requires timeout.enabled.
  void set_transaction_timeout(const sc_core::sc_time& timeout);

  // ---- Fault injection -------------------------------------------------------
  // Schedule a fault; callable during elaboration and simulation. Returns a
  // fault id (0, 1, ...). Throws std::invalid_argument for an unsupported
  // kind/trigger combination.
  std::uint64_t schedule_fault(const FaultRequest& request);
  // Load a fault scenario file (format: integrations/coside/configuration/README.md).
  // Returns the number of faults scheduled.
  std::size_t load_fault_scenario(const std::string& path);
  // Index the next admitted transaction will get.
  std::uint64_t next_transaction_index() const;

  // ---- Observation -----------------------------------------------------------
  // Callbacks run synchronously inside model processes. They must not call
  // wait() and must not issue transactions to this bridge. With
  // include_trace, every model trace event is delivered as EventKind::Trace.
  using EventCallback = std::function<void(const BridgeEvent&)>;
  using CompletionCallback = std::function<void(const TransactionRecord&)>;
  std::size_t on_event(EventCallback callback, bool include_trace = false);
  std::size_t on_transaction_complete(CompletionCallback callback);

  std::optional<TransactionRecord> transaction(std::uint64_t index) const;
  std::vector<TransactionRecord> transactions() const;
  BridgeStatistics statistics() const;
  LinkState link_state() const;
  // Notified whenever a transaction finishes towards the initiator.
  const sc_core::sc_event& transaction_complete_event() const;

  // Write the standalone simulator's report files (trace.csv, trace.txt,
  // occupancy.csv, link_state.csv, aou08_wire.csv, result.json) for the run so
  // far. In result.json "pass" means "no model internal error and no credit
  // conservation problem", not an experiment verdict.
  void write_report(const std::string& directory) const;

  // ---- TLM interfaces (bound to the sockets) ---------------------------------
  void b_transport(tlm::tlm_generic_payload& trans, sc_core::sc_time& delay) override;
  tlm::tlm_sync_enum nb_transport_fw(tlm::tlm_generic_payload& trans, tlm::tlm_phase& phase,
                                     sc_core::sc_time& delay) override;
  // DMI is never granted: a direct pointer would bypass the link model.
  bool get_direct_mem_ptr(tlm::tlm_generic_payload& trans, tlm::tlm_dmi& dmi) override;
  // Forwarded to the far side in zero time, without the link model or faults.
  unsigned int transport_dbg(tlm::tlm_generic_payload& trans) override;
  tlm::tlm_sync_enum nb_transport_bw(tlm::tlm_generic_payload& trans, tlm::tlm_phase& phase,
                                     sc_core::sc_time& delay) override;
  void invalidate_direct_mem_ptr(sc_dt::uint64 start, sc_dt::uint64 end) override;

  class Impl;

 protected:
  void end_of_elaboration() override;
  void end_of_simulation() override;

 private:
  friend class BridgeTestAccess;
  std::unique_ptr<Impl> impl_;
};

}  // namespace nuvus::aou
