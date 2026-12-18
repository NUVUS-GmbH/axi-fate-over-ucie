// Copyright (c) 2026 nuvus GmbH. Noncommercial Use - No Redistribution License; see LICENSE.
#include "nuvus/aou/coside_adapter.hpp"
#include "nuvus_example_components.hpp"

#include <iostream>
#include <stdexcept>

namespace {
using namespace nuvus::aou;
using namespace nuvus::aou::examples;
using namespace sc_core;

void check(bool ok, const char* message) {
  if (!ok) throw std::runtime_error(message);
}

template <class Initiator>
void connect(Initiator& cpu, CosideAdapter& adapter, ExampleMemory& memory) {
  cpu.socket.bind(adapter.target_socket);
  adapter.initiator_socket.bind(memory.socket);
}

// @test-ids: TEST_COSIDE_ADAPTER_TRANSPORT
void transport() {
  const auto data = bytes_le(0x0123456789abcdefULL, 8);
  ExampleInitiator cpu("cpu", {write_op(0x1000, data), read_op(0x1000, 8)});
  CosideAdapter dut("dut");
  ExampleMemory memory("memory");
  connect(cpu, dut, memory);

  // Independent initiator with several outstanding requests. Its responses
  // must return through the outer target socket's backward interface.
  ExampleNbInitiator nb("nb", {write_op(0x1000, {0xaa}), write_op(0x1040, {0xbb})});
  CosideAdapter second("second", 64, false, 50000, 17, "", "", 3, 2.0, 4);
  ExampleMemory other("other");
  connect(nb, second, other);
  const auto& cfg = second.bridge.config();
  check(cfg.axi.data_bytes == 64 && cfg.axi.max_outstanding == 4 && cfg.link.clock_period_ns == 2.0 &&
            cfg.faults.seed == 17 && cfg.timeout.enabled && cfg.timeout.timeout_ns == 50000 &&
            cfg.recovery.policy == RecoveryPolicy::Discard && cfg.diagnostics.trace == TraceLevel::Transactions,
        "scalar configuration mismatch");
  check(dut.bridge.config().recovery.policy == RecoveryPolicy::LocalSlverr && !dut.bridge.config().timeout.enabled,
        "adapter defaults mismatch");
  sc_start(100, SC_US);
  check(cpu.done() && nb.done(), "unfinished transport");
  for (const auto& r : cpu.results()) check(r.status == tlm::TLM_OK_RESPONSE, "blocking response");
  for (const auto& r : nb.results()) check(r.status == tlm::TLM_OK_RESPONSE, "nonblocking response");
  check(cpu.results()[1].data == data && memory.byte(0x1000) == data[0], "readback or isolation failure");
  check(nb.max_in_flight() == 2 && nb.live_payloads() == 0, "backward path or payload lifetime");
  check(other.byte(0x1000) == 0xaa && other.byte(0x1040) == 0xbb, "nonblocking memory writes");

  unsigned char byte = 0;
  tlm::tlm_generic_payload gp;
  gp.set_command(tlm::TLM_READ_COMMAND);
  gp.set_address(0x1000);
  gp.set_data_ptr(&byte);
  gp.set_data_length(1);
  gp.set_streaming_width(1);
  tlm::tlm_dmi dmi;
  check(cpu.socket->transport_dbg(gp) == 1 && byte == data[0], "debug transport");
  check(!cpu.socket->get_direct_mem_ptr(gp, dmi), "DMI bypassed the link");
  check(dut.bridge.statistics().admitted == 2, "unexpected extra bridge transaction");
}

// @test-ids: TEST_COSIDE_ADAPTER_WATCHDOG
void watchdog() {
  ExampleInitiator cpu("cpu", {write_op(0x2000, {1, 2, 3, 4})});
  CosideAdapter dut("dut", 32, true, 2000);
  ExampleMemory memory("memory");
  memory.latency = sc_time(10, SC_US);
  connect(cpu, dut, memory);
  sc_start(100, SC_US);
  check(cpu.done(), "watchdog did not complete the request");
  const auto& r = cpu.results().front();
  check(r.status == tlm::TLM_GENERIC_ERROR_RESPONSE && r.outcome.resp == AxiResp::SlvErr &&
            r.outcome.watchdog_fired && r.outcome.resp_source == ResponseSource::Watchdog &&
            r.completed - r.issued < memory.latency, "missing or late watchdog SLVERR");
}

// @test-ids: TEST_COSIDE_ADAPTER_FAULTS
void faults(const char* overlay, const char* scenario) {
  std::vector<Operation> ops;
  for (unsigned i = 0; i < 4; ++i) ops.push_back(write_op(0x3000 + 64 * i, bytes_le(i + 1, 4)));
  ExampleInitiator cpu("cpu", ops);
  // Overlay selects local SLVERR despite the scalar Discard setting.
  CosideAdapter dut("dut", 32, false, 0, 7, overlay, scenario, 2, 1.0, 8, true);
  ExampleMemory memory("memory");
  connect(cpu, dut, memory);
  check(dut.bridge.config().axi.issue_mode == IssueMode::Serialized, "serialized mode");
  sc_start(40, SC_MS);
  check(cpu.done(), "fault campaign timed out");
  const auto stats = dut.bridge.statistics();
  // AoU 0.8 NAK replay does not increment transparent_retries. Check the
  // received bytes and exactly-once effect after the injected CRC failure.
  check(stats.faults_scheduled == 2 && stats.crc_failures == 1 && stats.linkerror_events == 1,
        "expected CRC replay and LinkError");
  const auto& r = cpu.results();
  check(r[0].status == tlm::TLM_OK_RESPONSE && r[1].status == tlm::TLM_OK_RESPONSE &&
            r[3].status == tlm::TLM_OK_RESPONSE, "failure before or after recovery");
  check(r[2].status == tlm::TLM_GENERIC_ERROR_RESPONSE && r[2].outcome.completion == Completion::LocalError &&
            r[2].outcome.resp == AxiResp::SlvErr && r[2].outcome.fate_for(Observer::A) == Fate::Unknown,
        "expected local SLVERR with unknown fate after commit");
  for (const auto& op : ops) {
    check(memory.writes_to(op.address) == 1, "missing or duplicate write");
    for (std::size_t i = 0; i < op.data.size(); ++i)
      check(memory.byte(op.address + i) == op.data[i], "corrupted target data");
  }
}

// @test-ids: TEST_COSIDE_ADAPTER_INVALID
void invalid() {
  try {
    CosideAdapter dut("invalid", 32, true, -1);
  } catch (const std::invalid_argument& e) {
    check(std::string(e.what()).find("timeout_ns") != std::string::npos, "wrong validation error");
    return;
  }
  throw std::runtime_error("negative timeout accepted");
}
}  // namespace

int sc_main(int argc, char** argv) {
  sc_core::sc_set_time_resolution(1, sc_core::SC_PS);
  const std::string mode = argc > 1 ? argv[1] : "transport";
  try {
    if (mode == "transport") transport();
    else if (mode == "watchdog") watchdog();
    else if (mode == "faults" && argc == 4) faults(argv[2], argv[3]);
    else if (mode == "invalid") invalid();
    else throw std::invalid_argument("usage: nuvus_coside_testbench [transport|watchdog|faults overlay scenario|invalid]");
    std::cout << "PASS " << mode << '\n';
    return 0;
  } catch (const std::exception& e) {
    std::cerr << "FAIL " << mode << ": " << e.what() << '\n';
    return 1;
  }
}
