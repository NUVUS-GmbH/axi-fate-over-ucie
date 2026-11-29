// Copyright (c) 2026 nuvus GmbH. Noncommercial Use - No Redistribution License; see LICENSE.
#pragma once

// Example TLM-2.0 components for connecting to nuvus::aou::AxiOverUcieBridge:
//
//   ExampleInitiator  - runs a list of read/write operations through
//                       b_transport from one or more SC_THREAD lanes
//                       (several lanes give multiple outstanding transactions)
//   ExampleNbInitiator- the same operations through nb_transport_fw (AT, base
//                       protocol) with a memory manager
//   ExampleMemory     - sparse byte-addressed memory target with optional
//                       latency, error windows, exclusive monitor and an access log
//
// Plain standard SystemC/TLM-2.0; no bridge-internal headers. They are
// examples and test fixtures, not part of the bridge library.

#include "nuvus/aou/axi_extension.hpp"

#include <systemc>
#include <tlm>

#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace nuvus::aou::examples {

constexpr unsigned kBusWidth = NUVUS_AOU_TLM_BUSWIDTH;

// One operation issued by an example initiator.
struct Operation {
  bool write = false;
  std::uint64_t address = 0;
  std::vector<unsigned char> data;          // write data, or read length via data.size()
  std::vector<unsigned char> byte_enable;   // optional
  bool attach_extension = true;             // attach an AxiExtension (outcome readable)
  AxiExtension request;                     // request attributes (explicit burst, id, ...)
  unsigned streaming_width = 0;             // 0: data length
  tlm::tlm_command command_override = tlm::TLM_IGNORE_COMMAND;  // tests: force a command
  bool use_override = false;
  sc_core::sc_time start_delay = sc_core::SC_ZERO_TIME;  // wait before issuing
};

// Result of one operation.
struct OperationResult {
  Operation op;
  tlm::tlm_response_status status = tlm::TLM_INCOMPLETE_RESPONSE;
  std::vector<unsigned char> data;  // read data (or write data echoed)
  AxiExtension outcome;             // valid when op.attach_extension
  sc_core::sc_time issued;
  sc_core::sc_time completed;
};

inline std::vector<unsigned char> bytes_le(std::uint64_t value, unsigned count) {
  std::vector<unsigned char> out(count);
  for (unsigned i = 0; i < count; ++i) out[i] = static_cast<unsigned char>(value >> (8 * (i % 8)));
  return out;
}

inline Operation write_op(std::uint64_t address, std::vector<unsigned char> data) {
  Operation op;
  op.write = true;
  op.address = address;
  op.data = std::move(data);
  return op;
}

inline Operation read_op(std::uint64_t address, unsigned length) {
  Operation op;
  op.address = address;
  op.data.assign(length, 0);
  return op;
}

inline void prepare(tlm::tlm_generic_payload& gp, OperationResult& r, AxiExtension& ext) {
  const Operation& op = r.op;
  r.data = op.data;
  tlm::tlm_command cmd = op.write ? tlm::TLM_WRITE_COMMAND : tlm::TLM_READ_COMMAND;
  if (op.use_override) cmd = op.command_override;
  gp.set_command(cmd);
  gp.set_address(op.address);
  gp.set_data_ptr(r.data.data());
  gp.set_data_length(static_cast<unsigned>(r.data.size()));
  gp.set_streaming_width(op.streaming_width != 0 ? op.streaming_width : static_cast<unsigned>(r.data.size()));
  if (!op.byte_enable.empty()) {
    gp.set_byte_enable_ptr(const_cast<unsigned char*>(op.byte_enable.data()));
    gp.set_byte_enable_length(static_cast<unsigned>(op.byte_enable.size()));
  } else {
    gp.set_byte_enable_ptr(nullptr);
    gp.set_byte_enable_length(0);
  }
  gp.set_dmi_allowed(false);
  gp.set_response_status(tlm::TLM_INCOMPLETE_RESPONSE);
  if (op.attach_extension) {
    ext = op.request;
    gp.set_extension(&ext);
  }
}

