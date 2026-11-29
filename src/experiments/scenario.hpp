#pragma once

// Experiment layer: turns an experiment name into a run setup and judges the
// simulator's result against what that experiment expects. The simulator
// itself only sees the RunSpec base and returns a RunResult.

#include "sim/run_spec.hpp"

#include <string>
#include <vector>

namespace ucie {

struct Config;
namespace experiments {
struct ExperimentDef;
}

// An experiment's run setup plus what the evaluator needs to judge it.
struct Scenario : RunSpec {
  std::string experiment;  // registered name (experiments/registry.hpp)
  std::string format_fault;
  std::string axi_bridge_cell;
  bool format_budget_ok = true;
  bool format_expect_pressure = false;
  int format_outstanding = 1;
  int format_effective_slots = 0;
};

Scenario make_scenario(const experiments::ExperimentDef& def, Config& config);
Verdict evaluate(const Scenario& scenario, const RunResult& run);
void prepare_axi_bridge(Config& config, Scenario& scenario);
void check_axi_bridge(const Scenario& scenario, const RunResult& run, Verdict& verdict);
// Cells the integrated campaign runs. Historical profiles are not in this list.
const std::vector<std::string>& axi_bridge_cells();

}  // namespace ucie
