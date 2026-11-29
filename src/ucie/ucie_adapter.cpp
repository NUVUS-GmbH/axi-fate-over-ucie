#include "sim/modules.hpp"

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

UcieAdapter::UcieAdapter(sc_core::sc_module_name name, World& world, int side)
    : sc_module(name), w_(world), side_(side) {
  // @need-ids: SYSTEMC_PRC_001
  SC_THREAD(tx);
  SC_THREAD(rx);
  SC_THREAD(monitor);
}

namespace {

int logical_protocol_bytes(const World& w, const Flit& flit) {
  const int header = std::max(0, w.cfg.format_bridge_header_bytes);
  if (flit.axis_segment || flit.role == FlitRole::StreamSegment) {
    return header + std::max(0, flit.valid_bytes);
  }
  if (flit.role == FlitRole::WriteData) return header + std::max(0, w.cfg.format_data_bytes);
  if (flit.role == FlitRole::Response) return header + std::max(0, w.cfg.format_response_bytes);
  return header + 16;
}

}  // namespace

void UcieAdapter::tx() {
  if (w_.cfg.aou08_basic) { tx_aou08(); return; }
  if (w_.cfg.executable_flit_format) {
    tx_format();
    return;
  }
  while (true) {
    while (!w_.mainband_active()) sc_core::wait(w_.link.state_ev);
    const auto epoch = w_.link.epoch;
    Flit flit;
    bool from_ctrl = false;
    if (w_.ctrl_q[side_].try_pop(flit)) {
      from_ctrl = true;
    } else if (w_.replay_q[side_].try_pop(flit)) {
      flit.replay = true;
      // Replay-budget / reserved-bandwidth yield: if the protected guest has a
      // flit that may use a TX slot now, defer this interfering-guest replay.
      if (side_ == 0 && w_.is_interfering_guest(flit.guest_id) && w_.prefer_safety_now()) {
        Flit safety;
        if (w_.send_q[side_].try_pop_if(safety, [&](const Flit& f) {
              return w_.is_protected_guest(f.guest_id) && !w_.tx_slot_blocks(side_, f);
            })) {
          w_.resources.yield_events += 1;
          w_.log(TraceLevel::Transactions, "replay_yield", "UCIe", w_.find(flit.logical_id),
                 "interfering-guest replay deferred so the protected guest can use the shared TX slot");
          w_.replay_q[side_].push(flit);
          flit = safety;
          flit.replay = false;
          if (w_.run.tx_qos.reserved_safety_bandwidth) {
            w_.resources.reserved_slots_granted += 1;
            w_.reserved_countdown = 4;
          }
        }
      }
    } else {
      // Prefer a protected-guest flit when a TX QoS option asks for it.
      bool took = false;
      if (side_ == 0 && w_.prefer_safety_now()) {
        took = w_.send_q[side_].try_pop_if(flit, [&](const Flit& f) { return w_.is_protected_guest(f.guest_id); });
        if (took) {
          flit.replay = false;
          if (w_.run.tx_qos.reserved_safety_bandwidth) {
            w_.resources.reserved_slots_granted += 1;
            w_.reserved_countdown = 4;
          }
        }
      }
      if (!took) {
        Flit peek;
        if (w_.send_q[side_].try_peek(peek) && w_.tx_slot_blocks(side_, peek)) {
          const double wait_start = w_.now_ns();
          const WaitCause cause =
              w_.waits.watches(peek.guest_id) ? w_.waits.slot_block_cause(w_, side_) : WaitCause::None;
          sc_core::wait(w_.ack_ev[side_] | w_.replay_q[side_].data_event() | w_.ctrl_q[side_].data_event() |
                        w_.link.state_ev | w_.link.flushed);
          if (cause != WaitCause::None) w_.waits.record(w_.txns, cause, wait_start, w_.now_ns());
          continue;
        }
        if (w_.send_q[side_].try_pop(flit)) {
          flit.replay = false;
          if (side_ == 0 && w_.reserved_countdown > 0) --w_.reserved_countdown;
        } else {
          sc_core::wait(w_.ctrl_q[side_].data_event() | w_.replay_q[side_].data_event() |
                        w_.send_q[side_].data_event() | w_.link.state_ev);
          continue;
        }
      }
    }
    if (!w_.mainband_active() || w_.link.epoch != epoch) continue;

    if (from_ctrl) {
      if (w_.arm.suppress_ack && flit.role == FlitRole::Ack) {
        if (!w_.arm.persistent) w_.arm.suppress_ack = false;
        w_.log(TraceLevel::Transactions, "ack_loss", "UCIe", w_.find(flit.logical_id),
               "[MODEL] ACK withheld (delivery may already have occurred)");
        continue;
      }
      flit.link_epoch = w_.link.wire_gen;
      flit.crc_ok = true;
      sc_core::wait(w_.cycles(1));
      if (w_.link.wire_gen != flit.link_epoch) continue;
      if (flit.role != FlitRole::Ack && flit.role != FlitRole::Nak &&
          (side_ == 0 ? w_.link.aou_a : w_.link.aou_b) != AouState::Enabled) continue;
      w_.wire[side_].push(flit);
      continue;
    }

    if (!flit.replay) {
      if (flit.slot >= w_.txns.size()) continue;
      auto& tx = w_.slot(flit.slot);
      // Response flits may still be transmitted after local close so WDT-04
      // can observe and discard a late arrival. Requests/data stop once closed.
      const bool allow_late_response =
          flit.role == FlitRole::Response && w_.remote_may_continue(tx);
      if (tx.visible.classified && !allow_late_response) continue;
      // @need-ids: PROJECT_V05_CRD_001
      if (!w_.credit[side_].try_acquire()) {
        w_.note(tx, Phase::WaitingForCredit, "AoU", "waiting for an AoU credit");
        const double credit_start = w_.now_ns();
        bool got = false;
        while (!(got = w_.credit[side_].try_acquire())) {
          sc_core::wait(w_.credit_ev[side_] | w_.link.flushed | w_.link.state_ev);
          if (w_.link.epoch != epoch || (tx.visible.classified && !allow_late_response) ||
              !w_.mainband_active())
            break;
        }
        if (w_.waits.watches(tx.guest_id)) w_.waits.record(w_.txns, WaitCause::Credit, credit_start, w_.now_ns());
        if (!got) continue;
      }
      ++w_.credits_consumed[side_];
      if (w_.link.epoch != epoch || (tx.visible.classified && !allow_late_response) ||
          !w_.mainband_active())
        continue;
      // @need-ids: UCIE20_RTY_004
      while (static_cast<int>(w_.retry[side_].size()) >= w_.max_unacked()) {
        w_.log(TraceLevel::Full, "backpressure", "UCIe", &tx, "retry buffer is at the unacked cap");
        const double bp_start = w_.now_ns();
        sc_core::wait(w_.ack_ev[side_] | w_.link.flushed);
        if (w_.waits.watches(tx.guest_id)) w_.waits.record(w_.txns, WaitCause::Credit, bp_start, w_.now_ns());
        if (w_.link.epoch != epoch || (tx.visible.classified && !allow_late_response)) break;
      }
      if (w_.link.epoch != epoch || (tx.visible.classified && !allow_late_response)) continue;

      // Re-check slot occupancy after credit waits (another guest may have taken it).
      if (w_.tx_slot_blocks(side_, flit)) {
        const double wait_start = w_.now_ns();
        const WaitCause cause =
            w_.waits.watches(flit.guest_id) ? w_.waits.slot_block_cause(w_, side_) : WaitCause::None;
        w_.send_q[side_].push(flit);
        w_.tx_peak[side_] = std::max(w_.tx_peak[side_], w_.send_q[side_].size());
        w_.sample("tx_" + std::to_string(side_), w_.send_q[side_].size());
        sc_core::wait(w_.ack_ev[side_] | w_.replay_q[side_].data_event() | w_.ctrl_q[side_].data_event() |
                      w_.link.state_ev | w_.link.flushed);
        if (cause != WaitCause::None) w_.waits.record(w_.txns, cause, wait_start, w_.now_ns());
        continue;
      }

      // @need-ids: UCIE20_RTY_003
      if (w_.uses_per_guest_seq() && flit.guest_id < 3) {
        flit.vc = static_cast<int>(flit.guest_id);
        flit.seq = w_.link.next_seq_guest[side_][flit.vc];
        w_.link.next_seq_guest[side_][flit.vc] =
            static_cast<std::uint8_t>(w_.link.next_seq_guest[side_][flit.vc] + 1);
      } else {
        flit.vc = -1;
        flit.seq = w_.link.next_seq[side_];
        w_.link.next_seq[side_] = static_cast<std::uint8_t>(w_.link.next_seq[side_] + 1);
      }
      flit.link_epoch = w_.link.wire_gen;
      w_.note(tx, Phase::QueuedForLink, "UCIe", "queued for the link");
      if (flit.role == FlitRole::Request) {
        tx.visible.handed_to_ucie = true;
        w_.note(tx, Phase::Transmitting, "UCIe", "UCIe TX begins");
      } else if (flit.role == FlitRole::WriteData) {
        tx.visible.data_attempted = true;
        w_.log(TraceLevel::Transactions, "wdata_tx", "UCIe", &tx, "write-data TX begins");
      } else if (flit.role == FlitRole::StreamSegment) {
        tx.visible.handed_to_ucie = true;
        tx.visible.data_attempted = true;
        w_.note(tx, Phase::Transmitting, "UCIe",
                "UCIe TX AXIS segment beat=" + std::to_string(flit.beat_index));
      } else if (flit.role == FlitRole::Response) {
        w_.note(tx, Phase::ResponseTransmitting, "UCIe", "response TX");
      }
      if ((tx.visible.classified && !allow_late_response) || w_.link.destructive ||
          w_.link.epoch != epoch)
        continue;
      // @need-ids: UCIE20_NEG_003
      if (w_.cfg.retry_enabled) {
        if (!w_.retry[side_].push(flit)) {
          w_.internal_errors.push_back("retry buffer push exceeded capacity");
          w_.record_error("retry_buffer_full", &tx, "retry buffer push exceeded capacity");
          continue;
        }
        w_.acquire_tx_slot(side_, flit);
      }
      // When retry is disabled, flits are not retained; outstanding-slot
      // accounting is skipped so the TX path is limited only by FIFO/credits.
      w_.tx_peak[side_] = std::max(w_.tx_peak[side_], w_.send_q[side_].size());
      w_.sample("retry_" + std::to_string(side_), w_.retry[side_].size());
      w_.sample("tx_" + std::to_string(side_), w_.send_q[side_].size());
      w_.sample("queue_guest_" + std::to_string(tx.guest_id), w_.guest_q[tx.guest_id].size());
    } else {
      flit.link_epoch = w_.link.wire_gen;
      flit.crc_ok = true;
      flit.corrupt_bits = 0;
      flit.drop = false;
      flit.duplicate = false;
      if (side_ == 0 && w_.is_interfering_guest(flit.guest_id)) {
        ++w_.resources.interfering_replay_attempts;
        w_.resources.tx_slot_is_replay = true;
      }
      w_.acquire_tx_slot(side_, flit);
    }

    w_.apply_tx(flit);
    sc_core::wait(w_.serialization());
    if (w_.link.epoch != epoch ||
        (side_ == 0 ? w_.link.aou_a : w_.link.aou_b) != AouState::Enabled) continue;
    if (flit.slot < w_.txns.size() && w_.slot(flit.slot).visible.classified && !flit.replay &&
        flit.role != FlitRole::Response) {
      continue;
    }
    if (!w_.wire[side_].push(flit)) continue;
    w_.arm_replay_deadline(side_, flit.seq);
  }
}

