#include "sim/components.hpp"

#include <algorithm>

namespace ucie {

Sideband::Sideband(sc_core::sc_module_name name, State state) : sc_module(name), state_(std::move(state)) {
  // @need-ids: SYSTEMC_PRC_001
  SC_THREAD(run);
}

void Sideband::deliver(SidebandRecord msg, int mainband_ahead) {
  // [MODEL] A priority sideband message does not wait behind mainband flits.
  // A non-priority message waits one modeled flit time per queued mainband
  // @need-ids: UCIE30_PSP_001, UCIE30_PSP_002
  // flit. UCIe 3.0's priority sideband packet is not an AXI completion and
  // carries no commit bit (transaction-level study, Rev 3.0 §4.1.5.2).
  sc_core::sc_time latency(msg.priority ? state_.cfg.priority_sideband_ns : state_.cfg.sideband_message_ns,
                           sc_core::SC_NS);
  if (!msg.priority && mainband_ahead > 0) latency += timing->serialization() * mainband_ahead;
  sc_core::wait(latency);
  msg.t_rx_ns = timing->now_ns();
  msg.latency_ns = msg.t_rx_ns - msg.t_gen_ns;
  if (msg.priority && state_.sideband_stats.priority_sideband_ns < 0)
    state_.sideband_stats.priority_sideband_ns = msg.latency_ns;
  if (!msg.priority && msg.reason == "management" && state_.sideband_stats.normal_sideband_ns < 0) {
    state_.sideband_stats.normal_sideband_ns = msg.latency_ns;
  }
  state_.sideband_stats.sideband_log.push_back(msg);
  state_.sideband_stats.sideband_peak = std::max(state_.sideband_stats.sideband_peak, sb_out->size() + 1);
  if (msg.latency_ns >= 0) {
    state_.sideband_stats.sideband_max_latency_ns =
        std::max(state_.sideband_stats.sideband_max_latency_ns, msg.latency_ns);
  }
  diagnostics->sample("sideband", sb_out->size());
  diagnostics->log(TraceLevel::Transactions, "sideband_rx", "Sideband", nullptr,
                   std::string(msg.priority ? "priority" : "normal") + " sideband delivered (" + msg.reason + ")");
  sb_in->push(msg);
}

void Sideband::run() {
  if (state_.sideband_saturation) {
    while (send_q->size() < 4 && link_control->status().state != LinkState::LinkError) {
      sc_core::wait(send_q->data_event() | state_.progress);
    }
    const int ahead = static_cast<int>(send_q->size() + replay_q->size());
    SidebandRecord fast;
    fast.priority = true;
    fast.reason = "safety";
    fast.t_gen_ns = timing->now_ns();
    SidebandRecord slow;
    slow.priority = false;
    slow.reason = "management";
    slow.t_gen_ns = fast.t_gen_ns;
    for (std::size_t i = 0; i < transactions->size(); ++i) transactions->at(i).visible.priority_sideband = true;
    deliver(fast, 0);
    deliver(slow, std::max(ahead, 1));
  }
  while (true) {
    SidebandRecord msg;
    if (!sb_out->pop(msg)) continue;
    deliver(msg, 0);
  }
}

SafetyManager::SafetyManager(sc_core::sc_module_name name, State state)
    : sc_module(name), state_(std::move(state)) {
  // @need-ids: SYSTEMC_PRC_001
  SC_THREAD(run);
}

void SafetyManager::run() {
  while (true) {
    SidebandRecord msg;
    if (!sb_in->pop(msg)) continue;
    if (state_.safety_stats.safe_notify_ns < 0) state_.safety_stats.safe_notify_ns = timing->now_ns();
    SafetyAction action = SafetyAction::Record;
    if (msg.reason == "LinkError")
      action = state_.on_link_error;
    else if (msg.reason == "EmergencyShutdown")
      action = state_.on_shutdown;
    else if (msg.reason == "deadline")
      action = state_.on_deadline;
    else if (msg.reason == "throttle")
      action = state_.on_thermal;
    diagnostics->log(TraceLevel::Summary, "safety", "Safety", nullptr,
                     "safety manager received " + msg.reason + " and records the configured action");
    if (action == SafetyAction::SafeState && !state_.safety_stats.safe_entered) {
      // [MODEL] One clock for the manager to enter the safe state after the
      // message. The policy is the scenario's, not a required UCIe behavior.
      sc_core::wait(timing->cycles(1));
      state_.safety_stats.safe_entered = true;
      state_.safety_stats.safe_entry_ns = timing->now_ns();
      diagnostics->log(TraceLevel::Summary, "safe_state", "Safety", nullptr, "safe state entered");
    } else if (action == SafetyAction::Degraded) {
      link_control->degrade();
    }
  }
}

FaultInjector::FaultInjector(sc_core::sc_module_name name, State state)
    : sc_module(name), state_(std::move(state)) {
  // @need-ids: SYSTEMC_PRC_001
  SC_THREAD(run);
}

// @need-ids: NUVUS_MODEL_FLT_001
void FaultInjector::run() {
  // Indices, not pointers: an embedding may append phase-triggered faults to
  // run.faults while this process waits, which can reallocate the vector.
  std::vector<std::size_t> timed;
  for (std::size_t i = 0; i < state_.faults.size(); ++i) {
    if (state_.faults[i].trigger == Trigger::AbsoluteTime) timed.push_back(i);
  }
  if (timed.empty()) return;
  sc_core::wait(state_.up_ev);
  for (const std::size_t index : timed) {
    if (state_.faults[index].fired) continue;
    const double due = state_.origin_ns + state_.faults[index].at_ns;
    if (timing->now_ns() < due) sc_core::wait(due - timing->now_ns(), sc_core::SC_NS);
    fault_schedule->apply_timed_fault(state_.faults[index]);
  }
}

}  // namespace ucie
