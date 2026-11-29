#include "common/config.hpp"
#include "experiments/registry.hpp"
#include "experiments/scenario.hpp"
#include "sim/modules.hpp"

#include <systemc>

#include <cstdlib>
#include <iostream>
#include <string>

namespace {

// Ends the standalone run when the experiment is finished. The simulation
// library never stops the kernel; the executable that owns sc_main does.
class StopWhenFinished : public sc_core::sc_module {
 public:
  StopWhenFinished(sc_core::sc_module_name name, const ucie::ChipletSystem& system)
      : sc_module(name), system_(system) {
    SC_THREAD(run);
  }

 private:
  void run() {
    if (!system_.finished()) sc_core::wait(system_.finished_event());
    // @need-ids: SYSTEMC_SIM_002
    sc_core::sc_stop();
  }
  const ucie::ChipletSystem& system_;
};

void usage() {
  std::cerr << "usage: ucie_sim --experiment <name> [--config file] [--seed N] [--output dir]\n"
            << "experiments:\n";
  for (const auto& def : ucie::experiments::registry().all()) std::cerr << "  " << def.name << "\n";
}

}  // namespace

int sc_main(int argc, char* argv[]) {
  std::string experiment_name = "baseline_unknown";
  std::string config_path;
  std::string output;
  std::uint64_t seed = 1;
  bool seed_set = false;
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    auto need = [&](const char* flag) {
      if (i + 1 >= argc) {
        std::cerr << "missing value for " << flag << "\n";
        std::exit(2);
      }
      return std::string(argv[++i]);
    };
    if (arg == "--help" || arg == "-h") {
      usage();
      return 0;
    } else if (arg == "--experiment") {
      experiment_name = need("--experiment");
    } else if (arg == "--config") {
      config_path = need("--config");
    } else if (arg == "--output") {
      output = need("--output");
    } else if (arg == "--seed") {
      seed = static_cast<std::uint64_t>(std::stoull(need("--seed")));
      seed_set = true;
    } else {
      std::cerr << "unknown argument " << arg << "\n";
      usage();
      return 2;
    }
  }

  const ucie::experiments::ExperimentDef* experiment = ucie::experiments::registry().find(experiment_name);
  if (experiment == nullptr) {
    std::cerr << "unknown experiment " << experiment_name << "\n";
    usage();
    return 2;
  }

  // Before any sc_time object. Handshake and buffer waits are multiples of
  // this resolution. Recovery timers are sc_time values, not PHY cycles.
  // @need-ids: SYSTEMC_TIM_001
  sc_core::sc_set_time_resolution(1, sc_core::SC_PS);

  ucie::Config config = ucie::Config::defaults();
  if (!config_path.empty()) config.overlay_yaml(config_path);
  if (seed_set) config.seed = seed;
  if (output.empty()) output = std::string("timed_results/") + experiment_name;

  // The experiment layer sets up the run and judges it. The simulator only
  // receives the RunSpec part of the scenario.
  const ucie::Scenario scenario = ucie::make_scenario(*experiment, config);
  ucie::ChipletSystem system("ucie", config, static_cast<const ucie::RunSpec&>(scenario), output);
  StopWhenFinished stopper("stop_when_finished", system);
  // @need-ids: SYSTEMC_SIM_001
  sc_core::sc_start();
  const ucie::Verdict verdict = ucie::evaluate(scenario, system.result());
  system.report(system.result(), verdict);
  return verdict.pass ? 0 : 1;
}
