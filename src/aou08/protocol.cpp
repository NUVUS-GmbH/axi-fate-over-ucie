#include "aou08/protocol.hpp"
#include <algorithm>
#include <limits>
#include <stdexcept>

namespace aou08 {
namespace {
void require(bool ok, const char* reason) { if (!ok) throw std::invalid_argument(reason); }
struct Bits {
  Bytes b;
  unsigned pos = 0;
  // @need-ids: AOU08_PKG_002
  void put(std::uint64_t value, unsigned width) {
    require(width <= 64 && (width == 64 || value < (std::uint64_t{1} << width)), "field exceeds width");
    for (unsigned n = width; n > 0; --n, ++pos) {
      if (pos / 8 >= b.size()) b.push_back(0);
      b[pos / 8] |= ((value >> (n - 1)) & 1) << (7 - pos % 8);
    }
  }
  std::uint64_t get(unsigned width) {
    require(width <= 64 && pos + width <= b.size() * 8, "short message");
    std::uint64_t value = 0;
    while (width--) { value = (value << 1) | ((b[pos / 8] >> (7 - pos % 8)) & 1); ++pos; }
    return value;
  }
  void zero(unsigned width) { require(get(width) == 0, "nonzero reserved field"); }
  // @need-ids: AOU08_PKG_002
  void pad() { while (pos % 40) put(0, 1); }
};
bool is_data(Type t) { return t == Type::WriteData || t == Type::WriteDataFull || t == Type::ReadData; }
// @need-ids: AOU08_PKG_002
unsigned message_granules(std::uint8_t first, std::uint8_t second) {
  unsigned t = first >> 4;
  if (t == 1 || t == 2) return 3;
  if (t == 5) return 1;
  if (t == 3 || t == 4 || t == 6) {
    unsigned d = first & 3;
    require(d < 3, "reserved DLENGTH");
    const unsigned w[] = {8, 15, 30}, r[] = {8, 14, 27}, f[] = {7, 14, 27};
    return (t == 3 ? w : t == 4 ? r : f)[d];
  }
  require(t == 0, "reserved MSGTYPE");
  unsigned misc = (first >> 1) & 7;
  if (misc == 4) return 2;
  require(misc == 2, "unsupported Basic Profile MiscOp");
  unsigned op = ((first & 1) << 3) | (second >> 5);
  require(op < 4, "reserved ActivationOp");
  return op == 0 ? 4 : 1;
}
// @need-ids: AOU08_CRD_007
unsigned choose_grant(unsigned n, unsigned type) {
  unsigned best = 0;
  for (unsigned c = 0; c < (type == 4 ? 4u : 8u); ++c)
    if (credit_value(c) <= n) best = credit_value(c);
  return best;
}
}

// @need-ids: AOU08_CRD_002
unsigned pool(Type t) {
  require(t != Type::Misc && unsigned(t) <= 6, "Misc is not credited");
  return t == Type::WriteDataFull ? 2 : unsigned(t) - 1;
}
// @need-ids: AOU08_CRD_007
unsigned credit_value(unsigned e) {
  static constexpr unsigned table[] = {0, 1, 4, 8, 16, 32, 64, 128};
  require(e < 8, "invalid credit encoding"); return table[e];
}
// @need-ids: AOU08_CRD_007
unsigned credit_encoding(unsigned v) {
  for (unsigned i = 0; i < 8; ++i) if (credit_value(i) == v) return i;
  throw std::invalid_argument("credit grant is not representable");
}
// @need-ids: AOU08_PKG_002, AOU08_PRO_002
unsigned read_data_bytes(unsigned arsize) {
  require(arsize <= 7, "ARSIZE exceeds Basic Profile width");
  return std::max(32u, 1u << arsize);
}

// Tables 2-13, 18, 25-27; diagrams 6-21. FLEX is USER in Basic Profile.
// @need-ids: AOU08_PKG_002, AOU08_CRD_007, AOU08_PRO_002
Bytes encode(const Message& m) {
  Bits w;
  require(unsigned(m.type) <= 6, "unsupported MSGTYPE");
  w.put(unsigned(m.type), 4);
  if (m.type == Type::Misc) {
    w.put(m.misc, 3);
    if (m.misc == 2) {
      require(unsigned(m.op) < 4, "unsupported ActivationOp");
      w.put(unsigned(m.op), 4);
      if (m.op == Op::ActivateReq) {
        w.put(0, 3);
        for (unsigned rp = 0; rp < 4; ++rp) {
          if (rp) w.put(0, 14);
          w.put(m.profiles[rp].id, 5); w.put(m.profiles[rp].revision, 5); w.put(m.profiles[rp].options, 16);
        }
      } else w.put(0, 29);
    } else {
      require(m.misc == 4, "unsupported Basic Profile MiscOp");
      for (unsigned t = 0; t < 5; ++t) for (unsigned rp = 0; rp < 4; ++rp)
        w.put(credit_encoding(m.grants[rp][t]), t == 4 ? 2 : 3);
      w.put(0, 17);
    }
  } else {
    w.put(m.rp, 2);
    if (m.type == Type::WriteReq || m.type == Type::ReadReq) { w.put(0, 1); w.put(m.lock, 1); }
    else if (is_data(m.type)) {
      require(m.data.size() == 32 || m.data.size() == 64 || m.data.size() == 128, "unsupported data width");
      w.put(m.data.size() == 32 ? 0 : m.data.size() == 64 ? 1 : 2, 2);
    } else w.put(0, 2);
    w.put(m.user, 16);
    if (m.type == Type::WriteReq || m.type == Type::ReadReq) {
      w.put(m.id, 10); w.put(m.size, 3); w.put(m.prot, 3); w.put(m.len, 8);
      w.put(m.cache, 4); w.put(m.qos, 4); w.put(m.address, 64);
    } else if (m.type == Type::WriteResp) {
      w.put(m.id, 10); w.put(m.response, 2); w.put(0, 4);
    } else {
      if (m.type == Type::ReadData) { w.put(m.id, 10); w.put(m.response, 2); w.put(m.last, 1); w.put(0, 3); }
      for (auto byte : m.data) w.put(byte, 8);
      if (m.type == Type::WriteData) {
        require(m.strobes.size() == m.data.size() / 8, "WSTRB width mismatch");
        for (auto byte : m.strobes) w.put(byte, 8);
      }
      if (m.type == Type::WriteDataFull)
        require(m.strobes.empty() || (m.strobes.size() == m.data.size()/8 &&
                std::all_of(m.strobes.begin(), m.strobes.end(), [](auto b){return b == 255;})), "WriteDataFull requires all bytes valid");
      w.pad();
    }
  }
  return w.b;
}
// @need-ids: AOU08_PKG_002, AOU08_PRO_002
Message decode(const Bytes& b) {
  require(b.size() >= 5 && b.size() == message_granules(b[0], b[1]) * 5, "message size mismatch");
  Bits r{b}; Message m; m.type = Type(r.get(4));
  if (m.type == Type::Misc) {
    m.misc = r.get(3);
    if (m.misc == 2) {
      m.op = Op(r.get(4));
      if (m.op == Op::ActivateReq) {
        r.zero(3);
        for (unsigned rp = 0; rp < 4; ++rp) {
          if (rp) r.zero(14);
          m.profiles[rp] = {unsigned(r.get(5)), unsigned(r.get(5)), unsigned(r.get(16))};
        }
      } else r.zero(29);
    } else {
      for (unsigned t = 0; t < 5; ++t) for (unsigned rp = 0; rp < 4; ++rp)
        m.grants[rp][t] = credit_value(r.get(t == 4 ? 2 : 3));
      r.zero(17);
    }
  } else {
    m.rp = r.get(2); unsigned d = 0;
    if (m.type == Type::WriteReq || m.type == Type::ReadReq) { r.zero(1); m.lock = r.get(1); }
    else if (is_data(m.type)) d = r.get(2);
    else r.zero(2);
    m.user = r.get(16);
    if (m.type == Type::WriteReq || m.type == Type::ReadReq) {
      m.id = r.get(10); m.size = r.get(3); m.prot = r.get(3); m.len = r.get(8);
      m.cache = r.get(4); m.qos = r.get(4); m.address = r.get(64);
    } else if (m.type == Type::WriteResp) {
      m.id = r.get(10); m.response = r.get(2); r.zero(4);
    } else {
      if (m.type == Type::ReadData) { m.id = r.get(10); m.response = r.get(2); m.last = r.get(1); r.zero(3); }
      for (unsigned i = 0; i < (32u << d); ++i) m.data.push_back(r.get(8));
      if (m.type == Type::WriteData) for (unsigned i = 0; i < m.data.size()/8; ++i) m.strobes.push_back(r.get(8));
      while (r.pos < b.size()*8) r.zero(1);
    }
  }
  return m;
}
// @need-ids: AOU08_CRD_001
unsigned granules(const Message& m) { return unsigned(encode(m).size()/5); }

// Figure 4: payload blocks at 2,66,130,194; Figure 5: PH byte positions.
// @need-ids: AOU08_PKG_001
unsigned granule_offset(unsigned g) { require(g < 48, "granule index"); return (g/12)*64 + 2 + (g%12)*5; }
// @need-ids: AOU08_PKG_001, AOU08_PKG_004, AOU08_CRD_007
Header header(const Wire& w) {
  Header h; h.fdid = w[62] & 3; h.credit = w[128] | (unsigned(w[129]) << 8);
  const unsigned ph[] = {62, 64, 190, 192};
  require((w[62] & 12) == 0, "reserved protocol header bits");
  for (unsigned chunk = 0; chunk < 4; ++chunk) {
    if (chunk) require((w[ph[chunk]] & 15) == 0, "reserved protocol header bits");
    unsigned starts = (w[ph[chunk]] >> 4) | (unsigned(w[ph[chunk]+1]) << 4);
    h.starts |= std::uint64_t(starts) << (chunk*12);
  }
  return h;
}
// @need-ids: AOU08_PKG_001, AOU08_PKG_004, AOU08_CRD_007
void header(Wire& w, const Header& h) {
  require(h.fdid < 4 && h.starts < (std::uint64_t{1} << 48) && h.credit <= 65535, "header field overflow");
  const unsigned ph[] = {62, 64, 190, 192};
  for (unsigned c = 0; c < 4; ++c) {
    unsigned s = (h.starts >> (c*12)) & 4095;
    w[ph[c]] = (s & 15) << 4; w[ph[c]+1] = s >> 4;
  }
  w[62] |= h.fdid; w[128] = h.credit & 255; w[129] = h.credit >> 8;
}
// @need-ids: AOU08_PKG_001
Packer::Packer(unsigned fdid) : fdid_(fdid) { require(fdid < 4, "FDId out of range"); }
// @need-ids: AOU08_PKG_001, AOU08_PKG_003, AOU08_PKG_004, AOU08_PKG_005
std::vector<Wire> Packer::pack(const std::vector<Message>& messages) const {
  std::vector<Wire> result; Wire w{}; Header h{fdid_, 0, 0}; unsigned at = 0, misc[2] = {0,0};
  auto emit = [&] { header(w,h); result.push_back(w); w = {}; h = {fdid_,0,0}; at = 0; misc[0] = misc[1] = 0; };
  for (const auto& m : messages) {
    auto bytes = encode(m); unsigned n = bytes.size()/5;
    const bool activation = m.type == Type::Misc && m.misc == 2;
    if (activation && at) emit();
    if (m.type == Type::Misc && !activation) {
      // Implementation choice: do not split a Misc message across a half-flit.
      if (at%24 + n > 24 || misc[at/24] == 2) {
        if (at < 24) at = 24; else emit();
      }
      ++misc[at/24];
    }
    h.starts |= std::uint64_t{1} << at;
    for (unsigned g = 0; g < n; ++g) {
      std::copy_n(bytes.begin()+g*5, 5, w.begin()+granule_offset(at));
      if (++at == 48) emit();
    }
    if (activation) emit();
  }
  if (at) emit();
  return result;
}
void Unpacker::reset() { pending_.clear(); expected_ = 0; }
// @need-ids: AOU08_PKG_002, AOU08_PKG_003, AOU08_PKG_004, AOU08_PKG_005
std::vector<Message> Unpacker::accept(const Wire& w) {
  Header h = header(w); std::vector<Message> result; unsigned misc[2] = {0,0};
  if (partial()) require(fdid_ == h.fdid, "continuation changed FDId");
  for (unsigned g = 0; g < 48; ++g) {
    bool start = (h.starts >> g) & 1;
    auto off = granule_offset(g);
    if (partial()) require(!start, "message interleaved with continuation");
    else if (start) {
      expected_ = message_granules(w[off], w[off+1])*5; fdid_ = h.fdid;
      if ((w[off] >> 4) == 0) {
        if (((w[off] >> 1) & 7) == 2) require(g == 0 && h.starts == 1, "activation is not isolated at G0");

      }
    } else continue; // empty granule contents are not messages
    const auto first = pending_.empty() ? w[off] : pending_[0];
    if ((pending_.empty() || g%24 == 0) && (first >> 4) == 0 && ((first >> 1) & 7) != 2)
      require(++misc[g/24] <= 2, "too many Misc messages in half-flit");
    pending_.insert(pending_.end(), w.begin()+off, w.begin()+off+5);
    if (pending_.size() == expected_) { result.push_back(decode(pending_)); pending_.clear(); }
  }
  return result;
}

// @need-ids: AOU08_CRD_002, AOU08_CRD_003
CreditBank::CreditBank(unsigned rps, unsigned maximum) : rps_(rps), maximum_(maximum) {
  require(rps >= 1 && rps <= 4 && maximum > 0, "invalid credit configuration");
}
// @need-ids: AOU08_ACT_002
void CreditBank::reset() { counters_ = {}; }
// @need-ids: AOU08_CRD_002, AOU08_CRD_005, AOU08_CRD_006
void CreditBank::grant(unsigned rp, unsigned t, unsigned amount) {
  require(rp < rps_ && t < 5, "grant to unsupported pool");
  auto& c = counters_[rp][t]; c += std::min(amount, maximum_ - c);
}
// @need-ids: AOU08_CRD_001, AOU08_CRD_002, AOU08_CRD_008
bool CreditBank::consume(unsigned rp, Type type, unsigned n) {
  if (type == Type::Misc) return true;
  require(rp < rps_ && n > 0, "invalid credit consumption");
  auto& c = counters_[rp][pool(type)]; if (c < n) return false; c -= n; return true;
}
unsigned CreditBank::available(unsigned rp, Type t) const { require(rp < rps_, "unsupported RP"); return counters_[rp][pool(t)]; }
// @need-ids: AOU08_CRD_005, AOU08_CRD_007
void CreditBank::apply_header(unsigned f) {
  require(f <= 65535, "MsgCredit width"); unsigned rp = f >> 14;
  require(rp < rps_, "MsgCredit unsupported RP");
  for (unsigned t = 0; t < 5; ++t) grant(rp,t,credit_value((f >> (t*3)) & (t == 4 ? 3 : 7)));
}
// @need-ids: AOU08_CRD_005, AOU08_CRD_008
void CreditBank::apply(const Pools& values) {
  for (unsigned rp = 0; rp < 4; ++rp) for (unsigned t = 0; t < 5; ++t) {
    if (rp >= rps_) require(values[rp][t] == 0, "nonzero unsupported RP grant");
    else grant(rp,t,values[rp][t]);
  }
}
// @need-ids: AOU08_CRD_003, AOU08_PRO_001
void validate_pair(const Config& a, const Config& b) {
  require(a.rps == b.rps && a.rps >= 1 && a.rps <= 4, "configure common RP count before activation");
  require(a.fdid == b.fdid && a.fdid < 4, "FDId mismatch");
  for (unsigned rp = 0; rp < a.rps; ++rp)
    require(a.profiles[rp] == Profile{} && b.profiles[rp] == Profile{}, "only Basic Profile is implemented");
}
// @need-ids: AOU08_PRO_001, AOU08_CRD_003
Endpoint::Endpoint(Config c) : config_(c), tx_(c.rps,c.counter_max) {
  validate_pair(c,c);
  for (unsigned rp = 0; rp < 4; ++rp) for (unsigned t = 0; t < 5; ++t)
    require(c.capacity[rp][t] <= c.counter_max && (rp < c.rps || c.capacity[rp][t] == 0), "invalid receive capacity");
  disabled();
}
// @need-ids: AOU08_ACT_002, AOU08_CRD_004
void Endpoint::disabled() {
  state_ = State::Disabled; tx_.reset(); pending_grants_ = config_.capacity; rx_used_ = {};
  controls_.clear(); received_.clear(); unpacker_.reset();
  for (auto& rp : queued_) for (auto& q : rp) q.clear();
  sent_req_ = recv_req_ = sent_ack_ = recv_ack_ = false;
  sent_deact_ = recv_deact_ = sent_deack_ = recv_deack_ = false;
}
// @need-ids: AOU08_ACT_004
void Endpoint::transport_ready(unsigned format, bool streaming) {
  require(state_ == State::Disabled, "transport configuration requires DISABLED");
  require(format == 6 && streaming, "AoU requires Streaming Format 6"); ready_ = true;
}
void Endpoint::control(Op op) { Message m; m.type = Type::Misc; m.op = op; m.profiles = config_.profiles; controls_.push_back(m); }
// @need-ids: AOU08_ACT_002, AOU08_ACT_003
void Endpoint::activate() {
  require(ready_ && state_ == State::Disabled && controls_.empty(), "activation prerequisites"); control(Op::ActivateReq);
}
// @need-ids: AOU08_ACT_005
void Endpoint::fail(const std::string& reason) { state_ = State::Error; error_ = reason; }
// @need-ids: AOU08_ACT_006
void Endpoint::recover() {
  require(state_ == State::Error, "recovery requires ERROR"); disabled(); ready_ = false; error_.clear();
}
bool Endpoint::request(Type t) const { return t == Type::WriteReq || t == Type::ReadReq; }
// @need-ids: AOU08_ACT_003, AOU08_CRD_009
bool Endpoint::grant_tx_allowed() const { return state_ == State::Enabled || state_ == State::Deactivate || (state_ == State::Activate && sent_ack_); }
// @need-ids: AOU08_ACT_003, AOU08_CRD_009
bool Endpoint::grant_rx_allowed() const { return state_ == State::Enabled || state_ == State::Deactivate || (state_ == State::Activate && recv_ack_); }
// @need-ids: AOU08_ACT_001, AOU08_ACT_008
bool Endpoint::send(const Message& m) {
  require(m.type != Type::Misc && m.rp < config_.rps, "use lifecycle methods for Misc messages");
  encode(m); // reject malformed local messages before admission
  if (state_ != State::Enabled && state_ != State::Deactivate) return false;
  if (request(m.type) && (sent_deact_ || std::any_of(controls_.begin(),controls_.end(),
      [](const auto& x){return x.op == Op::DeactivateReq;}))) return false;
  queued_[m.rp][pool(m.type)].push_back(m); return true;
}
// @need-ids: AOU08_ACT_001, AOU08_ACT_003, AOU08_ACT_008
void Endpoint::update_state() {
  if (state_ == State::Activate && sent_ack_ && recv_ack_) state_ = State::Enabled;
  bool rx_empty = true;
  for (const auto& rp : rx_used_) for (auto used : rp) rx_empty &= used == 0;
  if (state_ == State::Deactivate && sent_deack_ && recv_deack_ && !queued() && received_.empty() && rx_empty) disabled();
}
// @need-ids: AOU08_ACT_003, AOU08_ACT_005, AOU08_ACT_008, AOU08_PRO_002
void Endpoint::activation(const Message& m) {
  switch (m.op) {
    case Op::ActivateReq:
      require((state_ == State::Disabled || state_ == State::Activate) && !recv_req_, "unexpected ActivateReq");
      peer_profiles_ = m.profiles;
      for (const auto& p : peer_profiles_) require(p == Profile{}, "Basic Profile mismatch");
      recv_req_ = true; state_ = State::Activate;
      if (!sent_req_ && std::none_of(controls_.begin(),controls_.end(),[](auto& x){return x.op == Op::ActivateReq;})) control(Op::ActivateReq);
      control(Op::ActivateAck); break;
    case Op::ActivateAck:
      require(state_ == State::Activate && sent_req_ && !recv_ack_, "unexpected ActivateAck"); recv_ack_ = true; break;
    case Op::DeactivateReq:
      require((state_ == State::Enabled || state_ == State::Deactivate) && !recv_deact_, "unexpected DeactivateReq");
      recv_deact_ = true; state_ = State::Deactivate; control(Op::DeactivateAck); break;
    case Op::DeactivateAck:
      require(state_ == State::Deactivate && sent_deact_ && !recv_deack_, "unexpected DeactivateAck"); recv_deack_ = true; break;
  }
  update_state();
}
bool Endpoint::queued() const {
  for (const auto& rp : queued_) for (const auto& q : rp) if (!q.empty()) return true;
  return false;
}
// @need-ids: AOU08_CRD_007, AOU08_CRD_008, AOU08_CRD_009
std::vector<Message> Endpoint::advertise(bool all) {
  std::vector<Message> result;
  do {
    Message m; m.type = Type::Misc; m.misc = 4; bool any = false;
    for (unsigned rp = 0; rp < config_.rps; ++rp) for (unsigned t = 0; t < 5; ++t) {
      unsigned n = choose_grant(pending_grants_[rp][t],t);
      m.grants[rp][t] = n; pending_grants_[rp][t] -= n; any |= n != 0;
    }
    if (!any) break;
    result.push_back(m);
  } while (all);
  return result;
}
// @need-ids: AOU08_ACT_007
bool Endpoint::deactivate(bool complete) {
  if (!complete || (state_ != State::Enabled && state_ != State::Deactivate) || sent_deact_) return false;
  for (auto& rp : queued_) for (const auto& q : rp) if (!q.empty()) return false;
  if (std::any_of(controls_.begin(),controls_.end(),[](auto& x){return x.op == Op::DeactivateReq;})) return false;
  control(Op::DeactivateReq); return true;
}
// @need-ids: AOU08_CRD_001, AOU08_CRD_002, AOU08_CRD_008, AOU08_CRD_009, AOU08_ACT_001, AOU08_ACT_003, AOU08_ACT_008
std::vector<Wire> Endpoint::transmit() {
  if (!ready_ || state_ == State::Error) return {};
  Packer packer(config_.fdid);
  if (!controls_.empty() && !(controls_.front().op == Op::DeactivateAck && queued())) {
    Message m = controls_.front(); controls_.pop_front();
    if (m.op == Op::ActivateReq) { sent_req_ = true; state_ = State::Activate; }
    if (m.op == Op::ActivateAck) sent_ack_ = true;
    if (m.op == Op::DeactivateReq) { sent_deact_ = true; state_ = State::Deactivate; }
    if (m.op == Op::DeactivateAck) sent_deack_ = true;
    std::vector<Message> messages{m};
    // Initial capacities are advertised while still ACTIVATE, after our ACK.
    // Packer forces the ACK into its own flit before the CrdtGrant flits.
    if (m.op == Op::ActivateAck) {
      auto grants = advertise(true); messages.insert(messages.end(),grants.begin(),grants.end());
    }
    auto out = packer.pack(messages); update_state(); return out;
  }
  std::vector<Message> messages;
  if (grant_tx_allowed()) messages = advertise(false);
  if (state_ == State::Enabled || state_ == State::Deactivate) {
    // Round robin across independent pools. A blocked AW cannot block W or B.
    for (unsigned step = 0; step < config_.rps*5; ++step) {
      unsigned index = (arbitration_ + step) % (config_.rps*5), rp = index/5, t = index%5;
      auto& q = queued_[rp][t];
      while (!q.empty() && !(sent_deact_ && request(q.front().type)) && tx_.consume(rp,q.front().type,granules(q.front()))) {
        messages.push_back(q.front()); q.pop_front();
      }
    }
    arbitration_ = (arbitration_+1) % (config_.rps*5);
  }
  auto frames = packer.pack(messages); update_state(); return frames;
}
// @need-ids: AOU08_ACT_005, AOU08_ACT_003, AOU08_CRD_005, AOU08_CRD_008
void Endpoint::receive(const Wire& w) {
  if (state_ == State::Error || !ready_) return;
  try {
    auto h = header(w);
    require(h.fdid == config_.fdid, "FDId routed to wrong endpoint");
    // Header credit is applied in the state at arrival, not after an activation
    // message from this same flit. Activation packets carry no initial grants.
    if (h.credit & 0x3fff) { require(grant_rx_allowed(), "credit received before ActivateAck"); tx_.apply_header(h.credit); }
    else require((h.credit >> 14) < config_.rps, "unsupported credit RP");
    auto messages = unpacker_.accept(w);
    for (const auto& m : messages) {
      if (m.type == Type::Misc) {
        if (m.misc == 2) activation(m);
        else { require(grant_rx_allowed(), "CrdtGrant received before ActivateAck"); tx_.apply(m.grants); }
      } else {
        require(state_ == State::Enabled || state_ == State::Deactivate, "data before ENABLED");
        require(m.rp < config_.rps, "unsupported receive RP"); unsigned t = pool(m.type), n = granules(m);
        require(n <= config_.capacity[m.rp][t] - rx_used_[m.rp][t], "receive capacity exceeded");
        rx_used_[m.rp][t] += n; received_.push_back(m);
      }
    }
  } catch (const std::invalid_argument& e) { fail(e.what()); }
}
// @need-ids: AOU08_CRD_002, AOU08_CRD_005
std::vector<Message> Endpoint::take_received() {
  if (state_ == State::Error) return {};
  auto result = std::move(received_); received_.clear();
  return result;
}
// @need-ids: AOU08_CRD_001, AOU08_CRD_002, AOU08_CRD_005
void Endpoint::release(const Message& m) {
  unsigned t = pool(m.type), n = granules(m);
  require(m.rp < config_.rps && rx_used_[m.rp][t] >= n, "invalid receive release");
  rx_used_[m.rp][t] -= n; pending_grants_[m.rp][t] += n;
  update_state();
}
// @need-ids: AOU08_CRD_001, AOU08_CRD_005
std::vector<Message> Endpoint::drain() {
  auto result = take_received();
  for (const auto& m : result) release(m);
  return result;
}
} // namespace aou08
