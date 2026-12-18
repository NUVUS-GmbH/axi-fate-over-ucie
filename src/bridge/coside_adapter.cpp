// Copyright (c) 2026 nuvus GmbH. Noncommercial Use - No Redistribution License; see LICENSE.
#include "nuvus/aou/coside_adapter.hpp"

#include <cmath>
#include <stdexcept>
#include <utility>

namespace nuvus::aou {
namespace {

BridgeConfig make_config(unsigned data_bytes, bool local_slverr, double timeout_ns, unsigned long long seed,
                         std::string model_yaml, std::string fault_scenario, unsigned trace_level,
                         double clock_period_ns, unsigned max_outstanding, bool serialized) {
  if (!std::isfinite(timeout_ns) || timeout_ns < 0)
    throw std::invalid_argument("CosideAdapter: timeout_ns must be finite and >= 0");
  if (!std::isfinite(clock_period_ns) || clock_period_ns <= 0)
    throw std::invalid_argument("CosideAdapter: clock_period_ns must be finite and > 0");
  if (trace_level > static_cast<unsigned>(TraceLevel::Full))
    throw std::invalid_argument("CosideAdapter: trace_level must be in 0..4");

  BridgeConfig config;
  config.axi.data_bytes = data_bytes;
  config.axi.max_outstanding = max_outstanding;
  config.axi.issue_mode = serialized ? IssueMode::Serialized : IssueMode::Pipelined;
  config.recovery.policy = local_slverr ? RecoveryPolicy::LocalSlverr : RecoveryPolicy::Discard;
  config.timeout.enabled = timeout_ns > 0;
  if (config.timeout.enabled) config.timeout.timeout_ns = timeout_ns;
  config.link.clock_period_ns = clock_period_ns;
  config.faults.seed = seed;
  config.faults.scenario_file = std::move(fault_scenario);
  config.model_yaml = std::move(model_yaml);
  config.diagnostics.trace = static_cast<TraceLevel>(trace_level);
  return config;  // The bridge validates the remaining fields before starting its processes.
}

}  // namespace

CosideAdapter::CosideAdapter(sc_core::sc_module_name name, unsigned data_bytes, bool local_slverr,
                             double timeout_ns, unsigned long long seed, std::string model_yaml,
                             std::string fault_scenario, unsigned trace_level, double clock_period_ns,
                             unsigned max_outstanding, bool serialized)
    : sc_module(name),
      target_socket("target_socket"),
      initiator_socket("initiator_socket"),
      bridge("bridge", make_config(data_bytes, local_slverr, timeout_ns, seed, std::move(model_yaml),
                                   std::move(fault_scenario), trace_level, clock_period_ns, max_outstanding,
                                   serialized)) {
  // Hierarchical binding also connects the TLM backward path. No forwarding
  // callbacks, payload copies or extra simulation delays are needed.
  target_socket.bind(bridge.target_socket);
  bridge.initiator_socket.bind(initiator_socket);
}

}  // namespace nuvus::aou
