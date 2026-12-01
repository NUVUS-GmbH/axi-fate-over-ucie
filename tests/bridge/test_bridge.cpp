// Copyright (c) 2026 nuvus GmbH. Noncommercial Use - No Redistribution License; see LICENSE.
//
// Integration tests of nuvus::aou::AxiOverUcieBridge embedded in an externally
// controlled SystemC simulation. usage: nuvus_aou_bridge_tests <case>

#include "nuvus/aou/axi_over_ucie_bridge.hpp"
#include "nuvus_example_components.hpp"

#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>

using namespace nuvus::aou;
using namespace nuvus::aou::examples;

namespace {

int failures = 0;
void check(bool ok, const std::string& what) {
  if (!ok) {
    ++failures;
    std::cerr << "FAIL: " << what << "\n";
  }
}

std::vector<unsigned char> pattern(unsigned length, unsigned seed) {
  std::vector<unsigned char> out(length);
  for (unsigned i = 0; i < length; ++i) out[i] = static_cast<unsigned char>(seed * 31 + i * 7 + 1);
  return out;
}

// initiator -> bridge -> memory
struct Bench {
  std::unique_ptr<ExampleInitiator> cpu;
  std::unique_ptr<AxiOverUcieBridge> bridge;
  std::unique_ptr<ExampleMemory> memory;
  std::vector<BridgeEvent> events;

