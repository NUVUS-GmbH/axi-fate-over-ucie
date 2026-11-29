#include "axi_bridge/port.hpp"

#include "ucie/slice_identity.hpp"

namespace ucie {
namespace axi_bridge {
namespace {

AttemptRecord* attempt_at(Master& master, int attempt) {
  if (attempt < 0 || attempt >= static_cast<int>(master.attempts.size())) return nullptr;
  return &master.attempts[static_cast<std::size_t>(attempt)];
}

const AttemptRecord* attempt_at_c(const Master& master, int attempt) {
  if (attempt < 0 || attempt >= static_cast<int>(master.attempts.size())) return nullptr;
  return &master.attempts[static_cast<std::size_t>(attempt)];
}

}  // namespace

void Port::configure(const PortConfig& cfg) {
  master.rd_retry_max = cfg.rd_retry_max;
  master.wr_retry_max = cfg.wr_retry_max;
  master.consec_max = cfg.consec_max;
  master.retry_delay_ns = cfg.retry_delay_ns;
  master.regions.clear();
  if (cfg.region_enable && cfg.region_hi >= cfg.region_lo) {
    master.regions.push_back({cfg.region_lo, cfg.region_hi});
  }
  master.delay_is_project_default = false;
  master.region_is_project_map = false;
  master.bounds_are_confirmed_project_defaults = false;
  master.addr_window_implemented = false;
  master.exclusive_implemented = false;
  master.wdt_mst_implemented = false;
  master.uses_generationless_key = false;
  // @need-ids: PROJECT_V08_IDM_011
  // Unknown-TID discard and the saturating ID-map error counter are not implemented.
  master.csr_implemented = false;
  master.ecc_modeled = false;
  master.interrupt_pin_implemented = false;
}

const char* Port::level() const {
  if (transport_traversed) return kLevelIntegrated;
  return kLevelAdapter;
}

int Port::admit(const Request& req) { return master.issue(req, Mechanism::InitialAttempt); }

void Port::arm_watchdog(int logical, long long timeout_ns) { master.arm_attempt_timeout(logical, timeout_ns); }

Txn* Port::bridge_of(int attempt) {
  AttemptRecord* at = attempt_at(master, attempt);
  if (at == nullptr) return nullptr;
  return master.bridge.txn(at->bridge_index);
}

const Txn* Port::bridge_of(int attempt) const {
  const AttemptRecord* at = attempt_at_c(master, attempt);
  if (at == nullptr) return nullptr;
  return master.bridge.get(at->bridge_index);
}

int Port::logical_of(int attempt) const {
  const AttemptRecord* at = attempt_at_c(master, attempt);
  if (at == nullptr) return -1;
  return at->logical;
}

Hs Port::address_handshake(int attempt, long long now) {
  Hs out;
  master.set_now(now);
  AttemptRecord* at = attempt_at(master, attempt);
  if (at == nullptr) return out;
  out.ok = master.bridge.address(at->bridge_index, true, true);
  const Txn* txn = master.bridge.get(at->bridge_index);
  out.address_accepted = txn != nullptr && txn->address_accepted;
  out.ok = out.address_accepted;
  return out;
}

Hs Port::write_beat(int attempt, bool wlast, bool discard, long long now) {
  return write_beat(attempt, wlast, true, discard, now);
}

Hs Port::write_beat(int attempt, bool wlast, bool ready, bool discard, long long now) {
  Hs out;
  master.set_now(now);
  AttemptRecord* at = attempt_at(master, attempt);
  if (at == nullptr) return out;
  // discard skips the discrete architectural cell. The timed target owns effects.
  out.ok = master.bridge.write_beat(at->bridge_index, true, ready, wlast, discard, {});
  const Txn* txn = master.bridge.get(at->bridge_index);
  if (txn == nullptr) return out;
  out.final_data = txn->final_data;
  out.response_valid = txn->response_valid;
  out.terminal = terminal_name(txn->terminal);
  return out;
}

bool Port::ready_for_transport(int attempt) const {
  const Txn* txn = bridge_of(attempt);
  if (txn == nullptr || !txn->address_accepted) return false;
  if (!txn->is_write) return true;
  return txn->final_data;
}

void Port::mark_transport() { transport_traversed = true; }

Hs Port::note_target(int attempt, int policy_resp, int observed_effects, long long commit_ns, long long now) {
  Hs out;
  master.set_now(now);
  AttemptRecord* at = attempt_at(master, attempt);
  if (at == nullptr) return out;
  const int bridge_resp = policy_resp == kDecerr ? kSlverr : policy_resp;
  const bool offered = master.bridge.offer_target(at->bridge_index, bridge_resp, observed_effects, commit_ns);
  const Txn* txn = master.bridge.get(at->bridge_index);
  if (txn == nullptr) return out;
  out.premature = !offered && log_has(*txn, Ev::PrematureRefused);
  out.held = offered && !txn->response_valid;
  out.response_valid = txn->response_valid;
  out.refused = !offered;
  out.terminal = terminal_name(txn->terminal);
  if (!offered) return out;
  at->policy_resp = policy_resp;
  at->injected_resp = policy_resp;
  at->bridge_resp = bridge_resp;
  at->origin = "target_response";
  at->decerr_terminal_absent = policy_resp == kDecerr;
  at->response_available = txn->response_valid;
  at->available_ns = txn->available_ns;
  at->target_bytes = observed_effects;
  out.ok = true;
  return out;
}

Hs Port::handshake(int attempt, bool ready, long long now) {
  Hs out;
  if (!ready) return out;
  master.set_now(now);
  AttemptRecord* at = attempt_at(master, attempt);
  if (at == nullptr) return out;
  Txn* txn = master.bridge.txn(at->bridge_index);
  if (txn == nullptr || !txn->response_valid || txn->protocol_complete) return out;
  if (txn->response_valid) {
    at->response_available = true;
    if (at->available_ns < 0) at->available_ns = txn->available_ns;
    if (at->policy_resp < 0 && txn->resp >= 0 &&
        (txn->origin == Origin::Watchdog || txn->origin == Origin::LocalAbort)) {
      at->policy_resp = txn->resp;
      at->origin = origin_name(txn->origin);
    }
  }
  const bool completing = txn->is_write || txn->read_cursor + 1 >= txn->beats;
  if (!completing) {
    out.ok = master.bridge.handshake_response(at->bridge_index, true);
    txn = master.bridge.txn(at->bridge_index);
    out.protocol_complete = txn != nullptr && txn->protocol_complete;
    out.response_valid = txn != nullptr && txn->response_valid;
    return out;
  }
  const int logical = at->logical;
  out.ok = master.accept(logical);
  txn = master.bridge.txn(at->bridge_index);
  out.protocol_complete = txn != nullptr && txn->protocol_complete;
  out.terminal = txn != nullptr ? terminal_name(txn->terminal) : "";
  return out;
}

bool Port::begin_source_abort(int attempt, long long now) {
  master.set_now(now);
  AttemptRecord* at = attempt_at(master, attempt);
  if (at == nullptr) return false;
  Txn* txn = master.bridge.txn(at->bridge_index);
  if (txn == nullptr || txn->protocol_complete) return false;
  if (txn->is_write && txn->origin == Origin::Target && txn->resp >= 0) return false;
  if (!master.bridge.begin_local_abort(at->bridge_index)) return false;
  at->policy_resp = kSlverr;
  at->origin = "local_abort";
  at->bridge_resp = kSlverr;
  txn = master.bridge.txn(at->bridge_index);
  if (txn != nullptr && txn->response_valid) {
    at->response_available = true;
    at->available_ns = txn->available_ns;
    ++local_responses_published;
  }
  return true;
}

void Port::tick(long long now) { master.advance_to(now); master.bridge.tick_watchdog(); }

std::vector<int> Port::take_unspawned() {
  std::vector<int> out;
  for (int i = 0; i < static_cast<int>(master.attempts.size()); ++i) {
    if (spawned_attempts.count(i) != 0) continue;
    const Mechanism mechanism = master.attempts[static_cast<std::size_t>(i)].mechanism;
    if (mechanism == Mechanism::InitialAttempt) continue;
    if (mechanism == Mechanism::UcieTransportReplay) continue;
    spawned_attempts.insert(i);
    out.push_back(i);
  }
  return out;
}

PolicySignature signature_of(const Master& master) {
  PolicySignature sig;
  sig.master_reissues = master.master_reissues;
  sig.software_reissues = master.software_reissues;
  sig.ucie_transport_replays = master.ucie_transport_replays;
  sig.quiesced = master.quiesced;
  sig.consec = master.consec;
  sig.slverr_cnt = master.slverr_cnt;
  sig.decerr_cnt = master.decerr_cnt;
  sig.issues_refused = master.issues_refused_quiesce;
  sig.retries_aborted_link = master.retries_aborted_link;
  sig.retries_aborted_quiesce = master.retries_aborted_quiesce;
  sig.final_resp.reserve(master.logicals.size());
  for (const auto& logical : master.logicals) sig.final_resp.push_back(logical.final_resp);
  for (const auto& row : master.trace) {
    sig.actions.push_back(std::string(row.mechanism) + ":" + row.action + ":" + std::to_string(row.resp));
  }
  return sig;
}

bool credits_lost(int issued, int returned, int held) { return returned + held < issued; }

bool credits_duplicated(int issued, int returned, int held) { return returned > issued || held < 0; }

bool ground_truth_leaked(const std::string& decision_note) {
  return decision_note.find("GT:") != std::string::npos ||
         decision_note.find("architectural_commit") != std::string::npos ||
         decision_note.find("commit_count") != std::string::npos;
}

}  // namespace axi_bridge
}  // namespace ucie
