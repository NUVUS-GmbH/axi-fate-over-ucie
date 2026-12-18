// Copyright (c) 2026 nuvus GmbH. Noncommercial Use - No Redistribution License; see LICENSE.
#pragma once

#include "nuvus/aou/axi_over_ucie_bridge.hpp"

namespace nuvus::aou {

// Symbol-facing SystemC module. The host binds only these two sockets and
// owns the kernel. The child remains accessible for monitoring and control.
class CosideAdapter : public sc_core::sc_module {
 public:
  tlm::tlm_target_socket<NUVUS_AOU_TLM_BUSWIDTH> target_socket;
  tlm::tlm_initiator_socket<NUVUS_AOU_TLM_BUSWIDTH> initiator_socket;
  AxiOverUcieBridge bridge;

  // timeout_ns == 0 disables the watchdog. Trace levels 0..4 select
  // None, Errors, Summary, Transactions and Full. Paths are optional.
  CosideAdapter(sc_core::sc_module_name name, unsigned data_bytes = 32, bool local_slverr = true,
                double timeout_ns = 0.0, unsigned long long seed = 1, std::string model_yaml = "",
                std::string fault_scenario = "", unsigned trace_level = 2, double clock_period_ns = 1.0,
                unsigned max_outstanding = 8, bool serialized = false);

  const char* kind() const override { return "nuvus::aou::CosideAdapter"; }
};

}  // namespace nuvus::aou
