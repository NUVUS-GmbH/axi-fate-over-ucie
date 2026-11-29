#include "experiments/support.hpp"

#include "common/config.hpp"
#include "ucie/bridge_encoding.hpp"
#include "ucie/flit_format.hpp"

#include <algorithm>
#include <cmath>
#include <sstream>
#include <string>

namespace ucie::experiments {

double clean_write_ns(const Config& c) {
  const double hop = (c.serialization_cycles + c.propagation_cycles + c.buffer_cycles) * c.clock_period_ns;
  const double fixed =
      (c.axi_handshake_cycles + c.aou_pack_cycles + c.arbitration_cycles + c.target_accept_cycles +
       c.target_commit_cycles + c.target_response_cycles + c.aou_pack_cycles + c.completion_cycles) *
      c.clock_period_ns;
  // Request, write data, and response each cross the link once.
  return fixed + hop * 3.0;
}

Issue mmio(int guest, double delay, double deadline, int priority, Criticality crit) {
  Issue issue;
  issue.guest = guest;
  issue.op = OpKind::IncrementCounter;
  issue.address = 0x1000;
  issue.delay_ns = delay;
  issue.deadline_ns = deadline;
  issue.priority = priority;
  issue.criticality = crit;
  return issue;
}

Issue mem(int guest, double delay, int data, std::uint64_t address) {
  Issue issue;
  issue.guest = guest;
  issue.op = OpKind::MemoryWrite;
  issue.address = address;
  issue.data = data;
  issue.delay_ns = delay;
  issue.criticality = Criticality::BestEffort;
  return issue;
}

Issue axis_pkt(AxisSinkKind sink, int beats, int last_valid_bytes) {
  Issue issue;
  issue.guest = 0;
  issue.op = OpKind::IncrementCounter;
  issue.address = 0x2000;
  issue.data = 0xA5;
  issue.criticality = Criticality::SafetyCritical;
  issue.axis.enabled = true;
  issue.axis.sink = sink;
  issue.axis.beats = std::max(1, beats);
  issue.axis.last_valid_bytes = last_valid_bytes;
  return issue;
}

FaultSpec corrupt_stream_after_beat(int /*beat_hint*/) {
  // Corrupt StreamSegment payloads persistently after arming at Transmitting.
  FaultSpec fault;
  fault.trigger = Trigger::Phase;
  fault.phase = Phase::Transmitting;
  fault.role = FlitRole::StreamSegment;
  fault.kind = FaultKind::RepeatedCorruption;
  fault.persistent = true;
  fault.fail_retrain = true;
  fault.corrupt_bits = 1;
  return fault;
}

void axis_base(Config& config, Scenario& scenario) {
  config.axis_profile_enabled = true;
  config.axis_settle_grace_ns = 8000;
  config.expose_bridge_diagnostics = true;
  config.use_diag_in_classifier = true;
  scenario.policy = RecoveryPolicy::LocalSlverr;
  config.local_slverr_on_link_error = true;
}

void apply_format_resources(Config& config) {
  config.executable_flit_format = true;
  const auto geo = accepted_geometry(config.format_number, config.format_optional_bytes);
  FormatLayout layout = geo.layout;
  if (!geo.ok) {
    if (!streaming_layout(config.format_number, layout)) streaming_layout(6, layout);
  }
  const bool bridge_record = config.format_bridge_encoding == "v05_axi4_mm_record_p2";
  int provision_header = config.format_bridge_header_bytes;
  if (bridge_record) {
    const int fit = max_application_in_accepted(layout.protocol_bytes, true);
    provision_header = layout.protocol_bytes > fit ? layout.protocol_bytes - fit : layout.protocol_bytes;
    config.format_record_provision_header = provision_header;
  }
  config.format_raw_protocol_per_slot = geo.raw_protocol_positions;
  config.format_accepted_per_slot = layout.protocol_bytes;
  config.format_optional_ignored_per_slot = geo.optional_ignored;
  config.format_first_half_accepted = geo.first_half_accepted;
  const auto prov = provision_buffer(layout, config.format_buffer_mode, config.format_buffer_flits,
                                     config.format_usable_budget_bytes, provision_header);
  config.format_budget_ok = prov.ok;
  config.format_budget_mode = prov.mode;
  config.format_budgeted = prov.budgeted;
  config.format_budget_rounding = prov.rounding;
  config.format_effective_slots = prov.slots;
  config.format_effective_wire_bytes = prov.wire_bytes;
  config.format_effective_protocol_bytes = prov.protocol_capacity_bytes;
  config.format_effective_application_bytes = prov.application_capacity_bytes;
  config.format_application_per_slot = prov.application_bytes_per_slot;
  if (!prov.ok) {
    config.credit_depth = 0;
    config.single_inflight_slot = config.format_single_inflight;
    return;
  }
  config.credit_depth = prov.slots;
  const bool named_budget = prov.mode == "wire_bytes" || prov.mode == "usable_at_least" ||
                            prov.mode == "usable_strict" || config.format_expect_pressure;
  if (named_budget) {
    // Replay retention is the same slot count as the named pool. A larger
    // retry buffer would hide the capacity the comparison claims to set.
    config.retry_buffer_entries = prov.slots;
    config.tx_buffer_entries = std::max(config.tx_buffer_entries, prov.slots + 4);
  } else {
    config.retry_buffer_entries = std::max(config.retry_buffer_entries, prov.slots + 4);
    config.tx_buffer_entries = std::max(config.tx_buffer_entries, prov.slots + 4);
  }
  config.single_inflight_slot = config.format_single_inflight;
}

void arm_format_fault(Config& config, Scenario& scenario) {
  const std::string& fault = config.format_fault;
  if (fault.empty() || fault == "none") return;
  if (fault == "crc0_data" || fault == "crc1_data") {
    FaultSpec crc;
    crc.trigger = Trigger::Phase;
    crc.phase = Phase::Transmitting;
    crc.role = config.format_kind.find("axis") == 0 ? FlitRole::StreamSegment : FlitRole::WriteData;
    crc.kind = FaultKind::SingleBit;
    crc.corrupt_bits = 1;
    crc.crc_half = fault == "crc1_data" ? 2 : 1;
    scenario.faults.push_back(crc);
    if (config.format_outstanding <= 1) {
      config.format_single_inflight = true;
      config.single_inflight_slot = true;
    }
    return;
  }
  if (fault == "drop_data") {
    FaultSpec drop;
    drop.trigger = Trigger::Phase;
    drop.phase = Phase::Transmitting;
    drop.role = config.format_kind.find("axis") == 0 ? FlitRole::StreamSegment : FlitRole::WriteData;
    drop.kind = FaultKind::DroppedFlit;
    scenario.faults.push_back(drop);
    if (config.format_outstanding <= 1) {
      config.format_single_inflight = true;
      config.single_inflight_slot = true;
    }
    return;
  }
  if (fault == "response_drop") {
    FaultSpec drop;
    drop.trigger = Trigger::Phase;
    drop.phase = Phase::ResponseTransmitting;
    drop.role = FlitRole::Response;
    drop.kind = FaultKind::DroppedFlit;
    scenario.faults.push_back(drop);
    if (config.format_outstanding <= 1) {
      config.format_single_inflight = true;
      config.single_inflight_slot = true;
    }
    return;
  }
  if (fault == "ack_suppress") {
    FaultSpec ack;
    ack.trigger = Trigger::Phase;
    ack.phase = Phase::Transmitting;
    ack.kind = FaultKind::AckNakLoss;
    ack.persistent = false;
    scenario.faults.push_back(ack);
    if (config.format_outstanding <= 1) {
      config.format_single_inflight = true;
      config.single_inflight_slot = true;
    }
    return;
  }
  // Response loss is persistent across the replays of one attempt, then the
  // destructive flush clears the arm. rearm_each_attempt covers later attempts.
  const bool oneshot = fault == "atomic_blind" || fault == "atomic_blind_oneshot" ||
                       fault == "atomic_noretry_oneshot";
  const bool persistent = fault == "atomic_blind_persistent" || fault == "atomic_noretry_persistent";
  const bool blind = fault == "atomic_blind" || fault == "atomic_blind_oneshot" ||
                     fault == "atomic_blind_persistent";
  if (oneshot || persistent) {
    config.master_retry = blind ? MasterRetryPolicy::BlindRetry : MasterRetryPolicy::Abort;
    auto loss = corrupt_response(true);
    loss.rearm_each_attempt = persistent;
    scenario.faults.push_back(loss);
  }
}

Issue format_stream_issue(const Config& config) {
  const int width = std::max(1, config.axis_tdata_bytes);
  const int payload = std::max(1, config.format_data_bytes);
  const int beats = std::max(1, (payload + width - 1) / width);
  int last = payload % width;
  if (last == 0) last = width;
  return axis_pkt(AxisSinkKind::Imm, beats, last);
}

void axi5_base(Config& config, Scenario& scenario) {
  // AXI5-MM-P1 profile. Orthogonal to AXIS — never enable axis here.
  config.axi5_mm_p1_enabled = true;
  config.axis_profile_enabled = false;
  config.axi5_trace_signals_present = true;
  config.axi5_use_trace_in_classify = false;
  config.axi5_atomic_location_init = 10;
  config.axi5_atomic_address = 0xA000;
  config.poison_target_policy = PoisonTargetPolicy::RejectWithoutCommitSlverr;
  config.expose_bridge_diagnostics = true;
  config.use_diag_in_classifier = true;
  scenario.policy = RecoveryPolicy::LocalSlverr;
  config.local_slverr_on_link_error = true;
  scenario.counter_start = 7;  // MM baseline counter untouched by AtomicStore path
}

Issue atomic_store_add(int operand, double delay) {
  Issue issue;
  issue.guest = 0;
  issue.op = OpKind::MemoryWrite;  // wire is write channel; effect is AtomicStore
  issue.address = 0xA000;
  issue.data = operand;
  issue.delay_ns = delay;
  issue.deadline_ns = -1;
  issue.priority = 0;
  issue.criticality = Criticality::SafetyCritical;
  issue.axi5.enabled = true;
  issue.axi5.form = Axi5AtomicForm::AtomicStore;
  issue.axi5.atomic_op = Axi5AtomicOp::Add;
  issue.axi5.awatop = kAwatopAtomicStoreAddLe;
  return issue;
}

FaultSpec corrupt_response(bool fail_retrain) {
  FaultSpec fault;
  fault.trigger = Trigger::Phase;
  fault.phase = Phase::ResponseTransmitting;
  fault.role = FlitRole::Response;
  fault.kind = FaultKind::RepeatedCorruption;
  fault.persistent = true;
  fault.fail_retrain = fail_retrain;
  fault.corrupt_bits = 1;
  return fault;
}

FaultSpec corrupt_request() {
  FaultSpec fault;
  fault.trigger = Trigger::Phase;
  fault.phase = Phase::Transmitting;
  fault.role = FlitRole::Request;
  fault.kind = FaultKind::RepeatedCorruption;
  fault.persistent = true;
  fault.fail_retrain = true;
  fault.corrupt_bits = 1;
  return fault;
}

void add_violation_strings(const RunResult& run, Verdict& verdict) {
  for (const auto& issue : check_transaction_invariants(run.transactions)) {
    std::ostringstream line;
    line << "T" << issue.logical_id << ":";
    if (issue.false_safe_retry) line << " FALSE_SAFE_RETRY";
    if (issue.at_most_once) line << " AT_MOST_ONCE_VIOLATION";
    if (issue.completion_inconsistent) line << " COMPLETION_INCONSISTENT";
    if (issue.false_sure_effect) line << " FALSE_SURE_EFFECT";
    if (issue.false_sure_no_effect) line << " FALSE_SURE_NO_EFFECT";
    if (issue.duplicate_completion) line << " DUPLICATE_COMPLETION";
    if (issue.second_local_response) line << " SECOND_LOCAL_RESPONSE";
    verdict.violations.push_back(line.str());
  }
}

bool has_flag(const Verdict& verdict, const char* flag) {
  for (const auto& line : verdict.violations) {
    if (line.find(flag) != std::string::npos) return true;
  }
  return false;
}

const Transaction* first_guest(const RunResult& run, std::uint32_t guest) {
  for (const auto& tx : run.transactions) {
    if (tx.guest_id == guest) return &tx;
  }
  return nullptr;
}

void require(Verdict& verdict, bool cond, const std::string& why) {
  if (!cond) verdict.failures.push_back(why);
}

// Shared-link FFI workload: six Guest A best-effort writes + one Guest B
// safety-critical increment. Deadline is left unset here; the campaign applies
// the Option B experimental timing budget from the measured quiet baseline.
void load_shared_ffi_workload(Scenario& scenario, Config& config, bool with_deadline) {
  scenario.policy = RecoveryPolicy::Discard;
  scenario.retrain_preserves_retry = true;
  scenario.arbitration = ArbPolicy::RoundRobin;
  // Guest A (0) is the bulk guest whose faults interfere; Guest B (1) is the
  // safety-critical guest the TX QoS options protect and the wait probe watches.
  scenario.roles.interfering_guest = 0;
  scenario.roles.protected_guest = 1;
  config.replay_limit = 6;
  for (int i = 0; i < 6; ++i) scenario.issues.push_back(mem(0, 0, i, 0x3000 + i * 4));
  const double deadline = with_deadline ? clean_write_ns(config) * 1.2 : -1.0;
  scenario.issues.push_back(mmio(1, 0, deadline, 1, Criticality::SafetyCritical));
}

void arm_guest_storm(Scenario& scenario, int guest) {
  FaultSpec storm;
  storm.issue_index = 0;
  for (std::size_t i = 0; i < scenario.issues.size(); ++i) {
    if (scenario.issues[i].guest == guest) {
      storm.issue_index = static_cast<int>(i);
      break;
    }
  }
  storm.guest = guest;
  storm.trigger = Trigger::Phase;
  storm.phase = Phase::Transmitting;
  storm.kind = FaultKind::BurstError;
  storm.storm_naks = 2;
  scenario.faults.push_back(storm);
}

void require_guest_b_clean(const RunResult& run, Verdict& verdict, const Transaction* b) {
  require(verdict, b != nullptr, "guest B missing");
  if (!b) return;
  require(verdict, b->retry_count == 0, "GuestB.crc_failures/retry_count != 0");
  require(verdict, b->replay_count == 0, "GuestB.replay_count != 0");
  require(verdict, run.linkerror_events == 0 || b->visible.axi_completed_ok,
          "guest B saw link destruction");
  require(verdict, b->visible.axi_completed_ok && b->completion_received,
          "GuestB.completion_received != true");
  require(verdict, b->ground.architectural_commit_count == 1, "GuestB.commit_count != 1");
}

}  // namespace ucie::experiments
