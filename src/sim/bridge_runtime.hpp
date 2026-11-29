#pragma once

// Timed side of profile v05_systemc_integrated.
// Owns no second retry policy. Calls ucie::axi_bridge::Port, which calls Master.

#include "sim/world.hpp"

namespace ucie {

void axi_bridge_configure(World& w);
void axi_bridge_sync_link(World& w);
void axi_bridge_accept(World& w, Transaction& tx, std::uint32_t slot, std::uint64_t epoch);
void axi_bridge_complete(World& w, Transaction& tx);
void axi_bridge_policy_tick(World& w);
void axi_bridge_service_abort(World& w, Transaction& tx, bool timed);
void axi_bridge_note_flush(World& w, const char* when);
void axi_bridge_arm_target_response(World& w, Transaction& tx, Flit& response);
void axi_bridge_fill_result(const World& w, RunResult& result);

}  // namespace ucie
