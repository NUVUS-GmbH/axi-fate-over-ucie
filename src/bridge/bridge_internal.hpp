// Copyright (c) 2026 nuvus GmbH. Noncommercial Use - No Redistribution License; see LICENSE.
#pragma once

// Not installed. White-box access used by the repository's integration tests
// to compare the embedded model state with a standalone run.

#include "nuvus/aou/axi_over_ucie_bridge.hpp"
#include "sim/world.hpp"

namespace nuvus::aou {

class BridgeTestAccess {
 public:
  static ucie::World& world(AxiOverUcieBridge& bridge);
};

}  // namespace nuvus::aou