void UcieAdapter::rx() {
  while (true) {
    Flit flit;
    if (!w_.arrive[side_].pop(flit)) continue;
    // @need-ids: AOU08_ACT_005
    // Link-level ACK/NAK is not AoU traffic. Ignore protocol payload and
    // protocol credit returns in ERROR or DISABLED, including early halves.
    const auto aou = side_ == 0 ? w_.link.aou_a : w_.link.aou_b;
    if ((aou == AouState::Error || (aou == AouState::Disabled && !flit.aou08_payload)) &&
        flit.role != FlitRole::Ack && flit.role != FlitRole::Nak) continue;
    if (flit.link_epoch != w_.link.wire_gen) continue;
    if (flit.aou08_payload) {
      aou08::FdiReceiver fdi(w_.cfg.aou08_fdi_bytes);
      std::optional<aou08::Wire> assembled;
      for (unsigned offset=0;offset<256;offset+=w_.cfg.aou08_fdi_bytes) {
        sc_core::wait(w_.cycles(1));
        const bool active=flit.link_epoch==w_.link.wire_gen && w_.aou08.transport_active();
        const bool last=offset+w_.cfg.aou08_fdi_bytes==256;
        const bool cancel=last && !flit.crc_ok;
        aou08::Bytes beat(flit.aou08_wire.begin()+offset,flit.aou08_wire.begin()+offset+w_.cfg.aou08_fdi_bytes);
        assembled=fdi.tick(beat,true,active,cancel); ++w_.aou08.fdi_rx_beats;
        if(cancel) ++w_.aou08.fdi_cancels;
        if(!active) break;
      }
      if(flit.link_epoch!=w_.link.wire_gen || !w_.aou08.transport_active()) continue;
      if(flit.crc_ok && !assembled) throw std::runtime_error("incomplete FDI flit");
      if(assembled) flit.aou08_wire=*assembled;
    }

    // @need-ids: UCIE20_FDI_001
    if (flit.early_half) {
      // [SPEC] UCIe 2.0 §10.2.5: a latency-optimized flit may present a 128B
      // half before the other half's CRC is known. CRC0 failure is not
      // forwarded. This path does not consume a sequence number or an ACK;
      // the full flit still does.
      if (!flit.crc0_ok || flit.drop) continue;
      if (w_.cfg.format_crc_check_cycles > 0) sc_core::wait(w_.cycles(w_.cfg.format_crc_check_cycles));
      if (flit.link_epoch != w_.link.wire_gen) continue;
      for (const auto& slice : flit.slices) {
        if (!slice.wholly_in_first_half || !slice.completes_logical) {
          if (slice.wholly_in_first_half) {
            if (auto* tx = w_.find(slice.logical_id)) w_.stamp_format_times(*tx, "rx_first");
          }
          continue;
        }
        if (auto* tx = w_.find(slice.logical_id)) {
          w_.stamp_format_times(*tx, "rx_first");
          w_.stamp_format_times(*tx, "integrity");
        }
        deliver_slice(slice);
      }
      continue;
    }

    if (flit.role == FlitRole::CreditReturn) {
      w_.credit[side_].on_return();
      w_.credit_ev[side_].notify(sc_core::SC_ZERO_TIME);
      continue;
    }
    if (flit.role == FlitRole::Ack) {
      if (!w_.cfg.retry_enabled) {
        w_.ack_ev[side_].notify(sc_core::SC_ZERO_TIME);
        continue;
      }
      if (auto stored = w_.retry[side_].copy_seq(flit.seq)) {
        if (stored->slices.empty()) {
          if (auto* tx = w_.find(stored->logical_id)) note_ack(*tx, stored->role);
        } else {
          for (const auto& slice : stored->slices) {
            if (auto* tx = w_.find(slice.logical_id)) note_ack(*tx, slice.role);
          }
        }
        if (stored->replay) ++w_.link.transparent_retries;
        const bool was_replay = stored->replay;
        w_.retry[side_].ack(flit.seq);
        w_.release_tx_slot(side_, *stored, was_replay);
        w_.link.streak[side_] = 0;
        w_.ack_ev[side_].notify(sc_core::SC_ZERO_TIME);
      }
      continue;
    }
    if (flit.role == FlitRole::Nak) {
      if (w_.retry[side_].mark_nak(flit.seq)) w_.nak_ev[side_].notify(sc_core::SC_ZERO_TIME);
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
    if (w_.cfg.crc_enabled && !flit.crc_ok) {
      if (flit.corrupt_bits > 0 && flit.corrupt_bits <= w_.cfg.crc_detection_bits) {
        w_.note_detection();
        // @need-ids: PROJECT_V05_CNT_001, PROJECT_V05_DD_003
        ++w_.link.crc_failures;
      }
      auto* tx = w_.find(flit.logical_id);
      w_.record_error("crc_error", tx, "CRC mismatch; NAK requested");
      const int sender = 1 - side_;
      std::uint8_t expect = w_.link.expected_seq[sender];
      if (flit.vc >= 0 && flit.vc < 3) expect = w_.link.expected_seq_guest[sender][flit.vc];
      Flit nak;
      nak.role = FlitRole::Nak;
      nak.seq = expect;
      nak.logical_id = flit.logical_id;
      nak.slot = flit.slot;
      nak.link_epoch = w_.link.wire_gen;
      w_.ctrl_q[side_].push(nak);
      continue;
    }

    sc_core::wait(w_.cycles(w_.cfg.buffer_cycles));
    if (flit.link_epoch != w_.link.wire_gen ||
        (side_ == 0 ? w_.link.aou_a : w_.link.aou_b) == AouState::Error ||
        ((side_ == 0 ? w_.link.aou_a : w_.link.aou_b) == AouState::Disabled && !flit.aou08_payload)) continue;
    w_.rx_peak[side_] = std::max(w_.rx_peak[side_], w_.arrive[side_].size());
    w_.sample("rx_" + std::to_string(side_), w_.arrive[side_].size());

    if (w_.already_accepted(side_, flit)) {
      // [SPEC] UCIe 2.0 §3.8 duplicate suppression: a replay of an already
      // accepted sequence is acknowledged and not forwarded again.
      // @need-ids: PROJECT_V05_CNT_002, PCIE60_RTY_002
      ++w_.link.transparent_retries;
      if (auto* tx = w_.find(flit.logical_id)) {
        w_.log(TraceLevel::Transactions, "duplicate_suppress", "UCIe", tx,
               "duplicate " + std::string(to_string(flit.role)) + " suppressed");
      }
      Flit ack;
      ack.role = FlitRole::Ack;
      ack.seq = flit.seq;
      ack.logical_id = flit.logical_id;
      ack.slot = flit.slot;
      ack.link_epoch = w_.link.wire_gen;
      w_.ctrl_q[side_].push(ack);
      continue;
    }

    const int sender = 1 - side_;
    std::uint8_t* expect =
        (flit.vc >= 0 && flit.vc < 3) ? &w_.link.expected_seq_guest[sender][flit.vc]
                                     : &w_.link.expected_seq[sender];
    if (flit.seq != *expect) {
      // [MODEL] Go-back-N receive: discard flits ahead of the expected sequence.
      // Do not emit an extra NAK here — the CRC/timeout path already requested
      // replay of *expect. Extra NAKs would inflate the retry streak.
      w_.log(TraceLevel::Transactions, "sequence_discard", "UCIe", w_.find(flit.logical_id),
             "[MODEL] discard flit ahead of expected seq (awaiting go-back-N replay)");
      continue;
    }
    // @need-ids: UCIE20_RTY_003, PCIE60_RTY_001
    *expect = static_cast<std::uint8_t>(*expect + 1);
    w_.remember(side_, flit);
    w_.link.streak[sender] = 0;

    if (flit.aou08_payload) {
      Flit ack; ack.role = FlitRole::Ack; ack.seq = flit.seq;
      ack.link_epoch = w_.link.wire_gen;
      w_.ctrl_q[side_].push(ack);
      if (flit.link_epoch == w_.link.wire_gen) w_.aou08.receive(side_, flit.aou08_wire);
      continue;
    }
    if (flit.transport) {
      // A non-zero hold is downstream backpressure: ACK and the credit stay
      // outstanding together, and they are returned before the slice is
      // delivered so completion cannot race ahead of the credit return.
      // Hold zero keeps delivery before the ACK, which is the existing path.
      const bool hold = w_.cfg.format_credit_hold_ns > 0;
      if (hold) {
        const auto wire_gen = flit.link_epoch;
        sc_core::wait(sc_core::sc_time(w_.cfg.format_credit_hold_ns, sc_core::SC_NS), w_.link.flushed);
        if (w_.link.wire_gen != wire_gen ||
            (side_ == 0 ? w_.link.aou_a : w_.link.aou_b) == AouState::Error ||
            ((side_ == 0 ? w_.link.aou_a : w_.link.aou_b) == AouState::Disabled && !flit.aou08_payload)) continue;
      }
      auto deliver_transport = [&]() {
        for (const auto& slice : flit.slices) {
          if (auto* stx = w_.find(slice.logical_id)) {
            if (stx->t_rx_first_ns < 0) w_.stamp_format_times(*stx, "rx_first");
            if (slice.completes_logical) w_.stamp_format_times(*stx, "integrity");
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
      ack.link_epoch = w_.link.wire_gen;
      w_.ctrl_q[side_].push(ack);
      w_.note_credit_freed(side_);
      if (const int n = w_.take_credit_update(side_)) {
        for (int i = 0; i < n; ++i) {
          Flit cred;
          cred.role = FlitRole::CreditReturn;
          cred.logical_id = flit.logical_id;
          cred.slot = flit.slot;
          cred.link_epoch = w_.link.wire_gen;
          w_.ctrl_q[side_].push(cred);
        }
      }
      if (hold) deliver_transport();
      continue;
    }

    if (flit.slot >= w_.txns.size()) continue;
    auto& tx = w_.slot(flit.slot);

    if (side_ == 1 && flit.role == FlitRole::StreamSegment) {
      if (tx.visible.classified && !w_.remote_may_continue(tx)) continue;
      if (tx.t_remote_rx_ns < 0) {
        w_.note(tx, Phase::RemoteReceived, "UCIe", "remote endpoint receives AXIS segment");
      }
      w_.accept_axis_segment(tx, flit);
    } else if (side_ == 1 && (flit.role == FlitRole::Request || flit.role == FlitRole::WriteData)) {
      // Remote may still accept a request even if the initiator later times out.
      if (tx.visible.classified && !w_.remote_may_continue(tx)) continue;
      if (tx.t_remote_rx_ns < 0) {
        w_.note(tx, Phase::RemoteReceived, "UCIe", "remote endpoint receives the request");
      }
      auto& part = w_.partial[flit.slot];
      if (flit.role == FlitRole::Request) part.request = true;
      if (flit.role == FlitRole::WriteData) part.data = true;
      if (part.request && (!tx.is_write || part.data) && !part.queued) {
        part.queued = true;
        w_.target_q.push(flit.slot);
      }
    } else if (side_ == 0 && flit.role == FlitRole::Response) {
      const auto disp = w_.handle_incoming_response(tx, flit);
      if (disp != World::LateDisposition::Accept) {
        // Still ACK the flit for link credit/seq hygiene; do not complete AXI.
      } else if (tx.visible.classified) {
        // Already classified without local_closed path — refuse second completion.
        continue;
      } else {
        tx.visible.response_at_local_aou = true;
        w_.note(tx, Phase::ResponseReceived, "AoU", "response received by the initiating AoU");
        w_.completion_q.push(flit.slot);
      }
    } else if (tx.visible.classified) {
      continue;
    }

    Flit ack;
    ack.role = FlitRole::Ack;
    ack.seq = flit.seq;
    ack.logical_id = flit.logical_id;
    ack.slot = flit.slot;
    ack.link_epoch = w_.link.wire_gen;
    w_.ctrl_q[side_].push(ack);

    // [REFERENCE-SLIDE] Early credit return + credit update threshold.
    // Credits are freed when the RX path accepts the flit (early). Updates are
    // batched until threshold flits are freed.
    w_.note_credit_freed(side_);
    if (const int n = w_.take_credit_update(side_)) {
      for (int i = 0; i < n; ++i) {
        Flit cred;
        cred.role = FlitRole::CreditReturn;
        cred.logical_id = flit.logical_id;
        cred.slot = flit.slot;
        cred.link_epoch = w_.link.wire_gen;
        w_.ctrl_q[side_].push(cred);
      }
    }
  }
}

void UcieAdapter::monitor() {
  while (true) {
    if (w_.link.resend[side_] && w_.link.state == LinkState::Active && !w_.link.busy) {
      w_.link.resend[side_] = false;
      for (auto flit : w_.retry[side_].snapshot()) {
        flit.replay = true;
        flit.crc_ok = true;
        flit.corrupt_bits = 0;
        flit.drop = false;
        w_.replay_q[side_].push(flit);
      }
    }
    if (w_.cfg.aou08_basic ? !w_.aou08.transport_active() :
        (w_.link.busy || w_.link.state != LinkState::Active)) {
      sc_core::wait(w_.link.idle_ev | w_.link.state_ev);
      continue;
    }
    {
      auto replay_set = w_.retry[side_].take_nak_replay();
      if (!replay_set.empty()) {
        Transaction* tx = w_.find(replay_set.front().logical_id);
        if (tx && !tx->visible.classified) {
          note_nak(*tx, replay_set.front().role);
          ++tx->retry_count;
          ++tx->replay_count;
        }
        ++w_.link.streak[side_];
        std::ostringstream text;
        text << "UCIe CRC failure on the " << to_string(replay_set.front().role)
             << " flit (1-bit corruption); go-back-N replay of " << replay_set.size()
             << " flit(s), streak " << w_.link.streak[side_];
        w_.log(TraceLevel::Transactions, "crc", "UCIe", tx, text.str());
        for (auto& spec : w_.run.faults) {
          if (spec.fired || spec.trigger != Trigger::Condition) continue;
          if (tx && tx->retry_count >= spec.retry_at) {
            spec.fired = true;
            w_.link.fail_retrain = spec.fail_retrain;
            w_.request(RecoveryCmd::Retrain);
          }
        }
        // @need-ids: PROJECT_V05_DD_005, UCIE20_RTN_002
        if (w_.link.streak[side_] >= w_.cfg.replay_limit) {
          w_.log(TraceLevel::Transactions, "retry_threshold", "UCIe", tx, "Retry threshold exceeded");
          w_.record_error("retry_exhaustion", tx, "Retry threshold exceeded; Retrain requested");
          // @need-ids: UCIE20_RTY_007
          // [SPEC] UCIe 2.0 §3.8: a condition that sends PCIe to Recovery makes
          // the adapter initiate Retrain. The integer limit is a parameter.
          w_.request(RecoveryCmd::Retrain);
          continue;
        }
        for (auto flit : replay_set) {
          flit.replay = true;
          flit.crc_ok = true;
          flit.corrupt_bits = 0;
          flit.drop = false;
          w_.replay_q[side_].push(flit);
        }
        w_.record_error("retry", tx, "CRC NAK go-back-N replay scheduled");
        continue;
      }
    }
    // @need-ids: UCIE20_RTY_001
    if (auto expired = w_.retry[side_].take_expired(w_.now_ns())) {
      Transaction* tx = w_.find(expired->logical_id);
      if (tx && !tx->visible.classified) {
        note_timeout(*tx, expired->role);
        ++tx->retry_count;
        ++tx->replay_count;
        w_.log(TraceLevel::Transactions, "replay_timeout", "UCIe", tx,
               "[SPEC] replay timeout reached (REPLAY_TIMEOUT_FLIT_COUNT >= 375, UCIe 2.0 3.8)");
      } else if (tx && tx->visible.classified && !expired->aou08_payload) {
        // Entry already removed by take_expired; free slot accounting only.
        w_.release_tx_slot(side_, *expired, true);
        w_.ack_ev[side_].notify(sc_core::SC_ZERO_TIME);
        continue;
      }
      ++w_.link.streak[side_];
      if (w_.link.streak[side_] >= w_.cfg.replay_limit) {
        w_.log(TraceLevel::Transactions, "retry_threshold", "UCIe", tx, "Retry threshold exceeded");
        w_.record_error("retry_exhaustion", tx, "Replay timeout exhaustion; Retrain requested");
        w_.request(RecoveryCmd::Retrain);
        continue;
      }
      expired->replay = true;
      expired->crc_ok = true;
      expired->corrupt_bits = 0;
      w_.replay_q[side_].push(*expired);
      continue;
    }
    sc_core::wait(sc_core::sc_time(1, sc_core::SC_US),
                  w_.nak_ev[side_] | w_.timer_ev[side_] | w_.link.state_ev | w_.link.idle_ev);
  }
}

bool UcieAdapter::take_transport(Flit& out, std::uint64_t epoch) {
  // @need-ids: PROJECT_V05_DD_001, UCIE20_NEG_001
  // Format 6 is the negotiated streaming layout, and a rejected number falls back to it.
  const AcceptedGeometry geo = accepted_geometry(w_.cfg.format_number, w_.cfg.format_optional_bytes);
  FormatLayout layout = geo.layout;
  if (!geo.ok && !streaming_layout(w_.cfg.format_number, layout)) streaming_layout(6, layout);
  if (!packer_ready_) {
    packer_.rebind(layout);
    packer_ready_ = true;
  }
  if (!ready_.empty()) {
    out = ready_.front();
    ready_.pop_front();
    return true;
  }
  const bool dense = w_.cfg.format_mapping == "dense";
  Flit logical;
  bool popped = false;
  while (w_.send_q[side_].try_pop(logical)) {
    popped = true;
    if (logical.link_epoch != 0 && logical.link_epoch != w_.link.wire_gen) continue;
    if (logical.slot < w_.txns.size()) w_.stamp_format_times(w_.slot(logical.slot), "pack");
    const bool bridge_record = w_.cfg.format_bridge_encoding == "v05_axi4_mm_record_p2";
    const bool place = bridge_record || w_.cfg.format_optional_bytes == "zero";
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
        request.application_bytes = std::max(0, w_.cfg.format_data_bytes);
        request.carries_data = true;
      } else if (logical.role == FlitRole::Response) {
        request.application_bytes = std::max(0, w_.cfg.format_response_bytes);
        request.carries_data = false;
      } else {
        request.application_bytes = 0;
        request.carries_data = false;
      }
      record = encode_record(request);
      nbytes = static_cast<int>(record.stream.size());
      if (nbytes < 1) nbytes = 1;
      w_.format_metadata_bytes += record.metadata_bytes;
    } else {
      nbytes = logical_protocol_bytes(w_, logical);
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
      if (!audit.ok) w_.internal_errors.push_back(std::string("format audit: ") + audit.reason);
      ready_.push_back(flit_from_plan(plan, layout.number));
      w_.format_protocol_bytes += plan.protocol_used;
      w_.format_pad_bytes += plan.pad_bytes;
      w_.format_optional_ignored_bytes += plan.optional_ignored_bytes;
    }
    if (!dense) break;
    (void)epoch;
  }
  if (dense && packer_.pending()) {
    const bool open = packer_.holds_open_stream();
    bool due = !open;
    if (open && w_.cfg.format_flush_ns > 0) {
      if (packer_hold_since_ns_ < 0) packer_hold_since_ns_ = w_.now_ns();
      if (w_.now_ns() + 1e-9 >= packer_hold_since_ns_ + w_.cfg.format_flush_ns) due = true;
    }
    if (due && popped) {
      // A non-stream group is flushed only after the queue drain above, so
      // request and data pushed in the same AoU turn share a flit when they fit.
    }
    if (due) {
      for (const auto& plan : packer_.flush()) {
        ready_.push_back(flit_from_plan(plan, layout.number));
        w_.format_protocol_bytes += plan.protocol_used;
        w_.format_pad_bytes += plan.pad_bytes;
        w_.format_optional_ignored_bytes += plan.optional_ignored_bytes;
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
    if (flit.slot < w_.txns.size() && !response) {
      auto& tx = w_.slot(flit.slot);
      if (tx.visible.classified && !w_.remote_may_continue(tx)) closed = true;
    }
    if (closed) return;
    // @need-ids: PROJECT_V05_CRD_001
    if (!w_.credit[side_].try_acquire()) {
      const double stalled = w_.now_ns();
      ready_.push_front(flit);
      sc_core::wait(w_.credit_ev[side_] | w_.link.flushed | w_.link.state_ev);
      w_.add_format_stall(side_, "credit", stalled);
      return;
    }
    ++w_.credits_consumed[side_];
    w_.note_format_occupancy(side_);
    // A credit is paired with a retained flit. Putting the flit back, or
    // dropping it after a flush reinitialized the pool, must not leave the
    // acquire counted. Releasing after reinit would create a credit.
    auto release_unretained = [&]() {
      if (w_.link.epoch != epoch) return;
      w_.credit[side_].on_return();
      if (w_.credits_consumed[side_] > 0) --w_.credits_consumed[side_];
      w_.credit_ev[side_].notify(sc_core::SC_ZERO_TIME);
    };
    // @need-ids: UCIE20_RTY_004
    while (static_cast<int>(w_.retry[side_].size()) >= w_.max_unacked()) {
      const double stalled = w_.now_ns();
      release_unretained();
      ready_.push_front(flit);
      sc_core::wait(w_.ack_ev[side_] | w_.replay_q[side_].data_event() | w_.link.flushed);
      w_.add_format_stall(side_, "retry_cap", stalled);
      return;
    }
    if (w_.link.epoch != epoch || !w_.mainband_active()) {
      release_unretained();
      return;
    }
    // @need-ids: UCIE20_RTY_003
    if (w_.uses_per_guest_seq() && flit.guest_id < 3) {
      flit.vc = static_cast<int>(flit.guest_id);
      flit.seq = w_.link.next_seq_guest[side_][flit.vc];
      w_.link.next_seq_guest[side_][flit.vc] =
          static_cast<std::uint8_t>(w_.link.next_seq_guest[side_][flit.vc] + 1);
    } else {
      flit.vc = -1;
      flit.seq = w_.link.next_seq[side_];
      w_.link.next_seq[side_] = static_cast<std::uint8_t>(w_.link.next_seq[side_] + 1);
    }
    flit.link_epoch = w_.link.wire_gen;
    for (const auto& slice : flit.slices) {
      if (slice.slot >= w_.txns.size()) continue;
      auto& tx = w_.slot(slice.slot);
      ++tx.transport_flits;
      w_.stamp_format_times(tx, "tx_start");
      if (slice.role == FlitRole::Request || slice.role == FlitRole::StreamSegment) {
        tx.visible.handed_to_ucie = true;
        if (slice.role == FlitRole::StreamSegment) tx.visible.data_attempted = true;
        std::ostringstream began;
        began << "format transport TX begins ";
        if (w_.cfg.axi_bridge.enabled && tx.axi_bridge.attempt_index >= 0) {
          began << "v05_logical=" << tx.axi_bridge.logical << " v05_attempt=" << tx.axi_bridge.attempt_index
                << " attempt_generation=" << tx.axi_bridge.attempt_generation
                << " bridge_generation=" << tx.bridge.generation << " axi_id=" << tx.axi_id
                << " sysc_id=" << tx.logical_id;
        } else {
          began << "logical_op=" << tx.axi5.logical_op_id
                << " attempt_index=" << tx.axi5.transfer_attempt
                << " generation=" << tx.bridge.generation;
        }
        w_.note(tx, Phase::Transmitting, "UCIe", began.str());
      } else if (slice.role == FlitRole::WriteData) {
        tx.visible.data_attempted = true;
      } else if (slice.role == FlitRole::Response && tx.t_response_tx_ns < 0) {
        std::ostringstream began;
        began << "format response TX begins ";
        if (w_.cfg.axi_bridge.enabled && tx.axi_bridge.attempt_index >= 0) {
          began << "v05_logical=" << tx.axi_bridge.logical << " v05_attempt=" << tx.axi_bridge.attempt_index
                << " attempt_generation=" << tx.axi_bridge.attempt_generation
                << " bridge_generation=" << tx.bridge.generation << " axi_id=" << tx.axi_id
                << " sysc_id=" << tx.logical_id;
        } else {
          began << "logical_op=" << tx.axi5.logical_op_id
                << " attempt_index=" << tx.axi5.transfer_attempt
                << " generation=" << tx.bridge.generation;
        }
        w_.note(tx, Phase::ResponseTransmitting, "UCIe", began.str());
      }
    }
    if (w_.cfg.retry_enabled) {
      if (!w_.retry[side_].push(flit)) {
        w_.internal_errors.push_back("retry buffer push exceeded capacity");
        if (w_.link.epoch == epoch) {
          w_.credit[side_].on_return();
          if (w_.credits_consumed[side_] > 0) --w_.credits_consumed[side_];
          w_.credit_ev[side_].notify(sc_core::SC_ZERO_TIME);
        }
        return;
      }
      w_.acquire_tx_slot(side_, flit);
      w_.note_format_occupancy(side_);
    }
  } else {
    flit.link_epoch = w_.link.wire_gen;
    // @need-ids: UCIE20_CRC_003
    flit.crc_ok = true;
    flit.crc0_ok = true;
    flit.crc1_ok = true;
    flit.corrupt_bits = 0;
    flit.drop = false;
    flit.duplicate = false;
    w_.acquire_tx_slot(side_, flit);
  }

  w_.apply_tx(flit);
  ++w_.format_flits_sent;
  const double scale = w_.link.rate_scale;
  // @need-ids: PROJECT_V05_PHY_001, PROJECT_V08_IDO_007
  // Serialization uses the configured raw rate, 32 GT/s unless the profile overrides it.
  const long long half_ps = wire_time_ps(128, w_.cfg.format_link_width, w_.cfg.format_speed_gts);
  const auto half = sc_core::sc_time(static_cast<double>(half_ps) * scale, sc_core::SC_PS);
  sc_core::wait(half);
  if (w_.link.epoch != epoch ||
      (side_ == 0 ? w_.link.aou_a : w_.link.aou_b) != AouState::Enabled) return;
  for (const auto& slice : flit.slices) {
    if (slice.slot < w_.txns.size()) w_.stamp_format_times(w_.slot(slice.slot), "tx_half");
  }
  // @need-ids: UCIE20_FDI_001
  const bool half_delivery = w_.cfg.format_delivery == "half";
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
      w_.wire[side_].push(early);
    }
  }
  sc_core::wait(half);
  if (w_.link.epoch != epoch ||
      (side_ == 0 ? w_.link.aou_a : w_.link.aou_b) != AouState::Enabled) return;
  for (const auto& slice : flit.slices) {
    if (slice.slot < w_.txns.size()) w_.stamp_format_times(w_.slot(slice.slot), "tx_finish");
  }
  flit.early_half = false;
  if (!w_.wire[side_].push(flit)) return;
  w_.arm_replay_deadline(side_, flit.seq);
}

void UcieAdapter::tx_format() {
  while (true) {
    while (!w_.mainband_active()) sc_core::wait(w_.link.state_ev);
    const auto epoch = w_.link.epoch;
    Flit flit;
    bool from_ctrl = false;
    bool from_replay = false;
    if (w_.ctrl_q[side_].try_pop(flit)) {
      from_ctrl = true;
    } else if (w_.replay_q[side_].try_pop(flit)) {
      from_replay = true;
      flit.replay = true;
    } else if (!take_transport(flit, epoch)) {
      if (w_.cfg.format_mapping == "dense" && packer_.pending() && w_.cfg.format_flush_ns > 0) {
        sc_core::wait(sc_core::sc_time(w_.cfg.format_flush_ns, sc_core::SC_NS),
                      w_.send_q[side_].data_event() | w_.replay_q[side_].data_event() |
                          w_.ctrl_q[side_].data_event() | w_.link.state_ev | w_.link.flushed);
      } else {
        sc_core::wait(w_.send_q[side_].data_event() | w_.replay_q[side_].data_event() |
                      w_.ctrl_q[side_].data_event() | w_.link.state_ev | w_.link.flushed);
      }
      continue;
    }
    if (!w_.mainband_active() || w_.link.epoch != epoch) continue;
    if (from_ctrl) {
      if (w_.arm.suppress_ack && flit.role == FlitRole::Ack) {
        if (!w_.arm.persistent) w_.arm.suppress_ack = false;
        w_.log(TraceLevel::Transactions, "ack_loss", "UCIe", w_.find(flit.logical_id),
               "[MODEL] ACK withheld (delivery may already have occurred)");
        continue;
      }
      flit.link_epoch = w_.link.wire_gen;
      flit.crc_ok = true;
      sc_core::wait(w_.cycles(1));
      if (w_.link.wire_gen != flit.link_epoch) continue;
      if (flit.role != FlitRole::Ack && flit.role != FlitRole::Nak &&
          (side_ == 0 ? w_.link.aou_a : w_.link.aou_b) != AouState::Enabled) continue;
      w_.wire[side_].push(flit);
      continue;
    }
    // A replay is the flit that already holds the in-flight slot. Blocking it
    // on that slot prevents the retransmission the slot is waiting for.
    if (!from_replay && w_.tx_slot_blocks(side_, flit)) {
      const double stalled = w_.now_ns();
      ready_.push_front(flit);
      sc_core::wait(w_.ack_ev[side_] | w_.replay_q[side_].data_event() | w_.link.state_ev |
                    w_.link.flushed);
      // With the single-inflight slot off, this wait is the unacked/retry cap.
      const char* why = w_.cfg.single_inflight_slot ? "tx_slot" : "retry_cap";
      w_.add_format_stall(side_, why, stalled);
      continue;
    }
    transmit_transport(flit, from_replay, epoch);
  }
}

void UcieAdapter::deliver_slice(const ProtoSlice& slice) {
  // Re-check after CRC/receive-buffer/credit-hold waits, not just queue pop.
  // @need-ids: AOU08_ACT_005
  const auto aou = side_ == 0 ? w_.link.aou_a : w_.link.aou_b;
  if (aou == AouState::Error || aou == AouState::Disabled) return;
  // @need-ids: UCIE20_FDI_001
  if (!w_.claim_slice(slice)) return;
  if (slice.slot >= w_.txns.size()) return;
  auto& tx = w_.slot(slice.slot);
  if (tx.visible.classified && !w_.remote_may_continue(tx) && slice.role != FlitRole::Response) return;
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
  if (slice.parity_error && slice.beat_index >= 0 &&
      slice.beat_index < static_cast<int>(tx.axis.offers.size())) {
    tx.axis.offers[static_cast<std::size_t>(slice.beat_index)].parity_error = true;
    tx.axis.parity_error = true;
  }
  w_.stamp_format_times(tx, "deliver");
  if (side_ == 1 && (flit.axis_segment || flit.role == FlitRole::StreamSegment)) {
    if (tx.t_remote_rx_ns < 0) {
      w_.note(tx, Phase::RemoteReceived, "UCIe", "remote endpoint receives AXIS segment");
    }
    w_.accept_axis_segment(tx, flit);
    return;
  }
  if (side_ == 1 && (flit.role == FlitRole::Request || flit.role == FlitRole::WriteData)) {
    if (tx.t_remote_rx_ns < 0) {
      w_.note(tx, Phase::RemoteReceived, "UCIe", "remote endpoint receives the request");
    }
    auto& part = w_.partial[flit.slot];
    if (flit.role == FlitRole::Request) part.request = true;
    if (flit.role == FlitRole::WriteData && slice.completes_logical) part.data = true;
    if (part.request && (!tx.is_write || part.data) && !part.queued) {
      part.queued = true;
      w_.target_q.push(flit.slot);
    }
    return;
  }
  if (side_ == 0 && flit.role == FlitRole::Response) {
    const auto disp = w_.handle_incoming_response(tx, flit);
    if (disp != World::LateDisposition::Accept || tx.visible.classified) return;
    tx.visible.response_at_local_aou = true;
    w_.note(tx, Phase::ResponseReceived, "AoU", "response received by the initiating AoU");
    w_.completion_q.push(flit.slot);
  }
}

}  // namespace ucie

namespace ucie {
void UcieAdapter::tx_aou08() {
  while (true) {
    while (!w_.aou08.transport_active()) sc_core::wait(w_.link.state_ev | w_.aou08.changed);
    const auto epoch = w_.link.epoch;
    Flit f;
    bool control = w_.ctrl_q[side_].try_pop(f);
    bool replay = !control && w_.replay_q[side_].try_pop(f);
    if (!control && !replay) {
      // Check retention capacity before taking bytes out of the AoU engine.
      // AoU granules were consumed once when packed, never on UCIe replay.
      if (static_cast<int>(w_.retry[side_].size()) >= w_.max_unacked()) {
        sc_core::wait(w_.ack_ev[side_] | w_.ctrl_q[side_].data_event() |
                      w_.replay_q[side_].data_event() | w_.link.state_ev | w_.link.flushed);
        continue;
      }
      if (!w_.aou08.next(side_, f)) {
        sc_core::wait(w_.aou08.changed | w_.ctrl_q[side_].data_event() |
                      w_.replay_q[side_].data_event() | w_.link.state_ev | w_.link.flushed);
        continue;
      }
      f.seq = w_.link.next_seq[side_]++;
      f.link_epoch = w_.link.wire_gen;
      if (!w_.retry[side_].push(f)) throw std::runtime_error("AoU retry capacity invariant");
      for (const auto& s : f.slices) {
        auto& tx = w_.slot(s.slot);
        ++tx.transport_flits;
        if (s.role == FlitRole::Request) {
          tx.visible.handed_to_ucie = true;
          w_.note(tx, Phase::Transmitting, "UCIe", "AoU Format 6 request TX");
        } else if (s.role == FlitRole::WriteData) tx.visible.data_attempted = true;
        else w_.note(tx, Phase::ResponseTransmitting, "UCIe", "AoU Format 6 response TX");
      }
    }
    f.link_epoch = w_.link.wire_gen;
    if (control) {
      if (f.role == FlitRole::CreditReturn) throw std::runtime_error("legacy credit on AoU path");
      if (f.role == FlitRole::Ack && w_.arm.suppress_ack) {
        if (!w_.arm.persistent) w_.arm.suppress_ack = false;
        continue;
      }
      sc_core::wait(w_.cycles(1));
    } else {
      f.replay = replay; f.crc_ok = true; f.drop = false; f.duplicate = false; f.corrupt_bits = 0;
      // lp_valid/lp_irdy are held with stable bytes while pl_trdy is low.
      for (unsigned offset=0;offset<256;offset+=w_.cfg.aou08_fdi_bytes) {
        sc_core::wait(w_.cycles(1+w_.cfg.aou08_fdi_stall_cycles));
        if(epoch!=w_.link.epoch || !w_.aou08.transport_active()) break;
        ++w_.aou08.fdi_tx_beats;
      }
      if(epoch!=w_.link.epoch || !w_.aou08.transport_active()) continue;
      w_.apply_tx(f);
      ++w_.aou08.frames_tx;
      ++w_.format_flits_sent;
      sc_core::wait(sc_core::sc_time(static_cast<double>(wire_time_ps(256,
          w_.cfg.format_link_width, w_.cfg.format_speed_gts)) * w_.link.rate_scale, sc_core::SC_PS));
    }
    if (epoch != w_.link.epoch || !w_.aou08.transport_active()) continue;
    if (!control) w_.aou08.wire_trace.push_back({w_.now_ns(), side_, f});
    if (w_.wire[side_].push(f) && !control) w_.arm_replay_deadline(side_, f.seq);
  }
}
} // namespace ucie
