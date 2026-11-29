#pragma once

#include "aou08/protocol.hpp"
#include "ucie/flit.hpp"
#include <systemc>
#include <deque>
#include <map>

namespace ucie {
struct World;
struct Config;
struct Issue;
// Why `issue` cannot be carried by the AoU 0.8 Basic Profile binding under
// `cfg`, or an empty string when it can. The binding constructor applies it
// to the fixed workload; an embedding applies it to each runtime issue.
std::string aou08_issue_error(const Config& cfg, const Issue& issue);
// Basic Profile memory binding: 1..4 RPs, 256/512/1024-bit data, INCR bursts,
// per-ID/channel ordering, USER/attributes, strobes and exclusive accesses.
// Flit slices are diagnostic annotations only; RX consumes aou08_wire.
class AouRuntime {
 public:
  explicit AouRuntime(World& world);
  bool start();
  bool shutdown();
  // Implementation-defined firmware register model, not standard AoU addresses.
  std::uint32_t read_register(unsigned side, unsigned address) const;
  void write_register(unsigned side, unsigned address, std::uint32_t value);
  std::uint64_t fdi_tx_beats=0, fdi_rx_beats=0, fdi_cancels=0;
  std::uint64_t deactivations=0;
  std::string commit(std::uint32_t slot);
  // commit() when World::external_target is set.
  std::string commit_external(std::uint32_t slot);
  bool transport_active() const;
  void fail(const std::string& reason);
  void flush();
  void submit(std::uint32_t slot);
  void respond(std::uint32_t slot);
  bool next(int side, Flit& flit);
  void receive(int side, const aou08::Wire& wire);
  void dispatch(int side);
  void sync_state();
  bool settled() const;
  sc_core::sc_event changed, received[2];
  aou08::Endpoint endpoints[2];
  struct WireRecord { double time_ns; int side; Flit flit; };
  std::vector<WireRecord> wire_trace;
  std::uint64_t granules_consumed = 0, granules_released = 0;
  std::uint64_t frames_tx = 0, frames_rx = 0, messages_rx = 0, activations = 0;
 private:
  World& w_;
  bool ready_ = false;
  std::map<unsigned, std::deque<std::uint32_t>> ids_, request_ids_, diagnostic_ids_, diagnostic_response_ids_;
  std::map<std::uint32_t, unsigned> response_beats_;
  std::array<std::map<std::uint64_t, std::uint8_t>, 4> memory_;
  struct Reservation { std::uint64_t begin, end; };
  std::map<unsigned, Reservation> reservations_;
  unsigned key(const aou08::Message& m) const;
  void accept_writes(unsigned rp);
  void queue_request(const aou08::Message& request, std::uint32_t slot);
  std::map<std::uint32_t, unsigned> slots_;
  std::deque<Flit> frames_[2];
  aou08::Unpacker diagnostics_[2];
  std::deque<std::uint32_t> diagnostic_writes_[4];
  std::deque<aou08::Message> pending_[2], aw_[4], wd_[4];
  std::map<unsigned, std::uint32_t> assembling_;
  void release(int side, const aou08::Message& message);
  void deliver_request(const aou08::Message& request);
};
} // namespace ucie
