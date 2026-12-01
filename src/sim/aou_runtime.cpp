#include "sim/aou_runtime.hpp"
#include "sim/world.hpp"
#include <limits>
#include <algorithm>
#include <stdexcept>

namespace ucie {
namespace {
// @need-ids: AOU08_CRD_002, AOU08_CRD_003, AOU08_CRD_009
aou08::Config protocol_config(const World& w) {
  aou08::Config c;
  c.rps = w.cfg.aou08_basic ? static_cast<unsigned>(w.cfg.aou08_rps) : 1;
  for (unsigned rp = 0; rp < c.rps && rp < 4; ++rp)
    c.capacity[rp].fill(static_cast<unsigned>(w.cfg.aou08_capacity));
  return c;
}
AouState state(aou08::State s) {
  switch (s) {
    case aou08::State::Disabled: return AouState::Disabled;
    case aou08::State::Activate: return AouState::Activate;
    case aou08::State::Enabled: return AouState::Enabled;
    case aou08::State::Deactivate: return AouState::Deactivate;
    case aou08::State::Error: return AouState::Error;
  }
  return AouState::Error;
}

}
// @need-ids: AXI_ISSUE_L_AXI_003, AXI_ISSUE_L_AXI_020, NUVUS_MODEL_RUN_003
std::string aou08_issue_error(const Config& cfg, const Issue& i) {
  if (i.axis.enabled || i.axi5.enabled || i.axi5.form != Axi5AtomicForm::None ||
      i.axi5.wpoison || i.axi5.awtrace || i.axi5.wtrace || i.axi5.exclusive ||
      (i.op != OpKind::MemoryWrite && i.op != OpKind::MemoryRead) ||
      i.burst_len < 1 || i.burst_len > 256 || i.aou.size > 7 ||
      i.aou.rp >= static_cast<unsigned>(cfg.aou08_rps) ||
      (i.aou.data_bytes != 32 && i.aou.data_bytes != 64 && i.aou.data_bytes != 128) ||
      (1u << i.aou.size) > i.aou.data_bytes ||
      ((i.address & 4095) / (1u << i.aou.size) + i.burst_len) * (1u << i.aou.size) > 4096 ||
      i.axi_id > 1023)
    return "AoU 0.8 binding requires Basic Profile memory requests: INCR, 1..256 beats, 4KiB boundary, legal width/RP/ID";
  try {
    aou08::Message probe; probe.rp=i.aou.rp; probe.size=i.aou.size; probe.user=i.aou.user;
    probe.prot=i.aou.prot; probe.cache=i.aou.cache; probe.qos=i.aou.qos;
    aou08::encode(probe);
  } catch (const std::invalid_argument& error) {
    return error.what();
  }
  if (!i.aou.writes.empty() && i.aou.writes.size() != static_cast<unsigned>(i.burst_len))
    return "AoU write beat count must match AWLEN";
  unsigned beat=0;
  for (const auto& b : i.aou.writes) {
    if (b.data.size()!=i.aou.data_bytes || b.strobes.size()!=i.aou.data_bytes/8 || b.user>65535)
      return "AoU AXI write vector width mismatch";
    const auto address=aou08::beat_address(i.address,i.aou.size,beat++);
    const auto lane=address%i.aou.data_bytes;
    const auto count=(1u<<i.aou.size)-address%(1u<<i.aou.size);
    for(unsigned n=0;n<i.aou.data_bytes;++n)
      if ((b.strobes[b.strobes.size()-1-n/8]>>(n%8)&1) && (n<lane || n>=lane+count))
        return "AoU WSTRB outside transfer byte lanes";
  }
  aou08::Message data; data.type=aou08::Type::WriteData;
  data.data.resize(i.aou.data_bytes); data.strobes.resize(i.aou.data_bytes/8);
  if (cfg.aou08_capacity < static_cast<int>(aou08::granules(data)))
    return "AoU receive capacity must hold a complete data message";
  return {};
}

// @need-ids: AOU08_ACT_004, AOU08_PRO_002, AOU08_PRO_003
AouRuntime::AouRuntime(World& w)
    : endpoints{aou08::Endpoint(protocol_config(w)), aou08::Endpoint(protocol_config(w))}, w_(w) {
  if (!w.cfg.aou08_basic) return;
  if (w.cfg.aou08_rps < 1 || w.cfg.aou08_rps > 4 || w.cfg.aou08_capacity < 8 || w.cfg.aou08_capacity > 65535 ||
      w.cfg.aou08_activation_timeout_ns <= 0 || !w.cfg.aou08_streaming ||
      (w.cfg.aou08_fdi_bytes!=32 && w.cfg.aou08_fdi_bytes!=64 && w.cfg.aou08_fdi_bytes!=128 && w.cfg.aou08_fdi_bytes!=256) ||
      w.cfg.aou08_fdi_stall_cycles<0 || !w.cfg.retry_enabled || !w.cfg.crc_enabled ||
      w.cfg.executable_flit_format || w.cfg.axi_bridge.enabled || w.cfg.axis5_profile_enabled ||
      w.cfg.format_number != 6 || w.cfg.single_inflight_slot || w.max_unacked() > 127 || w.max_unacked() < 1 ||
      w.cfg.axi5_mm_p1_enabled || w.cfg.axis_profile_enabled ||
      !w.run.retrain_preserves_retry || w.run.tx_qos.virtual_channels)
    throw std::invalid_argument("AoU 0.8 binding requires Format 6, CRC/retry, capacity 8..65535, and no experimental bridge/slot mode");
  for (const auto& i : w.run.issues) {
    const std::string why = aou08_issue_error(w.cfg, i);
    if (!why.empty()) throw std::invalid_argument(why);
  }
  aou08::validate_pair(endpoints[0].config(), endpoints[1].config());
}
// @need-ids: AOU08_ACT_004, AOU08_ACT_005
bool AouRuntime::transport_active() const {
  return ready_ && (w_.link.state == LinkState::Active || w_.link.state == LinkState::Recovering) &&
      endpoints[0].state() != aou08::State::Error && endpoints[1].state() != aou08::State::Error;
}
void AouRuntime::sync_state() {
  const auto a = state(endpoints[0].state()), b = state(endpoints[1].state());
  if (a != w_.link.aou_a || b != w_.link.aou_b) {
    w_.link.aou_a = a; w_.link.aou_b = b;
    w_.log(TraceLevel::Summary, "aou08_state", "AoU", nullptr,
           "wire handshake state A=" + std::to_string(static_cast<int>(a)) + " B=" + std::to_string(static_cast<int>(b)));
    w_.link.state_ev.notify(sc_core::SC_ZERO_TIME);
    changed.notify(sc_core::SC_ZERO_TIME);
  }
}
// @need-ids: AOU08_ACT_003, AOU08_ACT_006, AOU08_CRD_009
bool AouRuntime::start() {
  // Timed Rx_active_req/Sts handshake precedes pl_state_sts Active. The model
  // exposes selected Format/Protocol and refuses incompatible selections.
  sc_core::wait(w_.cycles(1));
  w_.log(TraceLevel::Summary,"fdi_rx_active","FDI",nullptr,"Rx_active_req/Sts accepted; Streaming Format 6 selected");
  for (auto& ep : endpoints) {
    if (ep.state() == aou08::State::Error) ep.recover();
    ep.transport_ready(w_.cfg.format_number, w_.cfg.aou08_streaming); ep.activate();
  }
  ready_ = true;
  changed.notify(sc_core::SC_ZERO_TIME);
  w_.set_state(LinkState::Recovering);
  sync_state();
  const double deadline = w_.now_ns() + w_.cfg.aou08_activation_timeout_ns;
  while (endpoints[0].state() != aou08::State::Enabled || endpoints[1].state() != aou08::State::Enabled) {
    if (!ready_ || w_.now_ns() >= deadline) {
      fail("AoU activation did not complete");
      return false;
    }
    sc_core::wait(sc_core::sc_time(deadline-w_.now_ns(), sc_core::SC_NS), changed);
  }
  ++activations;
  return true;
}
// @need-ids: AOU08_ACT_005
void AouRuntime::fail(const std::string& reason) {
  ready_ = false;
  for (auto& ep : endpoints) ep.fail(reason);
  for (int side = 0; side < 2; ++side) { pending_[side].clear(); frames_[side].clear(); }
  for (unsigned rp=0;rp<4;++rp) { aw_[rp].clear(); wd_[rp].clear(); }
  assembling_.clear();
  sync_state();
}
// @need-ids: AOU08_ACT_005
void AouRuntime::flush() {
  fail("transport flushed");
  ids_.clear(); request_ids_.clear(); diagnostic_ids_.clear(); diagnostic_response_ids_.clear(); slots_.clear(); response_beats_.clear();
  reservations_.clear(); assembling_.clear();
  for (unsigned rp=0;rp<4;++rp) { diagnostic_writes_[rp].clear(); aw_[rp].clear(); wd_[rp].clear(); }
  for (int side = 0; side < 2; ++side) {
    frames_[side].clear(); pending_[side].clear(); diagnostics_[side].reset();
    received[side].notify(sc_core::SC_ZERO_TIME);
  }
}
// @need-ids: AOU08_PKG_001, AOU08_PKG_002, AOU08_PRO_002
void AouRuntime::submit(std::uint32_t slot) {
  auto& tx = w_.slot(slot);
  const auto epoch = w_.link.epoch;
  while (slots_.size() >= 1024) {
    sc_core::wait(changed | w_.link.flushed);
    if (epoch != w_.link.epoch) return;
  }
  aou08::Message req;
  req.type = tx.is_write ? aou08::Type::WriteReq : aou08::Type::ReadReq;
  req.id = tx.axi_id % 1024; req.rp=tx.aou.rp; req.size=tx.aou.size;
  req.address=tx.address; req.len=tx.proto.burst_len-1;
  req.user=tx.aou.user; req.lock=tx.aou.lock; req.prot=tx.aou.prot;
  req.cache=tx.aou.cache; req.qos=tx.aou.qos;
  const auto k=key(req);
  ids_[k].push_back(slot); request_ids_[k].push_back(slot); diagnostic_ids_[k].push_back(slot);
  slots_[slot]=k; response_beats_[slot]=0;
  tx.aou.received_writes.clear(); tx.aou.target_responses.clear(); tx.aou.received_responses.clear(); tx.aou.accepted_responses=0; tx.aou.response_error=0;
  if (!endpoints[0].send(req)) throw std::runtime_error("AoU request submitted outside ENABLED");
  if (tx.is_write) for (int beat=0;beat<tx.proto.burst_len;++beat) {
    aou08::Message data; data.type=aou08::Type::WriteData; data.rp=req.rp;
    data.data.resize(tx.aou.data_bytes); data.strobes.resize(tx.aou.data_bytes/8);
    if (!tx.aou.writes.empty()) {
      const auto& b=tx.aou.writes[beat]; data.data=b.data; data.strobes=b.strobes; data.user=b.user;
    } else {
      const auto address=aou08::beat_address(req.address,req.size,beat);
      const auto count=(std::uint64_t{1}<<req.size)-(address% (std::uint64_t{1}<<req.size));
      for (std::uint64_t n=0; n<count; ++n) {
        const auto a=address+n;
        const auto lane=a%data.data.size();
        data.data[data.data.size()-1-lane]=static_cast<std::uint32_t>(tx.data) >> (8*((a-address)%4));
        data.strobes[data.strobes.size()-1-lane/8] |= 1u<<(lane%8);
      }
    }
    if (tx.aou.full_write && std::all_of(data.strobes.begin(),data.strobes.end(),[](auto b){return b==255;}))
      data.type=aou08::Type::WriteDataFull;
    endpoints[0].send(data); diagnostic_writes_[req.rp].push_back(slot);
  }
  changed.notify(sc_core::SC_ZERO_TIME);
}
// @need-ids: AOU08_PKG_004
unsigned AouRuntime::key(const aou08::Message& m) const {
  const bool write=m.type==aou08::Type::WriteReq || m.type==aou08::Type::WriteResp;
  return m.rp*2048 + (write ? 1024 : 0) + m.id;
}
// @need-ids: AOU08_PRO_002, NUVUS_MODEL_GT_001
std::string AouRuntime::commit(std::uint32_t slot) {
  if (w_.external_target != nullptr) return commit_external(slot);
  auto& tx=w_.slot(slot); auto& a=tx.aou; const auto& req=a.received_request;
  auto& memory=memory_[req.rp];
  const unsigned monitor=req.rp*1024+req.id;
  const auto begin=req.address;
  const auto end=(begin & ~((std::uint64_t{1}<<req.size)-1)) + ((std::uint64_t(req.len)+1)<<req.size)-1;
  bool perform=true; unsigned response=0;
  if (req.lock) {
    if (!tx.is_write) { reservations_[monitor]={begin,end}; response=1; }
    else {
      const auto found=reservations_.find(monitor);
      perform=found!=reservations_.end() && found->second.begin==begin && found->second.end==end;
      response=perform ? 1 : 0;
      reservations_.erase(monitor);
    }
  }
  if (tx.is_write && perform) {
    for (unsigned beat=0;beat<=req.len;++beat) {
      const auto& m=a.received_writes.at(beat);
      auto address=aou08::beat_address(begin,req.size,beat);
      const auto count=(std::uint64_t{1}<<req.size)-(address%(std::uint64_t{1}<<req.size));
      for (std::uint64_t n=0;n<count;++n) {
        const auto at=address+n;
        auto lane=at%m.data.size();
        bool strobe=m.type==aou08::Type::WriteDataFull || ((m.strobes[m.strobes.size()-1-lane/8]>>(lane%8))&1);
        if (strobe) memory[at]=m.data[m.data.size()-1-lane];
      }
    }
    for (auto it=reservations_.begin();it!=reservations_.end();) {
      if (it->first/1024==req.rp && it->second.begin<=end && begin<=it->second.end) it=reservations_.erase(it);
      else ++it;
    }
    ++w_.target.write_applications[begin];
  }
  if (!tx.is_write) ++w_.target.read_applies;
  if (perform) ++tx.ground.architectural_commit_count;
  a.target_responses.clear();
  for (unsigned beat=0;beat<(tx.is_write?1:req.len+1);++beat) {
    aou08::Message m; m.rp=req.rp; m.id=req.id; m.user=req.user; m.response=response;
    m.type=tx.is_write?aou08::Type::WriteResp:aou08::Type::ReadData;
    if (!tx.is_write) {
      m.data.resize(aou08::read_data_bytes(req.size)); m.last=beat==req.len;
      auto address=aou08::beat_address(begin,req.size,beat);
      const auto count=(std::uint64_t{1}<<req.size)-(address%(std::uint64_t{1}<<req.size));
      for (std::uint64_t n=0;n<count;++n) {const auto at=address+n;m.data[m.data.size()-1-at%m.data.size()]=memory[at];}
    }
    a.target_responses.push_back(std::move(m));
  }
  // Keep the historical scalar observation for narrow legacy workloads.
  std::uint32_t scalar=0;
  for (unsigned n=0;n<std::min<std::uint64_t>(4,(std::uint64_t{1}<<req.size)-begin%(std::uint64_t{1}<<req.size));++n) scalar|=std::uint32_t(memory[begin+n])<<(8*n);
  if (tx.is_write) w_.target.memory[begin]=static_cast<std::int32_t>(scalar);
  return tx.is_write ? (perform ? "AoU memory burst committed" : "AoU exclusive write failed") : "AoU memory burst read";
}
// Same commit point and response construction as commit(), with the access
// performed by World::external_target from the request decoded off the wire.
// Exclusive monitoring is the external target's responsibility.
// @need-ids: AXI_ISSUE_L_AXI_016, AXI_ISSUE_L_AXI_018, NUVUS_MODEL_GT_001, NUVUS_MODEL_EMB_003
std::string AouRuntime::commit_external(std::uint32_t slot) {
  auto& tx=w_.slot(slot);
  const auto req=tx.aou.received_request;
  const auto begin=req.address;
  ExternalTargetOutcome outcome=w_.external_target->execute(tx);
  // execute() may wait; the slot reference stays valid (the pool is reserved).
  auto& a=tx.aou;
  if (outcome.response>3) outcome.response=2;
  if (outcome.performed) {
    if (tx.is_write) ++w_.target.write_applications[begin];
    else ++w_.target.read_applies;
    ++tx.ground.architectural_commit_count;
  }
  a.target_responses.clear();
  for (unsigned beat=0;beat<(tx.is_write?1:req.len+1);++beat) {
    aou08::Message m; m.rp=req.rp; m.id=req.id; m.user=req.user; m.response=outcome.response;
    m.type=tx.is_write?aou08::Type::WriteResp:aou08::Type::ReadData;
    if (!tx.is_write) {
      m.data.resize(aou08::read_data_bytes(req.size)); m.last=beat==req.len;
      auto address=aou08::beat_address(begin,req.size,beat);
      const auto count=(std::uint64_t{1}<<req.size)-(address%(std::uint64_t{1}<<req.size));
      for (std::uint64_t n=0;n<count;++n) {
        const auto at=address+n; const auto offset=at-begin;
        m.data[m.data.size()-1-at%m.data.size()]=offset<outcome.read_bytes.size()?outcome.read_bytes[offset]:0;
      }
    }
    a.target_responses.push_back(std::move(m));
  }
  std::string text=tx.is_write ? "external target write" : "external target read";
  text+=" resp="+std::to_string(outcome.response)+(outcome.performed?" performed":" not performed");
  if (!outcome.note.empty()) text+=" ("+outcome.note+")";
  return text;
}
// @need-ids: AOU08_PRO_002, AOU08_PKG_002
void AouRuntime::respond(std::uint32_t slot) {
  if (!slots_.count(slot) || (endpoints[1].state()!=aou08::State::Enabled && endpoints[1].state()!=aou08::State::Deactivate)) return;
  diagnostic_response_ids_[slots_.at(slot)].push_back(slot);
  for (const auto& m : w_.slot(slot).aou.target_responses)
    if (!endpoints[1].send(m)) throw std::runtime_error("AoU response rejected");
  changed.notify(sc_core::SC_ZERO_TIME);
}

// @need-ids: AOU08_PKG_003, AOU08_PKG_005, AOU08_CRD_001
bool AouRuntime::next(int side, Flit& out) {
  if (frames_[side].empty()) {
    for (const auto& wire : endpoints[side].transmit()) {
      Flit f; f.aou08_payload = true; f.transport = true; f.format_number = 6;
      f.aou08_wire = wire; f.slot = std::numeric_limits<std::uint32_t>::max();
      // Diagnostics never feed receive-side reconstruction.
      for (const auto& m : diagnostics_[side].accept(wire)) {
        if (m.type == aou08::Type::Misc) continue;
        granules_consumed += aou08::granules(m);
        std::uint32_t slot;
        FlitRole role;
        if (m.type == aou08::Type::WriteData || m.type == aou08::Type::WriteDataFull) {
          if (diagnostic_writes_[m.rp].empty()) throw std::runtime_error("unmatched transmitted W");
          slot = diagnostic_writes_[m.rp].front(); diagnostic_writes_[m.rp].pop_front(); role = FlitRole::WriteData;
        } else {
          auto& q=side==0 ? diagnostic_ids_.at(key(m)) : diagnostic_response_ids_.at(key(m));
          slot=q.front(); if (side==0 || m.type==aou08::Type::WriteResp || m.last) q.pop_front();
          role = side == 0 ? FlitRole::Request : FlitRole::Response;
        }
        const auto& tx = w_.slot(slot);
        ProtoSlice s; s.slot = slot; s.logical_id = tx.logical_id; s.guest_id = tx.guest_id; s.role = role;
        f.slices.push_back(s);
        if (f.slices.size() == 1) { f.slot = slot; f.logical_id = tx.logical_id; f.guest_id = tx.guest_id; f.role = role; }
      }
      frames_[side].push_back(f);
    }
    sync_state();
  }
  if (frames_[side].empty()) return false;
  out = frames_[side].front(); frames_[side].pop_front(); return true;
}
// @need-ids: AOU08_ACT_005, AOU08_PKG_002
void AouRuntime::receive(int side, const aou08::Wire& wire) {
  endpoints[side].receive(wire); ++frames_rx;
  if (endpoints[side].state() == aou08::State::Error) {
    w_.internal_errors.push_back("AoU decode: " + endpoints[side].error());
    fail(endpoints[side].error()); return;
  }
  auto messages = endpoints[side].take_received();
  messages_rx += messages.size();
  for (auto& m : messages) pending_[side].push_back(std::move(m));
  received[side].notify(sc_core::SC_ZERO_TIME); changed.notify(sc_core::SC_ZERO_TIME); sync_state();
}
// @need-ids: AOU08_CRD_001, AOU08_CRD_008
void AouRuntime::release(int side, const aou08::Message& m) {
  endpoints[side].release(m); granules_released += aou08::granules(m); changed.notify(sc_core::SC_ZERO_TIME);
}
// @need-ids: AOU08_CRD_008
void AouRuntime::queue_request(const aou08::Message& req, std::uint32_t slot) {
  const auto epoch=w_.link.epoch; auto& tx=w_.slot(slot);
  w_.note(tx, Phase::RemoteReceived, "AoU", "decoded Basic Profile burst from Format 6 bytes");
  w_.partial[slot]={true,tx.is_write,true};
  if (w_.target_q.push(slot) && epoch==w_.link.epoch) release(1,req);
}
// @need-ids: AOU08_PKG_002, AOU08_PRO_002
void AouRuntime::deliver_request(const aou08::Message& req) {
  auto& q=request_ids_.at(key(req));
  if (q.empty()) throw std::runtime_error("unmatched AoU request");
  auto slot=q.front(); q.pop_front(); auto& tx=w_.slot(slot);
  tx.address=req.address; tx.is_write=req.type==aou08::Type::WriteReq;
  tx.op=tx.is_write?OpKind::MemoryWrite:OpKind::MemoryRead;
  tx.proto.burst_len=req.len+1; tx.aou.received_request=req;
  if (!tx.is_write) queue_request(req,slot);
  else assembling_[req.rp]=slot;
}
// @need-ids: AOU08_CRD_001, AOU08_CRD_008
void AouRuntime::accept_writes(unsigned rp) {
  while (true) {
    if (!assembling_.count(rp)) {
      if (aw_[rp].empty()) return;
      auto next=aw_[rp].front();aw_[rp].pop_front();deliver_request(next);
    }
    if (wd_[rp].empty()) return;
    const auto slot=assembling_.at(rp); auto& tx=w_.slot(slot);
    const auto req=tx.aou.received_request;
    auto m=wd_[rp].front(); wd_[rp].pop_front();
    // One bounded <=4KiB burst assembler per RP. W credits can return before
    // the entire burst arrives, avoiding a burst-size/credit-capacity deadlock.
    tx.aou.received_writes.push_back(m); release(1,m);
    if (tx.aou.received_writes.size()==req.len+1) {
      assembling_.erase(rp); queue_request(req,slot);

    }
  }
}
// @need-ids: AOU08_PKG_002, AOU08_PRO_002
void AouRuntime::dispatch(int side) {
  while (true) {
    if (pending_[side].empty()) { sc_core::wait(received[side] | w_.link.flushed); continue; }
    try {
      const auto epoch=w_.link.epoch;
      auto m=pending_[side].front(); pending_[side].pop_front();
      if (side==1) {
        if (m.type==aou08::Type::ReadReq) deliver_request(m);
        else if (m.type==aou08::Type::WriteReq) {
          if (assembling_.count(m.rp)) aw_[m.rp].push_back(m); else deliver_request(m);
          accept_writes(m.rp);
        } else if (m.type==aou08::Type::WriteData || m.type==aou08::Type::WriteDataFull) {
          wd_[m.rp].push_back(m); accept_writes(m.rp);
        } else throw std::runtime_error("unexpected AoU target message type");
      } else {
        auto& q=ids_.at(key(m)); if (q.empty()) throw std::runtime_error("unmatched AoU response ID");
        const auto slot=q.front(); auto& tx=w_.slot(slot); const unsigned beat=response_beats_[slot]++;
        const bool last=tx.is_write || beat+1==static_cast<unsigned>(tx.proto.burst_len);
        if ((tx.is_write && m.type!=aou08::Type::WriteResp) ||
            (!tx.is_write && (m.type!=aou08::Type::ReadData || m.last!=last ||
            m.data.size()!=aou08::read_data_bytes(tx.aou.size)))) throw std::runtime_error("AoU R beat count/width/RLAST mismatch");
        tx.aou.received_responses.push_back(m);
        Flit response; response.role=FlitRole::Response; response.slot=slot; response.beat_index=beat;
        response.bridge_token=tx.bridge.token; response.bridge_generation=tx.bridge.generation;
        response.resp=static_cast<AxiResp>(m.response); response.rlast=m.last;
        const auto disposition=w_.handle_incoming_response(tx,response);
        if (disposition==World::LateDisposition::Accept && !tx.visible.classified) {
          tx.visible.response_at_local_aou=true;
          w_.note(tx,Phase::ResponseReceived,"AoU","decoded complete Basic Profile response burst");
          w_.completion_q.push(slot);
        }
        if (epoch==w_.link.epoch) {
          release(0,m);
          if (last) { q.pop_front(); if (q.empty()) ids_.erase(key(m)); slots_.erase(slot); response_beats_.erase(slot); }
        }
      }
    } catch (const sc_core::sc_unwind_exception&) {
      // sc_unwind_exception derives from std::exception: re-throw it before the broad handler below.
      // @need-ids: SYSTEMC_PRC_003
      throw;
    } catch (const std::exception& error) {
      w_.internal_errors.push_back(std::string("AoU binding: ")+error.what());
      fail(error.what()); w_.watchdog_ev.notify(sc_core::SC_ZERO_TIME);
    }
  }
}

// @need-ids: AOU08_ACT_007
bool AouRuntime::settled() const {
  if (!ids_.empty()) return false;
  for (int side = 0; side < 2; ++side) {
    if (!frames_[side].empty() || !pending_[side].empty() || w_.retry[side].size() ||
        w_.wire[side].size() || w_.arrive[side].size() || w_.ctrl_q[side].size()) return false;
    for (unsigned rp=0;rp<endpoints[side].config().rps;++rp) for (auto t : {aou08::Type::WriteReq, aou08::Type::ReadReq, aou08::Type::WriteData,
                   aou08::Type::ReadData, aou08::Type::WriteResp})
      if (endpoints[side].available(rp,t) != (endpoints[side].state()==aou08::State::Disabled ? 0u : static_cast<unsigned>(w_.cfg.aou08_capacity))) return false;
  }
  return true;
}
} // namespace ucie

