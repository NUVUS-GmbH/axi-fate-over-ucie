#pragma once

// Every experiment ucie_sim can run, by name. Each family file registers its
// own experiments in register_<family>(); registry.cpp lists the families.
// Adding an experiment to a family touches only that family's file.

#include "experiments/scenario.hpp"

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ucie {
struct Config;
}

namespace ucie::experiments {

// Fills the scenario (and may adjust the config) for one experiment.
using SetupFn = void (*)(Config& config, Scenario& scenario);
// Judges the run: adds the experiment's own failures to the verdict.
using CheckFn = void (*)(const Scenario& scenario, const RunResult& run, Verdict& verdict);

struct ExperimentDef {
  std::string name;
  SetupFn setup = nullptr;
  CheckFn check = nullptr;
};

class Registry {
 public:
  void add(std::string name, SetupFn setup, CheckFn check);
  // An older name that still selects `target`.
  void alias(std::string alias, std::string target);
  // By name or alias; nullptr if unknown.
  const ExperimentDef* find(std::string_view name) const;
  // In registration order.
  const std::vector<ExperimentDef>& all() const { return defs_; }

 private:
  std::vector<ExperimentDef> defs_;
  std::vector<std::pair<std::string, std::string>> aliases_;
};

const Registry& registry();

void register_aou08(Registry& r);
void register_fate_recovery(Registry& r);
void register_cross_guest(Registry& r);
void register_reference(Registry& r);
void register_fault_handling(Registry& r);
void register_axis(Registry& r);
void register_axi5_mm(Registry& r);
void register_format_study(Registry& r);
void register_axis5(Registry& r);
void register_axi_bridge(Registry& r);

}  // namespace ucie::experiments