// Blocking-transport initiator. Operations are distributed round-robin over
// `lanes` SC_THREADs; within one lane they run in order.
class ExampleInitiator : public sc_core::sc_module {
 public:
  tlm::tlm_initiator_socket<kBusWidth> socket;

  ExampleInitiator(sc_core::sc_module_name name, std::vector<Operation> ops, unsigned lanes = 1)
      : sc_module(name), socket("socket"), ops_(std::move(ops)), results_(ops_.size()) {
    socket.bind(bw_);
    for (unsigned lane = 0; lane < lanes; ++lane) {
      sc_core::sc_spawn_options o;
      sc_core::sc_spawn([this, lane, lanes] { run(lane, lanes); }, sc_core::sc_gen_unique_name("lane"), &o);
    }
    lanes_left_ = lanes;
  }

  const std::vector<OperationResult>& results() const { return results_; }
  bool done() const { return lanes_left_ == 0; }
  const sc_core::sc_event& done_event() const { return done_ev_; }
  // Optional hook called after each operation (from the issuing thread).
  std::function<void(std::size_t, const OperationResult&)> after_each;

 private:
  struct Bw : tlm::tlm_bw_transport_if<> {
    tlm::tlm_sync_enum nb_transport_bw(tlm::tlm_generic_payload&, tlm::tlm_phase&, sc_core::sc_time&) override {
      return tlm::TLM_COMPLETED;
    }
    void invalidate_direct_mem_ptr(sc_dt::uint64, sc_dt::uint64) override {}
  } bw_;

  void run(unsigned lane, unsigned lanes) {
    for (std::size_t i = lane; i < ops_.size(); i += lanes) {
      OperationResult& r = results_[i];
      r.op = ops_[i];
      if (r.op.start_delay > sc_core::SC_ZERO_TIME) sc_core::wait(r.op.start_delay);
      tlm::tlm_generic_payload gp;
      AxiExtension ext;
      prepare(gp, r, ext);
      sc_core::sc_time delay = sc_core::SC_ZERO_TIME;
      r.issued = sc_core::sc_time_stamp();
      socket->b_transport(gp, delay);
      if (delay > sc_core::SC_ZERO_TIME) sc_core::wait(delay);
      r.completed = sc_core::sc_time_stamp();
      r.status = gp.get_response_status();
      if (r.op.attach_extension) {
        r.outcome = ext;
        gp.clear_extension(&ext);
      }
      if (after_each) after_each(i, r);
    }
    if (--lanes_left_ == 0) done_ev_.notify(sc_core::SC_ZERO_TIME);
  }

  std::vector<Operation> ops_;
  std::vector<OperationResult> results_;
  unsigned lanes_left_ = 0;
  sc_core::sc_event done_ev_;
};

// Minimal memory manager for nb_transport payloads.
class PayloadPool : public tlm::tlm_mm_interface {
 public:
  tlm::tlm_generic_payload* allocate() {
    tlm::tlm_generic_payload* gp;
    if (free_.empty()) {
      owned_.push_back(std::make_unique<tlm::tlm_generic_payload>(this));
      gp = owned_.back().get();
    } else {
      gp = free_.back();
      free_.pop_back();
    }
    ++live_;
    return gp;
  }
  void free(tlm::tlm_generic_payload* gp) override {
    gp->reset();
    free_.push_back(gp);
    --live_;
  }
  int live() const { return live_; }

 private:
  std::vector<std::unique_ptr<tlm::tlm_generic_payload>> owned_;
  std::vector<tlm::tlm_generic_payload*> free_;
  int live_ = 0;
};

// Non-blocking (AT) initiator: sends every operation with BEGIN_REQ as soon
// as the previous request phase ended, so all of them are outstanding at once.
class ExampleNbInitiator : public sc_core::sc_module, public tlm::tlm_bw_transport_if<> {
 public:
  tlm::tlm_initiator_socket<kBusWidth> socket;