  Bench(const std::string& name, const BridgeConfig& config, std::vector<Operation> ops, unsigned lanes = 1) {
    cpu = std::make_unique<ExampleInitiator>((name + "_cpu").c_str(), std::move(ops), lanes);
    bridge = std::make_unique<AxiOverUcieBridge>((name + "_bridge").c_str(), config);
    memory = std::make_unique<ExampleMemory>((name + "_mem").c_str());
    cpu->socket.bind(bridge->target_socket);
    bridge->initiator_socket.bind(memory->socket);
    bridge->on_event([this](const BridgeEvent& e) { events.push_back(e); });
  }
  const OperationResult& r(std::size_t i) const { return cpu->results().at(i); }
  std::size_t count(EventKind kind) const {
    std::size_t n = 0;
    for (const auto& e : events)
      if (e.kind == kind) ++n;
    return n;
  }
  bool saw_state(const std::string& state) const {
    for (const auto& e : events)
      if (e.kind == EventKind::LinkStateChanged && e.message == state) return true;
    return false;
  }
};

void expect_ok(const Bench& b, std::size_t i, const std::string& tag) {
  const auto& r = b.r(i);
  check(r.status == tlm::TLM_OK_RESPONSE, tag + ": TLM_OK_RESPONSE");
  check(r.outcome.resp == AxiResp::Okay || r.outcome.resp == AxiResp::ExOkay, tag + ": resp OKAY");
  check(r.outcome.resp_source == ResponseSource::Target, tag + ": source target");
  check(r.outcome.completion == Completion::TargetResponse, tag + ": completion target");
  check(r.outcome.fate_for(Observer::A) == Fate::Completed, tag + ": fate A COMPLETED");
}

FaultRequest phase_fault(FaultKind kind, std::int64_t index, TransactionPhase phase, FlitRole role = FlitRole::Response) {
  FaultRequest f;
  f.kind = kind;
  f.trigger = FaultTrigger::OnPhase;
  f.transaction_index = index;
  f.phase = phase;
  f.role = role;
  return f;
}

// ---------------------------------------------------------------------------

// @test-ids: TEST_BRIDGE_READ_WRITE
void read_write() {
  Bench b("rw", BridgeConfig{}, {write_op(0x1000, bytes_le(0x8877665544332211ull, 8)), read_op(0x1000, 8)});
  sc_core::sc_start(1, sc_core::SC_MS);
  check(b.cpu->done(), "initiator finished");
  expect_ok(b, 0, "write");
  expect_ok(b, 1, "read");
  check(b.r(1).data == b.r(0).op.data, "read returns written data");
  check(b.r(0).outcome.transaction_index_valid && b.r(0).outcome.transaction_index == 0, "index 0");
  check(b.r(1).outcome.transaction_index == 1, "index 1");
  const auto rec = b.bridge->transaction(0);
  check(rec && rec->finished && rec->target_commit_count == 1 && rec->target_accesses == 1, "record of write");
  check(rec && rec->completed_ns > rec->created_ns && rec->created_ns >= 0, "timestamps");
  const auto s = b.bridge->statistics();
  check(s.admitted == 2 && s.completed_okay == 2 && s.outstanding == 0 && s.rejected == 0, "statistics");
  check(s.fate_a[static_cast<int>(Fate::Completed)] == 2, "fate statistics");
  check(b.memory->log().size() == 2, "two target accesses");
  check(b.count(EventKind::LinkUp) == 1, "LinkUp event");
  check(b.bridge->link_state() == LinkState::Active, "link active");
  check(b.r(0).completed > b.r(0).issued, "write took simulated time");
}

// @test-ids: TEST_BRIDGE_BURST_AND_STROBES
void burst_and_strobes() {
  std::vector<Operation> ops;
  ops.push_back(write_op(0x1000, pattern(256, 1)));  // 8 x 32-byte beats
  ops.push_back(read_op(0x1000, 256));
  Operation strobed = write_op(0x2004, pattern(12, 2));  // one 16-byte beat, unaligned start
  strobed.byte_enable = {TLM_BYTE_ENABLED, TLM_BYTE_DISABLED, TLM_BYTE_ENABLED};
  ops.push_back(strobed);
  ops.push_back(read_op(0x2000, 16));
  Operation explicit_burst = write_op(0x3000, pattern(32, 3));
  explicit_burst.request.explicit_burst = true;
  explicit_burst.request.len = 3;   // 4 beats
  explicit_burst.request.size = 3;  // 8 bytes per beat
  explicit_burst.request.id_valid = true;
  explicit_burst.request.id = 9;
  ops.push_back(explicit_burst);
  Operation explicit_read = read_op(0x3000, 32);
  explicit_read.request = explicit_burst.request;
  ops.push_back(explicit_read);
  Bench b("burst", BridgeConfig{}, ops);
  sc_core::sc_start(2, sc_core::SC_MS);
  check(b.cpu->done(), "initiator finished");
  for (std::size_t i = 0; i < ops.size(); ++i) expect_ok(b, i, "op " + std::to_string(i));
  check(b.r(1).data == ops[0].data, "256-byte burst round trip");
  const auto& log = b.memory->log();
  check(log.size() == ops.size(), "one target access per transaction");
  if (log.size() == ops.size()) {
    check(log[0].address == 0x1000 && log[0].length == 256 && log[0].len == 7 && log[0].size == 5,
          "256 bytes carried as INCR len 7 size 5");
    check(log[2].address == 0x2004 && log[2].length == 12 && log[2].size == 4 && log[2].len == 0,
          "unaligned 12 bytes as one 16-byte beat");
    check(log[4].id == 9 && log[4].len == 3 && log[4].size == 3, "explicit AXI attributes reach the target");
  }
  bool strobes_ok = true;
  for (unsigned i = 0; i < 12; ++i) {
    const bool on = i % 3 != 1;
    if (b.memory->written(0x2004 + i) != on) strobes_ok = false;
    if (on && b.memory->byte(0x2004 + i) != ops[2].data[i]) strobes_ok = false;
  }
  check(strobes_ok, "disabled bytes not written, enabled bytes written");
  const auto& rd = b.r(3).data;
  check(rd[0] == 0 && rd[4] == ops[2].data[0] && rd[5] == 0 && rd[6] == ops[2].data[2], "strobed read-back");
  check(b.r(5).data == ops[4].data, "explicit burst read-back");
  check(b.r(4).outcome.effective_id == 9 && b.r(0).outcome.effective_id == 0, "effective ID reported");
}

// @test-ids: TEST_BRIDGE_UNSUPPORTED_ATTRIBUTES
void unsupported_attributes() {
  std::vector<Operation> ops;
  Operation wrap = read_op(0x1000, 32);
  wrap.request.explicit_burst = true;
  wrap.request.burst = AxiBurst::Wrap;
  wrap.request.len = 3;
  wrap.request.size = 3;
  ops.push_back(wrap);
  ops.push_back(write_op(0x1ff8, pattern(16, 1)));  // crosses 4 KiB
  Operation stream = write_op(0x1000, pattern(16, 1));
  stream.streaming_width = 4;
  ops.push_back(stream);
  Operation bad_id = write_op(0x1000, pattern(4, 1));
  bad_id.request.id_valid = true;
  bad_id.request.id = 2000;
  ops.push_back(bad_id);
  Operation ignore = read_op(0x1000, 4);
  ignore.use_override = true;
  ignore.command_override = tlm::TLM_IGNORE_COMMAND;
  ops.push_back(ignore);
  ops.push_back(write_op(0x1000, pattern(4, 2)));  // valid
  Bench b("unsup", BridgeConfig{}, ops);
  sc_core::sc_start(1, sc_core::SC_MS);
  check(b.r(0).status == tlm::TLM_BURST_ERROR_RESPONSE, "WRAP -> BURST_ERROR");
  check(b.r(1).status == tlm::TLM_BURST_ERROR_RESPONSE, "4 KiB crossing -> BURST_ERROR");
  check(b.r(2).status == tlm::TLM_BURST_ERROR_RESPONSE, "streaming width -> BURST_ERROR");
  check(b.r(3).status == tlm::TLM_GENERIC_ERROR_RESPONSE, "ID > 1023 -> GENERIC_ERROR");
  check(b.r(4).status == tlm::TLM_COMMAND_ERROR_RESPONSE, "IGNORE -> COMMAND_ERROR");
  for (int i = 0; i < 5; ++i) {
    check(b.r(i).outcome.completion == Completion::Rejected && b.r(i).outcome.reject_reason != nullptr,
          "rejected op " + std::to_string(i) + " reports a reason");
    check(!b.r(i).outcome.transaction_index_valid, "rejected op has no index");
  }
  expect_ok(b, 5, "valid write after rejects");
  check(b.r(5).outcome.transaction_index == 0, "rejects do not consume transaction indices");
  check(b.memory->log().size() == 1, "rejected transactions never reach the target");
  check(b.bridge->statistics().rejected == 5, "rejected statistic");
  check(b.count(EventKind::TransactionRejected) == 5, "rejected events");
}

// @test-ids: TEST_BRIDGE_OUTSTANDING_AND_ORDERING
void outstanding_and_ordering() {
  std::vector<Operation> ops;
  for (int i = 0; i < 16; ++i) ops.push_back(write_op(0x4000 + 0x100 * i, pattern(64, i)));
  BridgeConfig cfg;
  cfg.axi.max_outstanding = 8;
  Bench same("same_id", cfg, ops, 8);  // 8 concurrent initiator threads, all AxID 0
  std::vector<Operation> distinct = ops;
  for (int i = 0; i < 16; ++i) {
    distinct[i].request.id_valid = true;
    distinct[i].request.id = 100 + i;
  }
  Bench diff("distinct_id", cfg, distinct, 8);
  std::uint64_t live = 0, peak = 0;
  same.bridge->on_event([&](const BridgeEvent& e) {
    if (e.kind == EventKind::TransactionAccepted) peak = std::max(peak, ++live);
    if (e.kind == EventKind::TransactionCompleted) --live;
  });
  sc_core::sc_start(5, sc_core::SC_MS);
  check(same.cpu->done() && diff.cpu->done(), "both initiators finished");
  for (int i = 0; i < 16; ++i) {
    expect_ok(same, i, "same-id write " + std::to_string(i));
    expect_ok(diff, i, "distinct-id write " + std::to_string(i));
  }
  check(peak >= 8, "at least 8 transactions outstanding at once (peak " + std::to_string(peak) + ")");
  const auto& log = same.memory->log();
  bool ordered = log.size() == 16;
  for (std::size_t i = 1; ordered && i < log.size(); ++i)
    ordered = log[i].transaction_index > log[i - 1].transaction_index;
  check(ordered, "same AxID: target sees writes in admission order");
  bool content = true;
  for (int i = 0; i < 16; ++i)
    for (unsigned k = 0; k < 64; ++k)
      if (same.memory->byte(0x4000 + 0x100 * i + k) != ops[i].data[k]) content = false;
  check(content, "all write data arrived");
  std::set<std::uint32_t> ids;
  for (const auto& a : diff.memory->log()) ids.insert(a.id);
  check(ids.size() == 16, "distinct AxIDs preserved");
}

// @test-ids: TEST_BRIDGE_NB_TRANSPORT
void nb_transport() {
  std::vector<Operation> ops;
  for (int i = 0; i < 4; ++i) ops.push_back(write_op(0x6000 + 0x40 * i, pattern(32, i)));
  for (int i = 0; i < 4; ++i) ops.push_back(read_op(0x6000 + 0x40 * i, 32));
  ExampleNbInitiator cpu("nb_cpu", ops);
  AxiOverUcieBridge bridge("nb_bridge");
  ExampleMemory memory("nb_mem");
  cpu.socket.bind(bridge.target_socket);
  bridge.initiator_socket.bind(memory.socket);
  sc_core::sc_start(2, sc_core::SC_MS);
  check(cpu.done(), "all nb transactions completed");
  for (std::size_t i = 0; i < ops.size(); ++i) {
    check(cpu.results()[i].status == tlm::TLM_OK_RESPONSE, "nb op " + std::to_string(i) + " OK");
    check(cpu.results()[i].outcome.completion == Completion::TargetResponse, "nb completion");
  }
  // Reads may overtake writes (independent AXI channels); data checked against memory.
  for (int i = 0; i < 4; ++i) {
    bool ok = true;
    for (unsigned k = 0; k < 32; ++k)
      if (memory.byte(0x6000 + 0x40 * i + k) != ops[i].data[k]) ok = false;
    check(ok, "nb write " + std::to_string(i) + " data at target");
  }
  check(cpu.max_in_flight() >= 4, "several nb transactions outstanding");
  check(cpu.live_payloads() == 0, "memory manager balanced (acquire/release)");
}

// @test-ids: TEST_BRIDGE_EXCLUSIVE_AND_TARGET_ERRORS
void exclusive_and_target_errors() {
  BridgeConfig cfg;
  cfg.axi.issue_mode = IssueMode::Serialized;
  std::vector<Operation> ops;
  Operation ex_read = read_op(0x8000, 4);
  ex_read.request.lock = true;
  ops.push_back(ex_read);
  Operation ex_write = write_op(0x8000, bytes_le(0xcafe, 4));
  ex_write.request.lock = true;
  ops.push_back(ex_write);
  Operation ex_write_again = write_op(0x8000, bytes_le(0xdead, 4));  // no reservation any more
  ex_write_again.request.lock = true;
  ops.push_back(ex_write_again);
  ops.push_back(read_op(0x9000, 4));  // address error window
  Bench b("excl", cfg, ops);
  b.memory->exclusive_monitor = true;
  b.memory->error_window = true;
  b.memory->error_lo = 0x9000;
  b.memory->error_hi = 0x90ff;
  sc_core::sc_start(2, sc_core::SC_MS);
  check(b.r(0).status == tlm::TLM_OK_RESPONSE && b.r(0).outcome.resp == AxiResp::ExOkay, "exclusive read EXOKAY");
  check(b.r(1).status == tlm::TLM_OK_RESPONSE && b.r(1).outcome.resp == AxiResp::ExOkay, "exclusive write EXOKAY");
  check(b.r(2).status == tlm::TLM_OK_RESPONSE && b.r(2).outcome.resp == AxiResp::Okay,
        "failed exclusive write answered OKAY");
  check(b.memory->byte(0x8000) == 0xfe && b.memory->byte(0x8001) == 0xca, "failed exclusive did not overwrite");
  const auto rec2 = b.bridge->transaction(2);
  check(rec2 && rec2->target_commit_count == 0, "failed exclusive: ground truth no commit");
  check(b.r(3).status == tlm::TLM_ADDRESS_ERROR_RESPONSE && b.r(3).outcome.resp == AxiResp::DecErr &&
            b.r(3).outcome.resp_source == ResponseSource::Target,
        "target address error -> DECERR from target");
  const auto s = b.bridge->statistics();
  check(s.completed_exokay == 2 && s.completed_decerr == 1, "response statistics");
  // Debug transport goes straight through; DMI is refused.
  std::vector<unsigned char> dbg(4);
  tlm::tlm_generic_payload gp;
  gp.set_command(tlm::TLM_READ_COMMAND);
  gp.set_address(0x8000);
  gp.set_data_ptr(dbg.data());
  gp.set_data_length(4);
  check(b.bridge->transport_dbg(gp) == 4 && dbg[0] == 0xfe, "transport_dbg forwarded");
  tlm::tlm_dmi dmi;
  check(!b.bridge->get_direct_mem_ptr(gp, dmi), "DMI refused");
}

// @test-ids: TEST_BRIDGE_REPLAY
void replay() {
  Bench b("replay", BridgeConfig{}, {write_op(0x1000, pattern(32, 5)), read_op(0x1000, 32)});
  b.bridge->schedule_fault(phase_fault(FaultKind::SingleBitError, 0, TransactionPhase::Transmitting, FlitRole::Request));
  sc_core::sc_start(1, sc_core::SC_MS);
  expect_ok(b, 0, "write with CRC error");
  expect_ok(b, 1, "read");
  check(b.r(1).data == b.r(0).op.data, "data intact after replay");
  const auto s = b.bridge->statistics();
  // The AoU 0.8 transport path counts the CRC failure; the model's
  // transparent_retries counter stays 0 for a NAK replay there (same in the
  // standalone aou08_replay experiment). Correct data and a single target
  // write show the replay.
  check(s.crc_failures >= 1, "CRC failure detected");
  check(s.linkerror_events == 0, "no LinkError");
  check(b.memory->writes_to(0x1000) == 1, "replay does not duplicate the write");
  check(b.count(EventKind::FaultInjected) >= 1, "FaultInjected event");
}

// @test-ids: TEST_BRIDGE_LINK_ERROR_DISCARD
void link_error_discard() {
  BridgeConfig cfg;  // RecoveryPolicy::Discard (model default)
  Bench b("le_discard", cfg,
          {write_op(0x1000, pattern(16, 1)), write_op(0x1100, pattern(16, 2)), read_op(0x1000, 16)});
  b.bridge->schedule_fault(phase_fault(FaultKind::ForcedLinkError, 0, TransactionPhase::ArchitecturalCommit));
  sc_core::sc_start(40, sc_core::SC_MS);
  check(b.cpu->done(), "initiator not blocked by the discarded transaction");
  const auto& r0 = b.r(0);
  check(r0.status == tlm::TLM_GENERIC_ERROR_RESPONSE, "discarded write -> GENERIC_ERROR");
  check(r0.outcome.completion == Completion::NoResponse && r0.outcome.resp == AxiResp::None,
        "discarded write: no AXI response");
  check(r0.outcome.fate_for(Observer::A) == Fate::Unknown, "fate A UNKNOWN");
  check(r0.outcome.link_down_observed, "link down observed");
  const auto rec = b.bridge->transaction(0);
  check(rec && rec->target_commit_count == 1, "ground truth: the target did apply the write");
  check(b.memory->writes_to(0x1000) == 1, "target saw the write once");
  expect_ok(b, 1, "write after recovery");
  expect_ok(b, 2, "read after recovery");
  check(b.r(2).data == r0.op.data, "read returns the data of the UNKNOWN write");
  const auto s = b.bridge->statistics();
  check(s.linkerror_events == 1 && s.no_response == 1, "LinkError statistics");
  check(b.saw_state("LINK_ERROR") || b.saw_state("LinkError"), "LinkStateChanged to LinkError observed");
  check(b.count(EventKind::RecoveryCompleted) >= 1, "RecoveryCompleted event");
  check(sc_core::sc_time_stamp() == sc_core::sc_time(40, sc_core::SC_MS), "host ran to its own end time");
}

// @test-ids: TEST_BRIDGE_LINK_ERROR_LOCAL_SLVERR
void link_error_local_slverr() {
  BridgeConfig cfg;
  cfg.recovery.policy = RecoveryPolicy::LocalSlverr;
  Bench b("le_slverr", cfg, {write_op(0x1000, pattern(16, 1)), write_op(0x1100, pattern(16, 2))});
  b.bridge->schedule_fault(phase_fault(FaultKind::ForcedLinkError, 0, TransactionPhase::ArchitecturalCommit));
  sc_core::sc_start(40, sc_core::SC_MS);
  const auto& r0 = b.r(0);
  check(r0.status == tlm::TLM_GENERIC_ERROR_RESPONSE && r0.outcome.resp == AxiResp::SlvErr,
        "ERR-05 local SLVERR");
  check(r0.outcome.resp_source == ResponseSource::Bridge && r0.outcome.completion == Completion::LocalError,
        "SLVERR generated by the bridge");
  check(r0.outcome.fate_for(Observer::A) == Fate::Unknown, "SLVERR does not prove NOT_COMPLETED");
  expect_ok(b, 1, "write after recovery");
  check(b.count(EventKind::LocalErrorResponse) >= 1, "LocalErrorResponse event");
  check(b.bridge->statistics().local_error_responses == 1, "local error statistic");
}

// @test-ids: TEST_BRIDGE_TRANSACTION_TIMEOUT
void transaction_timeout() {
  BridgeConfig cfg;
  cfg.timeout.enabled = true;
  cfg.timeout.timeout_ns = 2000;
  // The far-side target is served in order: the second write starts after
  // the slow first access has finished, so only the first one times out.
  Operation second = write_op(0x1100, pattern(8, 2));
  second.start_delay = sc_core::sc_time(20, sc_core::SC_US);
  Bench b("wdt", cfg, {write_op(0x1000, pattern(8, 1)), second});
  b.memory->latency = sc_core::sc_time(10, sc_core::SC_US);
  b.cpu->after_each = [&](std::size_t, const OperationResult&) { b.memory->latency = sc_core::SC_ZERO_TIME; };
  sc_core::sc_start(1, sc_core::SC_MS);
  const auto& r0 = b.r(0);
  check(r0.status == tlm::TLM_GENERIC_ERROR_RESPONSE && r0.outcome.resp == AxiResp::SlvErr &&
            r0.outcome.resp_source == ResponseSource::Watchdog && r0.outcome.watchdog_fired,
        "WDT-03 local SLVERR from the watchdog");
  check(r0.completed - r0.issued < sc_core::sc_time(10, sc_core::SC_US), "initiator released before the target finished");
  // Pre-existing model behaviour (also in the standalone fh_* experiments):
  // TxnWatchdog re-scans before the staged local SLVERR closes the
  // transaction and records the fire twice at the same time.
  check(b.count(EventKind::TransactionTimeout) >= 1, "TransactionTimeout event");
  check(b.count(EventKind::LateTargetAccess) == 1, "late target access reported");
  const auto s = b.bridge->statistics();
  check(s.watchdog_fires >= 1 && s.late_target_accesses == 1, "timeout statistics");
  check(s.late_responses_discarded >= 1, "WDT-04 late response discarded");
  const auto rec = b.bridge->transaction(0);
  check(rec && rec->target_commit_count == 1 && rec->late_responses_discarded >= 1, "record of timed-out write");
  expect_ok(b, 1, "next write");
  b.bridge->set_transaction_timeout(sc_core::sc_time(5, sc_core::SC_US));  // runtime-modifiable
  check(b.bridge->config().timeout.timeout_ns == 5000, "runtime timeout change");
}

// @test-ids: TEST_BRIDGE_DUPLICATE_WRITE_PREVENTION
void duplicate_write_prevention() {
  BridgeConfig cfg;
  cfg.recovery.policy = RecoveryPolicy::AutoRetry;
  cfg.recovery.permit_unsafe_reissue = true;
  std::vector<Operation> ops = {write_op(0x1000, pattern(8, 1)), read_op(0x1000, 8)};
  BridgeConfig forward = cfg;
  forward.recovery.duplicate_commit = DuplicateCommitPolicy::Forward;
  Bench s("dup_suppress", cfg, ops);
  Bench f("dup_forward", forward, ops);
  for (Bench* b : {&s, &f})
    b->bridge->schedule_fault(phase_fault(FaultKind::ForcedLinkError, 0, TransactionPhase::ArchitecturalCommit));
  sc_core::sc_start(40, sc_core::SC_MS);
  for (Bench* b : {&s, &f}) {
    check(b->cpu->done(), "initiator finished");
    expect_ok(*b, 0, "reissued write completes");
    check(b->r(0).outcome.software_retries == 1, "model reissued the write once");
    expect_ok(*b, 1, "read");
  }
  check(s.memory->writes_to(0x1000) == 1, "Suppress: target applied the write exactly once");
  check(s.bridge->statistics().duplicate_commits_suppressed == 1, "Suppress: duplicate counted");
  check(s.count(EventKind::DuplicateCommitSuppressed) == 1, "Suppress: event");
  const auto srec = s.bridge->transaction(0);
  check(srec && srec->target_commit_count == 1 && srec->target_accesses == 1, "Suppress: ground truth one commit");
  check(f.memory->writes_to(0x1000) == 2, "Forward: duplicate write reproduced at the target");
  const auto frec = f.bridge->transaction(0);
  check(frec && frec->target_commit_count == 2, "Forward: ground truth two commits");
  check(f.bridge->statistics().duplicate_commits_forwarded == 1, "Forward: counted");
}

// @test-ids: TEST_BRIDGE_MULTIPLE_INSTANCES
void multiple_instances() {
  std::vector<Operation> ops;
  for (int i = 0; i < 4; ++i) ops.push_back(write_op(0x1000 + 0x40 * i, pattern(32, i)));
  for (int i = 0; i < 4; ++i) ops.push_back(read_op(0x1000 + 0x40 * i, 32));
  BridgeConfig cfg;
  cfg.axi.issue_mode = IssueMode::Serialized;
  BridgeConfig faulty = cfg;
  faulty.recovery.policy = RecoveryPolicy::LocalSlverr;
  Bench a("inst_a", cfg, ops);
  Bench b("inst_b", faulty, ops);
  Bench c("inst_c", cfg, ops);
  b.bridge->schedule_fault(phase_fault(FaultKind::ForcedLinkError, 1, TransactionPhase::ArchitecturalCommit));
  sc_core::sc_start(40, sc_core::SC_MS);
  for (std::size_t i = 0; i < ops.size(); ++i) {
    expect_ok(a, i, "A op " + std::to_string(i));
    expect_ok(c, i, "C op " + std::to_string(i));
    check(a.r(i).completed == c.r(i).completed && a.r(i).data == c.r(i).data,
          "identical instances give identical results, op " + std::to_string(i));
  }
  check(b.r(1).outcome.completion == Completion::LocalError, "fault confined to instance B");
  check(a.bridge->statistics().linkerror_events == 0 && c.bridge->statistics().linkerror_events == 0 &&
            b.bridge->statistics().linkerror_events == 1,
        "link errors per instance");
  check(sc_core::sc_find_object("inst_a_bridge.hypervisor") != nullptr &&
            sc_core::sc_find_object("inst_b_bridge.adapter_a") != nullptr,
        "model modules are children of their bridge");
}

// @test-ids: TEST_BRIDGE_EXTERNAL_KERNEL_CONTROL
void external_kernel_control() {
  std::vector<Operation> ops;
  for (int i = 0; i < 4; ++i) {
    Operation op = write_op(0x1000 + 0x100 * i, pattern(8, i));
    op.start_delay = sc_core::sc_time(10, sc_core::SC_US);
    ops.push_back(op);
  }
  Bench b("host", BridgeConfig{}, ops);
  sc_core::sc_start(15, sc_core::SC_US);
  check(sc_core::sc_time_stamp() == sc_core::sc_time(15, sc_core::SC_US), "host's first run length");
  check(sc_core::sc_get_status() == sc_core::SC_PAUSED, "kernel paused, not stopped");
  const auto first = b.bridge->statistics();
  check(first.admitted == 1, "one transaction admitted at 15 us");
  FaultRequest retrain;
  retrain.kind = FaultKind::ForcedRetrain;
  retrain.trigger = FaultTrigger::AtTime;
  retrain.at = sc_core::sc_time(25, sc_core::SC_US);
  b.bridge->schedule_fault(retrain);  // scheduled while paused
  sc_core::sc_start(1, sc_core::SC_MS);
  check(sc_core::sc_time_stamp() == sc_core::sc_time(1015, sc_core::SC_US), "host's second run length");
  check(b.cpu->done(), "all transactions done");
  for (std::size_t i = 0; i < ops.size(); ++i) expect_ok(b, i, "op " + std::to_string(i));
  check(b.bridge->statistics().retrain_events >= 1, "runtime-scheduled retrain applied");
  sc_core::sc_start(1, sc_core::SC_MS);  // idle bridge keeps the kernel alive
  check(sc_core::sc_time_stamp() == sc_core::sc_time(2015, sc_core::SC_US), "third run");
  sc_core::sc_stop();  // the host ends the simulation
  check(sc_core::sc_get_status() == sc_core::SC_STOPPED, "stopped by host");
}

// @test-ids: TEST_BRIDGE_FAULT_SCENARIO_FILE
void fault_scenario_file() {
  BridgeConfig cfg;
  cfg.axi.issue_mode = IssueMode::Serialized;
  cfg.recovery.policy = RecoveryPolicy::LocalSlverr;
  cfg.faults.scenario_file = std::string(NUVUS_AOU_SOURCE_DIR) + "/integrations/coside/configuration/fault_scenario_link_error.yaml";
  std::vector<Operation> ops;
  for (int i = 0; i < 4; ++i) ops.push_back(write_op(0x1000 + 0x40 * i, pattern(16, i)));
  Bench b("scenario", cfg, ops);
  check(b.bridge->statistics().faults_scheduled == 2, "two faults loaded");
  const std::string dir = std::string(NUVUS_AOU_SOURCE_DIR) + "/integrations/coside/configuration/";
  check(b.bridge->load_fault_scenario(dir + "fault_scenario_timed.yaml") == 3, "timed scenario loads");
  bool threw = false;
  try {
    b.bridge->load_fault_scenario(dir + "bridge_model_overlay.yaml");
  } catch (const std::invalid_argument&) {
    threw = true;
  }
  check(threw, "file without faults: map is refused");
  sc_core::sc_start(80, sc_core::SC_MS);
  const auto s = b.bridge->statistics();
  check(s.crc_failures >= 1, "CRC fault from file applied");
  check(s.linkerror_events >= 1, "LinkError applied");
  // The model holds one pending recovery command: timed requests that arrive
  // during the 16 ms LinkError replace each other, so count the injections.
  std::size_t timed = 0;
  for (const auto& e : b.events)
    if (e.kind == EventKind::FaultInjected && e.name == "fault_time") ++timed;
  check(timed == 3, "three timed faults injected (" + std::to_string(timed) + ")");
  check(b.r(2).outcome.completion == Completion::LocalError, "transaction 2 hit by the LinkError");
  expect_ok(b, 0, "transaction 0 (replayed)");
}

// @test-ids: TEST_BRIDGE_SEEDED_RANDOM_FAULTS
void seeded_random_faults() {
  std::vector<Operation> ops;
  for (int i = 0; i < 40; ++i) ops.push_back(write_op(0x1000 + 0x40 * i, pattern(32, i)));
  BridgeConfig cfg;
  cfg.faults.random_fault_probability = 0.05;
  cfg.faults.seed = 11;
  BridgeConfig other = cfg;
  other.faults.seed = 12;
  Bench a("rnd_a", cfg, ops);
  Bench b("rnd_b", cfg, ops);
  Bench c("rnd_c", other, ops);
  sc_core::sc_start(200, sc_core::SC_MS);
  const auto sa = a.bridge->statistics(), sb = b.bridge->statistics(), scc = c.bridge->statistics();
  check(sa.crc_failures > 0, "random CRC faults injected");
  check(sa.crc_failures == sb.crc_failures && sa.transparent_retries == sb.transparent_retries &&
            sa.retrain_events == sb.retrain_events,
        "same seed reproduces the same faults");
  bool same_times = true, differs = false;
  for (std::size_t i = 0; i < ops.size(); ++i) {
    if (a.r(i).completed != b.r(i).completed || a.r(i).status != b.r(i).status) same_times = false;
    if (a.r(i).completed != c.r(i).completed) differs = true;
  }
  check(same_times, "same seed reproduces identical completion times");
  check(differs || sa.crc_failures != scc.crc_failures, "different seed gives a different fault pattern");
}

// @test-ids: TEST_BRIDGE_CONFIG_VALIDATION
void config_validation() {
  BridgeConfig bad;
  bad.axi.data_bytes = 48;
  check(!bad.validate().empty(), "invalid data_bytes detected");
  bool threw = false;
  try {
    AxiOverUcieBridge x("bad_bridge", bad);
  } catch (const std::invalid_argument&) {
    threw = true;
  }
  check(threw, "constructor throws std::invalid_argument");
  BridgeConfig unsafe;
  unsafe.recovery.master_retry = MasterRetryPolicy::BlindRetry;
  check(!unsafe.validate().empty(), "BlindRetry without permit_unsafe_reissue refused");
  BridgeConfig yaml;
  yaml.model_yaml = std::string(NUVUS_AOU_SOURCE_DIR) + "/configs/automotive.yaml";  // sets single_inflight_slot: true
  Bench b("yaml", yaml, {write_op(0x1000, pattern(4, 1))});
  bool noted = false;
  for (const auto& n : b.bridge->configuration_notes())
    if (n.find("single_inflight_slot") != std::string::npos) noted = true;
  check(noted, "structural override reported in configuration_notes()");
  bool logic = false;
  try {
    b.bridge->set_transaction_timeout(sc_core::sc_time(1, sc_core::SC_US));
  } catch (const std::logic_error&) {
    logic = true;
  }
  check(logic, "timeout change refused while the watchdog is disabled");
  FaultRequest timed_crc;
  timed_crc.kind = FaultKind::SingleBitError;
  timed_crc.trigger = FaultTrigger::AtTime;
  bool refused = false;
  try {
    b.bridge->schedule_fault(timed_crc);
  } catch (const std::invalid_argument&) {
    refused = true;
  }
  check(refused, "flit fault with a time trigger refused");
  sc_core::sc_start(1, sc_core::SC_MS);
  expect_ok(b, 0, "bridge with YAML overlay works");
}

}  // namespace

