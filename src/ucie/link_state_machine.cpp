#include "sim/components.hpp"

#include <sstream>

namespace ucie {

LinkStateMachine::LinkStateMachine(sc_core::sc_module_name name, State state)
    : sc_module(name), state_(std::move(state)) {
  // @need-ids: SYSTEMC_PRC_001
  SC_THREAD(run);
}

// Basic Profile mode waits for the bilateral on-wire activation exchange.
// @need-ids: AOU08_ACT_003, AOU08_ACT_006, AOU08_CRD_009, AOU08_PRO_001, AOU08_PRO_002
void LinkStateMachine::reactivate() {
  // [MODEL] Reactivation delay is configured. It is not a UCIe training time.
  recovery->set_state(LinkState::Recovering);
  diagnostics->log(TraceLevel::Summary, "reactivating", "Link", nullptr, "[MODEL] link reactivation");
  sc_core::wait(state_.cfg.reactivation_ns, sc_core::SC_NS);
  if (!state_.link.remote_recovers) {
    state_.link.converged = false;
    diagnostics->log(TraceLevel::Summary, "remote_down", "Link", nullptr, "remote endpoint stays unresponsive");
    return;
  }
  if (state_.cfg.aou08_basic) {
    if (!aou08->start()) {
      diagnostics->internal_error("AoU activation timeout or protocol failure");
      state_.link.converged = false;
      state_.watchdog_ev.notify(sc_core::SC_ZERO_TIME);
      return;
    }
  } else {
    recovery->reinit_credits();
    state_.link.aou_a = AouState::Enabled;
    state_.link.aou_b = AouState::Enabled;
  }
  recovery->set_state(LinkState::Active);
  state_.link.converged = true;
  state_.link.recovery_set = true;
  state_.link.recovery_time_ns = timing->now_ns();
  for (std::size_t i = 0; i < transactions->size(); ++i) {
    auto& tx = transactions->at(i);
    if (!tx.pending_reissue) continue;
    tx.pending_reissue = false;
    ++tx.software_retry_count;
    if (tx.axi5.enabled) {
      ++tx.axi5.transfer_attempt;
      tx.axi5.atomic_effect_applied = false;
      tx.axi5.write_response_created = false;
      tx.axi5.read_response_created = false;
      // value_before/after / atomic_effects accumulate across attempts (GT).
    }
    // First-event gates must open again or the retry request is logged once
    // and a response fault cannot re-arm.
    tx.t_remote_rx_ns = -1;
    tx.t_response_tx_ns = -1;
    tx.t_response_created_ns = -1;
    tx.t_target_accepted_ns = -1;
    tx.t_ucie_tx_ns = -1;
    tx.ground.response_created = false;
    // ERR-07 / AutoRetry: reopen the logical transaction for a fresh attempt.
    // Prior SLVERR/OKAY fate remains in observer traces; protocol state resets.
    tx.visible.classified = false;
    tx.visible.axi_completed_ok = false;
    tx.visible.axi_completed_err = false;
    tx.visible.axi_accepted = false;
    tx.visible.resp_offered = false;
    tx.visible.resp_offer_valid = false;
    tx.visible.offered_resp = AxiResp::None;
    tx.visible.offered_source = RespSource::None;
    tx.visible.t_resp_offer_ns = -1;
    tx.visible.resp_accepted = false;
    tx.visible.axi_resp = AxiResp::None;
    tx.visible.axi_resp_source = RespSource::None;
    tx.visible.handed_to_ucie = false;
    tx.visible.data_attempted = false;
    tx.visible.request_ack = false;
    tx.visible.data_ack = false;
    tx.visible.response_ack = false;
    tx.visible.request_nak_only = false;
    tx.visible.data_nak_only = false;
    tx.visible.response_nak_only = false;
    tx.visible.request_timeout = false;
    tx.visible.data_timeout = false;
    tx.visible.response_timeout = false;
    tx.visible.response_at_local_aou = false;
    tx.visible.stopped = false;
    tx.visible.txn_watchdog_fired = false;
    tx.completion_received = false;
    tx.bridge.local_closed = false;
    ++tx.bridge.generation;
    const int saved_burst = std::max(1, tx.proto.burst_len);
    tx.proto = AxiProtocolRecord{};
    tx.proto.burst_len = saved_burst;
    tx.t_watchdog_arm_ns = -1;
    tx.t_watchdog_fire_ns = -1;
    tx.phase = Phase::Created;
    tx.recovery_epoch = static_cast<int>(state_.link.epoch);
    if (tx.axis.enabled) {
      // Preserve packet description; clear transfer / reception / effect staging.
      // Architectural ground.commit_count is intentionally NOT cleared.
      const auto offers = tx.axis.offers;
      const auto sink = tx.axis.sink;
      const auto beats = tx.axis.beat_count;
      const auto last_vb = tx.axis.last_beat_valid_bytes;
      const auto tid = tx.axis.tid;
      const auto tdest = tx.axis.tdest;
      const auto tuser = tx.axis.tuser;
      const auto app_ack = tx.axis.app_ack_mode;
      const auto pkt_id = tx.axis.packet_op_id;
      const bool pkt_id_en = tx.axis.packet_id_enabled;
      const int width = tx.axis.data_width_bytes;
      tx.axis = AxisRecord{};
      tx.axis.enabled = true;
      tx.axis.sink = sink;
      tx.axis.beat_count = beats;
      tx.axis.last_beat_valid_bytes = last_vb;
      tx.axis.data_width_bytes = width;
      tx.axis.tid = tid;
      tx.axis.tdest = tdest;
      tx.axis.tuser = tuser;
      tx.axis.offers = offers;
      tx.axis.app_ack_mode = app_ack;
      tx.axis.packet_op_id = pkt_id;
      tx.axis.packet_id_enabled = pkt_id_en;
      tx.axis.continuous_packets = true;
    }
    reassembly->fragments(i) = Partial{};
    reissue->push(static_cast<std::uint32_t>(i));
    std::ostringstream scheduled;
    scheduled << "retry scheduled logical_op=" << tx.axi5.logical_op_id
              << " attempt_index=" << tx.axi5.transfer_attempt << " generation=" << tx.bridge.generation
              << " commit_at_reissue=" << tx.ground.commit_at_reissue;
    diagnostics->log(TraceLevel::Transactions, "retry_scheduled", "Link", &tx, scheduled.str());
  }
  diagnostics->log(TraceLevel::Summary, "active", "Link", nullptr, "link is Active again");
  state_.progress.notify(sc_core::SC_ZERO_TIME);
}

// @need-ids: PROJECT_V05_FDI_004, PROJECT_V08_DIR_007, UCIE20_LNK_003
void LinkStateMachine::enter_link_error(const std::string& reason) {
  // observe_link_down enters AoU ERROR immediately. Recovery still uses the
  // historical timing abstraction; the separate aou08 engine exchanges handshakes.
  // @need-ids: AOU08_ACT_005, AOU08_ACT_006
  // [SPEC] UCIe 2.0 §10.3.3.7 LinkError. In-flight packets may be dropped.
  // Minimum residency defaults to 16 ms so a partner that missed the sideband
  // message still enters LinkError. §10.3.3.5 / §10.3.3.7 flush pipelines and
  // retry buffers. §10.3.4: the adapter does not guarantee protocol quiescence.
  recovery->capture_recovery_snapshot("LinkError", "SPEC");
  diagnostics->record_error("LinkError", nullptr, reason);
  ++state_.link.linkerror_events;
  state_.link.destructive = true;
  state_.in_l1 = false;
  recovery->set_state(LinkState::LinkError);
  state_.link.link_error_time_ns = timing->now_ns();
  diagnostics->log(TraceLevel::Summary, "link_error", "Link", nullptr, "LinkError entered");
  diagnostics->log(TraceLevel::Summary, "link_error", "Link", nullptr, reason);
  recovery->observe_link_down();
  SidebandRecord msg;
  msg.priority = true;
  msg.reason = "LinkError";
  msg.t_gen_ns = timing->now_ns();
  sb_out->push(msg);
  state_.sideband_stats.sideband_peak = std::max(state_.sideband_stats.sideband_peak, sb_out->size());
  // @need-ids: UCIE20_LNK_002
  diagnostics->log(TraceLevel::Summary, "residency", "Link", nullptr,
                   "[SPEC] LinkError minimum residency elapses (UCIe 2.0 10.3.3.7)");
  sc_core::wait(state_.cfg.link_error_residency_ns, sc_core::SC_NS);
  state_.link.aou_a = AouState::Disabled;
  state_.link.aou_b = AouState::Disabled;
  diagnostics->log(TraceLevel::Summary, "aou", "AoU", nullptr,
                   "[MODEL] explicit AoU recovery leaves ERROR for DISABLED");
  // @need-ids: UCIE20_LNK_003
  recovery->flush_destructive();
  if (state_.cfg.axis_dup_clear_on_reset) device->axis_dup_on_reset();
  recovery->apply_policy();
  // Local SLVERR now traverses the AXI READY/beat path asynchronously. Drain
  // those handshakes (and ERR-07 arming) before reactivation/reissue.
  while (true) {
    bool pending = false;
    for (std::size_t i = 0; i < transactions->size(); ++i) {
      const auto& tx = transactions->read(i);
      if (tx.bridge.pending_local_slverr) pending = true;
    }
    if (!pending) break;
    sc_core::wait(state_.progress);
  }
  if (state_.link.remote_recovers)
    reactivate();
  else
    state_.link.converged = false;
}

// @need-ids: UCIE20_LNK_001
void LinkStateMachine::enter_link_reset() {
  // AoU recovery allocation, not proof of a complete activation handshake.
  // @need-ids: AOU08_ACT_002, AOU08_ACT_006
  // [SPEC] UCIe 2.0 §10.3.3.5. Best-effort drain must not block entry.
  // Pipelines and retry buffers are flushed once the state is entered.
  recovery->capture_recovery_snapshot("LinkReset", "SPEC");
  diagnostics->record_error("LinkReset", nullptr, "LinkReset entered");
  ++state_.link.linkreset_events;
  state_.link.destructive = true;
  state_.in_l1 = false;
  recovery->set_state(LinkState::LinkReset);
  diagnostics->log(TraceLevel::Summary, "link_reset", "Link", nullptr, "LinkReset entered");
  recovery->observe_link_down();
  sc_core::wait(state_.cfg.link_reset_ns, sc_core::SC_NS);
  state_.link.aou_a = AouState::Disabled;
  state_.link.aou_b = AouState::Disabled;
  recovery->flush_destructive();
  recovery->apply_policy();
  while (true) {
    bool pending = false;
    for (std::size_t i = 0; i < transactions->size(); ++i) {
      const auto& tx = transactions->read(i);
      if (tx.bridge.pending_local_slverr) pending = true;
    }
    if (!pending) break;
    sc_core::wait(state_.progress);
  }
  recovery->set_state(LinkState::Reset);
  reactivate();
}

// @need-ids: PROJECT_V05_DD_005, UCIE20_PAR_001, UCIE20_RTN_002
void LinkStateMachine::do_retrain() {
  // [SPEC] UCIe 2.0 §10.3.3.4. The CRC threshold that provokes Retrain is
  // implementation specific. Retrain is not the FDI link-down event that
  // triggers AoU ERROR.
  recovery->capture_recovery_snapshot("Retrain", state_.cfg.retrain_preserves_retry ? "POLICY" : "POLICY");
  diagnostics->record_error("Retrain", nullptr, "Retrain entered");
  ++state_.link.retrain_events;
  // @need-ids: UCIE20_RTN_004
  state_.in_l1 = false;
  recovery->set_state(LinkState::Retrain);
  diagnostics->log(TraceLevel::Summary, "retrain", "Link", nullptr, "UCIe enters Retrain");
  diagnostics->log(TraceLevel::Summary, "retrain", "AoU", nullptr,
                   "AoU remains enabled across Retrain (FDI link-down is not signaled)");
  sc_core::wait(state_.cfg.retrain_ns, sc_core::SC_NS);
  if (state_.link.fail_retrain) {
    diagnostics->log(TraceLevel::Summary, "retrain_fail", "Link", nullptr, "Recovery fails");
    enter_link_error("Retrain did not restore the link");
    return;
  }
  // [POLICY] Successful Retrain ends the modeled PHY corruption. Survival of
  // retry-buffer payload is retrain_preserves_retry, not a stated flush rule.
  faults->clear_corruption();
  state_.link.streak[0] = 0;
  state_.link.streak[1] = 0;
  diagnostics->log(TraceLevel::Summary, "retrain_done", "Link", nullptr,
                   "Retrain completes and both adapters return to Active");
  if (!state_.link.preserve_retry) {
    std::vector<std::uint64_t> dropped;
    for (int side = 0; side < 2; ++side) {
      for (const auto& flit : state_.retry[side].snapshot()) dropped.push_back(flit.logical_id);
      state_.retry[side].flush();
      replay_q[side]->flush();
      wire[side]->flush();
      arrive[side]->flush();
    }
    ++state_.link.wire_gen;
    diagnostics->log(TraceLevel::Summary, "retrain_drop", "UCIe", nullptr,
                     "[POLICY] retry payload discarded on Retrain");
    for (auto id : dropped) {
      if (auto* tx = lookup->find(id)) {
        if (!tx->visible.classified && !tx->visible.axi_completed_ok) {
          state_.deadlock = true;
          recovery->abandon(*tx, false, false);
        }
      }
    }
  } else {
    state_.link.resend[0] = true;
    state_.link.resend[1] = true;
  }
  recovery->set_state(LinkState::Active);
  state_.link.converged = true;
}

void LinkStateMachine::emergency() {
  // @need-ids: AOU08_ACT_002, AOU08_ACT_006
  // @need-ids: UCIE30_EMG_001
  // [SPEC] Emergency Shutdown is fatal and is left by reset. No outstanding
  // transaction log is defined (UCIe 3.0 §8.4.2.2, as used by the study).
  // [POLICY] This model does not invent a completion or a best-effort drain.
  // [MODEL] After the reset it boots the link again so a later transaction in
  // the same campaign can run. That boot is not a UCIe completion.
  state_.link.emergency = true;
  state_.link.destructive = true;
  diagnostics->log(TraceLevel::Summary, "emergency", "Safety", nullptr,
                   "Emergency Shutdown asserted. No standardized outstanding-transaction log is defined");
  recovery->set_state(LinkState::Reset);
  recovery->observe_link_down();
  SidebandRecord msg;
  msg.priority = true;
  msg.reason = "EmergencyShutdown";
  msg.t_gen_ns = timing->now_ns();
  sb_out->push(msg);
  state_.link.aou_a = AouState::Disabled;
  state_.link.aou_b = AouState::Disabled;
  recovery->flush_destructive();
  recovery->apply_policy();
  reactivate();
}

// Allocation only: five-state lifecycle and orderly deactivation are gaps.
// @need-ids: AOU08_ACT_001, AOU08_ACT_002, AOU08_ACT_003, AOU08_ACT_004, AOU08_ACT_007, AOU08_ACT_008
void LinkStateMachine::run() {
  recovery->set_state(LinkState::Reset);
  state_.link.aou_a = AouState::Disabled;
  state_.link.aou_b = AouState::Disabled;
  sc_core::wait(state_.cfg.reactivation_ns, sc_core::SC_NS);
  if (state_.cfg.aou08_basic) {
    if (!aou08->start()) {
      diagnostics->internal_error("AoU activation timeout or protocol failure");
      state_.link.converged = false;
      state_.watchdog_ev.notify(sc_core::SC_ZERO_TIME);
      return;
    }
  } else {
    recovery->reinit_credits();
    state_.link.aou_a = AouState::Enabled;
    state_.link.aou_b = AouState::Enabled;
  }
  recovery->set_state(LinkState::Active);
  state_.link.converged = true;
  state_.up_ev.notify(sc_core::SC_ZERO_TIME);
  diagnostics->log(TraceLevel::Summary, "up", "Link", nullptr, "link is Active");

  while (true) {
    if (!state_.link.cmd_pending) sc_core::wait(state_.link.cmd_ev);
    const auto cmd = state_.link.cmd;
    state_.link.cmd_pending = false;
    state_.link.busy = true;
    switch (cmd) {
      case RecoveryCmd::Retrain:
        do_retrain();
        break;
      case RecoveryCmd::LinkReset:
        enter_link_reset();
        break;
      case RecoveryCmd::LinkError:
        enter_link_error("Forced LinkError");
        break;
      case RecoveryCmd::EmergencyShutdown:
        emergency();
        break;
      // @need-ids: PROJECT_V05_PHY_007, UCIE20_SB_001
      case RecoveryCmd::RemoteUnresponsive:
        state_.link.remote_recovers = false;
        enter_link_error("[SPEC] no sideband response; local side enters LinkError (UCIe 2.0 10.3.3.8)");
        break;
      case RecoveryCmd::EnterL1: {
        // [REFERENCE-SLIDE] L1 enabled. Entry/exit dwells are SIMULATION CONFIGURATION.
        // [ASSUMPTION] Retry buffer and credits are preserved across L1 (no flush).
        // The modeled cycle is entry → hold → exit in one command so the single
        // recovery-command slot is not overwritten mid-residency.
        if (!state_.cfg.l1_enabled) break;
        ++state_.l1_events;
        diagnostics->record_error("L1_entry", nullptr, "Entering L1");
        diagnostics->log(TraceLevel::Summary, "l1_entry", "Link", nullptr, "[MODEL] L1 entry");
        sc_core::wait(state_.cfg.l1_entry_ns, sc_core::SC_NS);
        state_.in_l1 = true;
        recovery->set_state(LinkState::L1);
        sc_core::wait(state_.cfg.l1_hold_ns, sc_core::SC_NS);
        diagnostics->record_error("L1_exit", nullptr, "Exiting L1");
        diagnostics->log(TraceLevel::Summary, "l1_exit", "Link", nullptr, "[MODEL] L1 exit");
        sc_core::wait(state_.cfg.l1_exit_ns, sc_core::SC_NS);
        state_.in_l1 = false;
        recovery->set_state(LinkState::Active);
        break;
      }
      case RecoveryCmd::ExitL1: {
        // Explicit exit if a test left the link in L1 without the combined cycle.
        if (!state_.cfg.l1_enabled) break;
        diagnostics->record_error("L1_exit", nullptr, "Exiting L1");
        diagnostics->log(TraceLevel::Summary, "l1_exit", "Link", nullptr, "[MODEL] L1 exit");
        sc_core::wait(state_.cfg.l1_exit_ns, sc_core::SC_NS);
        state_.in_l1 = false;
        recovery->set_state(LinkState::Active);
        break;
      }
      case RecoveryCmd::None:
        break;
    }
    if (state_.link.cmd_pending) continue;
    state_.link.busy = false;
    state_.link.destructive = false;
    state_.link.idle_ev.notify(sc_core::SC_ZERO_TIME);
    state_.progress.notify(sc_core::SC_ZERO_TIME);
  }
}

}  // namespace ucie
