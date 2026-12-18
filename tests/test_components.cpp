// This host links only nuvus_aou::components. It deliberately omits the
// simulator, its workload, TLM bridge, fault engine and recovery services.
#include "sim/components.hpp"

#include <iostream>

using namespace ucie;
using namespace sc_core;

namespace {
struct Clock : TimingIf {
  double now_ns() const override { return sc_time_stamp().to_seconds() * 1e9; }
  sc_time cycles(int n) const override { return sc_time(n, SC_NS); }
  sc_time serialization() const override { return cycles(1); }
};

struct Recorder : DiagnosticsIf, ObservationIf {
  std::vector<Phase> phases;
  void log(TraceLevel, const char*, const char*, const Transaction*, const std::string&) override {}
  void internal_error(const std::string& msg) override { SC_REPORT_ERROR("test", msg.c_str()); }
  void sample(const std::string&, std::size_t) override {}
  void record_error(const std::string&, const Transaction*, const std::string& msg) override {
    SC_REPORT_ERROR("component test", msg.c_str());
  }
  void note(Transaction&, Phase phase, const char*, const std::string&) override { phases.push_back(phase); }
  void record_observer_event(Transaction&, const std::string&) override {}
};

struct Counter : DeviceIf {
  int writes = 0;
  std::string commit(Transaction& tx) override {
    ++writes;
    ++tx.ground.architectural_commit_count;
    return "write";
  }
  std::string axis_commit_imm_beat(Transaction&, int, double) override { return {}; }
  std::string axis_commit_pkt_effect(Transaction&, double) override { return {}; }
};

struct Lifecycle : CompletionIf, RemoteAccessIf {
  int accepted = 0;
  void arm_txn_watchdog(Transaction&) override { ++accepted; }
  void complete(Transaction& tx) override { tx.visible.classified = true; }
  void complete_resp(Transaction&, AxiResp, RespSource) override {
    SC_REPORT_ERROR("test", "unexpected response");
  }
  void stream_local_abort(Transaction&, RespSource, const std::string&) override {
    SC_REPORT_ERROR("test", "abort");
  }
  void stream_settle(Transaction&) override { SC_REPORT_ERROR("test", "stream"); }
  bool remote_may_continue(const Transaction&) const override { return true; }
  std::uint32_t slot_index(const Transaction&) const override { return 0; }
};
}  // namespace

#define CHECK(expr)                                                      \
  do {                                                                   \
    if (!(expr)) {                                                       \
      std::cerr << "Failed at " << sc_time_stamp() << " " #expr << '\n'; \
      return 1;                                                          \
    }                                                                    \
  } while (false)

// @test-ids: TEST_INDEPENDENT_COMPONENTS
int sc_main(int, char**) {
  Clock clock;
  Recorder recorder;
  Lifecycle lifecycle;
  Config cfg{};
  cfg.aou08_basic = false;
  cfg.axi_bridge.enabled = false;
  cfg.arbitration_cycles = 2;
  cfg.axi_handshake_cycles = 3;
  cfg.aou_pack_cycles = 4;
  cfg.target_accept_cycles = 1;
  cfg.target_commit_cycles = 2;
  cfg.target_response_cycles = 1;
  LinkCtrl control;
  control.aou_a = AouState::Enabled;
  std::vector<Transaction> txns(1);
  TransactionTable transactions(txns);
  txns[0].logical_id = 42;
  txns[0].is_write = true;
  WaitProbe waits(0, 1);
  int late = 0;
  sc_event progress;
  std::vector<int> priorities{0, 1, 0}, weights{1, 1, 1};
  TimedQueue<std::uint32_t> guests[3], requests, packed, completions;
  TimedQueue<Flit> output(1);
  AxiInterconnect bus("bus", {ArbPolicy::Fifo, priorities, weights, cfg, waits});
  for (int i = 0; i < 3; ++i) bus.guest_q[i].bind(guests[i]);
  bus.axi_q.bind(requests);
  bus.transactions.bind(transactions);
  bus.timing.bind(clock);
  AxiMaster master("master", {RecoveryPolicy::Discard, cfg, late, progress});
  master.axi_q.bind(requests);
  master.aou_q.bind(packed);
  master.completion_q.bind(completions);
  master.transactions.bind(transactions);
  master.link_control.bind(control);
  master.timing.bind(clock);
  master.diagnostics.bind(recorder);
  master.observation.bind(recorder);
  master.completion.bind(lifecycle);
  master.remote_access.bind(lifecycle);
  AouEndpoint endpoint("endpoint", {cfg});
  endpoint.aou_q.bind(packed);
  endpoint.send_q.bind(output);
  endpoint.transactions.bind(transactions);
  endpoint.link_control.bind(control);
  endpoint.timing.bind(clock);
  endpoint.observation.bind(recorder);
  endpoint.diagnostics.bind(recorder);

  Counter counter;
  TimedQueue<std::uint32_t> target_requests;
  TimedQueue<Flit> responses;
  AxiTarget target("target", {cfg});
  target.device.bind(counter);
  target.target_q.bind(target_requests);
  target.send_q.bind(responses);
  target.transactions.bind(transactions);
  target.timing.bind(clock);
  target.link_control.bind(control);
  target.observation.bind(recorder);
  target.diagnostics.bind(recorder);
  target.remote_access.bind(lifecycle);

  // Independent bidirectional link with a host-supplied propagation delay.
  TimedQueue<Flit> wire[2], arrive[2];
  UcieLink link("link", {[&clock] { return clock.cycles(3); }, {}});
  link.link_control.bind(control);
  for (int i = 0; i < 2; ++i) {
    link.wire[i].bind(wire[i]);
    link.arrive[i].bind(arrive[i]);
  }
  CHECK(guests[0].push(0));
  sc_start(8, SC_NS);
  CHECK(txns[0].visible.axi_accepted && lifecycle.accepted == 1 && output.size() == 0);
  sc_start(2, SC_NS);
  CHECK(recorder.phases == std::vector<Phase>({Phase::AxiAccepted, Phase::AouPacked}));
  CHECK(output.blocked_pushes() == 1);
  Flit request, data, result;
  CHECK(output.try_pop(request) && request.role == FlitRole::Request);
  sc_start(1, SC_NS);
  CHECK(output.try_pop(data) && data.role == FlitRole::WriteData);
  CHECK(request.logical_id == 42 && data.logical_id == 42);
  request.link_epoch = control.wire_gen;
  data.link_epoch = control.wire_gen;
  CHECK(wire[0].push(request) && wire[1].push(data));
  sc_start(2, SC_NS);
  CHECK(arrive[0].size() == 0 && arrive[1].size() == 0);
  sc_start(2, SC_NS);
  CHECK(arrive[1].try_pop(result) && result.role == FlitRole::Request);
  CHECK(arrive[0].try_pop(result) && result.role == FlitRole::WriteData);
  CHECK(wire[0].push(request));
  sc_start(1, SC_NS);
  ++control.wire_gen;
  sc_start(3, SC_NS);
  CHECK(arrive[1].size() == 0);

  // A custom far-side device receives the reassembled request.
  CHECK(target_requests.push(request.slot));
  sc_start(2, SC_NS);
  CHECK(counter.writes == 0);
  sc_start(2, SC_NS);
  CHECK(counter.writes == 1 && responses.size() == 0);
  sc_start(5, SC_NS);
  CHECK(responses.try_pop(result) && result.role == FlitRole::Response && result.logical_id == 42);
  CHECK(txns[0].ground.architectural_commit_count == 1);
  return 0;
}
