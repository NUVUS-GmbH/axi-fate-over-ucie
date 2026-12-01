// Copyright (c) 2026 nuvus GmbH. Noncommercial Use - No Redistribution License; see LICENSE.
#include "bridge/model_config.hpp"

#include "aou08/protocol.hpp"
#include "common/yaml_subset.hpp"

#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>

namespace nuvus::aou {

// @need-ids: NUVUS_MODEL_RUN_003, NUVUS_MODEL_POL_002
std::vector<std::string> BridgeConfig::validate() const {
  std::vector<std::string> e;
  auto need = [&](bool ok, const char* what) {
    if (!ok) e.emplace_back(what);
  };
  need(axi.data_bytes == 32 || axi.data_bytes == 64 || axi.data_bytes == 128,
       "axi.data_bytes must be 32, 64 or 128");
  need(axi.resource_planes >= 1 && axi.resource_planes <= 4, "axi.resource_planes must be 1..4");
  need(axi.max_outstanding >= 1 && axi.max_outstanding <= 1024, "axi.max_outstanding must be 1..1024");
  need(axi.request_queue_entries >= 1, "axi.request_queue_entries must be >= 1");
  need(axi.response_queue_entries >= 1, "axi.response_queue_entries must be >= 1");
  need(axi.default_id <= 1023, "axi.default_id must be 0..1023");

  need(link.clock_period_ns > 0, "link.clock_period_ns must be > 0");
  need(link.serialization_cycles >= 1, "link.serialization_cycles must be >= 1");
  need(link.propagation_cycles >= 0 && link.buffer_cycles >= 0 && link.fdi_stall_cycles >= 0,
       "link cycle counts must be >= 0");
  need(link.fdi_bytes == 32 || link.fdi_bytes == 64 || link.fdi_bytes == 128 || link.fdi_bytes == 256,
       "link.fdi_bytes must be 32, 64, 128 or 256");
  need(link.tx_buffer_entries >= 1 && link.rx_buffer_entries >= 1, "link buffer entries must be >= 1");
  need(link.retry_buffer_entries >= 1, "link.retry_buffer_entries must be >= 1");
  need(link.credit_granules >= 8 && link.credit_granules <= 65535, "link.credit_granules must be 8..65535");
  need(link.credit_update_threshold >= 1, "link.credit_update_threshold must be >= 1");
  if (axi.data_bytes == 32 || axi.data_bytes == 64 || axi.data_bytes == 128) {
    aou08::Message w;
    w.type = aou08::Type::WriteData;
    w.data.resize(axi.data_bytes);
    w.strobes.resize(axi.data_bytes / 8);
    aou08::Message r;
    r.type = aou08::Type::ReadData;
    r.data.resize(axi.data_bytes);
    const unsigned needed = std::max(aou08::granules(w), aou08::granules(r));
    need(link.credit_granules >= needed,
         "link.credit_granules cannot hold one full-width data message for axi.data_bytes");
  }

  need(timing.axi_handshake_cycles >= 0 && timing.arbitration_cycles >= 0 && timing.aou_pack_cycles >= 0 &&
           timing.target_accept_cycles >= 0 && timing.target_commit_cycles >= 0 &&
           timing.target_response_cycles >= 0 && timing.completion_cycles >= 0 &&
           timing.response_ready_delay_cycles >= 0,
       "timing cycle counts must be >= 0");
  need(timing.activation_timeout_ns > 0, "timing.activation_timeout_ns must be > 0");

  need(replay.replay_timeout_flits >= 1, "replay.replay_timeout_flits must be >= 1");
  need(replay.replay_limit >= 0, "replay.replay_limit must be >= 0");
  need(replay.max_unacknowledged >= 1 && replay.max_unacknowledged <= 127,
       "replay.max_unacknowledged must be 1..127");

  need(recovery.retrain_ns >= 0 && recovery.link_reset_ns >= 0 && recovery.reactivation_ns >= 0,
       "recovery durations must be >= 0");
  need(recovery.link_error_residency_ns > 0 && recovery.sideband_timeout_ns > 0,
       "recovery.link_error_residency_ns and sideband_timeout_ns must be > 0");
  need(recovery.cancel_latency_ns >= 0, "recovery.cancel_latency_ns must be >= 0");
  need(recovery.permit_unsafe_reissue ||
           (recovery.policy != RecoveryPolicy::AutoRetry && recovery.master_retry != MasterRetryPolicy::BlindRetry),
       "recovery AutoRetry / BlindRetry can execute a write twice; set recovery.permit_unsafe_reissue");

  need(!timeout.enabled || timeout.timeout_ns > 0, "timeout.timeout_ns must be > 0");
  need(timeout.escalate_after >= 1, "timeout.escalate_after must be >= 1");
  need(faults.random_fault_probability >= 0 && faults.random_fault_probability <= 1,
       "faults.random_fault_probability must be 0..1");
  need(diagnostics.transaction_capacity >= 1 && diagnostics.transaction_capacity <= (std::size_t{1} << 20),
       "diagnostics.transaction_capacity must be 1..1048576");
  return e;
}

namespace detail {
namespace {

ucie::RecoveryPolicy to_model(RecoveryPolicy p) {
  switch (p) {
    case RecoveryPolicy::Discard: return ucie::RecoveryPolicy::Discard;
    case RecoveryPolicy::PreserveLocal: return ucie::RecoveryPolicy::PreserveLocal;
    case RecoveryPolicy::ExplicitUnknown: return ucie::RecoveryPolicy::ExplicitUnknown;
    case RecoveryPolicy::AutoRetry: return ucie::RecoveryPolicy::AutoRetry;
    case RecoveryPolicy::NoAutoRetry: return ucie::RecoveryPolicy::NoAutoRetry;
    case RecoveryPolicy::LocalSlverr: return ucie::RecoveryPolicy::LocalSlverr;
  }
  return ucie::RecoveryPolicy::Discard;
}

ucie::MasterRetryPolicy to_model(MasterRetryPolicy p) {
  switch (p) {
    case MasterRetryPolicy::Abort: return ucie::MasterRetryPolicy::Abort;
    case MasterRetryPolicy::BlindRetry: return ucie::MasterRetryPolicy::BlindRetry;
    case MasterRetryPolicy::RetryOnlyIfNotCompleted: return ucie::MasterRetryPolicy::RetryOnlyIfNotCompleted;
  }
  return ucie::MasterRetryPolicy::Abort;
}

std::string joined(const std::vector<std::string>& lines) {
  std::string out;
  for (const auto& l : lines) out += (out.empty() ? "" : "; ") + l;
  return out;
}

template <typename T>
void enforce(T& field, T required, const char* name, std::vector<std::string>& notes) {
  if (field != required) {
    notes.push_back(std::string("model_yaml value for ") + name +
                    " overridden: required by the AoU 0.8 Basic Profile bridge data path");
    field = required;
  }
}

}  // namespace

ucie::TraceLevel to_model(TraceLevel level) {
  switch (level) {
    case TraceLevel::None: return ucie::TraceLevel::None;
    case TraceLevel::Errors: return ucie::TraceLevel::Errors;
    case TraceLevel::Summary: return ucie::TraceLevel::Summary;
    case TraceLevel::Transactions: return ucie::TraceLevel::Transactions;
    case TraceLevel::Full: return ucie::TraceLevel::Full;
  }
  return ucie::TraceLevel::Summary;
}

// @need-ids: AOU08_PKG_001, PROJECT_V05_DD_003, NUVUS_MODEL_POL_002, NUVUS_MODEL_RUN_003
ucie::Config make_model_config(const BridgeConfig& b, std::vector<std::string>& notes) {
  const auto problems = b.validate();
  if (!problems.empty()) throw std::invalid_argument("invalid BridgeConfig: " + joined(problems));

  ucie::Config c = ucie::Config::defaults();
  // AXI port
  c.aou08_rps = static_cast<int>(b.axi.resource_planes);
  c.axi_queue_entries = static_cast<int>(b.axi.request_queue_entries);
  c.aou_queue_entries = static_cast<int>(b.axi.request_queue_entries);
  c.guest_queue_entries = static_cast<int>(b.axi.request_queue_entries);
  c.response_queue_entries = static_cast<int>(b.axi.response_queue_entries);
  // Link
  c.clock_period_ns = b.link.clock_period_ns;
  c.serialization_cycles = b.link.serialization_cycles;
  c.propagation_cycles = b.link.propagation_cycles;
  c.buffer_cycles = b.link.buffer_cycles;
  c.aou08_fdi_bytes = static_cast<int>(b.link.fdi_bytes);
  c.aou08_fdi_stall_cycles = b.link.fdi_stall_cycles;
  c.tx_buffer_entries = static_cast<int>(b.link.tx_buffer_entries);
  c.rx_buffer_entries = static_cast<int>(b.link.rx_buffer_entries);
  c.retry_buffer_entries = static_cast<int>(b.link.retry_buffer_entries);
  c.aou08_capacity = static_cast<int>(b.link.credit_granules);
  c.early_credit_return = b.link.early_credit_return;
  c.credit_update_threshold = b.link.credit_update_threshold;
  // Protocol timing
  c.axi_handshake_cycles = b.timing.axi_handshake_cycles;
  c.arbitration_cycles = b.timing.arbitration_cycles;
  c.aou_pack_cycles = b.timing.aou_pack_cycles;
  c.target_accept_cycles = b.timing.target_accept_cycles;
  c.target_commit_cycles = b.timing.target_commit_cycles;
  c.target_response_cycles = b.timing.target_response_cycles;
  c.completion_cycles = b.timing.completion_cycles;
  c.axi_resp_ready_delay_cycles = b.timing.response_ready_delay_cycles;
  c.aou08_activation_timeout_ns = b.timing.activation_timeout_ns;
  // Replay
  c.replay_timeout_flits = b.replay.replay_timeout_flits;
  c.replay_limit = b.replay.replay_limit;
  c.max_unacknowledged_cap = b.replay.max_unacknowledged;
  // Recovery
  c.recovery = to_model(b.recovery.policy);
  c.master_retry = to_model(b.recovery.master_retry);
  c.retrain_preserves_retry = b.recovery.retrain_preserves_retry;
  c.retrain_ns = b.recovery.retrain_ns;
  c.link_reset_ns = b.recovery.link_reset_ns;
  c.reactivation_ns = b.recovery.reactivation_ns;
  c.link_error_residency_ns = b.recovery.link_error_residency_ns;
  c.sideband_timeout_ns = b.recovery.sideband_timeout_ns;
  c.local_slverr_on_link_error = b.recovery.local_slverr_on_link_error;
  c.discard_late_responses = b.recovery.discard_late_responses;
  c.cancel_remote_on_local_close = b.recovery.cancel_remote_on_local_close;
  c.cancel_latency_ns = b.recovery.cancel_latency_ns;
  // Timeouts
  c.txn_watchdog_enabled = b.timeout.enabled;
  c.txn_watchdog_ns = b.timeout.timeout_ns;
  c.txn_watchdog_escalate_after = b.timeout.escalate_after;
  c.txn_watchdog_during_recovery = b.timeout.during_recovery;
  // Faults
  c.seed = b.faults.seed;
  c.random_fault_probability = b.faults.random_fault_probability;
  // Diagnostics
  c.trace = to_model(b.diagnostics.trace);
  c.expose_bridge_diagnostics = b.diagnostics.expose_bridge_diagnostics;
  c.use_diag_in_classifier = b.diagnostics.use_diagnostics_in_classifier;

  if (!b.model_yaml.empty()) c.overlay_yaml(b.model_yaml);

  // Structural requirements of the bridge data path.
  c.aou08_basic = true;  // the only profile that carries AXI bytes and strobes
  enforce(c.single_inflight_slot, false, "ucie.single_inflight_slot", notes);
  enforce(c.crc_enabled, true, "crc_enabled", notes);
  enforce(c.retry_enabled, true, "retry_enabled", notes);
  enforce(c.aou08_streaming, true, "aou.streaming", notes);
  enforce(c.aou08_shutdown, false, "aou.shutdown_after_run", notes);
  enforce(c.executable_flit_format, false, "format.executable", notes);
  enforce(c.axi_bridge.enabled, false, "axi_bridge.enabled", notes);
  enforce(c.axis_profile_enabled, false, "axis.enabled", notes);
  enforce(c.axis5_profile_enabled, false, "axis5.enabled", notes);
  enforce(c.axi5_mm_p1_enabled, false, "axi5.enabled", notes);
  enforce(c.format_number, 6, "format.number", notes);

  if (!b.recovery.permit_unsafe_reissue &&
      (c.recovery == ucie::RecoveryPolicy::AutoRetry || c.master_retry == ucie::MasterRetryPolicy::BlindRetry))
    throw std::invalid_argument(
        "invalid BridgeConfig: model_yaml selects AutoRetry/BlindRetry; set recovery.permit_unsafe_reissue");
  if (c.aou08_rps < 1 || c.aou08_rps > 4 || c.aou08_capacity < 8 || c.aou08_capacity > 65535)
    throw std::invalid_argument("invalid BridgeConfig: model_yaml resource planes / capacity out of range");
  return c;
}

ucie::RunSpec make_run_spec(const BridgeConfig& b, const ucie::Config& model, const std::string& name) {
  ucie::RunSpec run;
  run.name = name;
  run.open_workload = true;
  run.transaction_capacity = b.diagnostics.transaction_capacity;
  run.policy = model.recovery;
  run.retrain_preserves_retry = model.retrain_preserves_retry;
  run.counter_start = model.counter_start;
  const int outstanding = static_cast<int>(b.axi.max_outstanding);
  run.guest_outstanding = {outstanding, outstanding, outstanding};
  run.random_faults = model.random_fault_probability > 0;
  return run;
}

namespace {

ucie::FaultKind to_model(FaultKind k) {
  switch (k) {
    case FaultKind::SingleBitError: return ucie::FaultKind::SingleBit;
    case FaultKind::RepeatedCorruption: return ucie::FaultKind::RepeatedCorruption;
    case FaultKind::CorruptedRequest: return ucie::FaultKind::CorruptedRequest;
    case FaultKind::CorruptedResponse: return ucie::FaultKind::CorruptedResponse;
    case FaultKind::BurstError: return ucie::FaultKind::BurstError;
    case FaultKind::DroppedFlit: return ucie::FaultKind::DroppedFlit;
    case FaultKind::DuplicatedFlit: return ucie::FaultKind::DuplicatedFlit;
    case FaultKind::DelayedFlit: return ucie::FaultKind::DelayedFlit;
    case FaultKind::AckNakLoss: return ucie::FaultKind::AckNakLoss;
    case FaultKind::RetryTimeout: return ucie::FaultKind::RetryTimeout;
    case FaultKind::RetryExhaustion: return ucie::FaultKind::RetryExhaustion;
    case FaultKind::ForcedRetrain: return ucie::FaultKind::ForcedRetrain;
    case FaultKind::ForcedLinkReset: return ucie::FaultKind::ForcedLinkReset;
    case FaultKind::ForcedLinkError: return ucie::FaultKind::ForcedLinkError;
    case FaultKind::EndpointReset: return ucie::FaultKind::EndpointReset;
    case FaultKind::RemoteUnresponsive: return ucie::FaultKind::RemoteUnresponsive;
    case FaultKind::EmergencyShutdown: return ucie::FaultKind::EmergencyShutdown;
    case FaultKind::FastThrottle: return ucie::FaultKind::FastThrottle;
    case FaultKind::RateReduction: return ucie::FaultKind::RateReduction;
    case FaultKind::CreditLoss: return ucie::FaultKind::CreditLoss;
    case FaultKind::TargetSlowdown: return ucie::FaultKind::TargetSlowdown;
    case FaultKind::EnterL1: return ucie::FaultKind::EnterL1;
    case FaultKind::ExitL1: return ucie::FaultKind::ExitL1;
  }
  return ucie::FaultKind::None;
}

bool timed_kind(FaultKind k) {
  switch (k) {
    case FaultKind::ForcedRetrain:
    case FaultKind::ForcedLinkReset:
    case FaultKind::ForcedLinkError:
    case FaultKind::EmergencyShutdown:
    case FaultKind::FastThrottle:
    case FaultKind::RateReduction:
    case FaultKind::EnterL1:
    case FaultKind::ExitL1:
      return true;
    default:
      return false;
  }
}

ucie::FlitRole to_model(FlitRole r) {
  switch (r) {
    case FlitRole::Request: return ucie::FlitRole::Request;
    case FlitRole::WriteData: return ucie::FlitRole::WriteData;
    case FlitRole::Response: return ucie::FlitRole::Response;
  }
  return ucie::FlitRole::Response;
}

const std::map<std::string, FaultKind>& kind_names() {
  static const std::map<std::string, FaultKind> names = {
      {"single_bit_error", FaultKind::SingleBitError},
      {"repeated_corruption", FaultKind::RepeatedCorruption},
      {"corrupted_request", FaultKind::CorruptedRequest},
      {"corrupted_response", FaultKind::CorruptedResponse},
      {"burst_error", FaultKind::BurstError},
      {"dropped_flit", FaultKind::DroppedFlit},
      {"duplicated_flit", FaultKind::DuplicatedFlit},
      {"delayed_flit", FaultKind::DelayedFlit},
      {"ack_nak_loss", FaultKind::AckNakLoss},
      {"retry_timeout", FaultKind::RetryTimeout},
      {"retry_exhaustion", FaultKind::RetryExhaustion},
      {"forced_retrain", FaultKind::ForcedRetrain},
      {"forced_link_reset", FaultKind::ForcedLinkReset},
      {"forced_link_error", FaultKind::ForcedLinkError},
      {"endpoint_reset", FaultKind::EndpointReset},
      {"remote_unresponsive", FaultKind::RemoteUnresponsive},
      {"emergency_shutdown", FaultKind::EmergencyShutdown},
      {"fast_throttle", FaultKind::FastThrottle},
      {"rate_reduction", FaultKind::RateReduction},
      {"credit_loss", FaultKind::CreditLoss},
      {"target_slowdown", FaultKind::TargetSlowdown},
      {"enter_l1", FaultKind::EnterL1},
      {"exit_l1", FaultKind::ExitL1},
  };
  return names;
}

const std::map<std::string, TransactionPhase>& phase_names() {
  static const std::map<std::string, TransactionPhase> names = {
      {"created", TransactionPhase::Created},
      {"axi_accepted", TransactionPhase::AxiAccepted},
      {"aou_packed", TransactionPhase::AouPacked},
      {"waiting_for_credit", TransactionPhase::WaitingForCredit},
      {"queued_for_link", TransactionPhase::QueuedForLink},
      {"transmitting", TransactionPhase::Transmitting},
      {"remote_received", TransactionPhase::RemoteReceived},
      {"target_accepted", TransactionPhase::TargetAccepted},
      {"architectural_commit", TransactionPhase::ArchitecturalCommit},
      {"response_created", TransactionPhase::ResponseCreated},
      {"response_queued", TransactionPhase::ResponseQueued},
      {"response_transmitting", TransactionPhase::ResponseTransmitting},
      {"response_received", TransactionPhase::ResponseReceived},
      {"completed", TransactionPhase::Completed},
      {"failed", TransactionPhase::Failed},
  };
  return names;
}

}  // namespace

ucie::FaultSpec make_fault_spec(const FaultRequest& r) {
  ucie::FaultSpec s;
  s.kind = to_model(r.kind);
  if (r.trigger == FaultTrigger::AtTime) {
    if (!timed_kind(r.kind))
      throw std::invalid_argument(std::string("fault kind ") + to_string(r.kind) +
                                  " needs trigger OnPhase (it acts on a transaction's flits)");
    s.trigger = ucie::Trigger::AbsoluteTime;
    s.at_ns = r.at.to_seconds() * 1e9;
  } else {
    if (r.transaction_index < -1) throw std::invalid_argument("fault transaction_index must be >= -1");
    if (r.transaction_index > 0x7fffffff) throw std::invalid_argument("fault transaction_index too large");
    s.trigger = ucie::Trigger::Phase;
    s.issue_index = static_cast<int>(r.transaction_index);
    s.phase = static_cast<ucie::Phase>(static_cast<int>(r.phase));
  }
  if (r.corrupt_bits < 1) throw std::invalid_argument("fault corrupt_bits must be >= 1");
  if (r.storm_naks < 0 || r.extra_delay_ns < 0) throw std::invalid_argument("fault storm_naks/extra_delay_ns must be >= 0");
  if (r.throttle_factor <= 0) throw std::invalid_argument("fault throttle_factor must be > 0");
  if (r.bandwidth_factor <= 0 || r.bandwidth_factor > 1) throw std::invalid_argument("fault bandwidth_factor must be in (0, 1]");
  s.role = to_model(r.role);
  s.corrupt_bits = r.corrupt_bits;
  s.persistent = r.persistent;
  s.fail_retrain = r.fail_retrain;
  s.rearm_each_attempt = r.rearm_each_attempt;
  s.storm_naks = r.storm_naks;
  s.extra_delay_ns = r.extra_delay_ns;
  s.throttle_factor = r.throttle_factor;
  s.bandwidth_factor = r.bandwidth_factor;
  return s;
}

// @need-ids: NUVUS_MODEL_EMB_004
std::vector<FaultRequest> parse_fault_scenario(const std::string& path) {
  std::ifstream in(path);
  if (!in) throw std::invalid_argument("cannot open fault scenario: " + path);
  const ucie::yaml::Node root = ucie::yaml::parse_yaml_subset(in);
  const ucie::yaml::Node* faults = ucie::yaml::descend(root, {"faults"});
  if (faults == nullptr || !faults->is_map) throw std::invalid_argument(path + ": missing 'faults:' map");
  static const std::set<std::string> keys = {
      "kind", "trigger", "at_ns", "transaction", "phase", "role", "corrupt_bits", "persistent",
      "fail_retrain", "rearm_each_attempt", "storm_naks", "extra_delay_ns", "throttle_factor",
      "bandwidth_factor"};
  std::vector<FaultRequest> out;
  for (const auto& entry : faults->map) {
    const std::string& name = entry.first;
    const ucie::yaml::Node& node = entry.second;
    const std::string where = path + ": fault '" + name + "'";
    if (!node.is_map) throw std::invalid_argument(where + " must be a map");
    for (const auto& [key, unused] : node.map) {
      (void)unused;
      if (!keys.count(key)) throw std::invalid_argument(where + ": unknown key '" + key + "'");
    }
    auto scalar = [&](const char* key) -> const std::string* {
      auto it = node.map.find(key);
      return it == node.map.end() || it->second.is_map ? nullptr : &it->second.scalar;
    };
    FaultRequest r;
    const std::string* kind = scalar("kind");
    if (kind == nullptr || !kind_names().count(*kind)) throw std::invalid_argument(where + ": missing or unknown kind");
    r.kind = kind_names().at(*kind);
    const std::string* trigger = scalar("trigger");
    if (trigger == nullptr || (*trigger != "at_time" && *trigger != "on_phase"))
      throw std::invalid_argument(where + ": trigger must be at_time or on_phase");
    r.trigger = *trigger == "at_time" ? FaultTrigger::AtTime : FaultTrigger::OnPhase;
    try {
      if (const auto* v = scalar("at_ns")) r.at = sc_core::sc_time(std::stod(*v), sc_core::SC_NS);
      if (const auto* v = scalar("transaction")) r.transaction_index = std::stoll(*v);
      if (const auto* v = scalar("phase")) {
        if (!phase_names().count(*v)) throw std::invalid_argument("unknown phase " + *v);
        r.phase = phase_names().at(*v);
      }
      if (const auto* v = scalar("role")) {
        if (*v == "request") r.role = FlitRole::Request;
        else if (*v == "write_data") r.role = FlitRole::WriteData;
        else if (*v == "response") r.role = FlitRole::Response;
        else throw std::invalid_argument("unknown role " + *v);
      }
      auto flag = [&](const char* key, bool& dst) {
        if (const auto* v = scalar(key)) {
          if (*v == "true" || *v == "yes") dst = true;
          else if (*v == "false" || *v == "no") dst = false;
          else throw std::invalid_argument(std::string(key) + " must be true or false");
        }
      };
      flag("persistent", r.persistent);
      flag("fail_retrain", r.fail_retrain);
      flag("rearm_each_attempt", r.rearm_each_attempt);
      if (const auto* v = scalar("corrupt_bits")) r.corrupt_bits = std::stoi(*v);
      if (const auto* v = scalar("storm_naks")) r.storm_naks = std::stoi(*v);
      if (const auto* v = scalar("extra_delay_ns")) r.extra_delay_ns = std::stod(*v);
      if (const auto* v = scalar("throttle_factor")) r.throttle_factor = std::stod(*v);
      if (const auto* v = scalar("bandwidth_factor")) r.bandwidth_factor = std::stod(*v);
      make_fault_spec(r);  // validate now, with the file position in the message
    } catch (const std::invalid_argument& e) {
      throw std::invalid_argument(where + ": " + e.what());
    } catch (const std::out_of_range& e) {
      throw std::invalid_argument(where + ": value out of range");
    }
    out.push_back(r);
  }
  return out;
}

AxiResp from_model(ucie::AxiResp r) {
  switch (r) {
    case ucie::AxiResp::Okay: return AxiResp::Okay;
    case ucie::AxiResp::Exokay: return AxiResp::ExOkay;
    case ucie::AxiResp::Slverr: return AxiResp::SlvErr;
    case ucie::AxiResp::Decerr: return AxiResp::DecErr;
    case ucie::AxiResp::None: return AxiResp::None;
  }
  return AxiResp::None;
}

ResponseSource from_model(ucie::RespSource s) {
  switch (s) {
    case ucie::RespSource::None: return ResponseSource::None;
    case ucie::RespSource::Target: return ResponseSource::Target;
    case ucie::RespSource::Bridge: return ResponseSource::Bridge;
    case ucie::RespSource::Watchdog: return ResponseSource::Watchdog;
    case ucie::RespSource::Recovery: return ResponseSource::Recovery;
  }
  return ResponseSource::None;
}

Fate from_model(ucie::Fate f) {
  switch (f) {
    case ucie::Fate::Completed: return Fate::Completed;
    case ucie::Fate::NotCompleted: return Fate::NotCompleted;
    case ucie::Fate::Unknown: return Fate::Unknown;
  }
  return Fate::Unknown;
}

TransactionPhase from_model(ucie::Phase p) {
  if (p == ucie::Phase::Unknown) return TransactionPhase::Failed;
  return static_cast<TransactionPhase>(static_cast<int>(p));
}

LinkState from_model(ucie::LinkState s) { return static_cast<LinkState>(static_cast<int>(s)); }

static_assert(static_cast<int>(ucie::Phase::Failed) == static_cast<int>(TransactionPhase::Failed),
              "public TransactionPhase must mirror ucie::Phase");
static_assert(static_cast<int>(ucie::LinkState::L1) == static_cast<int>(LinkState::L1),
              "public LinkState must mirror ucie::LinkState");

}  // namespace detail
}  // namespace nuvus::aou
