#include "sim/components.hpp"

#include "ucie/bridge_encoding.hpp"
#include "ucie/flit_format.hpp"

#include <sstream>

namespace ucie {
namespace {

void note_nak(Transaction& tx, FlitRole role) {
  if (role == FlitRole::Request && !tx.visible.request_ack) tx.visible.request_nak_only = true;
  if ((role == FlitRole::WriteData || role == FlitRole::StreamSegment) && !tx.visible.data_ack)
    tx.visible.data_nak_only = true;
  if (role == FlitRole::Response && !tx.visible.response_ack) tx.visible.response_nak_only = true;
}

void note_ack(Transaction& tx, FlitRole role) {
  if (role == FlitRole::Request || role == FlitRole::StreamSegment) {
    tx.visible.request_ack = true;
    tx.visible.request_nak_only = false;
  }
  if (role == FlitRole::WriteData || role == FlitRole::StreamSegment) {
    tx.visible.data_ack = true;
    tx.visible.data_nak_only = false;
  }
  if (role == FlitRole::Response) {
    tx.visible.response_ack = true;
    tx.visible.response_nak_only = false;
  }
}

void note_timeout(Transaction& tx, FlitRole role) {
  if (role == FlitRole::Request || role == FlitRole::StreamSegment) tx.visible.request_timeout = true;
  if (role == FlitRole::WriteData || role == FlitRole::StreamSegment) tx.visible.data_timeout = true;
  if (role == FlitRole::Response) tx.visible.response_timeout = true;
}

}  // namespace

UcieAdapter::UcieAdapter(sc_core::sc_module_name name, State state, int side)
    : sc_module(name), state_(std::move(state)), side_(side) {
  // @need-ids: SYSTEMC_PRC_001
  if (side_ != 0 && side_ != 1) SC_REPORT_FATAL(name, "adapter side must be 0 or 1");
  SC_THREAD(tx);
  SC_THREAD(rx);
  SC_THREAD(monitor);
}

namespace {

int logical_protocol_bytes(const Config& cfg, const Flit& flit) {
  const int header = std::max(0, cfg.format_bridge_header_bytes);
  if (flit.axis_segment || flit.role == FlitRole::StreamSegment) {
    return header + std::max(0, flit.valid_bytes);
  }
  if (flit.role == FlitRole::WriteData) return header + std::max(0, cfg.format_data_bytes);
  if (flit.role == FlitRole::Response) return header + std::max(0, cfg.format_response_bytes);
  return header + 16;
}

}  // namespace

void UcieAdapter::tx() {
  if (state_.cfg.aou08_basic) {
    tx_aou08();
    return;
  }
  if (state_.cfg.executable_flit_format) {
    tx_format();
    return;
  }
  while (true) {
    while (!transport->mainband_active()) sc_core::wait(link_control->status().state_ev);
    const auto epoch = link_control->status().epoch;
    Flit flit;
    bool from_ctrl = false;
    if (ctrl_q->try_pop(flit)) {
      from_ctrl = true;
    } else if (replay_q->try_pop(flit)) {
      flit.replay = true;
      // Replay-budget / reserved-bandwidth yield: if the protected guest has a
      // flit that may use a TX slot now, defer this interfering-guest replay.
      if (side_ == 0 && scheduling->is_interfering_guest(flit.guest_id) && scheduling->prefer_safety_now()) {
        Flit safety;
        if (send_q->try_pop_if(safety, [&](const Flit& f) {
              return scheduling->is_protected_guest(f.guest_id) && !scheduling->tx_slot_blocks(side_, f);
            })) {
          state_.resources.yield_events += 1;
          diagnostics->log(TraceLevel::Transactions, "replay_yield", "UCIe", lookup->find(flit.logical_id),
                           "interfering-guest replay deferred so the protected guest can use the shared TX slot");
          replay_q->push(flit);
          flit = safety;
          flit.replay = false;
          if (state_.tx_qos.reserved_safety_bandwidth) {
            state_.resources.reserved_slots_granted += 1;
            state_.reserved_countdown = 4;
          }
        }
      }
    } else {
      // Prefer a protected-guest flit when a TX QoS option asks for it.
      bool took = false;
      if (side_ == 0 && scheduling->prefer_safety_now()) {
        took = send_q->try_pop_if(flit, [&](const Flit& f) { return scheduling->is_protected_guest(f.guest_id); });
        if (took) {
          flit.replay = false;
          if (state_.tx_qos.reserved_safety_bandwidth) {
            state_.resources.reserved_slots_granted += 1;
            state_.reserved_countdown = 4;
          }
        }
      }
      if (!took) {
        Flit peek;
        if (send_q->try_peek(peek) && scheduling->tx_slot_blocks(side_, peek)) {
          const double wait_start = timing->now_ns();
          const WaitCause cause =
              state_.waits.watches(peek.guest_id)
                  ? state_.waits.slot_block_cause(link_control->status(), state_.resources, !state_.retry.empty())
                  : WaitCause::None;
          sc_core::wait(ack_ev_ | replay_q->data_event() | ctrl_q->data_event() | link_control->status().state_ev |
                        link_control->status().flushed);
          if (cause != WaitCause::None) state_.waits.record(*transactions[0], cause, wait_start, timing->now_ns());
          continue;
        }
        if (send_q->try_pop(flit)) {
          flit.replay = false;
          if (side_ == 0 && state_.reserved_countdown > 0) --state_.reserved_countdown;
        } else {
          sc_core::wait(ctrl_q->data_event() | replay_q->data_event() | send_q->data_event() |
                        link_control->status().state_ev);
          continue;
        }
      }
    }
    if (!transport->mainband_active() || link_control->status().epoch != epoch) continue;

    if (from_ctrl) {
      if (flit.role == FlitRole::Ack && faults->suppress_ack()) {
        diagnostics->log(TraceLevel::Transactions, "ack_loss", "UCIe", lookup->find(flit.logical_id),
                         "[MODEL] ACK withheld (delivery may already have occurred)");
        continue;
      }
      flit.link_epoch = link_control->status().wire_gen;
      flit.crc_ok = true;
      sc_core::wait(timing->cycles(1));
      if (link_control->status().wire_gen != flit.link_epoch) continue;
      if (flit.role != FlitRole::Ack && flit.role != FlitRole::Nak &&
          (side_ == 0 ? link_control->status().aou_a : link_control->status().aou_b) != AouState::Enabled)
        continue;
      wire->push(flit);
      continue;
    }

    if (!flit.replay) {
      if (flit.slot >= transactions->size()) continue;
      auto& tx = transactions->at(flit.slot);
      // Response flits may still be transmitted after local close so WDT-04
      // can observe and discard a late arrival. Requests/data stop once closed.
      const bool allow_late_response = flit.role == FlitRole::Response && remote_access->remote_may_continue(tx);
      if (tx.visible.classified && !allow_late_response) continue;
      // @need-ids: PROJECT_V05_CRD_001
      if (!state_.credit.try_acquire()) {
        observation->note(tx, Phase::WaitingForCredit, "AoU", "waiting for an AoU credit");
        const double credit_start = timing->now_ns();
        bool got = false;
        while (!(got = state_.credit.try_acquire())) {
          sc_core::wait(credit_ev_ | link_control->status().flushed | link_control->status().state_ev);
          if (link_control->status().epoch != epoch || (tx.visible.classified && !allow_late_response) ||
              !transport->mainband_active())
            break;
        }
        if (state_.waits.watches(tx.guest_id))
          state_.waits.record(*transactions[0], WaitCause::Credit, credit_start, timing->now_ns());
        if (!got) continue;
      }
      ++state_.credits_consumed;
      if (link_control->status().epoch != epoch || (tx.visible.classified && !allow_late_response) ||
          !transport->mainband_active())
        continue;
      // @need-ids: UCIE20_RTY_004
      while (static_cast<int>(state_.retry.size()) >= transport->max_unacked()) {
        diagnostics->log(TraceLevel::Full, "backpressure", "UCIe", &tx, "retry buffer is at the unacked cap");
        const double bp_start = timing->now_ns();
        sc_core::wait(ack_ev_ | link_control->status().flushed);
        if (state_.waits.watches(tx.guest_id))
          state_.waits.record(*transactions[0], WaitCause::Credit, bp_start, timing->now_ns());
        if (link_control->status().epoch != epoch || (tx.visible.classified && !allow_late_response)) break;
      }
      if (link_control->status().epoch != epoch || (tx.visible.classified && !allow_late_response)) continue;

      // Re-check slot occupancy after credit waits (another guest may have taken it).
      if (scheduling->tx_slot_blocks(side_, flit)) {
        const double wait_start = timing->now_ns();
        const WaitCause cause =
            state_.waits.watches(flit.guest_id)
                ? state_.waits.slot_block_cause(link_control->status(), state_.resources, !state_.retry.empty())
                : WaitCause::None;
        send_q->push(flit);
        state_.tx_peak = std::max(state_.tx_peak, send_q->size());
        diagnostics->sample("tx_" + std::to_string(side_), send_q->size());
        sc_core::wait(ack_ev_ | replay_q->data_event() | ctrl_q->data_event() | link_control->status().state_ev |
                      link_control->status().flushed);
        if (cause != WaitCause::None) state_.waits.record(*transactions[0], cause, wait_start, timing->now_ns());
        continue;
      }

      // @need-ids: UCIE20_RTY_003
      if (scheduling->uses_per_guest_seq() && flit.guest_id < 3) {
        flit.vc = static_cast<int>(flit.guest_id);
        flit.seq = link_control->sequence().next_seq_guest[side_][flit.vc];
        link_control->sequence().next_seq_guest[side_][flit.vc] =
            static_cast<std::uint8_t>(link_control->sequence().next_seq_guest[side_][flit.vc] + 1);
      } else {
        flit.vc = -1;
        flit.seq = link_control->sequence().next_seq[side_];
        link_control->sequence().next_seq[side_] =
            static_cast<std::uint8_t>(link_control->sequence().next_seq[side_] + 1);
      }
      flit.link_epoch = link_control->status().wire_gen;
      observation->note(tx, Phase::QueuedForLink, "UCIe", "queued for the link");
      if (flit.role == FlitRole::Request) {
        tx.visible.handed_to_ucie = true;
        observation->note(tx, Phase::Transmitting, "UCIe", "UCIe TX begins");
      } else if (flit.role == FlitRole::WriteData) {
        tx.visible.data_attempted = true;
        diagnostics->log(TraceLevel::Transactions, "wdata_tx", "UCIe", &tx, "write-data TX begins");
      } else if (flit.role == FlitRole::StreamSegment) {
        tx.visible.handed_to_ucie = true;
        tx.visible.data_attempted = true;
        observation->note(tx, Phase::Transmitting, "UCIe",
                          "UCIe TX AXIS segment beat=" + std::to_string(flit.beat_index));
      } else if (flit.role == FlitRole::Response) {
        observation->note(tx, Phase::ResponseTransmitting, "UCIe", "response TX");
      }
      if ((tx.visible.classified && !allow_late_response) || link_control->status().destructive ||
          link_control->status().epoch != epoch)
        continue;
      // @need-ids: UCIE20_NEG_003
      if (state_.cfg.retry_enabled) {
        if (!state_.retry.push(flit)) {
          diagnostics->internal_error("retry buffer push exceeded capacity");
          diagnostics->record_error("retry_buffer_full", &tx, "retry buffer push exceeded capacity");
          continue;
        }
        scheduling->acquire_tx_slot(side_, flit);
      }
      // When retry is disabled, flits are not retained; outstanding-slot
      // accounting is skipped so the TX path is limited only by FIFO/credits.
      state_.tx_peak = std::max(state_.tx_peak, send_q->size());
      diagnostics->sample("retry_" + std::to_string(side_), state_.retry.size());
      diagnostics->sample("tx_" + std::to_string(side_), send_q->size());
      diagnostics->sample("queue_guest_" + std::to_string(tx.guest_id), guest_q[tx.guest_id]->size());
    } else {
      flit.link_epoch = link_control->status().wire_gen;
      flit.crc_ok = true;
      flit.corrupt_bits = 0;
      flit.drop = false;
      flit.duplicate = false;
      if (side_ == 0 && scheduling->is_interfering_guest(flit.guest_id)) {
        ++state_.resources.interfering_replay_attempts;
        state_.resources.tx_slot_is_replay = true;
      }
      scheduling->acquire_tx_slot(side_, flit);
    }

    transport->apply_tx(flit);
    sc_core::wait(timing->serialization());
    if (link_control->status().epoch != epoch ||
        (side_ == 0 ? link_control->status().aou_a : link_control->status().aou_b) != AouState::Enabled)
      continue;
    if (flit.slot < transactions->size() && transactions->at(flit.slot).visible.classified && !flit.replay &&
        flit.role != FlitRole::Response) {
      continue;
    }
    if (!wire->push(flit)) continue;
    transport->arm_replay_deadline(side_, flit.seq);
  }
}

void UcieAdapter::rx() {
  while (true) {
    Flit flit;
    if (!arrive->pop(flit)) continue;
    // @need-ids: AOU08_ACT_005
    // Link-level ACK/NAK is not AoU traffic. Ignore protocol payload and
    // protocol credit returns in ERROR or DISABLED, including early halves.
    const auto aou = side_ == 0 ? link_control->status().aou_a : link_control->status().aou_b;
    if ((aou == AouState::Error || (aou == AouState::Disabled && !flit.aou08_payload)) &&
        flit.role != FlitRole::Ack && flit.role != FlitRole::Nak)
      continue;
    if (flit.link_epoch != link_control->status().wire_gen) continue;
    if (flit.aou08_payload) {
      if (!state_.cfg.aou08_basic) {
        diagnostics->internal_error("AoU Basic Profile payload received by an adapter in legacy mode");
        continue;
      }
      aou08::FdiReceiver fdi(state_.cfg.aou08_fdi_bytes);
      std::optional<aou08::Wire> assembled;
      for (unsigned offset = 0; offset < 256; offset += state_.cfg.aou08_fdi_bytes) {
        sc_core::wait(timing->cycles(1));
        const bool active = flit.link_epoch == link_control->status().wire_gen && aou08->transport_active();
        const bool last = offset + state_.cfg.aou08_fdi_bytes == 256;
        const bool cancel = last && !flit.crc_ok;
        aou08::Bytes beat(flit.aou08_wire.begin() + offset,
                          flit.aou08_wire.begin() + offset + state_.cfg.aou08_fdi_bytes);
        assembled = fdi.tick(beat, true, active, cancel);
        aou08->record_rx_beat(cancel);
        if (!active) break;
      }
      if (flit.link_epoch != link_control->status().wire_gen || !aou08->transport_active()) continue;
      if (flit.crc_ok && !assembled) throw std::runtime_error("incomplete FDI flit");
      if (assembled) flit.aou08_wire = *assembled;
    }

    // @need-ids: UCIE20_FDI_001
    if (flit.early_half) {
      // [SPEC] UCIe 2.0 §10.2.5: a latency-optimized flit may present a 128B
      // half before the other half's CRC is known. CRC0 failure is not
      // forwarded. This path does not consume a sequence number or an ACK;
      // the full flit still does.
      if (!flit.crc0_ok || flit.drop) continue;
      if (state_.cfg.format_crc_check_cycles > 0)
        sc_core::wait(timing->cycles(state_.cfg.format_crc_check_cycles));
      if (flit.link_epoch != link_control->status().wire_gen) continue;
      for (const auto& slice : flit.slices) {
        if (!slice.wholly_in_first_half || !slice.completes_logical) {
          if (slice.wholly_in_first_half) {
            if (auto* tx = lookup->find(slice.logical_id)) delivery->stamp_format_times(*tx, "rx_first");
          }
          continue;
        }
        if (auto* tx = lookup->find(slice.logical_id)) {
          delivery->stamp_format_times(*tx, "rx_first");
          delivery->stamp_format_times(*tx, "integrity");
        }
        deliver_slice(slice);
      }
      continue;
    }

    if (flit.role == FlitRole::CreditReturn) {
      state_.credit.on_return();
      credit_ev_.notify(sc_core::SC_ZERO_TIME);
      continue;
    }
    if (flit.role == FlitRole::Ack) {
      if (!state_.cfg.retry_enabled) {
        ack_ev_.notify(sc_core::SC_ZERO_TIME);
        continue;
      }
      if (auto stored = state_.retry.copy_seq(flit.seq)) {
        if (stored->slices.empty()) {
          if (auto* tx = lookup->find(stored->logical_id)) note_ack(*tx, stored->role);
        } else {
          for (const auto& slice : stored->slices) {
            if (auto* tx = lookup->find(slice.logical_id)) note_ack(*tx, slice.role);
          }
        }
        if (stored->replay) ++link_control->sequence().transparent_retries;
        const bool was_replay = stored->replay;
        state_.retry.ack(flit.seq);
        scheduling->release_tx_slot(side_, *stored, was_replay);
        link_control->sequence().streak[side_] = 0;
        ack_ev_.notify(sc_core::SC_ZERO_TIME);
      }
      continue;
    }
    if (flit.role == FlitRole::Nak) {
      if (state_.retry.mark_nak(flit.seq)) nak_ev_.notify(sc_core::SC_ZERO_TIME);
      continue;
    }

    // @need-ids: UCIE20_CRC_002
    // [SPEC] UCIe 2.0 §3.7: a CRC mismatch makes the flit invalid. Replay is
    // requested. The flit is not forwarded. One, two, and three bit errors are
    // detected. This model does not execute the CRC LFSR.
    // [REFERENCE-SLIDE] CRC may be disabled for the throughput-overhead experiment.
    // [MODEL] With multiple outstanding flits, NAK the expected sequence so the
    // transmitter can go-back-N rather than treating a later in-flight flit as
    // @need-ids: UCIE20_RTY_006
    // an uncorrectable sequence error.
    // @need-ids: UCIE20_CRC_002
    if (state_.cfg.crc_enabled && !flit.crc_ok) {
      if (flit.corrupt_bits > 0 && flit.corrupt_bits <= state_.cfg.crc_detection_bits) {
        transport->note_detection();
        // @need-ids: PROJECT_V05_CNT_001, PROJECT_V05_DD_003
        ++link_control->sequence().crc_failures;
      }
      auto* tx = lookup->find(flit.logical_id);
      diagnostics->record_error("crc_error", tx, "CRC mismatch; NAK requested");
      const int sender = 1 - side_;
      std::uint8_t expect = link_control->sequence().expected_seq[sender];
      if (flit.vc >= 0 && flit.vc < 3) expect = link_control->sequence().expected_seq_guest[sender][flit.vc];
      Flit nak;
      nak.role = FlitRole::Nak;
      nak.seq = expect;
      nak.logical_id = flit.logical_id;
      nak.slot = flit.slot;
      nak.link_epoch = link_control->status().wire_gen;
      ctrl_q->push(nak);
      continue;
    }

    sc_core::wait(timing->cycles(state_.cfg.buffer_cycles));
    if (flit.link_epoch != link_control->status().wire_gen ||
        (side_ == 0 ? link_control->status().aou_a : link_control->status().aou_b) == AouState::Error ||
        ((side_ == 0 ? link_control->status().aou_a : link_control->status().aou_b) == AouState::Disabled &&
         !flit.aou08_payload))
      continue;
    state_.rx_peak = std::max(state_.rx_peak, arrive->size());
    diagnostics->sample("rx_" + std::to_string(side_), arrive->size());

    if (transport->already_accepted(side_, flit)) {
      // [SPEC] UCIe 2.0 §3.8 duplicate suppression: a replay of an already
      // accepted sequence is acknowledged and not forwarded again.
      // @need-ids: PROJECT_V05_CNT_002, PCIE60_RTY_002
      ++link_control->sequence().transparent_retries;
      if (auto* tx = lookup->find(flit.logical_id)) {
        diagnostics->log(TraceLevel::Transactions, "duplicate_suppress", "UCIe", tx,
                         "duplicate " + std::string(to_string(flit.role)) + " suppressed");
      }
      Flit ack;
      ack.role = FlitRole::Ack;
      ack.seq = flit.seq;
      ack.logical_id = flit.logical_id;
      ack.slot = flit.slot;
      ack.link_epoch = link_control->status().wire_gen;
      ctrl_q->push(ack);
      continue;
    }

    const int sender = 1 - side_;
    std::uint8_t* expect = (flit.vc >= 0 && flit.vc < 3)
                               ? &link_control->sequence().expected_seq_guest[sender][flit.vc]
                               : &link_control->sequence().expected_seq[sender];
    if (flit.seq != *expect) {
      // [MODEL] Go-back-N receive: discard flits ahead of the expected sequence.
      // Do not emit an extra NAK here — the CRC/timeout path already requested
      // replay of *expect. Extra NAKs would inflate the retry streak.
      diagnostics->log(TraceLevel::Transactions, "sequence_discard", "UCIe", lookup->find(flit.logical_id),
                       "[MODEL] discard flit ahead of expected seq (awaiting go-back-N replay)");
      continue;
    }
    // @need-ids: UCIE20_RTY_003, PCIE60_RTY_001
    *expect = static_cast<std::uint8_t>(*expect + 1);
    transport->remember(side_, flit);
    link_control->sequence().streak[sender] = 0;

    if (flit.aou08_payload) {
      Flit ack;
      ack.role = FlitRole::Ack;
      ack.seq = flit.seq;
      ack.link_epoch = link_control->status().wire_gen;
      ctrl_q->push(ack);
      if (flit.link_epoch == link_control->status().wire_gen) aou08->receive(side_, flit.aou08_wire);
      continue;
    }
    if (flit.transport) {
      // A non-zero hold is downstream backpressure: ACK and the credit stay
      // outstanding together, and they are returned before the slice is
      // delivered so completion cannot race ahead of the credit return.
      // Hold zero keeps delivery before the ACK, which is the existing path.
      const bool hold = state_.cfg.format_credit_hold_ns > 0;
      if (hold) {
        const auto wire_gen = flit.link_epoch;
        sc_core::wait(sc_core::sc_time(state_.cfg.format_credit_hold_ns, sc_core::SC_NS),
                      link_control->status().flushed);
        if (link_control->status().wire_gen != wire_gen ||
            (side_ == 0 ? link_control->status().aou_a : link_control->status().aou_b) == AouState::Error ||
            ((side_ == 0 ? link_control->status().aou_a : link_control->status().aou_b) == AouState::Disabled &&
             !flit.aou08_payload))
          continue;
      }
      auto deliver_transport = [&]() {
        for (const auto& slice : flit.slices) {
          if (auto* stx = lookup->find(slice.logical_id)) {
            if (stx->t_rx_first_ns < 0) delivery->stamp_format_times(*stx, "rx_first");
            if (slice.completes_logical) delivery->stamp_format_times(*stx, "integrity");
          }
          if (slice.completes_logical) deliver_slice(slice);
        }
      };
      if (!hold) deliver_transport();
      Flit ack;
      ack.role = FlitRole::Ack;
      ack.seq = flit.seq;
      ack.logical_id = flit.logical_id;
      ack.slot = flit.slot;
      ack.link_epoch = link_control->status().wire_gen;
      ctrl_q->push(ack);
      transport->note_credit_freed(side_);
      if (const int n = transport->take_credit_update(side_)) {
        for (int i = 0; i < n; ++i) {
          Flit cred;
          cred.role = FlitRole::CreditReturn;
          cred.logical_id = flit.logical_id;
          cred.slot = flit.slot;
          cred.link_epoch = link_control->status().wire_gen;
          ctrl_q->push(cred);
        }
      }
      if (hold) deliver_transport();
      continue;
    }

    if (flit.slot >= transactions->size()) continue;
    auto& tx = transactions->at(flit.slot);

    if (side_ == 1 && flit.role == FlitRole::StreamSegment) {
      if (tx.visible.classified && !remote_access->remote_may_continue(tx)) continue;
      if (tx.t_remote_rx_ns < 0) {
        observation->note(tx, Phase::RemoteReceived, "UCIe", "remote endpoint receives AXIS segment");
      }
      delivery->accept_axis_segment(tx, flit);
    } else if (side_ == 1 && (flit.role == FlitRole::Request || flit.role == FlitRole::WriteData)) {
      // Remote may still accept a request even if the initiator later times out.
      if (tx.visible.classified && !remote_access->remote_may_continue(tx)) continue;
      if (tx.t_remote_rx_ns < 0) {
        observation->note(tx, Phase::RemoteReceived, "UCIe", "remote endpoint receives the request");
      }
      auto& part = reassembly->fragments(flit.slot);
      if (flit.role == FlitRole::Request) part.request = true;
      if (flit.role == FlitRole::WriteData) part.data = true;
      if (part.request && (!tx.is_write || part.data) && !part.queued) {
        part.queued = true;
        target_q->push(flit.slot);
      }
    } else if (side_ == 0 && flit.role == FlitRole::Response) {
      const auto disp = delivery->handle_incoming_response(tx, flit);
      if (disp != LateDisposition::Accept) {
        // Still ACK the flit for link credit/seq hygiene; do not complete AXI.
      } else if (tx.visible.classified) {
        // Already classified without local_closed path — refuse second completion.
        continue;
      } else {
        tx.visible.response_at_local_aou = true;
        observation->note(tx, Phase::ResponseReceived, "AoU", "response received by the initiating AoU");
        completion_q->push(flit.slot);
      }
    } else if (tx.visible.classified) {
      continue;
    }

    Flit ack;
    ack.role = FlitRole::Ack;
    ack.seq = flit.seq;
    ack.logical_id = flit.logical_id;
    ack.slot = flit.slot;
    ack.link_epoch = link_control->status().wire_gen;
    ctrl_q->push(ack);

    // [REFERENCE-SLIDE] Early credit return + credit update threshold.
    // Credits are freed when the RX path accepts the flit (early). Updates are
    // batched until threshold flits are freed.
    transport->note_credit_freed(side_);
    if (const int n = transport->take_credit_update(side_)) {
      for (int i = 0; i < n; ++i) {
        Flit cred;
        cred.role = FlitRole::CreditReturn;
        cred.logical_id = flit.logical_id;
        cred.slot = flit.slot;
        cred.link_epoch = link_control->status().wire_gen;
        ctrl_q->push(cred);
      }
    }
  }
}

void UcieAdapter::monitor() {
  while (true) {
    if (link_control->sequence().resend[side_] && link_control->status().state == LinkState::Active &&
        !link_control->status().busy) {
      link_control->sequence().resend[side_] = false;
      for (auto flit : state_.retry.snapshot()) {
        flit.replay = true;
        flit.crc_ok = true;
        flit.corrupt_bits = 0;
        flit.drop = false;
        replay_q->push(flit);
      }
    }
    if (state_.cfg.aou08_basic
            ? !aou08->transport_active()
            : (link_control->status().busy || link_control->status().state != LinkState::Active)) {
      sc_core::wait(link_control->status().idle_ev | link_control->status().state_ev);
      continue;
    }
    {
      auto replay_set = state_.retry.take_nak_replay();
      if (!replay_set.empty()) {
        Transaction* tx = lookup->find(replay_set.front().logical_id);
        if (tx && !tx->visible.classified) {
          note_nak(*tx, replay_set.front().role);
          ++tx->retry_count;
          ++tx->replay_count;
        }
        ++link_control->sequence().streak[side_];
        std::ostringstream text;
        text << "UCIe CRC failure on the " << to_string(replay_set.front().role)
             << " flit (1-bit corruption); go-back-N replay of " << replay_set.size() << " flit(s), streak "
             << link_control->sequence().streak[side_];
        diagnostics->log(TraceLevel::Transactions, "crc", "UCIe", tx, text.str());
        faults->on_retry(tx);
        // @need-ids: PROJECT_V05_DD_005, UCIE20_RTN_002
        if (link_control->sequence().streak[side_] >= state_.cfg.replay_limit) {
          diagnostics->log(TraceLevel::Transactions, "retry_threshold", "UCIe", tx, "Retry threshold exceeded");
          diagnostics->record_error("retry_exhaustion", tx, "Retry threshold exceeded; Retrain requested");
          // @need-ids: UCIE20_RTY_007
          // [SPEC] UCIe 2.0 §3.8: a condition that sends PCIe to Recovery makes
          // the adapter initiate Retrain. The integer limit is a parameter.
          requests->request(RecoveryCmd::Retrain);
          continue;
        }
        for (auto flit : replay_set) {
          flit.replay = true;
          flit.crc_ok = true;
          flit.corrupt_bits = 0;
          flit.drop = false;
          replay_q->push(flit);
        }
        diagnostics->record_error("retry", tx, "CRC NAK go-back-N replay scheduled");
        continue;
      }
    }
    // @need-ids: UCIE20_RTY_001
    if (auto expired = state_.retry.take_expired(timing->now_ns())) {
      Transaction* tx = lookup->find(expired->logical_id);
      if (tx && !tx->visible.classified) {
        note_timeout(*tx, expired->role);
        ++tx->retry_count;
        ++tx->replay_count;
        diagnostics->log(TraceLevel::Transactions, "replay_timeout", "UCIe", tx,
                         "[SPEC] replay timeout reached (REPLAY_TIMEOUT_FLIT_COUNT >= 375, UCIe 2.0 3.8)");
      } else if (tx && tx->visible.classified && !expired->aou08_payload) {
        // Entry already removed by take_expired; free slot accounting only.
        scheduling->release_tx_slot(side_, *expired, true);
        ack_ev_.notify(sc_core::SC_ZERO_TIME);
        continue;
      }
      ++link_control->sequence().streak[side_];
      if (link_control->sequence().streak[side_] >= state_.cfg.replay_limit) {
        diagnostics->log(TraceLevel::Transactions, "retry_threshold", "UCIe", tx, "Retry threshold exceeded");
        diagnostics->record_error("retry_exhaustion", tx, "Replay timeout exhaustion; Retrain requested");
        requests->request(RecoveryCmd::Retrain);
        continue;
      }
      expired->replay = true;
      expired->crc_ok = true;
      expired->corrupt_bits = 0;
      replay_q->push(*expired);
      continue;
    }
    sc_core::wait(sc_core::sc_time(1, sc_core::SC_US),
                  nak_ev_ | state_.timer_ev | link_control->status().state_ev | link_control->status().idle_ev);
  }
}

bool UcieAdapter::take_transport(Flit& out, std::uint64_t epoch) {
  // @need-ids: PROJECT_V05_DD_001, UCIE20_NEG_001
  // Format 6 is the negotiated streaming layout, and a rejected number falls back to it.
  const AcceptedGeometry geo = accepted_geometry(state_.cfg.format_number, state_.cfg.format_optional_bytes);
  FormatLayout layout = geo.layout;
  if (!geo.ok && !streaming_layout(state_.cfg.format_number, layout)) streaming_layout(6, layout);
  if (!packer_ready_) {
    packer_.rebind(layout);
    packer_ready_ = true;
  }
  if (!ready_.empty()) {
    out = ready_.front();
    ready_.pop_front();
    return true;
  }
  const bool dense = state_.cfg.format_mapping == "dense";
  Flit logical;
  bool popped = false;
  while (send_q->try_pop(logical)) {
    popped = true;
    if (logical.link_epoch != 0 && logical.link_epoch != link_control->status().wire_gen) continue;
    if (logical.slot < transactions->size()) delivery->stamp_format_times(transactions->at(logical.slot), "pack");
    const bool bridge_record = state_.cfg.format_bridge_encoding == "v05_axi4_mm_record_p2";
    const bool place = bridge_record || state_.cfg.format_optional_bytes == "zero";
    EncodedRecord record;
    int nbytes = 0;
    if (bridge_record) {
      EncodeRequest request;
      request.encoding = "v05_axi4_mm_record_p2";
      request.accepted_per_flit = layout.protocol_bytes;
      request.first_half_accepted = layout.first_half_protocol;
      if (logical.axis_segment || logical.role == FlitRole::StreamSegment) {
        request.application_bytes = std::max(0, logical.valid_bytes);
        request.carries_data = true;
      } else if (logical.role == FlitRole::WriteData) {
        request.application_bytes = std::max(0, state_.cfg.format_data_bytes);
        request.carries_data = true;
      } else if (logical.role == FlitRole::Response) {
        request.application_bytes = std::max(0, state_.cfg.format_response_bytes);
        request.carries_data = false;
      } else {
        request.application_bytes = 0;
        request.carries_data = false;
      }
      record = encode_record(request);
      nbytes = static_cast<int>(record.stream.size());
      if (nbytes < 1) nbytes = 1;
      state_.format_stats.format_metadata_bytes += record.metadata_bytes;
    } else {
      nbytes = logical_protocol_bytes(state_.cfg, logical);
    }
    auto plans = dense ? packer_.append(logical, nbytes) : pack_separate(logical, nbytes, layout);
    for (auto& plan : plans) {
      if (place && !dense) {
        place_slices_on_flit(plan, geo);
        if (bridge_record) {
          for (auto& slice : plan.slices) {
            slice.application_bytes =
                application_bytes_in_encoded_slice(record, slice.message_offset, slice.proto_bytes);
          }
        }
      }
      const auto audit = audit_plan(plan, layout);
      if (!audit.ok) diagnostics->internal_error(std::string("format audit: ") + audit.reason);
      ready_.push_back(flit_from_plan(plan, layout.number));
      state_.format_stats.format_protocol_bytes += plan.protocol_used;
      state_.format_stats.format_pad_bytes += plan.pad_bytes;
      state_.format_stats.format_optional_ignored_bytes += plan.optional_ignored_bytes;
    }
    if (!dense) break;
    (void)epoch;
  }
  if (dense && packer_.pending()) {
    const bool open = packer_.holds_open_stream();
    bool due = !open;
    if (open && state_.cfg.format_flush_ns > 0) {
      if (packer_hold_since_ns_ < 0) packer_hold_since_ns_ = timing->now_ns();
      if (timing->now_ns() + 1e-9 >= packer_hold_since_ns_ + state_.cfg.format_flush_ns) due = true;
    }
    if (due && popped) {
      // A non-stream group is flushed only after the queue drain above, so
      // request and data pushed in the same AoU turn share a flit when they fit.
    }
    if (due) {
      for (const auto& plan : packer_.flush()) {
        ready_.push_back(flit_from_plan(plan, layout.number));
        state_.format_stats.format_protocol_bytes += plan.protocol_used;
        state_.format_stats.format_pad_bytes += plan.pad_bytes;
        state_.format_stats.format_optional_ignored_bytes += plan.optional_ignored_bytes;
      }
      packer_hold_since_ns_ = -1;
    }
  }
  if (ready_.empty()) return false;
  out = ready_.front();
  ready_.pop_front();
  return true;
}

void UcieAdapter::transmit_transport(Flit flit, bool replay, std::uint64_t epoch) {
  if (!replay) {
    bool response = flit.role == FlitRole::Response;
    for (const auto& slice : flit.slices) {
      if (slice.role == FlitRole::Response) response = true;
    }
    bool closed = false;
    if (flit.slot < transactions->size() && !response) {
      auto& tx = transactions->at(flit.slot);
      if (tx.visible.classified && !remote_access->remote_may_continue(tx)) closed = true;
    }
    if (closed) return;
    // @need-ids: PROJECT_V05_CRD_001
    if (!state_.credit.try_acquire()) {
      const double stalled = timing->now_ns();
      ready_.push_front(flit);
      sc_core::wait(credit_ev_ | link_control->status().flushed | link_control->status().state_ev);
      delivery->add_format_stall(side_, "credit", stalled);
      return;
    }
    ++state_.credits_consumed;
    delivery->note_format_occupancy(side_);
    // A credit is paired with a retained flit. Putting the flit back, or
    // dropping it after a flush reinitialized the pool, must not leave the
    // acquire counted. Releasing after reinit would create a credit.
    auto release_unretained = [&]() {
      if (link_control->status().epoch != epoch) return;
      state_.credit.on_return();
      if (state_.credits_consumed > 0) --state_.credits_consumed;
      credit_ev_.notify(sc_core::SC_ZERO_TIME);
    };
    // @need-ids: UCIE20_RTY_004
    while (static_cast<int>(state_.retry.size()) >= transport->max_unacked()) {
      const double stalled = timing->now_ns();
      release_unretained();
      ready_.push_front(flit);
      sc_core::wait(ack_ev_ | replay_q->data_event() | link_control->status().flushed);
      delivery->add_format_stall(side_, "retry_cap", stalled);
      return;
    }
    if (link_control->status().epoch != epoch || !transport->mainband_active()) {
      release_unretained();
      return;
    }
    // @need-ids: UCIE20_RTY_003
    if (scheduling->uses_per_guest_seq() && flit.guest_id < 3) {
      flit.vc = static_cast<int>(flit.guest_id);
      flit.seq = link_control->sequence().next_seq_guest[side_][flit.vc];
      link_control->sequence().next_seq_guest[side_][flit.vc] =
          static_cast<std::uint8_t>(link_control->sequence().next_seq_guest[side_][flit.vc] + 1);
    } else {
      flit.vc = -1;
      flit.seq = link_control->sequence().next_seq[side_];
      link_control->sequence().next_seq[side_] =
          static_cast<std::uint8_t>(link_control->sequence().next_seq[side_] + 1);
    }
    flit.link_epoch = link_control->status().wire_gen;
    for (const auto& slice : flit.slices) {
      if (slice.slot >= transactions->size()) continue;
      auto& tx = transactions->at(slice.slot);
      ++tx.transport_flits;
      delivery->stamp_format_times(tx, "tx_start");
      if (slice.role == FlitRole::Request || slice.role == FlitRole::StreamSegment) {
        tx.visible.handed_to_ucie = true;
        if (slice.role == FlitRole::StreamSegment) tx.visible.data_attempted = true;
        std::ostringstream began;
        began << "format transport TX begins ";
        if (state_.cfg.axi_bridge.enabled && tx.axi_bridge.attempt_index >= 0) {
          began << "v05_logical=" << tx.axi_bridge.logical << " v05_attempt=" << tx.axi_bridge.attempt_index
                << " attempt_generation=" << tx.axi_bridge.attempt_generation
                << " bridge_generation=" << tx.bridge.generation << " axi_id=" << tx.axi_id
                << " sysc_id=" << tx.logical_id;
        } else {
          began << "logical_op=" << tx.axi5.logical_op_id << " attempt_index=" << tx.axi5.transfer_attempt
                << " generation=" << tx.bridge.generation;
        }
        observation->note(tx, Phase::Transmitting, "UCIe", began.str());
      } else if (slice.role == FlitRole::WriteData) {
        tx.visible.data_attempted = true;
      } else if (slice.role == FlitRole::Response && tx.t_response_tx_ns < 0) {
        std::ostringstream began;
        began << "format response TX begins ";
        if (state_.cfg.axi_bridge.enabled && tx.axi_bridge.attempt_index >= 0) {
          began << "v05_logical=" << tx.axi_bridge.logical << " v05_attempt=" << tx.axi_bridge.attempt_index
                << " attempt_generation=" << tx.axi_bridge.attempt_generation
                << " bridge_generation=" << tx.bridge.generation << " axi_id=" << tx.axi_id
                << " sysc_id=" << tx.logical_id;
        } else {
          began << "logical_op=" << tx.axi5.logical_op_id << " attempt_index=" << tx.axi5.transfer_attempt
                << " generation=" << tx.bridge.generation;
        }
        observation->note(tx, Phase::ResponseTransmitting, "UCIe", began.str());
      }
    }
    if (state_.cfg.retry_enabled) {
      if (!state_.retry.push(flit)) {
        diagnostics->internal_error("retry buffer push exceeded capacity");
        if (link_control->status().epoch == epoch) {
          state_.credit.on_return();
          if (state_.credits_consumed > 0) --state_.credits_consumed;
          credit_ev_.notify(sc_core::SC_ZERO_TIME);
        }
        return;
      }
      scheduling->acquire_tx_slot(side_, flit);
      delivery->note_format_occupancy(side_);
    }
  } else {
    flit.link_epoch = link_control->status().wire_gen;
    // @need-ids: UCIE20_CRC_003
    flit.crc_ok = true;
    flit.crc0_ok = true;
    flit.crc1_ok = true;
    flit.corrupt_bits = 0;
    flit.drop = false;
    flit.duplicate = false;
    scheduling->acquire_tx_slot(side_, flit);
  }

  transport->apply_tx(flit);
  ++state_.format_stats.format_flits_sent;
  const double scale = link_control->status().rate_scale;
  // @need-ids: PROJECT_V05_PHY_001, PROJECT_V08_IDO_007
  // Serialization uses the configured raw rate, 32 GT/s unless the profile overrides it.
  const long long half_ps = wire_time_ps(128, state_.cfg.format_link_width, state_.cfg.format_speed_gts);
  const auto half = sc_core::sc_time(static_cast<double>(half_ps) * scale, sc_core::SC_PS);
  sc_core::wait(half);
  if (link_control->status().epoch != epoch ||
      (side_ == 0 ? link_control->status().aou_a : link_control->status().aou_b) != AouState::Enabled)
    return;
  for (const auto& slice : flit.slices) {
    if (slice.slot < transactions->size()) delivery->stamp_format_times(transactions->at(slice.slot), "tx_half");
  }
  // @need-ids: UCIE20_FDI_001
  const bool half_delivery = state_.cfg.format_delivery == "half";
  if (half_delivery && flit.crc0_ok && !flit.drop) {
    bool any = false;
    for (const auto& slice : flit.slices) {
      if (slice.wholly_in_first_half && slice.completes_logical) any = true;
    }
    if (any) {
      Flit early = flit;
      early.early_half = true;
      early.duplicate = false;
      early.drop = false;
      early.replay = replay;
      wire->push(early);
    }
  }
  sc_core::wait(half);
  if (link_control->status().epoch != epoch ||
      (side_ == 0 ? link_control->status().aou_a : link_control->status().aou_b) != AouState::Enabled)
    return;
  for (const auto& slice : flit.slices) {
    if (slice.slot < transactions->size()) delivery->stamp_format_times(transactions->at(slice.slot), "tx_finish");
  }
  flit.early_half = false;
  if (!wire->push(flit)) return;
  transport->arm_replay_deadline(side_, flit.seq);
}

void UcieAdapter::tx_format() {
  while (true) {
    while (!transport->mainband_active()) sc_core::wait(link_control->status().state_ev);
    const auto epoch = link_control->status().epoch;
    Flit flit;
    bool from_ctrl = false;
    bool from_replay = false;
    if (ctrl_q->try_pop(flit)) {
      from_ctrl = true;
    } else if (replay_q->try_pop(flit)) {
      from_replay = true;
      flit.replay = true;
    } else if (!take_transport(flit, epoch)) {
      if (state_.cfg.format_mapping == "dense" && packer_.pending() && state_.cfg.format_flush_ns > 0) {
        sc_core::wait(sc_core::sc_time(state_.cfg.format_flush_ns, sc_core::SC_NS),
                      send_q->data_event() | replay_q->data_event() | ctrl_q->data_event() |
                          link_control->status().state_ev | link_control->status().flushed);
      } else {
        sc_core::wait(send_q->data_event() | replay_q->data_event() | ctrl_q->data_event() |
                      link_control->status().state_ev | link_control->status().flushed);
      }
      continue;
    }
    if (!transport->mainband_active() || link_control->status().epoch != epoch) continue;
    if (from_ctrl) {
      if (flit.role == FlitRole::Ack && faults->suppress_ack()) {
        diagnostics->log(TraceLevel::Transactions, "ack_loss", "UCIe", lookup->find(flit.logical_id),
                         "[MODEL] ACK withheld (delivery may already have occurred)");
        continue;
      }
      flit.link_epoch = link_control->status().wire_gen;
      flit.crc_ok = true;
      sc_core::wait(timing->cycles(1));
      if (link_control->status().wire_gen != flit.link_epoch) continue;
      if (flit.role != FlitRole::Ack && flit.role != FlitRole::Nak &&
          (side_ == 0 ? link_control->status().aou_a : link_control->status().aou_b) != AouState::Enabled)
        continue;
      wire->push(flit);
      continue;
    }
    // A replay is the flit that already holds the in-flight slot. Blocking it
    // on that slot prevents the retransmission the slot is waiting for.
    if (!from_replay && scheduling->tx_slot_blocks(side_, flit)) {
      const double stalled = timing->now_ns();
      ready_.push_front(flit);
      sc_core::wait(ack_ev_ | replay_q->data_event() | link_control->status().state_ev |
                    link_control->status().flushed);
      // With the single-inflight slot off, this wait is the unacked/retry cap.
      const char* why = state_.cfg.single_inflight_slot ? "tx_slot" : "retry_cap";
      delivery->add_format_stall(side_, why, stalled);
      continue;
    }
    transmit_transport(flit, from_replay, epoch);
  }
}

void UcieAdapter::deliver_slice(const ProtoSlice& slice) {
  // Re-check after CRC/receive-buffer/credit-hold waits, not just queue pop.
  // @need-ids: AOU08_ACT_005
  const auto aou = side_ == 0 ? link_control->status().aou_a : link_control->status().aou_b;
  if (aou == AouState::Error || aou == AouState::Disabled) return;
  // @need-ids: UCIE20_FDI_001
  if (!delivery->claim_slice(slice)) return;
  if (slice.slot >= transactions->size()) return;
  auto& tx = transactions->at(slice.slot);
  if (tx.visible.classified && !remote_access->remote_may_continue(tx) && slice.role != FlitRole::Response) return;
  Flit flit;
  flit.logical_id = slice.logical_id;
  flit.slot = slice.slot;
  flit.guest_id = slice.guest_id;
  flit.axi_id = slice.axi_id;
  flit.role = slice.role;
  flit.beat_index = slice.beat_index;
  flit.axis_segment = slice.axis_segment;
  flit.tlast = slice.tlast;
  flit.tkeep = slice.tkeep;
  flit.tid = slice.tid;
  flit.tdest = slice.tdest;
  flit.tuser = slice.tuser;
  flit.tdata = slice.tdata;
  flit.valid_bytes = slice.valid_bytes;
  flit.packet_op_id = slice.packet_op_id;
  flit.bridge_token = slice.bridge_token;
  flit.bridge_generation = slice.bridge_generation;
  flit.resp = slice.resp;
  flit.parity_error = slice.parity_error;
  flit.completes_logical = slice.completes_logical;
  if (slice.parity_error && slice.beat_index >= 0 && slice.beat_index < static_cast<int>(tx.axis.offers.size())) {
    tx.axis.offers[static_cast<std::size_t>(slice.beat_index)].parity_error = true;
    tx.axis.parity_error = true;
  }
  delivery->stamp_format_times(tx, "deliver");
  if (side_ == 1 && (flit.axis_segment || flit.role == FlitRole::StreamSegment)) {
    if (tx.t_remote_rx_ns < 0) {
      observation->note(tx, Phase::RemoteReceived, "UCIe", "remote endpoint receives AXIS segment");
    }
    delivery->accept_axis_segment(tx, flit);
    return;
  }
  if (side_ == 1 && (flit.role == FlitRole::Request || flit.role == FlitRole::WriteData)) {
    if (tx.t_remote_rx_ns < 0) {
      observation->note(tx, Phase::RemoteReceived, "UCIe", "remote endpoint receives the request");
    }
    auto& part = reassembly->fragments(flit.slot);
    if (flit.role == FlitRole::Request) part.request = true;
    if (flit.role == FlitRole::WriteData && slice.completes_logical) part.data = true;
    if (part.request && (!tx.is_write || part.data) && !part.queued) {
      part.queued = true;
      target_q->push(flit.slot);
    }
    return;
  }
  if (side_ == 0 && flit.role == FlitRole::Response) {
    const auto disp = delivery->handle_incoming_response(tx, flit);
    if (disp != LateDisposition::Accept || tx.visible.classified) return;
    tx.visible.response_at_local_aou = true;
    observation->note(tx, Phase::ResponseReceived, "AoU", "response received by the initiating AoU");
    completion_q->push(flit.slot);
  }
}

}  // namespace ucie

