#pragma once

// The Format / optional-byte profiles the AXI bridge studies compare (see
// configs/profiles/axi_bridge/). The protocol code computes one geometry at a time;
// which geometries are worth comparing is the study's choice and lives here.

#include "axi_bridge/completion.hpp"
#include "axi_bridge/record_codec.hpp"

#include <vector>

namespace axi_bridge_study {

struct Profile {
  const char* name;
  int format;
  const char* policy;
};

inline const std::vector<Profile>& capacity_profiles() {
  static const std::vector<Profile> profiles = {
      {"v05_format6_zero_optional", 6, "zero"},
      {"study_format6_use_capacity", 6, "use"},
      {"study_format5_compare", 5, "use"},
  };
  return profiles;
}

inline std::vector<ucie::axi_bridge::CapacityRow> capacity_report() {
  std::vector<ucie::axi_bridge::CapacityRow> rows;
  for (const auto& p : capacity_profiles()) rows.push_back(ucie::axi_bridge::capacity_row(p.name, p.format, p.policy));
  return rows;
}

inline std::vector<ucie::axi_bridge::P4Capacity> p4_capacities() {
  std::vector<ucie::axi_bridge::P4Capacity> rows;
  for (const auto& p : capacity_profiles()) rows.push_back(ucie::axi_bridge::p4_capacity(p.name, p.format, p.policy));
  return rows;
}

}  // namespace axi_bridge_study
