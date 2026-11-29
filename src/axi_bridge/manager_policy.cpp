#include "axi_bridge/manager_policy.hpp"

#include <utility>

namespace ucie {
namespace axi_bridge {

const char* mechanism_name(Mechanism mechanism) {
  switch (mechanism) {
    case Mechanism::InitialAttempt: return "initial_attempt";
    case Mechanism::UcieTransportReplay: return "ucie_transport_replay";
    case Mechanism::MasterReissue: return "master_reissue";
    case Mechanism::SoftwareDirected: return "software_directed";
  }
  return "unknown";
}

const char* act_name(Act action) {
  switch (action) {
    case Act::Issue: return "issue";
    case Act::IssueRefused: return "issue_refused";
    case Act::Reissue: return "reissue";
    case Act::RetryQueued: return "retry_queued";
    case Act::RetryAborted: return "retry_aborted";
    case Act::Report: return "report";
    case Act::Quiesce: return "quiesce";
    case Act::Resume: return "resume";
    case Act::DropIdState: return "drop_id_state";
  }
  return "unknown";
}

const char* link_phase_name(LinkPhase phase) {
  switch (phase) {
    case LinkPhase::Active: return "active";
    case LinkPhase::Retrain: return "retrain";
    case LinkPhase::LinkReset: return "link_reset";
    case LinkPhase::LinkError: return "link_error";
    case LinkPhase::Down: return "down";
  }
  return "unknown";
}

IntegratedConfig integrated_config() { return IntegratedConfig{}; }

void Master::remember(const Observation& obs, int logical, int attempt, int resp) {
  observations.push_back(obs);
  Trace row;
  row.mechanism = mechanism_name(obs.mechanism);
  row.action = act_name(obs.action);
  row.logical = logical;
  row.attempt = attempt;
  row.axi_id = obs.axi_id;
  row.resp = resp;
  trace.push_back(row);
}

void Master::bump(int& counter, bool& sticky) {
  // @need-ids: PROJECT_V05_MST_008
  if (counter >= kCounterSat) {
    counter = kCounterSat;
    sticky = true;
    return;
  }
  ++counter;
  if (counter >= kCounterSat) sticky = true;
}

void Master::set_now(long long t) {
  now = t;
  bridge.now = t;
}

void Master::arm_attempt_timeout(int logical, long long timeout_ns) {
  if (timeout_ns < 0) return;
  const int index = open_index(logical);
  if (index < 0) return;
  const int bridge_index = attempts[static_cast<std::size_t>(index)].bridge_index;
  if (Txn* txn = bridge.txn(bridge_index)) txn->timeout_ns = timeout_ns;
}

void Master::set_link(LinkPhase phase) {
  // @need-ids: PROJECT_V05_INT_001
  link = phase;
  if (phase == LinkPhase::LinkError || phase == LinkPhase::Down) int_link_error = true;
}

// @need-ids: PROJECT_V05_INT_001
void Master::clear_int_link_error() { int_link_error = false; }

void Master::software_resume() {
  // @need-ids: PROJECT_V05_MST_006
  quiesced = false;
  Observation obs;
  obs.mechanism = Mechanism::SoftwareDirected;
  obs.action = Act::Resume;
  remember(obs, -1, -1, -1);
}

void Master::clear_consecutive() { consec = 0; }

void Master::clear_counters() {
  // @need-ids: PROJECT_V05_MST_008
  slverr_cnt = 0;
  decerr_cnt = 0;
}

void Master::clear_saturation_flags() {
  // @need-ids: PROJECT_V05_MST_008
  slverr_sat_sticky = false;
  decerr_sat_sticky = false;
}

bool Master::inject_ecc_event() {
  ++ecc_events_injected;
  // @need-ids: PROJECT_V08_IDM_012
  // The ID table's ECC reaction is not modeled. An injected event does not invalidate the table.
  ecc_modeled = false;
  secded_validated = false;
  return secded_validated;
}

bool Master::in_region(std::uint64_t address) const {
  // @need-ids: PROJECT_V05_MST_004
  for (const auto& region : regions) {
    if (address >= region.first && address <= region.second) return true;
  }
  return false;
}

bool Master::has_live_retry() const {
  for (const auto& item : pending) {
    if (item.live) return true;
  }
  return false;
}

bool Master::holds_production_key(std::uint64_t slice, int role, int beat, int offset,
                                  std::uint64_t generation) const {
  return production_keys.count(delivered_slice_key(slice, role, beat, offset, generation)) != 0;
}

int Master::reissues_of(int logical) const {
  if (logical < 0 || logical >= static_cast<int>(logicals.size())) return 0;
  int count = 0;
  for (int index : logicals[static_cast<std::size_t>(logical)].attempts) {
    if (attempts[static_cast<std::size_t>(index)].mechanism == Mechanism::MasterReissue) ++count;
  }
  return count;
}

int Master::open_index(int logical) const {
  if (logical < 0 || logical >= static_cast<int>(logicals.size())) return -1;
  const auto& op = logicals[static_cast<std::size_t>(logical)];
  if (op.attempts.empty()) return -1;
  const int index = op.attempts.back();
  if (attempts[static_cast<std::size_t>(index)].response_accepted) return -1;
  return index;
}

int Master::append_attempt(int logical, Mechanism mechanism) {
  LogicalRecord& op = logicals[static_cast<std::size_t>(logical)];
  AttemptRecord at;
  at.logical = logical;
  at.slice_id = op.slice_id;
  at.attempt = static_cast<int>(op.attempts.size());
  at.mechanism = mechanism;
  at.generation = next_generation++;
  at.axi_id = op.request.axi_id;
  at.is_write = op.request.is_write;
  at.beats = op.request.beats;
  at.address = op.request.address;
  at.attributes = op.request.attributes;
  at.side_effecting = op.request.side_effecting;
  at.exclusive = op.request.exclusive;
  const int role = at.is_write ? 1 : 0;
  const auto key = delivered_slice_key(at.slice_id, role, 0, 0, at.generation);
  if (production_keys.count(key) != 0) {
    suppressed_valid_attempt = true;
    return -1;
  }
  production_keys.insert(key);
  const int bridge_index = at.is_write ? bridge.add_write(at.axi_id, at.beats, kIdleWatchdogNs)
                                       : bridge.add_read(at.axi_id, at.beats, kIdleWatchdogNs);
  if (Txn* txn = bridge.txn(bridge_index)) txn->generation = at.generation;
  at.bridge_index = bridge_index;
  attempts.push_back(at);
  const int index = static_cast<int>(attempts.size()) - 1;
  op.attempts.push_back(index);
  if (mechanism == Mechanism::MasterReissue) ++master_reissues;
  if (mechanism == Mechanism::SoftwareDirected) ++software_reissues;
  if (mechanism == Mechanism::UcieTransportReplay) ++ucie_transport_replays;
  return index;
}

int Master::issue(const Request& req, Mechanism mechanism) {
  if (mechanism == Mechanism::MasterReissue || mechanism == Mechanism::UcieTransportReplay) return -1;
  Observation obs;
  obs.mechanism = mechanism;
  obs.is_write = req.is_write;
  obs.side_effecting = req.side_effecting;
  obs.axi_id = req.axi_id;
  obs.quiesced = quiesced;
  if (quiesced) {
    ++issues_refused_quiesce;
    obs.action = Act::IssueRefused;
    remember(obs, -1, -1, -1);
    return -1;
  }
  LogicalRecord op;
  op.id = static_cast<int>(logicals.size());
  op.request = req;
  op.slice_id = next_slice++;
  logicals.push_back(op);
  const int index = append_attempt(op.id, mechanism);
  if (index < 0) return -1;
  ++issues_accepted;
  obs.action = Act::Issue;
  obs.quiesced = false;
  remember(obs, op.id, attempts[static_cast<std::size_t>(index)].attempt, -1);
  return op.id;
}

int Master::software_reissue(int prior) {
  if (prior < 0 || prior >= static_cast<int>(logicals.size())) return -1;
  const Request req = logicals[static_cast<std::size_t>(prior)].request;
  Observation obs;
  obs.mechanism = Mechanism::SoftwareDirected;
  obs.is_write = req.is_write;
  obs.side_effecting = req.side_effecting;
  obs.axi_id = req.axi_id;
  obs.quiesced = quiesced;
  if (quiesced) {
    ++issues_refused_quiesce;
    obs.action = Act::IssueRefused;
    remember(obs, prior, -1, -1);
    return -1;
  }
  LogicalRecord op;
  op.id = static_cast<int>(logicals.size());
  op.request = req;
  op.slice_id = logicals[static_cast<std::size_t>(prior)].slice_id;
  op.software_of = prior;
  logicals.push_back(op);
  const int index = append_attempt(op.id, Mechanism::SoftwareDirected);
  if (index < 0) return -1;
  ++issues_accepted;
  obs.action = Act::Issue;
  obs.quiesced = false;
  remember(obs, op.id, attempts[static_cast<std::size_t>(index)].attempt, -1);
  return op.id;
}

bool Master::present_read(int logical, int policy_resp, bool poison) {
  const int index = open_index(logical);
  if (index < 0) return false;
  AttemptRecord& at = attempts[static_cast<std::size_t>(index)];
  at.injected_resp = policy_resp;
  at.poison = poison;
  // @need-ids: PROJECT_V05_MST_011
  at.policy_resp = poison ? kSlverr : policy_resp;
  at.data_discarded = at.policy_resp != kOkay;
  // @need-ids: AXI_ISSUE_L_AXI_005, PROJECT_V05_ERR_004
  at.decerr_terminal_absent = policy_resp == kDecerr;
  const int bridge_resp = at.policy_resp == kDecerr ? kSlverr : at.policy_resp;
  at.bridge_resp = bridge_resp;
  at.origin = "target_response";
  if (!bridge.address(at.bridge_index, true, true)) return false;
  if (!bridge.offer_target(at.bridge_index, bridge_resp, 0, bridge.now)) return false;
  Txn* txn = bridge.txn(at.bridge_index);
  if (txn == nullptr) return false;
  at.response_available = txn->response_valid;
  at.available_ns = txn->available_ns;
  at.target_bytes = txn->target_bytes;
  return at.response_available;
}

bool Master::present_write(int logical, bool reach_target, WriteEnd end, int policy_resp,
                           const WriteEffect& effect) {
  const int index = open_index(logical);
  if (index < 0) return false;
  AttemptRecord& at = attempts[static_cast<std::size_t>(index)];
  at.injected_resp = policy_resp;
  if (!bridge.address(at.bridge_index, true, true)) return false;
  for (int beat = 0; beat < at.beats; ++beat) {
    const bool wlast = beat + 1 == at.beats;
    if (!bridge.write_beat(at.bridge_index, true, true, wlast, !reach_target, effect)) return false;
  }
  Txn* txn = bridge.txn(at.bridge_index);
  if (txn == nullptr) return false;
  at.target_bytes = txn->target_bytes;
  if (end == WriteEnd::DataOnly) {
    at.origin = "response_absent";
    at.response_available = false;
    return true;
  }
  if (end == WriteEnd::LocalSlverr) {
    if (!bridge.begin_local_abort(at.bridge_index)) return false;
    at.policy_resp = kSlverr;
    at.bridge_resp = kSlverr;
    at.origin = "local_abort";
  } else {
    const int bridge_resp = policy_resp == kDecerr ? kSlverr : policy_resp;
    const int bytes = txn->target_bytes;
    if (!bridge.offer_target(at.bridge_index, bridge_resp, bytes, bridge.now)) return false;
    at.policy_resp = policy_resp;
    at.bridge_resp = bridge_resp;
    at.decerr_terminal_absent = policy_resp == kDecerr;
    at.origin = "target_response";
  }
  txn = bridge.txn(at.bridge_index);
  at.response_available = txn->response_valid;
  at.available_ns = txn->available_ns;
  at.target_bytes = txn->target_bytes;
  return at.response_available;
}

bool Master::accept(int logical) {
  // @need-ids: PROJECT_V05_ERR_007
  const int index = open_index(logical);
  if (index < 0) return false;
  if (!attempts[static_cast<std::size_t>(index)].response_available) return false;
  const int bridge_index = attempts[static_cast<std::size_t>(index)].bridge_index;
  if (!bridge.handshake_response(bridge_index, true)) return false;
  Txn* txn = bridge.txn(bridge_index);
  if (txn == nullptr || !txn->protocol_complete) return false;
  AttemptRecord& at = attempts[static_cast<std::size_t>(index)];
  at.response_accepted = true;
  at.accepted_ns = txn->handshake_ns;
  at.target_bytes = txn->target_bytes;
  if (at.policy_resp < 0 && txn->resp >= 0) {
    at.policy_resp = txn->resp;
    at.origin = origin_name(txn->origin);
  }
  at.knowledge = txn->knowledge;
  if (at.policy_resp == kDecerr) at.knowledge = Knowledge::Indeterminate;
  decide(index);
  return true;
}

const char* Master::retry_block_reason(int index) const {
  const AttemptRecord& at = attempts[static_cast<std::size_t>(index)];
  if (at.policy_resp == kOkay) return "completed_okay";
  // @need-ids: AXI_ISSUE_L_AXI_007, AXI_ISSUE_L_AXI_008, PROJECT_V05_EXC_005, PROJECT_V05_EXC_006
  // Exclusive accesses stay disabled, so the alignment and length restrictions are not executed.
  if (at.exclusive) return "exclusive_automatic_retry_disabled";
  // @need-ids: PROJECT_V05_ERR_010, PROJECT_V05_MST_003
  if (at.policy_resp == kDecerr) return "decerr_retry_bound_0";
  if (at.policy_resp != kSlverr) return "response_not_retried";
  if (at.is_write) {
    // @need-ids: PROJECT_V05_MST_002
    if (reissues_of(at.logical) >= wr_retry_max) return "mst_wr_retry_max";
  } else {
    // @need-ids: PROJECT_V05_MST_004
    if (at.side_effecting || !in_region(at.address)) return "outside_side_effect_free_region";
    if (retry_delay_ns < 0) return "mst_retry_delay_unresolved";
    // @need-ids: PROJECT_V05_MST_001
    if (reissues_of(at.logical) >= rd_retry_max) return "mst_rd_retry_max";
  }
  // @need-ids: PROJECT_V05_MST_005
  if (link != LinkPhase::Active || int_link_error) return "link_not_active_or_int_link_error";
  if (quiesced) return "quiesced";
  if (retry_delay_ns < 0) return "mst_retry_delay_unresolved";
  return "retry_queued";
}

bool Master::should_queue_retry(int index) const {
  return std::string(retry_block_reason(index)) == "retry_queued";
}

void Master::decide(int index) {
  // @need-ids: PROJECT_V05_ERR_007
  AttemptRecord& at = attempts[static_cast<std::size_t>(index)];
  // @need-ids: PROJECT_V05_MST_008
  if (at.policy_resp == kSlverr) bump(slverr_cnt, slverr_sat_sticky);
  if (at.policy_resp == kDecerr) bump(decerr_cnt, decerr_sat_sticky);
  // @need-ids: PROJECT_V08_IDM_005
  // Reads and writes share one table keyed by AXI ID.
  IdState& id = per_id[at.axi_id];
  id.present = true;
  id.axi_id = at.axi_id;
  id.last_resp = at.policy_resp;
  id.last_address = at.address;
  id.last_write = at.is_write;
  // @need-ids: PROJECT_V05_MST_007
  if (at.policy_resp == kSlverr || at.policy_resp == kDecerr) id.fault = true;
  if (at.policy_resp == kOkay) id.fault = false;
  if (at.policy_resp == kSlverr || at.policy_resp == kDecerr) {
    // @need-ids: PROJECT_V05_ERR_006, PROJECT_V05_MST_009
    err_log.valid = true;
    err_log.address = at.address;
    err_log.axi_id = at.axi_id;
    err_log.is_write = at.is_write;
    err_log.resp = at.policy_resp;
    err_log.attempt_mechanism = mechanism_name(at.mechanism);
    symbolic_int_axi_err = true;
  }
  if (should_queue_retry(index)) {
    PendingRetry item;
    item.logical = at.logical;
    // @need-ids: PROJECT_V05_MST_005
    item.due_ns = now + retry_delay_ns;
    item.live = true;
    at.block_reason = "retry_queued";
    pending.push_back(item);
    Observation obs;
    obs.mechanism = at.mechanism;
    obs.action = Act::RetryQueued;
    obs.is_write = at.is_write;
    obs.side_effecting = at.side_effecting;
    obs.triggering_resp = at.policy_resp;
    obs.axi_id = at.axi_id;
    obs.quiesced = quiesced;
    remember(obs, at.logical, at.attempt, at.policy_resp);
    return;
  }
  at.block_reason = retry_block_reason(index);
  finalize(index);
}

void Master::finalize(int index) {
  AttemptRecord& at = attempts[static_cast<std::size_t>(index)];
  LogicalRecord& op = logicals[static_cast<std::size_t>(at.logical)];
  if (op.reported) return;
  op.reported = true;
  op.final_resp = at.policy_resp;
  op.final_target_bytes = at.target_bytes;
  op.knowledge = at.knowledge;
  at.counts_toward_consecutive = at.policy_resp == kSlverr;
  if (at.policy_resp == kSlverr) {
    ++consec;
    // @need-ids: PROJECT_V05_MST_006
    if (consec >= consec_max && !quiesced) {
      quiesced = true;
      symbolic_int_quiesce = true;
      Observation quiet;
      quiet.mechanism = Mechanism::InitialAttempt;
      quiet.action = Act::Quiesce;
      quiet.axi_id = at.axi_id;
      remember(quiet, at.logical, at.attempt, at.policy_resp);
    }
  } else {
    consec = 0;
  }
  Observation obs;
  obs.mechanism = at.mechanism;
  obs.action = Act::Report;
  obs.is_write = at.is_write;
  obs.side_effecting = at.side_effecting;
  obs.triggering_resp = at.policy_resp;
  obs.axi_id = at.axi_id;
  obs.quiesced = quiesced;
  obs.id_state_present = per_id[at.axi_id].present;
  obs.id_fault_was_recorded = per_id[at.axi_id].fault;
  remember(obs, at.logical, at.attempt, at.policy_resp);
}

void Master::launch_due() {
  for (std::size_t i = 0; i < pending.size(); ++i) {
    if (!pending[i].live || pending[i].due_ns > now) continue;
    pending[i].live = false;
    const int logical = pending[i].logical;
    const int prev = logicals[static_cast<std::size_t>(logical)].attempts.back();
    const int triggering = attempts[static_cast<std::size_t>(prev)].policy_resp;
    const bool side = attempts[static_cast<std::size_t>(prev)].side_effecting;
    const bool is_write = attempts[static_cast<std::size_t>(prev)].is_write;
    const int axi = attempts[static_cast<std::size_t>(prev)].axi_id;
    // @need-ids: PROJECT_V05_MST_005
    const bool blocked = quiesced || link != LinkPhase::Active || int_link_error;
    if (blocked) {
      if (quiesced) ++retries_aborted_quiesce;
      else ++retries_aborted_link;
      attempts[static_cast<std::size_t>(prev)].block_reason =
          quiesced ? "quiesced" : "link_not_active_or_int_link_error";
      Observation obs;
      obs.mechanism = attempts[static_cast<std::size_t>(prev)].mechanism;
      obs.action = Act::RetryAborted;
      obs.is_write = is_write;
      obs.side_effecting = side;
      obs.triggering_resp = triggering;
      obs.axi_id = axi;
      obs.quiesced = quiesced;
      remember(obs, logical, attempts[static_cast<std::size_t>(prev)].attempt, triggering);
      finalize(prev);
      continue;
    }
    const int created = append_attempt(logical, Mechanism::MasterReissue);
    if (created < 0) {
      suppressed_valid_attempt = true;
      finalize(prev);
      continue;
    }
    Observation obs;
    obs.mechanism = Mechanism::MasterReissue;
    obs.action = Act::Reissue;
    obs.is_write = is_write;
    obs.side_effecting = side;
    obs.triggering_resp = triggering;
    obs.axi_id = axi;
    obs.quiesced = false;
    obs.id_state_present = true;
    remember(obs, logical, attempts[static_cast<std::size_t>(created)].attempt, triggering);
  }
}

void Master::advance_to(long long t) {
  if (t < now) return;
  while (true) {
    long long next = -1;
    for (const auto& item : pending) {
      if (item.live && item.due_ns <= t && (next < 0 || item.due_ns < next)) next = item.due_ns;
    }
    if (next < 0) break;
    set_now(next);
    launch_due();
  }
  set_now(t);
}

namespace {

TimeoutCandidate candidate_of(const char* name, long long ns, const TimeoutEvaluation& scale) {
  TimeoutCandidate row;
  row.name = name;
  row.ns = ns;
  row.exceeds_minimum_residency = ns > scale.residency_ns;
  row.exceeds_one_attempt_composition = ns > scale.one_attempt_ns;
  row.exceeds_logical_read_lower_bound = ns > scale.logical_read_lower_ns;
  row.proven_sufficient = false;
  row.sufficiency = "not_proven";
  return row;
}

}  // namespace

TimeoutEvaluation evaluate_timeouts() {
  TimeoutEvaluation row;
  row.replay_span_ns = kReplayLimitParameter * kReplayTimeoutNs;
  row.retrain_model_ns = kRetrainModelNs;
  row.residency_ns = kLinkErrorResidencyNs;
  // Minimum residency is only a lower addend. It is not the time recovery ends.
  row.one_attempt_ns = row.replay_span_ns + row.retrain_model_ns + row.residency_ns;
  row.read_attempts_in_lower_bound = 1 + kDraftRdRetryMax;
  row.logical_read_lower_ns = row.one_attempt_ns * row.read_attempts_in_lower_bound;
  row.wdt02_retry_plus_study_retrain_ns = row.replay_span_ns + row.retrain_model_ns;
  row.delay_resolved = false;
  row.wdt01_span_is_logical_operation = false;
  row.minimum_residency_is_maximum_completion_bound = false;
  row.one_attempt_sum_is_completion_time = false;
  row.logical_read_lower_bound_is_wdt01_timeout = false;
  row.exceeds_flags_are_duration_comparisons_not_coverage = true;
  row.wdt02_longest_latency_measured = false;
  row.candidate_covers_recovery_completion = false;
  row.proposed = candidate_of("draft_start_about_1ms", kWdtProposedNs, row);
  row.twice = candidate_of("experiment_twice_study_watchdog", kWdtAltTwiceNs, row);
  row.after_residency = candidate_of("experiment_17ms", kWdtAltAfterResidencyNs, row);
  row.any_proven_sufficient = false;
  row.exceeding_residency_is_sufficient = false;
  return row;
}

PoisonSiteReport poison_sites() {
  PoisonSiteReport report;
  report.source.site = "source_generated_metadata";
  report.protected_link.site = "corruption_on_protected_link";
  report.post_validation.site = "accepted_payload_byte_edited_then_decoded_again";
  report.source.crc_lfsr_executed = false;
  report.protected_link.crc_lfsr_executed = false;
  report.post_validation.crc_lfsr_executed = false;

  BurstSpec spec = spec_beats(Channel::W, 0, 0, 8, 1);
  for (std::uint64_t address = 0; address < 8; ++address) {
    ByteOverride byte;
    byte.address = address;
    byte.data = static_cast<std::uint8_t>(address);
    byte.strobe = true;
    byte.poison = true;
    spec.overrides.push_back(byte);
  }
  const Roundtrip trip = transport_roundtrip(spec, 6, "zero");
  if (!trip.ok) {
    report.reason = trip.reason.empty() ? "source_roundtrip" : trip.reason;
    return report;
  }
  int bits = 0;
  for (const auto& byte : trip.decoded.linear) {
    if (byte.poison) ++bits;
  }
  report.source.source_metadata = true;
  report.source.decode_called = true;
  report.source.crc_evaluated = false;
  report.source.crc_gate_failed = false;
  report.source.crc_flag_is_forced_label = false;
  report.source.physical_site_inferred_from_crc_flag = false;
  report.source.poison_bits = bits;
  report.source.mutation_after_validation = false;

  // Forced pass/fail label. No flit is corrupted and no CRC function runs.
  report.protected_link.source_metadata = false;
  report.protected_link.crc_evaluated = false;
  report.protected_link.crc_gate_failed = true;
  report.protected_link.crc_flag_is_forced_label = true;
  report.protected_link.physical_site_inferred_from_crc_flag = false;
  report.protected_link.decode_called = false;
  report.protected_link.mutation_after_validation = false;
  report.protected_link.poison_bits = 0;

  const WirePoison late = late_poison_on_wire(6, "zero");
  if (!late.ok) {
    report.reason = late.reason.empty() ? "late_poison" : late.reason;
    return report;
  }
  report.post_validation.source_metadata = false;
  report.post_validation.crc_evaluated = false;
  report.post_validation.crc_gate_failed = false;
  report.post_validation.crc_flag_is_forced_label = false;
  report.post_validation.physical_site_inferred_from_crc_flag = false;
  report.post_validation.decode_called = true;
  report.post_validation.mutation_after_validation = false;
  report.post_validation.mutated_flit_byte = late.mutated_flit_byte;
  report.post_validation.mutated_byte_is_crc = late.mutated_byte_is_crc;
  report.post_validation.unflipped_writes = late.unflipped_writes;
  report.post_validation.flipped_writes = late.flipped_writes;
  report.distinct = bits == 8 && !late.source_poison_consulted && late.flipped_writes != late.unflipped_writes &&
                    !late.crc_function_called && !late.mutated_byte_is_crc && late.mutated_flit_byte >= 0 &&
                    !report.protected_link.decode_called && report.protected_link.crc_flag_is_forced_label &&
                    !report.protected_link.physical_site_inferred_from_crc_flag &&
                    !report.post_validation.crc_evaluated && !report.post_validation.mutation_after_validation &&
                    !report.post_validation.physical_site_inferred_from_crc_flag &&
                    !report.source.crc_lfsr_executed && !report.post_validation.crc_lfsr_executed;
  if (!report.distinct && report.reason.empty()) report.reason = "sites_not_distinct";
  return report;
}

std::vector<const char*> detect_violations(const std::vector<Observation>& log) {
  std::vector<const char*> found;
  for (const auto& item : log) {
    const bool automatic = item.mechanism == Mechanism::MasterReissue && item.action == Act::Reissue;
    if (automatic && item.is_write) found.push_back("automatic_write_retry");
    if (automatic && item.side_effecting) found.push_back("automatic_side_effecting_read_retry");
    if (automatic && item.triggering_resp == kDecerr) found.push_back("automatic_decerr_retry");
    if (item.action == Act::Issue && item.quiesced) found.push_back("issue_while_quiesced");
    if (item.action == Act::DropIdState && item.id_fault_was_recorded && !item.id_state_present) {
      found.push_back("lost_per_id_error_state");
    }
  }
  return found;
}

}  // namespace axi_bridge
}  // namespace ucie
