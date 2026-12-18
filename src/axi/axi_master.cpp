#include "sim/components.hpp"
#include "ucie/flit_format.hpp"

#include <algorithm>

namespace ucie {

void AxiMaster::arm_err07_after_local(Transaction& tx) {
  // @need-ids: PROJECT_V05_ERR_007
  if (tx.software_retry_count >= 1) {
    if (state_.cfg.master_retry == MasterRetryPolicy::BlindRetry) {
      diagnostics->log(TraceLevel::Transactions, "err07_retry_bound", "Master", &tx,
                       "[PROJECT ERR-07] software retry bound reached (1); no further reissue");
    }
    return;
  }
  if (state_.cfg.master_retry == MasterRetryPolicy::BlindRetry) {
    tx.pending_reissue = true;
    tx.ground.commit_at_reissue = tx.ground.architectural_commit_count;
    diagnostics->log(TraceLevel::Transactions, "err07_blind_retry", "Master", &tx,
                     "[PROJECT ERR-07] BlindRetry armed after SLVERR");
    return;
  }
  if (state_.cfg.master_retry != MasterRetryPolicy::RetryOnlyIfNotCompleted) return;

  // Safe retry requires NOT_COMPLETED *and* that the old attempt cannot still
  // execute later (cancel_remote) or that target duplicate suppression exists.
  const bool not_completed = tx.visible.fate_d == Fate::NotCompleted || tx.visible.fate_c == Fate::NotCompleted ||
                             tx.visible.fate_a == Fate::NotCompleted;
  if (!not_completed) {
    diagnostics->log(TraceLevel::Transactions, "err07_safe_retry_blocked", "Master", &tx,
                     "[PROJECT ERR-07] RetryOnlyIfNotCompleted: classifier not NOT_COMPLETED");
    return;
  }
  // Instant cancel (latency 0) is a MODEL ASSUMPTION, not a confirmed wire cancel.
  if (remote_access->remote_may_continue(tx) && !state_.cfg.target_duplicate_suppress &&
      !state_.cfg.axis_dup_suppress) {
    diagnostics->log(
        TraceLevel::Transactions, "err07_safe_retry_blocked", "Master", &tx,
        "[PROJECT ERR-07] RetryOnlyIfNotCompleted: remote may still execute (no cancel/dup-suppress)");
    return;
  }
  tx.pending_reissue = true;
  tx.ground.commit_at_reissue = tx.ground.architectural_commit_count;
  diagnostics->log(TraceLevel::Transactions, "err07_safe_retry", "Master", &tx,
                   "[PROJECT ERR-07] RetryOnlyIfNotCompleted armed (remote cancelled or dup-suppress)");
}

bool AxiMaster::axis_accept_packet(Transaction& tx, std::uint32_t slot, std::uint64_t epoch) {
  // [SPECIFICATION FACT] IHI0051B §2.2: transfer = TVALID ∧ TREADY.
  // Transmitter must not wait for TREADY before TVALID; once TVALID is high,
  // payload is held stable until the handshake.
  tx.visible.axi_accepted = true;
  tx.proto.state = AxiProtoState::Outstanding;
  tx.proto.t_accepted_ns = timing->now_ns();
  observation->note(tx, Phase::AxiAccepted, "AXIS",
                    "AXIS manager begins packet T" + std::to_string(tx.logical_id));
  observation->record_observer_event(tx, "ACCEPT");
  // @need-ids: PROJECT_V05_WDT_001
  completion->arm_txn_watchdog(tx);
  // Phase faults (e.g. loss-before-first) may arm LinkError synchronously in note().
  if (tx.visible.classified || link_control->status().destructive || link_control->status().epoch != epoch) {
    if (!tx.visible.classified) {
      completion->stream_local_abort(tx, RespSource::Bridge,
                                     "[MODEL] AXIS abort immediately after accept (pre-transfer)");
    }
    return false;
  }

  std::uint8_t packet_tid = tx.axis.tid;
  std::uint8_t packet_tdest = tx.axis.tdest;

  for (int b = 0; b < tx.axis.beat_count; ++b) {
    if (tx.visible.classified || tx.axis.stream_aborted) return false;
    if (link_control->status().epoch != epoch || link_control->status().destructive) {
      if (!tx.visible.classified) {
        completion->stream_local_abort(tx, RespSource::Bridge,
                                       "[MODEL] AXIS local abort on link epoch/destructive during offer");
      }
      return false;
    }
    auto& offer = tx.axis.offers[static_cast<std::size_t>(b)];
    // @need-ids: AXIS_ISSUE_B_STR_002, AXIS_ISSUE_B_STR_006, AXIS_ISSUE_B_STR_007
    if (tx.axis.continuous_packets) {
      if (b == 0) {
        packet_tid = offer.tid;
        packet_tdest = offer.tdest;
      } else if (offer.tid != packet_tid || offer.tdest != packet_tdest) {
        tx.axis.protocol_error = true;
        tx.axis.protocol_error_reason = "Continuous_Packets TID/TDEST changed mid-packet";
        diagnostics->log(TraceLevel::Errors, "axis_protocol_error", "AXIS", &tx, tx.axis.protocol_error_reason);
        observation->record_observer_event(tx, "AXI:STREAM_PROTOCOL_ERROR");
        completion->stream_local_abort(tx, RespSource::Bridge, tx.axis.protocol_error_reason);
        return false;
      }
      if (!offer.tlast && offer.tkeep != 0xffff && tx.axis.data_width_bytes == 16) {
        tx.axis.protocol_error = true;
        tx.axis.protocol_error_reason = "Continuous_Packets requires TKEEP all-1 when TLAST=0";
        completion->stream_local_abort(tx, RespSource::Bridge, tx.axis.protocol_error_reason);
        return false;
      }
    }

    // AXI5-Stream (IHI 0051B §2.3 / §5): wakeup and odd byte parity.
    // Absent when the transaction is AXI4-Stream. Neither feature is an
    // AXI5-MM Atomic, Poison, or Trace signal.
    if (tx.axis.axis5 && state_.cfg.axis5_profile_enabled) {
      tx.axis.parity_policy = state_.cfg.axis5_parity_policy;
      // @need-ids: AXIS_ISSUE_B_STR_012, PROJECT_V05_STR_012
      // TWAKEUP is absent unless the AXI5-Stream profile declares Wakeup_Signal.
      if (state_.cfg.axis5_wakeup_signal) {
        if (state_.cfg.axis5_assert_wakeup) {
          if (!tx.axis.twakeup) {
            tx.axis.twakeup = true;
            tx.axis.t_wakeup_ns = timing->now_ns();
            if (state_.cfg.axis5_wakeup_lead_cycles > 0) {
              sc_core::wait(timing->cycles(state_.cfg.axis5_wakeup_lead_cycles));
            }
          }
        } else if (state_.cfg.axis5_ready_waits_for_wakeup) {
          tx.axis.wakeup_blocked = true;
          completion->stream_local_abort(
              tx, RespSource::Bridge, "[MODEL] AXI5-Stream receiver waits for TWAKEUP; source never asserts it");
          return false;
        }
      }
      // @need-ids: AXIS_ISSUE_B_STR_008, AXI_ISSUE_L_AXI_013, PROJECT_V05_CHK_001
      // Check_Type defaults off, so the interface has no parity signals until a profile enables it.
      if (state_.cfg.axis5_check_type) {
        std::uint8_t raw[16] = {};
        std::uint8_t chk[16] = {};
        const int n = std::max(1, std::min(16, offer.valid_bytes));
        for (int i = 0; i < n; ++i) {
          raw[i] = static_cast<std::uint8_t>((offer.tdata >> (8 * i)) & 0xff);
          chk[i] = odd_parity_bit(raw[i]);
        }
        if (state_.cfg.axis5_inject_parity_error && b == state_.cfg.axis5_parity_error_beat) {
          offer.tdata ^= 1;
          raw[0] = static_cast<std::uint8_t>(raw[0] ^ 1);
        }
        if (!tdata_parity_ok(raw, n, chk)) {
          offer.parity_error = true;
          tx.axis.parity_error = true;
          observation->record_observer_event(tx, "AXI:STREAM_PARITY_ERROR_" + std::to_string(b));
          if (state_.cfg.axis5_parity_policy != "propagate") {
            completion->stream_local_abort(
                tx, RespSource::Bridge,
                "[MODEL] AXI5-Stream RejectBeforeAccept: parity mismatch withholds the handshake");
            return false;
          }
        }
      }
    }

    // @need-ids: AXIS_ISSUE_B_STR_013
    // Assert TVALID with stable payload (may lead TREADY).
    tx.axis.tvalid = true;
    tx.axis.tready = false;
    tx.axis.held = offer;
    if (state_.cfg.axis_tvalid_lead_cycles > 0) {
      sc_core::wait(timing->cycles(state_.cfg.axis_tvalid_lead_cycles));
    }
    // Receiver backpressure: TREADY delayed.
    const int ready_delay = std::max(0, state_.cfg.axis_tready_delay_cycles);
    if (ready_delay > 0) {
      sc_core::wait(timing->cycles(ready_delay));
    }
    if (tx.visible.classified || tx.axis.stream_aborted) return false;
    if (link_control->status().epoch != epoch || link_control->status().destructive) {
      // TVALID still held; no transfer counted without READY handshake.
      completion->stream_local_abort(tx, RespSource::Bridge,
                                     "[MODEL] AXIS abort while TVALID held (no handshake)");
      return false;
    }
    tx.axis.tready = true;
    // Handshake: count transfer only here.
    sc_core::wait(timing->cycles(std::max(1, state_.cfg.axi_handshake_cycles)));
    tx.axis.tvalid = false;
    tx.axis.tready = false;
    tx.axis.local_beats_accepted += 1;
    tx.axis.local_bytes_accepted += offer.valid_bytes;
    tx.proto.beats_accepted = tx.axis.local_beats_accepted;
    ++tx.proto.beat_handshake_count;
    if (offer.tlast) {
      tx.axis.local_tlast_accepted = true;
      tx.axis.local_packet_done = true;
      tx.axis.t_local_tlast_ns = timing->now_ns();
    }
    diagnostics->log(TraceLevel::Transactions, "axis_transfer", "AXIS", &tx,
                     "TVALID&TREADY beat=" + std::to_string(b) + " tlast=" + (offer.tlast ? "1" : "0") +
                         " bytes=" + std::to_string(offer.valid_bytes));
    observation->record_observer_event(tx, "AXI:STREAM_TRANSFER_" + std::to_string(b));
    if (offer.tlast) observation->record_observer_event(tx, "AXI:STREAM_TLAST");

    // Bridge-AXIS-P1: one UCIe segment per local transfer. Local handshake is
    // not remote application processing.
    tx.axis.next_offer = b + 1;
    tx.axis.pending_pack_beats.push_back(b);
    aou_q->push(slot);
  }
  return true;
}

void AxiMaster::axis_wait_settle(Transaction& tx, std::uint64_t epoch) {
  if (tx.visible.classified || tx.axis.stream_aborted) return;
  if (tx.axis.app_ack_mode != AxisAppAckMode::Off) {
    // Wait for App-ACK via completion_q path, or abort/timeout.
    const double deadline =
        timing->now_ns() + std::max(state_.cfg.axis_settle_grace_ns, state_.cfg.txn_watchdog_ns);
    while (!tx.visible.classified && !tx.axis.app_ack_received && !tx.axis.stream_aborted) {
      if (timing->now_ns() >= deadline) break;
      if (link_control->status().epoch != epoch && link_control->status().destructive) break;
      sc_core::wait(timing->cycles(1),
                    state_.progress | link_control->status().state_ev | completion_q->data_event());
      if (tx.bridge.pending_local_slverr) return;  // abort path owns completion
    }
    if (tx.axis.app_ack_received && !tx.visible.classified) {
      completion->stream_settle(tx);
      return;
    }
    if (!tx.visible.classified) {
      completion->stream_local_abort(tx, RespSource::Watchdog,
                                     "[MODEL] AXIS App-ACK missing; local abort/timeout");
    }
    return;
  }

  // No App-ACK: wait for remote *effects* (not merely reception) or grace.
  // Reception alone must not be treated as application completion.
  const double deadline = timing->now_ns() + state_.cfg.axis_settle_grace_ns;
  while (!tx.visible.classified && !tx.axis.stream_aborted) {
    const bool remote_done = (tx.axis.sink == AxisSinkKind::Imm && tx.axis.app_effects >= tx.axis.beat_count) ||
                             (tx.axis.sink == AxisSinkKind::Pkt && tx.axis.app_effects >= 1);
    if (remote_done) {
      // Give phase faults armed at ArchitecturalCommit (LinkError → BlindRetry)
      // a chance to run before a clean settle races ahead of recovery policy.
      sc_core::wait(timing->cycles(8), state_.progress | link_control->status().state_ev);
      if (tx.visible.classified || tx.axis.stream_aborted || link_control->status().destructive) return;
      break;
    }
    if (timing->now_ns() >= deadline) break;
    if (link_control->status().destructive && link_control->status().epoch != epoch) break;
    sc_core::wait(timing->cycles(1), state_.progress | link_control->status().state_ev);
  }
  if (!tx.visible.classified && !tx.axis.stream_aborted) {
    completion->stream_settle(tx);
  }
}

AxiMaster::AxiMaster(sc_core::sc_module_name name, State state) : sc_module(name), state_(std::move(state)) {
  // @need-ids: SYSTEMC_PRC_001
  SC_THREAD(accept);
  SC_THREAD(complete);
  SC_THREAD(policy);
}

void AxiMaster::accept() {
  while (true) {
    std::uint32_t slot = 0;
    if (!axi_q->pop(slot)) continue;
    if (slot >= transactions->size()) continue;
    auto& tx = transactions->at(slot);
    const auto epoch = link_control->status().epoch;

    if (tx.axis.enabled) {
      if (!axis_accept_packet(tx, slot, epoch)) continue;
      axis_wait_settle(tx, epoch);
      continue;
    }

    if (state_.cfg.axi_bridge.enabled) {
      bridge->accept(tx, slot, epoch);
      continue;
    }

    // [MODEL] AXI handshake latency. Not defined by UCIe.
    // [SPECIFICATION FACT] AXI4: address (and write data) acceptance is a
    // VALID/READY handshake; acceptance alone is not completion.
    sc_core::wait(timing->cycles(state_.cfg.axi_handshake_cycles));
    if (link_control->status().epoch != epoch || tx.visible.classified) continue;
    tx.visible.axi_accepted = true;
    tx.proto.state = AxiProtoState::Outstanding;
    tx.proto.t_accepted_ns = timing->now_ns();
    tx.proto.beats_accepted = tx.is_write ? tx.proto.burst_len : 1;  // addr beat
    observation->note(tx, Phase::AxiAccepted, "AXI", "AXI accepts T" + std::to_string(tx.logical_id));
    observation->record_observer_event(tx, "ACCEPT");
    completion->arm_txn_watchdog(tx);
    if (tx.visible.classified || link_control->status().destructive || link_control->status().epoch != epoch)
      continue;
    aou_q->push(slot);
  }
}

void AxiMaster::complete() {
  while (true) {
    std::uint32_t slot = 0;
    if (!completion_q->pop(slot)) continue;
    if (slot >= transactions->size()) continue;
    auto& tx = transactions->at(slot);
    const auto epoch = link_control->status().epoch;

    if (state_.cfg.axi_bridge.enabled && !tx.axis.enabled) {
      bridge->complete(tx);
      continue;
    }

    if (tx.axis.enabled) {
      // Optional App-ACK return (separate interface). Loss is modeled by never
      // reaching here / suppress. Not an AXI-Stream BRESP.
      if (tx.visible.classified || tx.axis.stream_aborted) continue;
      if (tx.axis.app_ack_mode != AxisAppAckMode::Off) {
        tx.axis.app_ack_received = true;
        tx.axis.t_app_ack_ns = timing->now_ns();
        observation->record_observer_event(tx, "AXI:STREAM_APP_ACK_RX");
        completion->stream_settle(tx);
      }
      continue;
    }

    if (state_.cfg.aou08_basic && !tx.bridge.pending_local_slverr) {
      if (tx.aou.accepted_responses >= tx.aou.received_responses.size()) continue;
      const auto beat = tx.aou.accepted_responses++;
      const auto response = tx.aou.received_responses[beat];
      sc_core::wait(timing->cycles(state_.cfg.axi_resp_ready_delay_cycles + state_.cfg.completion_cycles));
      if (epoch != link_control->status().epoch || tx.visible.classified) continue;
      ++tx.proto.beats_responded;
      tx.proto.rlast_seen = response.last;
      if (!tx.is_write && beat == 0) {
        std::uint32_t scalar = 0;
        const auto count = std::min<std::uint64_t>(
            4, (std::uint64_t{1} << tx.aou.size) - tx.address % (std::uint64_t{1} << tx.aou.size));
        for (unsigned n = 0; n < count; ++n)
          scalar |=
              std::uint32_t(response.data[response.data.size() - 1 - (tx.address + n) % response.data.size()])
              << (8 * n);
        tx.data = static_cast<std::int32_t>(scalar);
      }
      if (response.response >= 2) tx.aou.response_error = response.response;
      tx.proto.resp = static_cast<AxiResp>(tx.aou.response_error ? tx.aou.response_error : response.response);
      tx.proto.resp_source = RespSource::Target;
      if (tx.is_write || response.last) completion->complete(tx);
      continue;
    }

    // Local SLVERR path (ERR-05 / WDT-03): VALID already asserted; apply READY
    // backpressure and per-beat read handshakes before completing.
    if (tx.bridge.pending_local_slverr) {
      if (tx.visible.classified || tx.visible.axi_completed_ok || tx.visible.axi_completed_err ||
          tx.bridge.local_closed) {
        tx.bridge.pending_local_slverr = false;
        continue;
      }
      if (state_.cfg.axi_resp_ready_delay_cycles > 0) {
        tx.proto.resp_backpressured = true;
        sc_core::wait(timing->cycles(state_.cfg.axi_resp_ready_delay_cycles));
      }
      // @need-ids: AXI_ISSUE_L_AXI_002, AXI_ISSUE_L_AXI_003, PROJECT_V05_WDT_003
      // [SPECIFICATION FACT] AXI4 §A3.4.4: remaining read beats + RLAST required.
      if (!tx.is_write) {
        while (tx.proto.beats_responded < tx.proto.burst_len) {
          sc_core::wait(timing->cycles(std::max(1, state_.cfg.completion_cycles)));
          ++tx.proto.beats_responded;
          ++tx.proto.beat_handshake_count;
          observation->record_observer_event(tx, "RBEAT_" + std::to_string(tx.proto.beats_responded));
        }
        // @need-ids: AXI_ISSUE_L_AXI_019
        tx.proto.rlast_seen = true;
        observation->record_observer_event(tx, "AXI:RLAST");
      } else {
        sc_core::wait(timing->cycles(state_.cfg.completion_cycles));
        ++tx.proto.beat_handshake_count;
      }
      const RespSource src = tx.bridge.pending_local_source;
      tx.bridge.pending_local_slverr = false;
      completion->complete_resp(tx, AxiResp::Slverr, src);
      arm_err07_after_local(tx);
      continue;
    }

    // Optional manager READY backpressure before accepting a target response.
    if (state_.cfg.axi_resp_ready_delay_cycles > 0) {
      if (tx.proto.t_resp_ready_ns < 0) tx.proto.t_resp_ready_ns = timing->now_ns();
      tx.proto.resp_backpressured = true;
      sc_core::wait(timing->cycles(state_.cfg.axi_resp_ready_delay_cycles));
    }
    sc_core::wait(timing->cycles(state_.cfg.completion_cycles));
    if (tx.visible.classified || tx.visible.axi_completed_ok || tx.visible.axi_completed_err) {
      // Already closed locally — treat as late if a second completion arrives.
      // @need-ids: PROJECT_V08_IDM_007, PROJECT_V08_WDT_004
      if (state_.cfg.discard_late_responses) {
        tx.bridge.late_response_seen = true;
        ++tx.bridge.late_responses_discarded;
        ++state_.late_responses_discarded;
        diagnostics->log(TraceLevel::Transactions, "late_response_discard", "AXI", &tx,
                         "[PROJECT WDT-04] completion_q entry after local close discarded");
        observation->record_observer_event(tx, "LATE_RESP_DISCARD");
      }
      continue;
    }
    if (link_control->status().epoch != epoch && state_.policy != RecoveryPolicy::PreserveLocal &&
        state_.policy != RecoveryPolicy::LocalSlverr) {
      continue;
    }
    completion->complete(tx);
  }
}

void AxiMaster::policy() {
  if (!state_.cfg.axi_bridge.enabled) {
    while (true) sc_core::wait(sc_core::sc_time(1, sc_core::SC_SEC));
  }
  while (true) {
    bridge->policy_tick();
    // Time-only. A progress notification is for the hypervisor, and must not
    // cancel this wait or the retry due time never arrives.
    sc_core::wait(timing->cycles(1));
  }
}

}  // namespace ucie