namespace ucie {
void UcieAdapter::tx_aou08() {
  while (true) {
    while (!aou08->transport_active()) sc_core::wait(link_control->status().state_ev | aou08->changed_event());
    const auto epoch = link_control->status().epoch;
    Flit f;
    bool control = ctrl_q->try_pop(f);
    bool replay = !control && replay_q->try_pop(f);
    if (!control && !replay) {
      // Check retention capacity before taking bytes out of the AoU engine.
      // AoU granules were consumed once when packed, never on UCIe replay.
      if (static_cast<int>(state_.retry.size()) >= transport->max_unacked()) {
        sc_core::wait(ack_ev_ | ctrl_q->data_event() | replay_q->data_event() | link_control->status().state_ev |
                      link_control->status().flushed);
        continue;
      }
      if (!aou08->next(side_, f)) {
        sc_core::wait(aou08->changed_event() | ctrl_q->data_event() | replay_q->data_event() |
                      link_control->status().state_ev | link_control->status().flushed);
        continue;
      }
      f.seq = link_control->sequence().next_seq[side_]++;
      f.link_epoch = link_control->status().wire_gen;
      if (!state_.retry.push(f)) throw std::runtime_error("AoU retry capacity invariant");
      for (const auto& s : f.slices) {
        auto& tx = transactions->at(s.slot);
        ++tx.transport_flits;
        if (s.role == FlitRole::Request) {
          tx.visible.handed_to_ucie = true;
          observation->note(tx, Phase::Transmitting, "UCIe", "AoU Format 6 request TX");
        } else if (s.role == FlitRole::WriteData)
          tx.visible.data_attempted = true;
        else
          observation->note(tx, Phase::ResponseTransmitting, "UCIe", "AoU Format 6 response TX");
      }
    }
    f.link_epoch = link_control->status().wire_gen;
    if (control) {
      if (f.role == FlitRole::CreditReturn) throw std::runtime_error("legacy credit on AoU path");
      if (f.role == FlitRole::Ack && faults->suppress_ack()) {
        continue;
      }
      sc_core::wait(timing->cycles(1));
    } else {
      f.replay = replay;
      f.crc_ok = true;
      f.drop = false;
      f.duplicate = false;
      f.corrupt_bits = 0;
      // lp_valid/lp_irdy are held with stable bytes while pl_trdy is low.
      for (unsigned offset = 0; offset < 256; offset += state_.cfg.aou08_fdi_bytes) {
        sc_core::wait(timing->cycles(1 + state_.cfg.aou08_fdi_stall_cycles));
        if (epoch != link_control->status().epoch || !aou08->transport_active()) break;
        aou08->record_tx_beat();
      }
      if (epoch != link_control->status().epoch || !aou08->transport_active()) continue;
      transport->apply_tx(f);
      aou08->record_frame();
      ++state_.format_stats.format_flits_sent;
      sc_core::wait(sc_core::sc_time(
          static_cast<double>(wire_time_ps(256, state_.cfg.format_link_width, state_.cfg.format_speed_gts)) *
              link_control->status().rate_scale,
          sc_core::SC_PS));
    }
    if (epoch != link_control->status().epoch || !aou08->transport_active()) continue;
    if (!control) aou08->record_wire(timing->now_ns(), side_, f);
    if (wire->push(f) && !control) transport->arm_replay_deadline(side_, f.seq);
  }
}
}  // namespace ucie