  ExampleNbInitiator(sc_core::sc_module_name name, std::vector<Operation> ops)
      : sc_module(name), socket("socket"), ops_(std::move(ops)), results_(ops_.size()), exts_(ops_.size()) {
    socket.bind(*this);
    sc_core::sc_spawn_options o;
    sc_core::sc_spawn([this] { run(); }, "issue", &o);
  }

  const std::vector<OperationResult>& results() const { return results_; }
  bool done() const { return finished_ == ops_.size(); }
  int live_payloads() const { return pool_.live(); }
  std::size_t max_in_flight() const { return max_in_flight_; }

  tlm::tlm_sync_enum nb_transport_bw(tlm::tlm_generic_payload& gp, tlm::tlm_phase& phase,
                                     sc_core::sc_time&) override {
    if (phase == tlm::END_REQ) {
      end_req_ev_.notify();
      return tlm::TLM_ACCEPTED;
    }
    if (phase == tlm::BEGIN_RESP) {
      complete(gp);
      phase = tlm::END_RESP;
      return tlm::TLM_COMPLETED;
    }
    return tlm::TLM_ACCEPTED;
  }
  void invalidate_direct_mem_ptr(sc_dt::uint64, sc_dt::uint64) override {}

 private:
  void run() {
    for (std::size_t i = 0; i < ops_.size(); ++i) {
      OperationResult& r = results_[i];
      r.op = ops_[i];
      tlm::tlm_generic_payload* gp = pool_.allocate();
      gp->acquire();
      prepare(*gp, r, exts_[i]);
      index_[gp] = i;
      tlm::tlm_phase phase = tlm::BEGIN_REQ;
      sc_core::sc_time t = sc_core::SC_ZERO_TIME;
      r.issued = sc_core::sc_time_stamp();
      ++in_flight_;
      if (in_flight_ > max_in_flight_) max_in_flight_ = in_flight_;
      const tlm::tlm_sync_enum s = socket->nb_transport_fw(*gp, phase, t);
      if (s == tlm::TLM_COMPLETED) {
        complete(*gp);
      } else if (s == tlm::TLM_ACCEPTED) {
        sc_core::wait(end_req_ev_);  // request exclusion rule
      }
    }
  }
  void complete(tlm::tlm_generic_payload& gp) {
    const std::size_t i = index_.at(&gp);
    OperationResult& r = results_[i];
    r.completed = sc_core::sc_time_stamp();
    r.status = gp.get_response_status();
    if (r.op.attach_extension) {
      r.outcome = exts_[i];
      gp.clear_extension(&exts_[i]);
    }
    --in_flight_;
    ++finished_;
    gp.release();
  }

  std::vector<Operation> ops_;
  std::vector<OperationResult> results_;
  std::vector<AxiExtension> exts_;
  std::map<tlm::tlm_generic_payload*, std::size_t> index_;
  PayloadPool pool_;
  sc_core::sc_event end_req_ev_;
  std::size_t in_flight_ = 0, max_in_flight_ = 0, finished_ = 0;
};

// Sparse memory target.
class ExampleMemory : public sc_core::sc_module, public tlm::tlm_fw_transport_if<> {
 public:
  tlm::tlm_target_socket<kBusWidth> socket;

  struct Access {
    sc_core::sc_time time;
    bool write = false;
    std::uint64_t address = 0;
    unsigned length = 0;
    std::uint32_t id = 0;
    bool has_extension = false;
    unsigned len = 0, size = 0;
    bool lock = false;
    std::uint64_t transaction_index = 0;
  };

  sc_core::sc_time latency = sc_core::SC_ZERO_TIME;  // waited inside b_transport
  bool error_window = false;                          // when set, [error_lo, error_hi] ...
  std::uint64_t error_lo = 0, error_hi = 0;           // ... answers TLM_ADDRESS_ERROR_RESPONSE
  bool slverr_on_error = false;                       // ... or TLM_GENERIC_ERROR_RESPONSE
  bool exclusive_monitor = false;                     // answer EXOKAY / failed exclusive via AxiExtension

