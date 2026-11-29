#include "experiments/registry.hpp"

#include <stdexcept>

namespace ucie::experiments {

void Registry::add(std::string name, SetupFn setup, CheckFn check) {
  if (setup == nullptr || check == nullptr) throw std::logic_error("experiment " + name + " lacks setup or check");
  if (find(name) != nullptr) throw std::logic_error("experiment " + name + " registered twice");
  defs_.push_back(ExperimentDef{std::move(name), setup, check});
}

void Registry::alias(std::string alias, std::string target) {
  if (find(alias) != nullptr) throw std::logic_error("experiment alias " + alias + " is already a name");
  if (find(target) == nullptr) throw std::logic_error("experiment alias " + alias + " targets unknown " + target);
  aliases_.emplace_back(std::move(alias), std::move(target));
}

const ExperimentDef* Registry::find(std::string_view name) const {
  for (const auto& def : defs_) {
    if (def.name == name) return &def;
  }
  for (const auto& [alias, target] : aliases_) {
    if (alias == name) return find(target);
  }
  return nullptr;
}

const Registry& registry() {
  static const Registry r = [] {
    Registry built;
    register_aou08(built);
    register_fate_recovery(built);
    register_cross_guest(built);
    register_reference(built);
    register_fault_handling(built);
    register_axis(built);
    register_axi5_mm(built);
    register_format_study(built);
    register_axis5(built);
    register_axi_bridge(built);
    return built;
  }();
  return r;
}

}  // namespace ucie::experiments
