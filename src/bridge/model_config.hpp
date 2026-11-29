// Copyright (c) 2026 nuvus GmbH. Noncommercial Use - No Redistribution License; see LICENSE.
#pragma once

// Internal: BridgeConfig -> model Config / RunSpec, and public enum <-> model
// enum conversions.

#include "common/config.hpp"
#include "faults/fault.hpp"
#include "nuvus/aou/bridge_config.hpp"
#include "nuvus/aou/diagnostics.hpp"
#include "sim/run_spec.hpp"

#include <string>
#include <vector>

namespace nuvus::aou::detail {

// Throws std::invalid_argument when the configuration (including the YAML
// overlay and the structural requirements) is invalid. Appends notes for
// values the bridge had to override.
ucie::Config make_model_config(const BridgeConfig& config, std::vector<std::string>& notes);
ucie::RunSpec make_run_spec(const BridgeConfig& config, const ucie::Config& model, const std::string& name);

// Throws std::invalid_argument for an unsupported kind/trigger combination.
ucie::FaultSpec make_fault_spec(const FaultRequest& request);
std::vector<FaultRequest> parse_fault_scenario(const std::string& path);

ucie::TraceLevel to_model(TraceLevel level);
AxiResp from_model(ucie::AxiResp resp);
ResponseSource from_model(ucie::RespSource source);
Fate from_model(ucie::Fate fate);
TransactionPhase from_model(ucie::Phase phase);
LinkState from_model(ucie::LinkState state);

}  // namespace nuvus::aou::detail
