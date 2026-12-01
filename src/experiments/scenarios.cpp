#include "experiments/scenario.hpp"

#include "common/config.hpp"
#include "experiments/registry.hpp"
#include "experiments/support.hpp"

namespace ucie {

using experiments::add_violation_strings;
using experiments::require;

Scenario make_scenario(const experiments::ExperimentDef& def, Config& config) {
  Scenario scenario;
  scenario.experiment = def.name;
  scenario.name = def.name;
  scenario.policy = config.recovery;
  scenario.retrain_preserves_retry = config.retrain_preserves_retry;
  scenario.counter_start = config.counter_start;
  def.setup(config, scenario);
  return scenario;
}

// @need-ids: NUVUS_MODEL_RUN_002
Verdict evaluate(const Scenario& scenario, const RunResult& run) {
  Verdict verdict;
  add_violation_strings(run, verdict);

  require(verdict, run.finished, "simulation did not finish");
  require(verdict, run.internal_errors.empty(), "internal error");
  if (!run.credit_problems.empty() && !scenario.random_faults) {
    require(verdict, false, "credit conservation: " + run.credit_problems.front());
  }
  if (const auto* def = experiments::registry().find(scenario.experiment)) {
    def->check(scenario, run, verdict);
  } else {
    require(verdict, false, "unknown experiment " + scenario.experiment);
  }

  verdict.pass = verdict.failures.empty();
  return verdict;
}

}  // namespace ucie
