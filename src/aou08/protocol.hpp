#pragma once

// AoU 0.8 Basic Profile protocol component. The boundary is a complete,
// integrity-checked Format 6 flit delivered exactly once, in order, by UCIe.
// UCIe header/CRC generation, replay and half-flit cancel belong to the adapter.
// This is not the historical AXIS/AXI5 experimental bridge mapping.
#include <array>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <vector>

namespace aou08 {
using Bytes = std::vector<std::uint8_t>;
using Wire = std::array<std::uint8_t, 256>;
enum class Type : unsigned { Misc, WriteReq, ReadReq, WriteData, ReadData, WriteResp, WriteDataFull };
enum class Op : unsigned { ActivateReq, ActivateAck, DeactivateReq, DeactivateAck };
enum class State { Disabled, Activate, Enabled, Deactivate, Error };
using Pools = std::array<std::array<unsigned, 5>, 4>; // RP, AW/AR/W/R/B
struct Profile {
  unsigned id = 0, revision = 0, options = 0;
  bool operator==(const Profile& b) const { return id == b.id && revision == b.revision && options == b.options; }
};
struct Message {
  Type type = Type::WriteReq;
  unsigned rp = 0, user = 0, id = 0, size = 5, prot = 0, len = 0, cache = 0, qos = 0;
  std::uint64_t address = 0;
  bool lock = false, last = false;
  unsigned response = 0;
  // MSB byte first, matching the specification diagrams (AXI bit vector).
  Bytes data, strobes;
  unsigned misc = 2;
  Op op = Op::ActivateReq;
  std::array<Profile, 4> profiles{};
  Pools grants{}; // decoded credit quantities, not wire encodings
};
Bytes encode(const Message& message);
Message decode(const Bytes& bytes);
unsigned granules(const Message& message);
unsigned pool(Type type);
unsigned credit_value(unsigned encoding);
unsigned credit_encoding(unsigned value); // throws for nonrepresentable quantities
unsigned read_data_bytes(unsigned arsize);

struct Header { unsigned fdid = 0; std::uint64_t starts = 0; unsigned credit = 0; };
Header header(const Wire& wire);
void header(Wire& wire, const Header& h);
unsigned granule_offset(unsigned g);

// Produces any legal concatenation, including boundary-spanning messages.
// Arbitration is deliberately separate; activation is isolated automatically.
class Packer {
 public:
  explicit Packer(unsigned fdid = 0);
  std::vector<Wire> pack(const std::vector<Message>& messages) const;
 private:
  unsigned fdid_;
};
class Unpacker {
 public:
  std::vector<Message> accept(const Wire& wire);
  void reset();
  bool partial() const { return !pending_.empty(); }
 private:
  Bytes pending_;
  unsigned expected_ = 0, fdid_ = 0;
};
class CreditBank {
 public:
  explicit CreditBank(unsigned rps = 1, unsigned maximum = 65535);
  void reset();
  void grant(unsigned rp, unsigned type, unsigned amount);
  bool consume(unsigned rp, Type type, unsigned count);
  unsigned available(unsigned rp, Type type) const;
  void apply_header(unsigned field);
  void apply(const Pools& grants);
 private:
  unsigned rps_, maximum_;
  Pools counters_{};
};
struct Config {
  unsigned rps = 1, fdid = 0, counter_max = 65535;
  Pools capacity{};
  std::array<Profile, 4> profiles{};
};
// Both endpoints must be configured before transport bring-up. This is a
// software integration check, not a protocol discovery/negotiation mechanism.
void validate_pair(const Config& a, const Config& b);

class Endpoint {
 public:
  explicit Endpoint(Config config);
  State state() const { return state_; }
  const std::string& error() const { return error_; }
  const Config& config() const { return config_; }
  const std::array<Profile, 4>& peer_profiles() const { return peer_profiles_; }
  unsigned available(unsigned rp, Type type) const { return tx_.available(rp, type); }
  void transport_ready(unsigned format, bool streaming);
  void activate();
  void fail(const std::string& reason);
  // Adapter must flush old traffic before explicit recovery. No on-wire epoch
  // extension is invented; the protocol cannot distinguish stale valid flits.
  void recover();
  bool send(const Message& message);
  std::vector<Wire> transmit();
  void receive(const Wire& wire);
  std::vector<Message> take_received(); // retain credit until downstream acceptance
  void release(const Message& message);
  std::vector<Message> drain(); // downstream accepted messages: return RX space
  // Mandatory software-quiesced option. Caller supplies an AXI-layer fact;
  // an empty protocol queue alone does NOT prove transaction quiescence.
  bool deactivate(bool all_issued_requests_complete);
 private:
  void disabled();
  void control(Op op);
  void activation(const Message& message);
  void update_state();
  std::vector<Message> advertise(bool all);
  bool queued() const;
  bool grant_tx_allowed() const;
  bool grant_rx_allowed() const;
  bool request(Type type) const;
  Config config_;
  CreditBank tx_;
  Pools pending_grants_{}, rx_used_{};
  State state_ = State::Disabled;
  bool ready_ = false, sent_req_ = false, recv_req_ = false, sent_ack_ = false, recv_ack_ = false;
  bool sent_deact_ = false, recv_deact_ = false, sent_deack_ = false, recv_deack_ = false;
  std::array<Profile, 4> peer_profiles_{};
  std::deque<Message> controls_;
  std::array<std::array<std::deque<Message>, 5>, 4> queued_;
  std::vector<Message> received_;
  Unpacker unpacker_;
  std::string error_;
  unsigned arbitration_ = 0;
};
} // namespace aou08