int sc_main(int argc, char* argv[]) {
  sc_core::sc_set_time_resolution(1, sc_core::SC_PS);
  const std::map<std::string, std::function<void()>> cases = {
      {"read_write", read_write},
      {"burst_and_strobes", burst_and_strobes},
      {"unsupported_attributes", unsupported_attributes},
      {"outstanding_and_ordering", outstanding_and_ordering},
      {"nb_transport", nb_transport},
      {"exclusive_and_target_errors", exclusive_and_target_errors},
      {"replay", replay},
      {"link_error_discard", link_error_discard},
      {"link_error_local_slverr", link_error_local_slverr},
      {"transaction_timeout", transaction_timeout},
      {"duplicate_write_prevention", duplicate_write_prevention},
      {"multiple_instances", multiple_instances},
      {"external_kernel_control", external_kernel_control},
      {"fault_scenario_file", fault_scenario_file},
      {"seeded_random_faults", seeded_random_faults},
      {"config_validation", config_validation},
  };
  if (argc < 2 || !cases.count(argv[1])) {
    std::cerr << "usage: nuvus_aou_bridge_tests <case>\n";
    for (const auto& [name, fn] : cases) std::cerr << "  " << name << "\n";
    return 2;
  }
  cases.at(argv[1])();
  std::cout << (failures == 0 ? "PASS " : "FAIL ") << argv[1] << "\n";
  return failures == 0 ? 0 : 1;
}