  explicit ExampleMemory(sc_core::sc_module_name name) : sc_module(name), socket("socket") { socket.bind(*this); }

  unsigned char byte(std::uint64_t address) const {
    auto it = memory_.find(address);
    return it == memory_.end() ? 0 : it->second;
  }
  bool written(std::uint64_t address) const { return memory_.count(address) != 0; }
  void poke(std::uint64_t address, unsigned char value) { memory_[address] = value; }
  const std::vector<Access>& log() const { return log_; }
  std::size_t writes_to(std::uint64_t address) const {
    std::size_t n = 0;
    for (const auto& a : log_)
      if (a.write && a.address == address) ++n;
    return n;
  }

  void b_transport(tlm::tlm_generic_payload& gp, sc_core::sc_time& delay) override {
    if (latency > sc_core::SC_ZERO_TIME) sc_core::wait(latency);
    Access a;
    a.time = sc_core::sc_time_stamp() + delay;
    a.write = gp.is_write();
    a.address = gp.get_address();
    a.length = gp.get_data_length();
    AxiExtension* ext = gp.get_extension<AxiExtension>();
    if (ext != nullptr) {
      a.has_extension = true;
      a.id = ext->id;
      a.len = ext->len;
      a.size = ext->size;
      a.lock = ext->lock;
      a.transaction_index = ext->transaction_index;
    }
    log_.push_back(a);
    if (error_window && a.address <= error_hi && a.address + a.length - 1 >= error_lo) {
      gp.set_response_status(slverr_on_error ? tlm::TLM_GENERIC_ERROR_RESPONSE : tlm::TLM_ADDRESS_ERROR_RESPONSE);
      return;
    }
    const bool lock = ext != nullptr && ext->lock && exclusive_monitor;
    if (lock && !gp.is_write()) {
      reservation_ = {a.address, a.length, true};
      ext->resp = AxiResp::ExOkay;
    } else if (lock && gp.is_write()) {
      const bool ok = reservation_.valid && reservation_.address == a.address && reservation_.length == a.length;
      reservation_.valid = false;
      ext->resp = ok ? AxiResp::ExOkay : AxiResp::Okay;
      if (!ok) {
        gp.set_response_status(tlm::TLM_OK_RESPONSE);
        return;  // failed exclusive: no update
      }
    }
    access(gp);
    if (gp.is_write() && reservation_.valid && a.address < reservation_.address + reservation_.length &&
        reservation_.address < a.address + a.length && !lock)
      reservation_.valid = false;
    gp.set_response_status(tlm::TLM_OK_RESPONSE);
  }
  tlm::tlm_sync_enum nb_transport_fw(tlm::tlm_generic_payload&, tlm::tlm_phase&, sc_core::sc_time&) override {
    SC_REPORT_ERROR(name(), "ExampleMemory supports b_transport only");
    return tlm::TLM_COMPLETED;
  }
  bool get_direct_mem_ptr(tlm::tlm_generic_payload&, tlm::tlm_dmi&) override { return false; }
  unsigned int transport_dbg(tlm::tlm_generic_payload& gp) override {
    access(gp);
    return gp.get_data_length();
  }

 private:
  void access(tlm::tlm_generic_payload& gp) {
    unsigned char* data = gp.get_data_ptr();
    const unsigned char* be = gp.get_byte_enable_ptr();
    const unsigned be_len = gp.get_byte_enable_length();
    for (unsigned i = 0; i < gp.get_data_length(); ++i) {
      if (be != nullptr && be_len != 0 && be[i % be_len] == TLM_BYTE_DISABLED) continue;
      if (gp.is_write()) memory_[gp.get_address() + i] = data[i];
      else data[i] = byte(gp.get_address() + i);
    }
  }
  struct Reservation {
    std::uint64_t address = 0;
    unsigned length = 0;
    bool valid = false;
  } reservation_;
  std::map<std::uint64_t, unsigned char> memory_;
  std::vector<Access> log_;
};

}  // namespace nuvus::aou::examples
