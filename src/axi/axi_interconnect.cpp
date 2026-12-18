#include "sim/components.hpp"

namespace ucie {

AxiInterconnect::AxiInterconnect(sc_core::sc_module_name name, State state)
    : sc_module(name), arbiter_(state.arbitration), state_(std::move(state)) {
  // @need-ids: SYSTEMC_PRC_001
  SC_THREAD(run);
}

void AxiInterconnect::run() {
  while (true) {
    std::vector<int> ready;
    for (int guest = 0; guest < 3; ++guest) {
      if (guest_q[guest]->size() > 0) ready.push_back(guest);
    }
    if (ready.empty()) {
      sc_core::wait(guest_q[0]->data_event() | guest_q[1]->data_event() | guest_q[2]->data_event());
      continue;
    }
    // FIFO keeps the ready vector in guest-id order, which matches single-queue
    // arrival when the scheduler fills one guest at a time. Strict, round-robin,
    // and weighted policies use the local arbiter.
    int index = 0;
    if (state_.arbitration != ArbPolicy::Fifo) {
      index = arbiter_.select(ready, state_.guest_priority, state_.guest_weight);
    }
    if (index < 0) continue;
    const int guest = ready[index];
    std::uint32_t slot = 0;
    if (!guest_q[guest]->try_pop(slot)) continue;
    // [MODEL] Arbitration delay at the shared AXI port.
    const double arb_start = timing->now_ns();
    sc_core::wait(timing->cycles(state_.cfg.arbitration_cycles));
    if (slot < transactions->size()) {
      auto& tx = transactions->read(slot);
      if (tx.visible.classified) continue;
      if (state_.waits.watches(tx.guest_id)) {
        state_.waits.record(*transactions[0], WaitCause::Arbitration, arb_start, timing->now_ns());
      }
    }
    axi_q->push(slot);
  }
}

}  // namespace ucie