namespace ucie {
// @need-ids: AOU08_ACT_007, AOU08_ACT_008
bool AouRuntime::shutdown() {
  for (const auto& tx:w_.txns)
    if (!tx.visible.axi_completed_ok && !tx.visible.axi_completed_err) return false;
  if (!settled()) return false;
  if (!endpoints[0].deactivate(true) || !endpoints[1].deactivate(true)) return false;
  changed.notify(sc_core::SC_ZERO_TIME);
  const auto deadline=w_.now_ns()+w_.cfg.aou08_activation_timeout_ns;
  while (endpoints[0].state()!=aou08::State::Disabled || endpoints[1].state()!=aou08::State::Disabled ||
         w_.retry[0].size() || w_.retry[1].size() || w_.ctrl_q[0].size() || w_.ctrl_q[1].size()) {
    if (w_.now_ns()>=deadline || !ready_) return false;
    sc_core::wait(w_.cycles(1));
  }
  ready_=false; ++deactivations; return true;
}
} // namespace ucie

namespace ucie {
// @need-ids: AOU08_PRO_001, AOU08_PRO_002
std::uint32_t AouRuntime::read_register(unsigned side,unsigned address) const {
  if(side>1 || address%4) throw std::invalid_argument("AoU register address");
  const auto& ep=endpoints[side];
  if(address==0) return static_cast<unsigned>(ep.state());
  if(address==4) return ep.config().rps;
  if(address==8) return (w_.cfg.aou08_streaming?0x100:0)|w_.cfg.format_number;
  if(address>=0x100 && address<0x120) {
    const unsigned rp=(address-0x100)/8;
    const auto& profile=(address&4)?ep.peer_profiles()[rp]:ep.config().profiles[rp];
    return (profile.id<<21)|(profile.revision<<16)|profile.options;
  }
  if(address>=0x200 && address<0x250) {
    const unsigned offset=(address-0x200)/4, rp=offset/5, type=offset%5;
    if(rp>=ep.config().rps) return 0;
    return ep.available(rp,static_cast<aou08::Type>(type+1));
  }
  throw std::invalid_argument("AoU register address");
}
// @need-ids: AOU08_PRO_001, AOU08_PRO_002
void AouRuntime::write_register(unsigned side,unsigned address,std::uint32_t value) {
  if(side>1 || address<0x100 || address>=0x120 || address%8)
    throw std::invalid_argument("AoU register is read-only or undefined");
  if(endpoints[side].state()!=aou08::State::Disabled)
    throw std::invalid_argument("AoU profile configuration requires DISABLED");
  if(value!=0) throw std::invalid_argument("unsupported Additional Profile");
  // Basic Profile is all zero. Writes are validated rather than silently masked.
}
} // namespace ucie
