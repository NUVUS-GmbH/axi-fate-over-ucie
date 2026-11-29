#include "sim/modules.hpp"

namespace ucie {

Hypervisor::Hypervisor(sc_core::sc_module_name name, World& world) : sc_module(name), w_(world) {
  // @need-ids: SYSTEMC_PRC_001
  SC_THREAD(run);
}

void Hypervisor::run() {
  sc_core::wait(w_.up_ev);
  w_.origin_ns = w_.now_ns();
  if (w_.cfg.executable_flit_format && !w_.cfg.format_budget_ok) {
    w_.log(TraceLevel::Summary, "budget_refused", "UCIe", nullptr,
           "buffer budget cannot hold one required transport unit; no slot allocated");
    w_.all_issued = true;
    w_.quiescent.notify(sc_core::SC_ZERO_TIME);
    return;
  }
  std::size_t next = 0;
  const auto& issues = w_.run.issues;
  while (true) {
    if (!w_.reissue.empty()) {
      const auto slot = w_.reissue.front();
      w_.reissue.pop_front();
      if (slot < w_.txns.size()) {
        auto& tx = w_.slot(slot);
        w_.log(TraceLevel::Transactions, "reissue", "Hypervisor", &tx,
               "automatic retry of the same logical transaction");
        w_.guest_q[tx.guest_id].push(slot);
      }
      continue;
    }
    if (next < issues.size()) {
      // Open workload: no new transaction is created while a destructive
      // recovery (LinkError, LinkReset, emergency shutdown) is in progress.
      // AxiMaster and AouEndpoint drop work that enters during that window
      // without classifying it, and apply_policy() has already run, so it
      // would stay open forever. Fixed workloads avoid the window with
      // wait_for_previous; an embedding cannot. This is request-channel
      // backpressure at the bridge input, not a protocol rule.
      if (w_.run.open_workload && w_.link.destructive) {
        sc_core::wait(w_.progress | w_.link.idle_ev);
        continue;
      }
      const auto& issue = issues[next];
      if (issue.wait_for_previous) {
        bool ready = !w_.link.busy && w_.reissue.empty();
        for (const auto& tx : w_.txns) {
          if (!tx.visible.classified) ready = false;
        }
        if (!ready) {
          sc_core::wait(w_.progress | w_.link.idle_ev);
          continue;
        }
      }
      const double due = w_.origin_ns + issue.delay_ns;
      if (w_.now_ns() + 1e-6 < due) {
        sc_core::wait(sc_core::sc_time(due - w_.now_ns(), sc_core::SC_NS), w_.progress);
        continue;
      }
      int limit = 8;
      if (issue.guest >= 0 && issue.guest < static_cast<int>(w_.run.guest_outstanding.size())) {
        limit = w_.run.guest_outstanding[issue.guest];
      }
      int active = 0;
      for (const auto& tx : w_.txns) {
        if (tx.guest_id == static_cast<std::uint32_t>(issue.guest) && !tx.visible.classified) ++active;
      }
      if (active >= limit) {
        sc_core::wait(w_.progress);
        continue;
      }
      if (issue.counter_reset >= 0) w_.target.counter = issue.counter_reset;
      const auto slot = w_.allocate(issue, static_cast<int>(next));
      ++next;
      if (issue.guest >= 0 && issue.guest < 3) w_.guest_q[issue.guest].push(slot);
      if (next == issues.size()) w_.all_issued = true;
      continue;
    }
    bool terminal = w_.all_issued && !w_.link.busy && w_.reissue.empty();
    double grace_deadline_ns = -1;
    for (const auto& tx : w_.txns) {
      if (!tx.visible.classified) terminal = false;
      if (tx.pending_reissue) terminal = false;
      if (w_.cfg.axi_bridge.enabled && w_.axi_bridge.port.master.has_live_retry()) terminal = false;
      if (w_.cfg.axi_bridge.enabled && w_.axi_bridge.software_pending) terminal = false;
      // Keep the campaign alive briefly while a locally closed txn may still
      // commit or deliver a late response on the wire (WDT-03/04 window).
      // response_created at the remote is not enough — wait for local arrival
      // or an explicit late-discard, else the grace timeout.
      if (tx.bridge.local_closed && w_.remote_may_continue(tx) &&
          tx.visible.handed_to_ucie && tx.bridge.late_responses_discarded == 0 &&
          !tx.visible.response_at_local_aou && tx.t_completion_ns >= 0) {
        const double end = tx.t_completion_ns + w_.cfg.axi_bridge.post_close_grace_ns;
        if (w_.now_ns() + 1e-6 < end) {
          terminal = false;
          if (grace_deadline_ns < 0 || end < grace_deadline_ns) grace_deadline_ns = end;
        }
      }
    }
    if (terminal) {
      if (!w_.run.open_workload) {
        w_.quiescent.notify(sc_core::SC_ZERO_TIME);
        return;
      }
      // Open workload: the embedding appends to run.issues and notifies
      // progress. The run is never declared quiescent from here.
      sc_core::wait(w_.progress | w_.link.idle_ev);
      continue;
    }
    // The grace is a time bound. Waiting only for another event never wakes
    // when the link is already idle, and the sim watchdog then looks like a
    // deadlock after a completed local SLVERR.
    if (grace_deadline_ns > w_.now_ns()) {
      sc_core::wait(sc_core::sc_time(grace_deadline_ns - w_.now_ns(), sc_core::SC_NS),
                    w_.progress | w_.link.idle_ev);
    } else {
      sc_core::wait(w_.progress | w_.link.idle_ev);
    }
  }
}

}  // namespace ucie
