#include "sim/bridge_runtime.hpp"

#include <sstream>

namespace ucie {
namespace {

void stamp(World& w, Transaction& tx, const std::string& ev) {
  tx.axi_bridge.axi_log.push_back(std::to_string(w.now_ns()) + " " + ev);
  w.record_observer_event(tx, "AXI:" + ev);
  w.log(TraceLevel::Transactions, "v05_axi", "AXI", &tx, ev);
}

void wait_cycles(World& w, Transaction& tx, int cycles) {
  // Time-only. A progress notification must not collapse a handshake into the
  // same timestamp as the previous channel. Link state is sampled between cycles.
  const int n = std::max(0, cycles);
  for (int i = 0; i < n; ++i) {
    if (tx.axi_bridge.abort_requested || w.link.state == LinkState::LinkError || w.link.state == LinkState::LinkReset) {
      return;
    }
    sc_core::wait(w.cycles(1));
  }
}

int policy_code(AxiResp resp) {
  switch (resp) {
    case AxiResp::Okay: return 0;
    case AxiResp::Exokay: return 1;
    case AxiResp::Slverr: return 2;
    case AxiResp::Decerr: return 3;
    case AxiResp::None: return -1;
  }
  return -1;
}

AxiResp axi_code(int resp) {
  if (resp == 3) return AxiResp::Decerr;
  if (resp == 1) return AxiResp::Exokay;
  if (resp == 2) return AxiResp::Slverr;
  return AxiResp::Okay;
}

axi_bridge::Txn* txn_of(World& w, Transaction& tx) { return w.axi_bridge.port.bridge_of(tx.axi_bridge.attempt_index); }

void remember_template(World& w, Transaction& tx) {
  axi_bridge::Request req;
  req.axi_id = static_cast<int>(tx.axi_id);
  req.is_write = tx.is_write;
  req.beats = std::max(1, tx.proto.burst_len);
  req.address = tx.address;
  req.side_effecting = tx.axi_bridge.side_effecting;
  req.exclusive = tx.axi_bridge.exclusive;
  AxiBridgeState::Template info;
  info.op = tx.op;
  info.data = tx.data;
  info.guest = static_cast<int>(tx.guest_id);
  info.burst = req.beats;
  info.side_effecting = tx.axi_bridge.side_effecting;
  info.exclusive = tx.axi_bridge.exclusive;
  info.axi_id = tx.axi_id;
  info.address = tx.address;
  info.extra_target_cycles = tx.axi_bridge.extra_target_cycles;
  info.note_delay_cycles = tx.axi_bridge.note_delay_cycles;
  info.ready_delay_cycles = tx.axi_bridge.ready_delay_cycles;
  w.axi_bridge.templates[tx.axi_bridge.logical] = info;
}

void bind_identity(World& w, Transaction& tx) {
  const axi_bridge::AttemptRecord& at = w.axi_bridge.port.master.attempts[static_cast<std::size_t>(tx.axi_bridge.attempt_index)];
  tx.bridge.generation = at.generation;
  tx.axi_bridge.attempt_generation = static_cast<int>(at.generation);
  if (tx.axi_bridge.logical >= 0 && tx.axi_bridge.logical < static_cast<int>(w.axi_bridge.port.master.logicals.size())) {
    tx.bridge.token = w.axi_bridge.port.master.logicals[static_cast<std::size_t>(tx.axi_bridge.logical)].slice_id;
  }
}

void conclude_stall(World& w, Transaction& tx, const char* terminal) {
  if (tx.visible.classified) return;
  axi_bridge::Txn* txn = txn_of(w, tx);
  if (txn != nullptr && !txn->protocol_complete) {
    w.axi_bridge.port.master.bridge.conclude_stalled_master(txn->index);
    tx.axi_bridge.terminal = axi_bridge::terminal_name(txn->terminal);
    tx.axi_bridge.assumption_violated = txn->assumption_violated || true;
  } else {
    tx.axi_bridge.terminal = terminal;
    tx.axi_bridge.assumption_violated = true;
  }
  tx.axi_bridge.internal_deadlock = false;
  if (tx.axi_bridge.attempt_index >= 0 &&
      tx.axi_bridge.attempt_index < static_cast<int>(w.axi_bridge.port.master.attempts.size())) {
    tx.axi_bridge.block_reason = w.axi_bridge.port.master.attempts[static_cast<std::size_t>(tx.axi_bridge.attempt_index)].block_reason;
  }
  stamp(w, tx, std::string("STALL_") + tx.axi_bridge.terminal);
  w.log(TraceLevel::Transactions, "v05_progress_assumption", "AXI", &tx,
        "master progress assumption violated; internal_deadlock=false terminal=" + tx.axi_bridge.terminal);
  tx.bridge.pending_local_slverr = false;
  w.abandon(tx, w.link.state == LinkState::LinkError, false);
}

void requeue(World& w, Transaction& tx) {
  w.completion_q.push(w.slot_index(tx));
  sc_core::wait(w.cycles(1), w.progress | w.link.state_ev);
}

void publish_local(World& w, Transaction& tx) {
  axi_bridge::Txn* txn = txn_of(w, tx);
  if (txn == nullptr || !txn->response_valid || tx.axi_bridge.local_published || txn->protocol_complete) return;
  if (txn->origin == axi_bridge::Origin::Target) return;
  tx.axi_bridge.local_published = true;
  tx.axi_bridge.origin = axi_bridge::origin_name(txn->origin);
  if (tx.t_resp_valid_ns < 0) tx.t_resp_valid_ns = w.now_ns();
  tx.bridge.pending_local_slverr = true;
  tx.bridge.pending_local_source =
      txn->origin == axi_bridge::Origin::Watchdog ? RespSource::Watchdog : RespSource::Bridge;
  stamp(w, tx, txn->is_write ? "B_VALID" : "R_VALID");
  w.completion_q.push(w.slot_index(tx));
  w.progress.notify(sc_core::SC_ZERO_TIME);
}

void spawn_attempt(World& w, int attempt) {
  const int logical = w.axi_bridge.port.logical_of(attempt);
  auto it = w.axi_bridge.templates.find(logical);
  if (it == w.axi_bridge.templates.end() && logical >= 0) {
    const auto& op = w.axi_bridge.port.master.logicals[static_cast<std::size_t>(logical)];
    if (op.software_of >= 0) it = w.axi_bridge.templates.find(op.software_of);
  }
  if (it == w.axi_bridge.templates.end()) return;
  const auto info = it->second;
  w.axi_bridge.templates[logical] = info;
  Issue issue;
  issue.guest = info.guest;
  issue.op = info.op;
  issue.data = info.data;
  issue.address = info.address;
  issue.burst_len = info.burst;
  issue.axi_id = static_cast<int>(info.axi_id);
  issue.axi_bridge.side_effecting = info.side_effecting;
  issue.axi_bridge.exclusive = info.exclusive;
  issue.axi_bridge.extra_target_cycles = info.extra_target_cycles;
  issue.axi_bridge.note_delay_cycles = info.note_delay_cycles;
  issue.axi_bridge.ready_delay_cycles = info.ready_delay_cycles;
  const auto slot = w.allocate(issue, -1);
  auto& tx = w.slot(slot);
  tx.axi_bridge.logical = logical;
  tx.axi_bridge.attempt_index = attempt;
  tx.axi_bridge.side_effecting = info.side_effecting;
  tx.axi_bridge.exclusive = info.exclusive;
  tx.axi_bridge.extra_target_cycles = info.extra_target_cycles;
  tx.axi_bridge.note_delay_cycles = info.note_delay_cycles;
  tx.axi_bridge.ready_delay_cycles = info.ready_delay_cycles;
  bind_identity(w, tx);
  w.guest_q[tx.guest_id].push(slot);
  w.progress.notify(sc_core::SC_ZERO_TIME);
  w.log(TraceLevel::Transactions, "v05_spawn", "Master", &tx,
        std::string(axi_bridge::mechanism_name(
            w.axi_bridge.port.master.attempts[static_cast<std::size_t>(attempt)].mechanism)) +
            " logical=" + std::to_string(logical) + " attempt=" + std::to_string(attempt));
}

// The one transaction the subject-only stimulus fields act on.
bool is_subject(const World& w, const Transaction& tx) {
  return tx.issue_index == w.run.axi_bridge_stimulus.subject_issue;
}

bool link_aborting(const World& w) {
  return w.link.state == LinkState::LinkError || w.link.state == LinkState::LinkReset;
}

void latch_offer(World& w, Transaction& tx, const axi_bridge::Txn* txn) {
  if (txn == nullptr || txn->resp < 0) return;
  int code_i = txn->resp;
  if (tx.axi_bridge.attempt_index >= 0 &&
      tx.axi_bridge.attempt_index < static_cast<int>(w.axi_bridge.port.master.attempts.size())) {
    const int policy = w.axi_bridge.port.master.attempts[static_cast<std::size_t>(tx.axi_bridge.attempt_index)].policy_resp;
    if (policy >= 0) code_i = policy;
  }
  const AxiResp code = axi_code(code_i);
  RespSource source = RespSource::Target;
  if (txn->origin == axi_bridge::Origin::Watchdog) source = RespSource::Watchdog;
  else if (txn->origin == axi_bridge::Origin::LocalAbort) source = RespSource::Bridge;
  if (!tx.visible.resp_offered) {
    tx.visible.resp_offered = true;
    tx.visible.resp_offer_valid = true;
    tx.visible.offered_resp = code;
    tx.visible.offered_source = source;
    tx.visible.t_resp_offer_ns = w.now_ns();
    return;
  }
  if (tx.is_write && tx.visible.resp_offer_valid && code != tx.visible.offered_resp) {
    stamp(w, tx, "OFFER_REPLACEMENT_REFUSED");
  }
}

}  // namespace

void axi_bridge_configure(World& w) {
  if (!w.cfg.axi_bridge.enabled) return;
  axi_bridge::PortConfig pc;
  pc.rd_retry_max = w.cfg.axi_bridge.rd_retry_max;
  pc.wr_retry_max = w.cfg.axi_bridge.wr_retry_max;
  pc.consec_max = w.cfg.axi_bridge.consec_max;
  pc.retry_delay_ns = static_cast<long long>(w.cfg.axi_bridge.retry_delay_ns);
  pc.region_enable = w.cfg.axi_bridge.region_enable;
  pc.region_lo = w.cfg.axi_bridge.region_lo;
  pc.region_hi = w.cfg.axi_bridge.region_hi;
  w.axi_bridge.port.configure(pc);
  w.axi_bridge.software_pending = w.cfg.axi_bridge.software_reissue;
  w.axi_bridge.forced_left = w.run.axi_bridge_stimulus.force_resp_count;
  w.axi_bridge.port.master.bridge.wdt_mst_implemented = false;
}

void axi_bridge_sync_link(World& w) {
  if (!w.cfg.axi_bridge.enabled) return;
  using LP = axi_bridge::LinkPhase;
  LP phase = w.axi_bridge.port.master.link;
  bool set = true;
  switch (w.link.state) {
    case LinkState::Active: phase = LP::Active; break;
    case LinkState::Retrain: phase = LP::Retrain; break;
    case LinkState::LinkReset: phase = LP::LinkReset; break;
    case LinkState::LinkError: phase = LP::LinkError; break;
    default: set = false; break;
  }
  if (set && phase != w.axi_bridge.port.master.link) {
    w.axi_bridge.port.master.set_link(phase);
    if (phase != LP::Active) axi_bridge_note_flush(w, "enter");
  }
  if (w.link.state == LinkState::Active && w.cfg.axi_bridge.clear_sticky_on_active) {
    w.axi_bridge.port.master.clear_int_link_error();
  }
  w.axi_bridge.port.master.bridge.in_recovery = w.link.busy || w.link.state == LinkState::LinkError ||
                                          w.link.state == LinkState::Retrain || w.link.state == LinkState::LinkReset;
}

void axi_bridge_note_flush(World& w, const char* when) {
  if (!w.cfg.axi_bridge.enabled) return;
  std::ostringstream row;
  row << "{\"when\":\"" << when << "\",\"t_ns\":" << w.now_ns() << ",\"retry0\":" << w.retry[0].size()
      << ",\"retry1\":" << w.retry[1].size() << ",\"credit_avail\":" << (w.credit[0].available() + w.credit[1].available())
      << ",\"credit_held\":" << (w.credit[0].held() + w.credit[1].held())
      << ",\"delivered_slices\":" << w.delivered_slices.size() << ",\"seq0\":" << static_cast<int>(w.link.next_seq[0])
      << ",\"live_retry\":" << (w.axi_bridge.port.master.has_live_retry() ? 1 : 0)
      << ",\"reinit_credits\":false}";
  w.axi_bridge.recovery_notes.push_back(row.str());
  if (std::string(when) == "after") {
    for (auto& tx : w.txns) {
      if (!tx.axi_bridge.local_published || tx.visible.classified || tx.axi_bridge.attempt_index < 0) continue;
      axi_bridge::Txn* txn = w.axi_bridge.port.bridge_of(tx.axi_bridge.attempt_index);
      if (txn != nullptr && txn->response_valid && !txn->protocol_complete) {
        tx.bridge.pending_local_slverr = true;
        w.completion_q.push(w.slot_index(tx));
      }
    }
  }
}

void axi_bridge_service_abort(World& w, Transaction& tx, bool timed) {
  // @need-ids: PROJECT_V05_ERR_005, PROJECT_V05_ERR_008
  if (!w.cfg.axi_bridge.enabled || tx.axi_bridge.abort_done || tx.visible.classified) return;
  if (tx.axi_bridge.attempt_index < 0) return;
  axi_bridge::Txn* txn = txn_of(w, tx);
  if (txn == nullptr) return;
  if (txn->protocol_complete) {
    tx.axi_bridge.abort_done = true;
    return;
  }
  if (!txn->address_accepted) {
    tx.axi_bridge.abort_done = true;
    w.abandon(tx, true, false);
    return;
  }
  if (txn->is_write && txn->origin == axi_bridge::Origin::Target && txn->resp >= 0) {
    tx.axi_bridge.abort_done = true;
    stamp(w, tx, "OFFERED_RESPONSE_KEPT");
    return;
  }
  w.axi_bridge.port.master.set_now(static_cast<long long>(w.now_ns()));
  if (txn->origin != axi_bridge::Origin::LocalAbort && txn->origin != axi_bridge::Origin::Watchdog) {
    w.axi_bridge.port.begin_source_abort(tx.axi_bridge.attempt_index, static_cast<long long>(w.now_ns()));
    stamp(w, tx, "LOCAL_ABORT");
  }
  txn = txn_of(w, tx);
  if (txn != nullptr && txn->is_write) {
    while (!txn->final_data && txn->data_accepted < txn->beats) {
      if (timed) wait_cycles(w, tx, std::max(1, w.cfg.axi_handshake_cycles));
      const bool last = txn->data_accepted + 1 >= txn->beats;
      w.axi_bridge.port.write_beat(tx.axi_bridge.attempt_index, last, true, static_cast<long long>(w.now_ns()));
      ++tx.axi_bridge.drain_beats;
      ++tx.axi_bridge.w_handshakes;
      tx.proto.beats_accepted = tx.axi_bridge.w_handshakes;
      stamp(w, tx, std::string("W_HS_DRAIN_") + std::to_string(tx.axi_bridge.w_handshakes));
      if (last) {
        tx.t_w_last_hs_ns = w.now_ns();
        tx.axi_bridge.wlast_accepted = true;
        stamp(w, tx, "W_LAST");
      }
      txn = txn_of(w, tx);
      if (txn == nullptr) break;
    }
  }
  tx.axi_bridge.abort_done = true;
  txn = txn_of(w, tx);
  if (txn != nullptr && txn->response_valid) publish_local(w, tx);
}

void axi_bridge_accept(World& w, Transaction& tx, std::uint32_t slot, std::uint64_t epoch) {
  (void)slot;
  (void)epoch;
  tx.axi_bridge.in_accept = true;
  if (tx.axi_bridge.attempt_index < 0) {
    axi_bridge::Request req;
    req.axi_id = static_cast<int>(tx.axi_id);
    req.is_write = tx.is_write;
    req.beats = std::max(1, tx.proto.burst_len);
    req.address = tx.address;
    req.side_effecting = tx.axi_bridge.side_effecting;
    req.exclusive = tx.axi_bridge.exclusive;
    const int logical = w.axi_bridge.port.admit(req);
    if (logical < 0) {
      tx.axi_bridge.refused_quiesce = true;
      tx.axi_bridge.in_accept = false;
      stamp(w, tx, "ISSUE_REFUSED_QUIESCE");
      w.abandon(tx, false, false);
      return;
    }
    tx.axi_bridge.logical = logical;
    tx.axi_bridge.attempt_index = w.axi_bridge.port.master.open_index(logical);
    w.axi_bridge.port.spawned_attempts.insert(tx.axi_bridge.attempt_index);
    remember_template(w, tx);
  }
  bind_identity(w, tx);
  if (w.run.axi_bridge_stimulus.subject_watchdog_ns >= 0 && is_subject(w, tx)) {
    w.axi_bridge.port.arm_watchdog(tx.axi_bridge.logical, static_cast<long long>(w.run.axi_bridge_stimulus.subject_watchdog_ns));
  }
  w.axi_bridge.port.master.set_now(static_cast<long long>(w.now_ns()));

  const std::uint64_t address = tx.address;
  const int data = tx.data;
  stamp(w, tx, tx.is_write ? "AW_VALID" : "AR_VALID");
  if (tx.is_write) tx.t_aw_valid_ns = w.now_ns();
  wait_cycles(w, tx, w.cfg.axi_bridge.aw_valid_lead_cycles);
  wait_cycles(w, tx, w.cfg.axi_bridge.aw_ready_delay_cycles);
  if (link_aborting(w) || tx.axi_bridge.abort_requested) {
    tx.axi_bridge.in_accept = false;
    axi_bridge_service_abort(w, tx, true);
    return;
  }
  // @need-ids: AXI_ISSUE_L_AXI_015
  if (tx.address != address || tx.data != data) {
    w.internal_errors.push_back("offered AXI information changed while backpressured");
  }
  wait_cycles(w, tx, std::max(1, w.cfg.axi_handshake_cycles));
  auto hs = w.axi_bridge.port.address_handshake(tx.axi_bridge.attempt_index, static_cast<long long>(w.now_ns()));
  if (!hs.address_accepted) {
    tx.axi_bridge.in_accept = false;
    w.abandon(tx, link_aborting(w), false);
    return;
  }
  tx.visible.axi_accepted = true;
  tx.proto.state = AxiProtoState::Outstanding;
  tx.proto.t_accepted_ns = w.now_ns();
  tx.t_aw_hs_ns = w.now_ns();
  tx.proto.beats_accepted = 0;
  stamp(w, tx, tx.is_write ? "AW_HS" : "AR_HS");
  w.note(tx, Phase::AxiAccepted, "AXI", "v05 address handshake T" + std::to_string(tx.logical_id));
  // The legacy transaction watchdog is not armed. The bridge timer is the one watchdog.

  if (tx.is_write && w.run.axi_bridge_stimulus.premature_probe) {
    const bool refused = !w.axi_bridge.port.master.bridge.offer_target(txn_of(w, tx)->index, axi_bridge::kSlverr, 0,
                                                                static_cast<long long>(w.now_ns()));
    stamp(w, tx, refused ? "PREMATURE_BVALID_REFUSED" : "PREMATURE_BVALID_ESCAPED");
  }

  if (tx.is_write) {
    const int beats = std::max(1, tx.proto.burst_len);
    const bool subject = is_subject(w, tx);
    for (int beat = 0; beat < beats; ++beat) {
      const bool last = beat + 1 == beats;
      if (subject && w.run.axi_bridge_stimulus.omit_final_beat && last) {
        stamp(w, tx, "FINAL_BEAT_ABSENT");
        tx.axi_bridge.in_accept = false;
        conclude_stall(w, tx, "UnresolvedMasterData");
        return;
      }
      if (w.run.axi_bridge_stimulus.abort_after_wbeats >= 0 && beat >= w.run.axi_bridge_stimulus.abort_after_wbeats) {
        tx.axi_bridge.abort_requested = true;
        w.axi_bridge.port.master.set_link(axi_bridge::LinkPhase::LinkError);
        w.request(RecoveryCmd::LinkError);
        tx.axi_bridge.in_accept = false;
        axi_bridge_service_abort(w, tx, true);
        return;
      }
      if (link_aborting(w) || tx.axi_bridge.abort_requested) {
        tx.axi_bridge.in_accept = false;
        axi_bridge_service_abort(w, tx, true);
        return;
      }
      if (beat == 0) {
        tx.t_w_valid_ns = w.now_ns();
        stamp(w, tx, "W_VALID_0");
      } else {
        stamp(w, tx, "W_VALID_" + std::to_string(beat));
      }
      if (last) {
        tx.axi_bridge.wlast_offered = true;
        stamp(w, tx, "W_LAST_OFFERED");
      }
      if (subject && w.run.axi_bridge_stimulus.wlast_ready_low && last) {
        w.axi_bridge.port.write_beat(tx.axi_bridge.attempt_index, true, false, true, static_cast<long long>(w.now_ns()));
        stamp(w, tx, "W_READY_LOW");
        tx.axi_bridge.in_accept = false;
        conclude_stall(w, tx, "UnresolvedMasterData");
        return;
      }
      wait_cycles(w, tx, w.cfg.axi_bridge.w_valid_lead_cycles);
      wait_cycles(w, tx, w.cfg.axi_bridge.w_ready_delay_cycles);
      if (last && w.cfg.axi_bridge.final_w_delay_cycles > 0) wait_cycles(w, tx, w.cfg.axi_bridge.final_w_delay_cycles);
      // @need-ids: AXI_ISSUE_L_AXI_015
      if (tx.address != address || tx.data != data) {
        w.internal_errors.push_back("write beat changed while backpressured");
      }
      if (link_aborting(w) || tx.axi_bridge.abort_requested) {
        tx.axi_bridge.in_accept = false;
        axi_bridge_service_abort(w, tx, true);
        return;
      }
      wait_cycles(w, tx, std::max(1, w.cfg.axi_handshake_cycles));
      const bool drop_wlast = subject && (w.run.axi_bridge_stimulus.accept_without_wlast || w.run.axi_bridge_stimulus.withhold_wlast);
      const bool assert_wlast = last && !drop_wlast;
      w.axi_bridge.port.write_beat(tx.axi_bridge.attempt_index, assert_wlast, true, static_cast<long long>(w.now_ns()));
      ++tx.axi_bridge.w_handshakes;
      tx.proto.beats_accepted = tx.axi_bridge.w_handshakes;
      stamp(w, tx, "W_HS_" + std::to_string(beat));
      if (assert_wlast) {
        tx.t_w_last_hs_ns = w.now_ns();
        tx.axi_bridge.wlast_accepted = true;
        stamp(w, tx, "W_LAST");
      } else if (last && drop_wlast) {
        stamp(w, tx, "WLAST_ABSENT");
        tx.axi_bridge.in_accept = false;
        conclude_stall(w, tx, "UnresolvedMasterWlast");
        return;
      }
    }
  }

  if (!w.axi_bridge.port.ready_for_transport(tx.axi_bridge.attempt_index)) {
    tx.axi_bridge.in_accept = false;
    conclude_stall(w, tx, "UnresolvedMasterData");
    return;
  }
  if (tx.is_write && (tx.t_aw_hs_ns < 0 || tx.t_w_last_hs_ns < 0 || !tx.axi_bridge.wlast_accepted)) {
    w.internal_errors.push_back(
        "store-and-forward profile: packed write enqueued before address and final write-data handshakes");
    tx.axi_bridge.in_accept = false;
    return;
  }
  tx.axi_bridge.transport_entered = true;
  w.axi_bridge.port.mark_transport();
  tx.axi_bridge.in_accept = false;
  w.aou_q.push(w.slot_index(tx));
  w.progress.notify(sc_core::SC_ZERO_TIME);
}

void axi_bridge_complete(World& w, Transaction& tx) {
  if (tx.axi_bridge.attempt_index < 0 || tx.visible.classified) {
    if (tx.visible.classified) {
      ++tx.bridge.late_responses_discarded;
      ++w.late_responses_discarded;
      stamp(w, tx, "LATE_OR_DUPLICATE_COMPLETION_DISCARD");
    }
    return;
  }
  axi_bridge::Txn* txn = txn_of(w, tx);
  if (txn == nullptr) return;
  if (txn->protocol_complete || tx.bridge.local_closed) {
    ++tx.bridge.late_responses_discarded;
    ++w.late_responses_discarded;
    stamp(w, tx, "DUPLICATE_RESPONSE_DISCARD");
    tx.bridge.pending_local_slverr = false;
    return;
  }

  const bool local = tx.axi_bridge.local_published || txn->origin == axi_bridge::Origin::Watchdog || txn->origin == axi_bridge::Origin::LocalAbort;
  if (!local && !tx.axi_bridge.target_noted) {
    if (tx.axi_bridge.note_delay_cycles > 0 && tx.axi_bridge.note_due_ns < 0) {
      tx.axi_bridge.note_due_ns = w.now_ns() + tx.axi_bridge.note_delay_cycles * w.cfg.clock_period_ns;
    }
    if (tx.axi_bridge.note_due_ns >= 0 && w.now_ns() + 1e-9 < tx.axi_bridge.note_due_ns) {
      requeue(w, tx);
      return;
    }
    if (!w.cfg.axi_bridge.tie_break.empty() && txn->arm_ns >= 0) {
      const long long now = static_cast<long long>(w.now_ns());
      txn->timeout_ns = std::max(0LL, now - txn->arm_ns);
      w.axi_bridge.port.master.set_now(now);
      w.axi_bridge.tie_applied = w.cfg.axi_bridge.tie_break;
      if (w.cfg.axi_bridge.tie_break == "watchdog_then_offer") w.axi_bridge.port.master.bridge.tick_watchdog();
    }
    txn = txn_of(w, tx);
    if (txn != nullptr && txn->origin != axi_bridge::Origin::Watchdog && txn->origin != axi_bridge::Origin::LocalAbort) {
      const int code = tx.axi_bridge.forced_code >= 0 ? tx.axi_bridge.forced_code : policy_code(tx.proto.resp);
      w.axi_bridge.port.note_target(tx.axi_bridge.attempt_index, code, 0, -1, static_cast<long long>(w.now_ns()));
      if (w.cfg.axi_bridge.tie_break == "offer_then_watchdog") {
        w.axi_bridge.port.master.bridge.tick_watchdog();
        w.axi_bridge.tie_applied = w.cfg.axi_bridge.tie_break;
      }
    }
    tx.axi_bridge.target_noted = true;
    txn = txn_of(w, tx);
  }
  txn = txn_of(w, tx);
  if (txn == nullptr) return;
  if (!txn->response_valid) {
    if (txn->terminal == axi_bridge::Terminal::BlockedOnOlderSameId) {
      const bool stamped = !tx.axi_bridge.axi_log.empty() &&
                           tx.axi_bridge.axi_log.back().find("HELD_SAME_ID") != std::string::npos;
      if (!stamped) stamp(w, tx, "HELD_SAME_ID");
    }
    requeue(w, tx);
    return;
  }
  // @need-ids: AXI_ISSUE_L_AXI_001, PROJECT_V05_ERR_008
  if (txn->is_write) {
    if (tx.t_resp_valid_ns < 0) {
      tx.t_resp_valid_ns = w.now_ns();
      tx.proto.t_resp_ready_ns = tx.t_resp_valid_ns;
      stamp(w, tx, "B_VALID");
    }
  } else {
    const std::string key = "R_VALID_" + std::to_string(tx.axi_bridge.r_handshakes);
    bool seen = false;
    for (const auto& line : tx.axi_bridge.axi_log) {
      if (line.find(key) != std::string::npos) seen = true;
    }
    if (!seen) {
      if (tx.t_resp_valid_ns < 0) {
        tx.t_resp_valid_ns = w.now_ns();
        tx.proto.t_resp_ready_ns = tx.t_resp_valid_ns;
      }
      stamp(w, tx, key);
    }
  }
  latch_offer(w, tx, txn);
  if (w.run.axi_bridge_stimulus.replace_offer_probe && tx.is_write) {
    bool probed = false;
    for (const auto& line : tx.axi_bridge.axi_log) {
      if (line.find("OFFER_REPLACEMENT_") != std::string::npos) probed = true;
    }
    if (!probed) {
      const int other = txn->resp == 0 ? axi_bridge::kSlverr : axi_bridge::kOkay;
      const bool refused =
          !w.axi_bridge.port.master.bridge.offer_target(txn->index, other, 0, static_cast<long long>(w.now_ns()));
      stamp(w, tx, refused ? "OFFER_REPLACEMENT_REFUSED" : "OFFER_REPLACEMENT_ESCAPED");
      txn = txn_of(w, tx);
      if (txn == nullptr) return;
    }
  }
  const int ready_cycles =
      tx.axi_bridge.ready_delay_cycles >= 0 ? tx.axi_bridge.ready_delay_cycles : w.cfg.axi_resp_ready_delay_cycles;
  if (w.run.axi_bridge_stimulus.withhold_ready) {
    conclude_stall(w, tx, "UnresolvedMasterReady");
    tx.bridge.pending_local_slverr = false;
    return;
  }
  if (!txn->is_write && w.run.axi_bridge_stimulus.withhold_after_rbeats >= 0 &&
      tx.axi_bridge.r_handshakes >= w.run.axi_bridge_stimulus.withhold_after_rbeats) {
    Transaction::ReadBeatObs beat;
    beat.offered = true;
    beat.offer_valid = txn->resp >= 0;
    beat.offered_code = txn->resp;
    beat.offer_ns = w.now_ns();
    if (txn->read_cursor < static_cast<int>(txn->read_beats.size())) {
      const auto& rec = txn->read_beats[static_cast<std::size_t>(txn->read_cursor)];
      if (rec.rresp >= 0) {
        beat.offer_valid = true;
        beat.offered_code = rec.rresp;
      }
    }
    tx.axi_bridge.read_beats.push_back(beat);
    conclude_stall(w, tx, "UnresolvedMasterReady");
    return;
  }
  if (ready_cycles > 0) {
    if (tx.axi_bridge.ready_due_ns < 0) tx.axi_bridge.ready_due_ns = w.now_ns() + ready_cycles * w.cfg.clock_period_ns;
    if (w.now_ns() + 1e-9 < tx.axi_bridge.ready_due_ns) {
      tx.proto.resp_backpressured = true;
      requeue(w, tx);
      return;
    }
  }
  if (w.cfg.completion_cycles > 0) {
    sc_core::wait(w.cycles(w.cfg.completion_cycles));
  }
  txn = txn_of(w, tx);
  if (txn == nullptr || txn->protocol_complete) return;
  if (w.run.axi_bridge_stimulus.abort_after_rbeats >= 0 && !txn->is_write && tx.axi_bridge.r_handshakes >= w.run.axi_bridge_stimulus.abort_after_rbeats &&
      !tx.axi_bridge.abort_done) {
    w.axi_bridge.port.begin_source_abort(tx.axi_bridge.attempt_index, static_cast<long long>(w.now_ns()));
    tx.axi_bridge.abort_done = true;
    stamp(w, tx, "READ_ABORT_REMAINING");
    txn = txn_of(w, tx);
  }
  const auto hs = w.axi_bridge.port.handshake(tx.axi_bridge.attempt_index, true, static_cast<long long>(w.now_ns()));
  txn = txn_of(w, tx);
  if (!txn->is_write) {
    ++tx.axi_bridge.r_handshakes;
    tx.proto.beats_responded = tx.axi_bridge.r_handshakes;
    int rresp = txn->resp;
    if (tx.axi_bridge.r_handshakes - 1 < static_cast<int>(txn->read_beats.size())) {
      rresp = txn->read_beats[static_cast<std::size_t>(tx.axi_bridge.r_handshakes - 1)].rresp;
    }
    tx.axi_bridge.rresp.push_back(rresp);
    Transaction::ReadBeatObs beat;
    beat.offered = true;
    beat.offer_valid = true;
    beat.offered_code = rresp;
    beat.offer_ns = tx.visible.t_resp_offer_ns >= 0 ? tx.visible.t_resp_offer_ns : w.now_ns();
    beat.accepted = true;
    beat.accept_valid = true;
    beat.accepted_code = rresp;
    beat.accept_ns = w.now_ns();
    tx.axi_bridge.read_beats.push_back(beat);
    stamp(w, tx, "R_HS_" + std::to_string(tx.axi_bridge.r_handshakes) + "_RRESP_" + std::to_string(rresp));
    if (hs.protocol_complete) {
      tx.proto.rlast_seen = true;
      stamp(w, tx, "R_LAST");
    } else {
      tx.axi_bridge.ready_due_ns = -1;
      return;
    }
  } else {
    stamp(w, tx, "B_HS");
    tx.proto.beats_responded = 1;
  }
  if (!hs.protocol_complete) return;

  const axi_bridge::AttemptRecord& at = w.axi_bridge.port.master.attempts[static_cast<std::size_t>(tx.axi_bridge.attempt_index)];
  tx.axi_bridge.origin = at.origin != nullptr ? at.origin : "";
  tx.axi_bridge.block_reason = at.block_reason != nullptr ? at.block_reason : "";
  tx.axi_bridge.terminal = txn->terminal == axi_bridge::Terminal::None ? "" : axi_bridge::terminal_name(txn->terminal);
  tx.axi_bridge.id_fault = w.axi_bridge.port.master.per_id[at.axi_id].fault;
  tx.axi_bridge.internal_deadlock = txn->internal_deadlock;
  tx.axi_bridge.knowledge = static_cast<int>(at.knowledge);
  tx.axi_bridge.knowledge_basis = at.knowledge == axi_bridge::Knowledge::Indeterminate
                               ? "slverr_or_decerr_effect_unknown"
                               : axi_bridge::effect_knowledge_basis(at.policy_resp == axi_bridge::kDecerr ? axi_bridge::kSlverr : at.policy_resp,
                                                             txn->origin);
  if (at.policy_resp == axi_bridge::kDecerr) tx.axi_bridge.knowledge_basis = "injected_decerr_not_addr_window";
  RespSource source = RespSource::Target;
  if (txn->origin == axi_bridge::Origin::Watchdog) source = RespSource::Watchdog;
  else if (txn->origin == axi_bridge::Origin::LocalAbort) source = RespSource::Bridge;
  tx.bridge.pending_local_slverr = false;
  AxiResp accepted = axi_code(at.policy_resp);
  if (tx.is_write && tx.visible.resp_offer_valid) accepted = tx.visible.offered_resp;
  w.complete_resp(tx, accepted, source);
  tx.proto.bready_accepted = true;
  if (w.run.axi_bridge_stimulus.duplicate_probe) {
    const bool again = !w.axi_bridge.port.master.bridge.offer_target(txn->index, axi_bridge::kSlverr, 0, static_cast<long long>(w.now_ns()));
    stamp(w, tx, again ? "DUPLICATE_RESPONSE_REFUSED" : "DUPLICATE_RESPONSE_ESCAPED");
  }
  w.progress.notify(sc_core::SC_ZERO_TIME);
}

void axi_bridge_policy_tick(World& w) {
  if (!w.cfg.axi_bridge.enabled) return;
  const long long now = static_cast<long long>(w.now_ns());
  axi_bridge_sync_link(w);
  w.axi_bridge.port.master.set_now(now);
  w.axi_bridge.port.tick(now);
  if (link_aborting(w)) {
    for (auto& tx : w.txns) {
      if (!tx.axi_bridge.in_accept && !tx.axi_bridge.abort_done && tx.axi_bridge.attempt_index >= 0 && !tx.visible.classified) {
        axi_bridge_service_abort(w, tx, false);
      }
    }
  }
  for (auto& tx : w.txns) {
    if (tx.visible.classified || tx.axi_bridge.attempt_index < 0) continue;
    axi_bridge::Txn* txn = txn_of(w, tx);
    if (txn == nullptr || txn->protocol_complete) continue;
    if (txn->response_valid && txn->origin != axi_bridge::Origin::Target && txn->origin != axi_bridge::Origin::None &&
        !tx.axi_bridge.local_published) {
      publish_local(w, tx);
    }
    const bool stalled = txn->assumption_violated || txn->terminal == axi_bridge::Terminal::UnresolvedMasterData ||
                         txn->terminal == axi_bridge::Terminal::UnresolvedMasterWlast ||
                         txn->terminal == axi_bridge::Terminal::UnresolvedMasterReady;
    const bool blocked = txn->terminal == axi_bridge::Terminal::BlockedOnOlderSameId && !txn->response_valid;
    const bool master_held = w.run.axi_bridge_stimulus.withhold_wlast || w.run.axi_bridge_stimulus.withhold_ready || w.run.axi_bridge_stimulus.omit_final_beat ||
                             w.run.axi_bridge_stimulus.accept_without_wlast || w.run.axi_bridge_stimulus.wlast_ready_low ||
                             w.run.axi_bridge_stimulus.withhold_after_rbeats >= 0;
    if (stalled || (blocked && master_held)) {
      conclude_stall(w, tx, axi_bridge::terminal_name(txn->terminal));
    }
  }
  if (w.cfg.axi_bridge.software_reissue && !w.axi_bridge.software_spawned && !w.axi_bridge.port.master.logicals.empty()) {
    const auto& first = w.axi_bridge.port.master.logicals.front();
    bool ready = first.reported;
    if (w.cfg.axi_bridge.software_overlap) {
      ready = false;
      for (const auto& tx : w.txns) {
        if (tx.axi_bridge.logical == first.id && tx.axi_bridge.transport_entered && !tx.visible.classified) ready = true;
      }
    }
    if (ready) {
      const int neu = w.axi_bridge.port.master.software_reissue(first.id);
      w.axi_bridge.software_spawned = true;
      w.axi_bridge.software_pending = false;
      if (neu >= 0) {
        const int attempt = w.axi_bridge.port.master.open_index(neu);
        if (attempt >= 0) {
          w.axi_bridge.port.spawned_attempts.insert(attempt);
          spawn_attempt(w, attempt);
        }
      }
    }
  }
  for (int attempt : w.axi_bridge.port.take_unspawned()) spawn_attempt(w, attempt);
  w.progress.notify(sc_core::SC_ZERO_TIME);
  if (w.axi_bridge.port.master.quiesced && !w.axi_bridge.quiesce_noted) {
    w.axi_bridge.quiesce_noted = true;
    int open = 0;
    for (const auto& tx : w.txns) {
      if (!tx.visible.classified && !tx.axi_bridge.refused_quiesce) ++open;
    }
    w.axi_bridge.open_at_quiesce = open;
  }
}

void axi_bridge_arm_target_response(World& w, Transaction& tx, Flit& response) {
  if (!w.cfg.axi_bridge.enabled) return;
  if (tx.axi_bridge.forced_code >= 0) {
    response.resp = axi_code(tx.axi_bridge.forced_code);
    return;
  }
  if (tx.axi_bridge.force_consumed || w.axi_bridge.forced_left <= 0 || w.run.axi_bridge_stimulus.force_resp.empty()) return;
  if (w.run.axi_bridge_stimulus.force_writes_only && !tx.is_write) return;
  tx.axi_bridge.force_consumed = true;
  --w.axi_bridge.forced_left;
  tx.axi_bridge.forced_code = w.run.axi_bridge_stimulus.force_resp == "decerr" ? 3 : 2;
  response.resp = axi_code(tx.axi_bridge.forced_code);
}

void axi_bridge_fill_result(const World& w, RunResult& result) {
  if (!w.cfg.axi_bridge.enabled) {
    result.axi_bridge.level = "not_this_profile";
    return;
  }
  result.axi_bridge.cell = w.cfg.axi_bridge.cell;
  result.axi_bridge.profile = axi_bridge::kIntegratedProfile;
  result.axi_bridge.transport_traversed = w.axi_bridge.port.transport_traversed;
  result.axi_bridge.level = w.axi_bridge.port.transport_traversed ? axi_bridge::kLevelIntegrated : axi_bridge::kLevelTimedMaster;
  result.axi_bridge.master_reissues = w.axi_bridge.port.master.master_reissues;
  result.axi_bridge.software_reissues = w.axi_bridge.port.master.software_reissues;
  result.axi_bridge.policy_transport_replays = w.axi_bridge.port.master.ucie_transport_replays;
  result.axi_bridge.link_transparent_retries = w.link.transparent_retries;
  result.axi_bridge.quiesced = w.axi_bridge.port.master.quiesced;
  result.axi_bridge.consec = w.axi_bridge.port.master.consec;
  result.axi_bridge.issues_refused = w.axi_bridge.port.master.issues_refused_quiesce;
  result.axi_bridge.retries_aborted_link = w.axi_bridge.port.master.retries_aborted_link;
  result.axi_bridge.retries_aborted_quiesce = w.axi_bridge.port.master.retries_aborted_quiesce;
  result.axi_bridge.addr_window = w.axi_bridge.port.master.addr_window_implemented;
  result.axi_bridge.exclusive_implemented = w.axi_bridge.port.master.exclusive_implemented;
  result.axi_bridge.wdt_mst = w.axi_bridge.port.master.wdt_mst_implemented;
  result.axi_bridge.generationless_key = w.axi_bridge.port.master.uses_generationless_key;
  result.axi_bridge.open_at_quiesce = w.axi_bridge.open_at_quiesce;
  result.axi_bridge.read_applies = w.target.read_applies;
  result.axi_bridge.tie_applied = w.axi_bridge.tie_applied;
  result.axi_bridge.recovery_notes = w.axi_bridge.recovery_notes;
  result.axi_bridge.timing_profile = w.cfg.axi_bridge.timing_profile;
  result.axi_bridge.configured_linkerror_residency_ns = w.cfg.link_error_residency_ns;
  result.axi_bridge.linkerror_enter_ns = w.link.link_error_enter_ns;
  result.axi_bridge.linkerror_exit_ns = w.link.link_error_exit_ns;
  result.axi_bridge.retrain_enter_ns = w.link.retrain_enter_ns;
  result.axi_bridge.retrain_exit_ns = w.link.retrain_exit_ns;
  result.axi_bridge.linkreset_enter_ns = w.link.link_reset_enter_ns;
  result.axi_bridge.linkreset_exit_ns = w.link.link_reset_exit_ns;
  result.axi_bridge.transport_permitted_ns = w.link.recovery_time_ns;
  if (w.target.memory.count(0x1000) != 0) result.axi_bridge.mem_value = w.target.memory.at(0x1000);
  if (w.target.memory.count(0x1800) != 0) result.axi_bridge.mem_value = w.target.memory.at(0x1800);
  int apps = 0;
  for (const auto& item : w.target.write_applications) apps += item.second;
  result.axi_bridge.write_apps = apps;
}

}  // namespace ucie
