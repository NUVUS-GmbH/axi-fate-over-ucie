#include "sim/components.hpp"

namespace ucie {

Hypervisor::Hypervisor(sc_core::sc_module_name name, State state) : sc_module(name), state_(std::move(state)) {
  // @need-ids: SYSTEMC_PRC_001
  SC_THREAD(run);
}

void Hypervisor::run() {
  sc_core::wait(state_.up_ev);
  state_.origin_ns = timing->now_ns();
  if (state_.cfg.executable_flit_format && !state_.cfg.format_budget_ok) {
    diagnostics->log(TraceLevel::Summary, "budget_refused", "UCIe", nullptr,
                     "buffer budget cannot hold one required transport unit; no slot allocated");
    state_.all_issued = true;
    state_.quiescent.notify(sc_core::SC_ZERO_TIME);
    return;
  }
  std::size_t next = 0;
  const auto& issues = state_.issues;
  while (true) {
    std::uint32_t pending = 0;
    if (reissue->try_pop(pending)) {
      const auto slot = pending;
      if (slot < transactions->size()) {
        auto& tx = transactions->read(slot);
        diagnostics->log(TraceLevel::Transactions, "reissue", "Hypervisor", &tx,
                         "automatic retry of the same logical transaction");
        guest_q[tx.guest_id]->push(slot);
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
      if (state_.open_workload && link_control->status().destructive) {
        sc_core::wait(state_.progress | link_control->status().idle_ev);
        continue;
      }
      const auto& issue = issues[next];
      if (issue.wait_for_previous) {
        bool ready = !link_control->status().busy && reissue->size() == 0;
        for (std::size_t i = 0; i < transactions->size(); ++i) {
          const auto& tx = transactions->read(i);
          if (!tx.visible.classified) ready = false;
        }
        if (!ready) {
          sc_core::wait(state_.progress | link_control->status().idle_ev);
          continue;
        }
      }
      const double due = state_.origin_ns + issue.delay_ns;
      if (timing->now_ns() + 1e-6 < due) {
        sc_core::wait(sc_core::sc_time(due - timing->now_ns(), sc_core::SC_NS), state_.progress);
        continue;
      }
      int limit = 8;
      if (issue.guest >= 0 && issue.guest < static_cast<int>(state_.guest_outstanding.size())) {
        limit = state_.guest_outstanding[issue.guest];
      }
      int active = 0;
      for (std::size_t i = 0; i < transactions->size(); ++i) {
        const auto& tx = transactions->read(i);
        if (tx.guest_id == static_cast<std::uint32_t>(issue.guest) && !tx.visible.classified) ++active;
      }
      if (active >= limit) {
        sc_core::wait(state_.progress);
        continue;
      }
      if (issue.counter_reset >= 0) admission->reset_counter(issue.counter_reset);
      const auto slot = admission->allocate(issue, static_cast<int>(next));
      ++next;
      if (issue.guest >= 0 && issue.guest < 3) guest_q[issue.guest]->push(slot);
      if (next == issues.size()) state_.all_issued = true;
      continue;
    }
    bool terminal = state_.all_issued && !link_control->status().busy && reissue->size() == 0;
    double grace_deadline_ns = -1;
    for (std::size_t i = 0; i < transactions->size(); ++i) {
      const auto& tx = transactions->read(i);
      if (!tx.visible.classified) terminal = false;
      if (tx.pending_reissue) terminal = false;
      if (state_.cfg.axi_bridge.enabled && admission->retry_pending()) terminal = false;
      // Keep the campaign alive briefly while a locally closed txn may still
      // commit or deliver a late response on the wire (WDT-03/04 window).
      // response_created at the remote is not enough — wait for local arrival
      // or an explicit late-discard, else the grace timeout.
      if (tx.bridge.local_closed && remote_access->remote_may_continue(tx) && tx.visible.handed_to_ucie &&
          tx.bridge.late_responses_discarded == 0 && !tx.visible.response_at_local_aou &&
          tx.t_completion_ns >= 0) {
        const double end = tx.t_completion_ns + state_.cfg.axi_bridge.post_close_grace_ns;
        if (timing->now_ns() + 1e-6 < end) {
          terminal = false;
          if (grace_deadline_ns < 0 || end < grace_deadline_ns) grace_deadline_ns = end;
        }
      }
    }
    if (terminal) {
      if (!state_.open_workload) {
        state_.quiescent.notify(sc_core::SC_ZERO_TIME);
        return;
      }
      // Open workload: the embedding appends to run.issues and notifies
      // progress. The run is never declared quiescent from here.
      sc_core::wait(state_.progress | link_control->status().idle_ev);
      continue;
    }
    // The grace is a time bound. Waiting only for another event never wakes
    // when the link is already idle, and the sim watchdog then looks like a
    // deadlock after a completed local SLVERR.
    if (grace_deadline_ns > timing->now_ns()) {
      sc_core::wait(sc_core::sc_time(grace_deadline_ns - timing->now_ns(), sc_core::SC_NS),
                    state_.progress | link_control->status().idle_ev);
    } else {
      sc_core::wait(state_.progress | link_control->status().idle_ev);
    }
  }
}

}  // namespace ucie
