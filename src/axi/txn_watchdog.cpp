#include "sim/components.hpp"

#include <algorithm>

namespace ucie {

TxnWatchdog::TxnWatchdog(sc_core::sc_module_name name, State state) : sc_module(name), state_(std::move(state)) {
  // @need-ids: SYSTEMC_PRC_001
  SC_THREAD(run);
}

void TxnWatchdog::run() {
  while (true) {
    if (!state_.cfg.txn_watchdog_enabled || state_.cfg.axi_bridge.enabled) {
      sc_core::wait(sc_core::sc_time(1, sc_core::SC_MS));
      continue;
    }
    const double now = timing->now_ns();
    double next_due = -1;
    for (std::size_t i = 0; i < transactions->size(); ++i) {
      auto& tx = transactions->at(i);
      if (!tx.visible.axi_accepted) continue;
      if (tx.visible.classified || tx.visible.axi_completed_ok || tx.visible.axi_completed_err) continue;
      if (tx.bridge.local_closed) continue;
      if (tx.t_watchdog_arm_ns < 0) continue;
      if (!state_.cfg.txn_watchdog_during_recovery && link_control->status().busy) continue;

      // @need-ids: PROJECT_V08_IDO_006
      // The armed timeout is the configured watchdog interval.
      const double due = tx.t_watchdog_arm_ns + state_.cfg.txn_watchdog_ns;
      if (now + 1e-9 >= due) {
        tx.t_watchdog_fire_ns = now;
        tx.visible.txn_watchdog_fired = true;
        ++tx.visible.txn_timeout_count;
        ++state_.watchdog_stats.txn_watchdog_fires;
        ++state_.watchdog_stats.txn_timeout_streak;
        diagnostics->log(TraceLevel::Transactions, "txn_watchdog_fire", "WDT", &tx,
                         "[PROJECT WDT-03] transaction timeout id=" + std::to_string(tx.axi_id) + " addr=0x" +
                             std::to_string(tx.address) + " dir=" + (tx.is_write ? "W" : "R") +
                             " cause=txn_watchdog");
        diagnostics->record_error("txn_watchdog", &tx, "AXI transaction watchdog timeout");
        // @need-ids: PROJECT_V05_WDT_003, PROJECT_V05_ERR_010
        timeout->local_slverr(tx, RespSource::Watchdog,
                              "[PROJECT WDT-03] local SLVERR after transaction watchdog");
        // ERR-07 is armed in AxiMaster after the SLVERR handshake completes.
        // @need-ids: PROJECT_V05_WDT_006
        if (state_.watchdog_stats.txn_timeout_streak >= state_.cfg.txn_watchdog_escalate_after) {
          state_.watchdog_stats.txn_watchdog_escalated = true;
          diagnostics->log(TraceLevel::Summary, "txn_watchdog_escalate", "WDT", &tx,
                           "[PROJECT CONFIG] escalate after repeated transaction timeouts");
          // Escalation is recorded; link recovery request is a policy choice.
          requests->request(RecoveryCmd::LinkError);
          state_.watchdog_stats.txn_timeout_streak = 0;
        }
        continue;
      }
      if (next_due < 0 || due < next_due) next_due = due;
    }
    if (next_due < 0) {
      sc_core::wait(sc_core::sc_time(std::max(1.0, state_.cfg.txn_watchdog_ns / 10.0), sc_core::SC_NS),
                    state_.progress | link_control->status().state_ev);
    } else {
      const double wait_ns = std::max(1.0, next_due - timing->now_ns());
      sc_core::wait(sc_core::sc_time(wait_ns, sc_core::SC_NS), state_.progress | link_control->status().state_ev);
    }
  }
}

}  // namespace ucie
