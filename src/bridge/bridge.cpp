// Copyright (c) 2026 nuvus GmbH. Noncommercial Use - No Redistribution License; see LICENSE.
//
// AxiOverUcieBridge: embeds the existing AXI-over-UCIe model (World plus its
// SystemC modules, see src/sim/modules.hpp) behind TLM-2.0 sockets.
//
// Data path
//   target_socket -> map_request -> ucie::Issue appended to World::run.issues
//   (open workload) -> Hypervisor / AxiMaster / AoU 0.8 endpoint / UCIe link
//   -> far-side AoU decode -> AxiTarget commit point -> ExternalTarget::execute
//   (this file) -> initiator_socket.b_transport -> response over the link ->
//   World::classify_now -> on_classified -> finalize -> TLM response.
//
// Nothing here re-implements protocol behaviour: AXI/AoU/UCIe timing, replay,
// recovery, watchdog and classification are the model's.

#ifndef SC_INCLUDE_DYNAMIC_PROCESSES
#define SC_INCLUDE_DYNAMIC_PROCESSES
#endif

#include "nuvus/aou/axi_over_ucie_bridge.hpp"

#include "bridge/axi_mapping.hpp"
#include "bridge/bridge_internal.hpp"
#include "bridge/model_config.hpp"
#include "sim/aou_runtime.hpp"
#include "sim/modules.hpp"

#include <algorithm>
#include <cstring>
#include <deque>
#include <map>
#include <set>
#include <stdexcept>

namespace nuvus::aou {
namespace {

struct Context {
  std::uint64_t index = 0;
  detail::AxiRequest request;
  tlm::tlm_generic_payload* gp = nullptr;  // initiator payload while the transaction is open
  bool nb = false;
  bool allocated = false;
  std::uint32_t slot = 0;
  bool finished = false;
  Completion completion = Completion::Pending;
  AxiResp resp = AxiResp::None;
  ResponseSource resp_source = ResponseSource::None;
  int target_accesses = 0;
  int duplicates_suppressed = 0;
  bool have_outcome = false;
  ucie::ExternalTargetOutcome first_outcome;
  sc_core::sc_event done;
};

struct NbResponse {
  tlm::tlm_generic_payload* gp = nullptr;
  Context* ctx = nullptr;
};

EventKind classify_event(const std::string& e) {
  static const std::map<std::string, EventKind> table = {
      {"link_state", EventKind::LinkStateChanged},
      {"up", EventKind::LinkUp},
      {"active", EventKind::RecoveryCompleted},
      {"fault", EventKind::FaultInjected},
      {"fault_time", EventKind::FaultInjected},
      {"txn_watchdog_fire", EventKind::TransactionTimeout},
      {"txn_watchdog_escalate", EventKind::TimeoutEscalation},
      {"local_slverr", EventKind::LocalErrorResponse},
      {"discard", EventKind::TransactionAbandoned},
      {"explicit_unknown", EventKind::TransactionAbandoned},
      {"retry_scheduled", EventKind::RetryScheduled},
      {"auto_retry_armed", EventKind::RetryScheduled},
      {"err07_blind_retry", EventKind::RetryScheduled},
      {"err07_safe_retry", EventKind::RetryScheduled},
      {"late_response_discard", EventKind::LateResponseDiscarded},
  };
  auto it = table.find(e);
  return it == table.end() ? EventKind::Trace : it->second;
}

}  // namespace

class AxiOverUcieBridge::Impl : public ucie::ExternalTarget {
 public:
  // @need-ids: NUVUS_MODEL_EMB_001, NUVUS_MODEL_EMB_002
  Impl(AxiOverUcieBridge& owner, const BridgeConfig& config)
      : owner_(owner),
        config_(config),
        model_(detail::make_model_config(config_, notes_)),
        world_(model_, detail::make_run_spec(config_, model_, owner.name())),
        parts_(world_) {
    params_.data_bytes = config_.axi.data_bytes;
    params_.resource_planes = config_.axi.resource_planes;
    params_.default_id = config_.axi.default_id;
    world_.external_target = this;
    world_.on_classified = [this](ucie::Transaction& tx) { on_classified(tx); };
    world_.on_event = [this](const ucie::TraceEvent& row, const ucie::Transaction* tx) { on_model_event(row, tx); };
    contexts_.reserve(config_.diagnostics.transaction_capacity);
    sc_core::sc_spawn_options opts;
    sc_core::sc_spawn([this] { finalizer(); }, "finalizer", &opts);
    sc_core::sc_spawn([this] { admission(); }, "nb_admission", &opts);
    sc_core::sc_spawn([this] { responder(); }, "nb_responder", &opts);
    sc_core::sc_spawn([this] { fault_scheduler(); }, "fault_scheduler", &opts);
    if (!config_.faults.scenario_file.empty()) load_fault_scenario(config_.faults.scenario_file);
  }

  // ---- configuration ----
  const BridgeConfig& config() const { return config_; }
  const std::vector<std::string>& notes() const { return notes_; }
  ucie::World& world() { return world_; }
  const ucie::World& world() const { return world_; }

  void set_trace_level(TraceLevel level) {
    config_.diagnostics.trace = level;
    world_.cfg.trace = detail::to_model(level);
  }
  void set_duplicate_policy(DuplicateCommitPolicy p) { config_.recovery.duplicate_commit = p; }
  void set_timeout(const sc_core::sc_time& t) {
    if (!world_.cfg.txn_watchdog_enabled)
      throw std::logic_error("set_transaction_timeout: the transaction watchdog is disabled (timeout.enabled)");
    if (t <= sc_core::SC_ZERO_TIME) throw std::invalid_argument("set_transaction_timeout: timeout must be > 0");
    world_.cfg.txn_watchdog_ns = t.to_seconds() * 1e9;
    config_.timeout.timeout_ns = world_.cfg.txn_watchdog_ns;
  }

  // ---- faults ----
  // @need-ids: NUVUS_MODEL_FLT_001, NUVUS_MODEL_EMB_004
  std::uint64_t schedule_fault(const FaultRequest& request) {
    ucie::FaultSpec spec = detail::make_fault_spec(request);
    const std::uint64_t id = faults_scheduled_++;
    if (request.trigger == FaultTrigger::AtTime) {
      timed_specs_.push_back(spec);
      timed_faults_.emplace(request.at, timed_specs_.size() - 1);
      fault_ev_.notify(sc_core::SC_ZERO_TIME);
    } else {
      // World::on_phase iterates run.faults by reference without holding it
      // across a wait; FaultInjector keeps indices. Appending is safe.
      world_.run.faults.push_back(spec);
    }
    return id;
  }
  // @need-ids: NUVUS_MODEL_EMB_004
  std::size_t load_fault_scenario(const std::string& path) {
    const auto requests = detail::parse_fault_scenario(path);
    for (const auto& r : requests) schedule_fault(r);
    return requests.size();
  }

  std::uint64_t next_index() const { return contexts_.size(); }

  // ---- observation ----
  // @need-ids: NUVUS_MODEL_EMB_004
  std::size_t add_event_cb(EventCallback cb, bool trace) {
    event_cbs_.emplace_back(std::move(cb), trace);
    return event_cbs_.size() - 1;
  }
  // @need-ids: NUVUS_MODEL_EMB_004
  std::size_t add_completion_cb(CompletionCallback cb) {
    completion_cbs_.push_back(std::move(cb));
    return completion_cbs_.size() - 1;
  }

  // @need-ids: NUVUS_MODEL_EMB_004
  TransactionRecord record(const Context& c) const {
    TransactionRecord r;
    r.index = c.index;
    r.is_write = c.request.write;
    r.address = c.request.address;
    r.id = c.request.id;
    r.beats = c.request.beats;
    r.size = c.request.size;
    r.allocated = c.allocated;
    r.finished = c.finished;
    r.completion = c.completion;
    r.resp = c.resp;
    r.resp_source = c.resp_source;
    r.target_accesses = c.target_accesses;
    r.duplicate_commits_suppressed = c.duplicates_suppressed;
    if (c.allocated) {
      const ucie::Transaction& tx = world_.txns.at(c.slot);
      r.phase = detail::from_model(tx.phase);
      r.fate[0] = detail::from_model(tx.visible.fate_a);
      r.fate[1] = detail::from_model(tx.visible.fate_b);
      r.fate[2] = detail::from_model(tx.visible.fate_c);
      r.fate[3] = detail::from_model(tx.visible.fate_d);
      r.target_commit_count = tx.ground.architectural_commit_count;
      r.software_retries = tx.software_retry_count;
      r.watchdog_fired = tx.visible.txn_watchdog_fired;
      r.late_responses_discarded = tx.bridge.late_responses_discarded;
      r.created_ns = tx.t_created_ns;
      r.accepted_ns = tx.proto.t_accepted_ns;
      r.completed_ns = tx.t_completion_ns;
    }
    return r;
  }
  std::optional<TransactionRecord> transaction(std::uint64_t index) const {
    if (index >= contexts_.size()) return std::nullopt;
    return record(*contexts_[index]);
  }
  std::vector<TransactionRecord> transactions() const {
    std::vector<TransactionRecord> out;
    out.reserve(contexts_.size());
    for (const auto& c : contexts_) out.push_back(record(*c));
    return out;
  }
  // @need-ids: NUVUS_MODEL_EMB_004
  BridgeStatistics statistics() const {
    BridgeStatistics s = stats_;
    s.outstanding = outstanding_;
    s.faults_scheduled = faults_scheduled_;
    s.crc_failures = world_.link.crc_failures;
    s.transparent_retries = world_.link.transparent_retries;
    s.retrain_events = world_.link.retrain_events;
    s.linkreset_events = world_.link.linkreset_events;
    s.linkerror_events = world_.link.linkerror_events;
    s.watchdog_fires = world_.watchdog_stats.txn_watchdog_fires;
    s.late_responses_discarded = world_.late_responses_discarded;
    s.internal_errors = world_.internal_errors.size();
    s.credit_problems = world_.credit_problems.size();
    s.link_state = detail::from_model(world_.link.state);
    return s;
  }
  LinkState link_state() const { return detail::from_model(world_.link.state); }
  const sc_core::sc_event& complete_event() const { return complete_ev_; }

  void write_report(const std::string& dir) const {
    ucie::RunResult result;
    ucie::collect_run_result(world_, result);
    ucie::Verdict verdict;
    verdict.pass = result.internal_errors.empty() && result.credit_problems.empty();
    ucie::write_run_outputs(world_, result, verdict, dir);
  }

  // ---- TLM forward path ----
  // @need-ids: SYSTEMC_TLM_001
  void b_transport(tlm::tlm_generic_payload& gp, sc_core::sc_time& delay) {
    // Synchronize to the annotated time; the model is timed, not loosely timed.
    if (delay > sc_core::SC_ZERO_TIME) {
      sc_core::wait(delay);
      delay = sc_core::SC_ZERO_TIME;
    }
    Context* ctx = admit(gp, false);
    if (ctx == nullptr) return;
    while (!ctx->finished) sc_core::wait(ctx->done);
    ctx->gp = nullptr;
  }

  // @need-ids: SYSTEMC_TLM_006, SYSTEMC_TLM_007
  tlm::tlm_sync_enum nb_transport_fw(tlm::tlm_generic_payload& gp, tlm::tlm_phase& phase, sc_core::sc_time& delay) {
    if (phase == tlm::BEGIN_REQ) {
      if (gp.has_mm()) gp.acquire();
      admissions_.emplace(sc_core::sc_time_stamp() + delay, &gp);
      admit_ev_.notify(delay);
      phase = tlm::END_REQ;
      return tlm::TLM_UPDATED;
    }
    if (phase == tlm::END_RESP) {
      if (&gp == response_in_flight_) {
        response_in_flight_ = nullptr;
        end_resp_ev_.notify(delay);
      } else {
        SC_REPORT_WARNING(owner_.name(), "END_RESP for a payload without an open response ignored");
      }
      return tlm::TLM_COMPLETED;
    }
    SC_REPORT_ERROR(owner_.name(), "nb_transport_fw: unexpected phase (base protocol: BEGIN_REQ or END_RESP)");
    return tlm::TLM_COMPLETED;
  }

  // ---- far side (ucie::ExternalTarget) ----
  // @need-ids: AXI_ISSUE_L_AXI_017, PROJECT_V05_ERR_003, SYSTEMC_TLM_008, NUVUS_MODEL_POL_002
  ucie::ExternalTargetOutcome execute(ucie::Transaction& tx) override {
    Context& ctx = *contexts_.at(static_cast<std::size_t>(tx.issue_index));
    if (ctx.target_accesses > 0) {
      if (config_.recovery.duplicate_commit == DuplicateCommitPolicy::Suppress) {
        ++ctx.duplicates_suppressed;
        ++stats_.duplicate_commits_suppressed;
        emit(EventKind::DuplicateCommitSuppressed, "duplicate_commit_suppressed", true, ctx.index,
             "second delivery of the transaction to the target answered from the first result");
        ucie::ExternalTargetOutcome repeat = ctx.first_outcome;
        repeat.performed = false;
        repeat.note = "duplicate delivery suppressed by bridge";
        return repeat;
      }
      ++stats_.duplicate_commits_forwarded;
      emit(EventKind::DuplicateCommitForwarded, "duplicate_commit_forwarded", true, ctx.index,
           "second delivery of the transaction forwarded to the target (DuplicateCommitPolicy::Forward)");
    }
    const aou08::Message req = tx.aou.received_request;
    detail::FarPayload far = detail::build_far_payload(req, tx.aou.received_writes, tx.is_write);

    tlm::tlm_generic_payload gp;
    gp.set_command(tx.is_write ? tlm::TLM_WRITE_COMMAND : tlm::TLM_READ_COMMAND);
    gp.set_address(far.address);
    gp.set_data_ptr(far.data.data());
    gp.set_data_length(static_cast<unsigned>(far.data.size()));
    gp.set_streaming_width(static_cast<unsigned>(far.data.size()));
    if (!far.byte_enable.empty()) {
      gp.set_byte_enable_ptr(far.byte_enable.data());
      gp.set_byte_enable_length(static_cast<unsigned>(far.byte_enable.size()));
    }
    gp.set_dmi_allowed(false);
    gp.set_response_status(tlm::TLM_INCOMPLETE_RESPONSE);

    AxiExtension ext;
    ext.explicit_burst = true;
    ext.len = static_cast<std::uint16_t>(req.len);
    ext.size = static_cast<std::uint8_t>(req.size);
    ext.burst = AxiBurst::Incr;
    ext.id_valid = true;
    ext.id = req.id;
    ext.lock = req.lock;
    ext.prot = static_cast<std::uint8_t>(req.prot);
    ext.cache = static_cast<std::uint8_t>(req.cache);
    ext.qos = static_cast<std::uint8_t>(req.qos);
    ext.user = req.user;
    ext.resource_plane = static_cast<std::uint8_t>(req.rp);
    ext.transaction_index = ctx.index;
    ext.transaction_index_valid = true;
    ext.effective_id = req.id;
    struct ExtensionGuard {
      tlm::tlm_generic_payload& gp;
      AxiExtension* ext;
      ~ExtensionGuard() { gp.clear_extension(ext); }
    } guard{gp, &ext};
    gp.set_extension(&ext);

    sc_core::sc_time delay = sc_core::SC_ZERO_TIME;
    owner_.initiator_socket->b_transport(gp, delay);
    if (delay > sc_core::SC_ZERO_TIME) sc_core::wait(delay);

    ++ctx.target_accesses;
    ++stats_.target_accesses;
    if (ctx.finished) {
      ++stats_.late_target_accesses;
      emit(EventKind::LateTargetAccess, "late_target_access", true, ctx.index,
           "target executed the transaction after the initiator already received its response");
    }

    ucie::ExternalTargetOutcome out;
    const auto status = gp.get_response_status();
    if (status == tlm::TLM_OK_RESPONSE) {
      out.response = ext.resp == AxiResp::ExOkay ? 1u : 0u;
      // An exclusive write answered with an explicit OKAY did not update memory.
      out.performed = !(req.lock && tx.is_write && ext.resp == AxiResp::Okay);
      if (!tx.is_write) out.read_bytes = far.data;
    } else if (status == tlm::TLM_ADDRESS_ERROR_RESPONSE) {
      out.response = 3;
      out.note = "target TLM_ADDRESS_ERROR_RESPONSE";
    } else {
      out.response = 2;
      out.note = std::string("target ") + gp.get_response_string();
      if (status == tlm::TLM_INCOMPLETE_RESPONSE) {
        SC_REPORT_WARNING(owner_.name(), "far-side target left TLM_INCOMPLETE_RESPONSE; answered as SLVERR");
      }
    }
    if (!ctx.have_outcome) {
      ctx.first_outcome = out;
      ctx.have_outcome = true;
    }
    emit(EventKind::TargetAccess, "target_access", true, ctx.index,
         std::string(tx.is_write ? "write" : "read") + " forwarded, " + gp.get_response_string());
    return out;
  }

  // @need-ids: SYSTEMC_TLM_009
  unsigned transport_dbg(tlm::tlm_generic_payload& gp) { return owner_.initiator_socket->transport_dbg(gp); }

  void end_of_elaboration() {
    if (sc_core::sc_get_time_resolution() > sc_core::sc_time(1, sc_core::SC_PS)) {
      SC_REPORT_WARNING(owner_.name(),
                        "SystemC time resolution is coarser than 1 ps; model cycle timing will be rounded");
    }
  }
  void end_of_simulation() {
    if (!config_.diagnostics.report_directory.empty()) write_report(config_.diagnostics.report_directory);
  }

 private:
  const char* intern(const std::string& text) { return reasons_.insert(text).first->c_str(); }

  // @need-ids: SYSTEMC_TLM_002, NUVUS_MODEL_RUN_003
  void reject(tlm::tlm_generic_payload& gp, AxiExtension* ext, tlm::tlm_response_status status,
              const std::string& reason) {
    gp.set_response_status(status);
    ++stats_.rejected;
    if (ext != nullptr) {
      ext->completion = Completion::Rejected;
      ext->reject_reason = intern(reason);
    }
    emit(EventKind::TransactionRejected, "rejected", false, 0, reason);
  }

  // @need-ids: NUVUS_MODEL_RUN_003, NUVUS_MODEL_EMB_003
  Context* admit(tlm::tlm_generic_payload& gp, bool nb) {
    AxiExtension* ext = gp.get_extension<AxiExtension>();
    if (ext != nullptr) ext->clear_outcome();
    const detail::MappedRequest mapped = detail::map_request(gp, ext, params_);
    if (!mapped.ok) {
      reject(gp, ext, mapped.status, mapped.reason);
      return nullptr;
    }
    if (contexts_.size() >= config_.diagnostics.transaction_capacity) {
      reject(gp, ext, tlm::TLM_GENERIC_ERROR_RESPONSE,
             "transaction capacity exhausted (diagnostics.transaction_capacity)");
      return nullptr;
    }
    const detail::AxiRequest& r = mapped.request;
    ucie::Issue issue;
    issue.guest = 0;
    issue.op = r.write ? ucie::OpKind::MemoryWrite : ucie::OpKind::MemoryRead;
    issue.address = r.address;
    issue.data = 0;
    issue.delay_ns = 0;
    issue.burst_len = static_cast<int>(r.beats);
    issue.axi_id = static_cast<int>(r.id);
    issue.wait_for_previous = config_.axi.issue_mode == IssueMode::Serialized;
    issue.aou.rp = r.resource_plane;
    issue.aou.size = r.size;
    issue.aou.data_bytes = config_.axi.data_bytes;
    issue.aou.user = r.user;
    issue.aou.prot = r.prot;
    issue.aou.cache = r.cache;
    issue.aou.qos = r.qos;
    issue.aou.lock = r.lock;
    issue.aou.writes = mapped.writes;
    const std::string why = ucie::aou08_issue_error(world_.cfg, issue);
    if (!why.empty()) {
      reject(gp, ext, tlm::TLM_GENERIC_ERROR_RESPONSE, why);
      return nullptr;
    }

    auto ctx = std::make_unique<Context>();
    ctx->index = contexts_.size();
    ctx->request = r;
    ctx->gp = &gp;
    ctx->nb = nb;
    Context* raw = ctx.get();
    contexts_.push_back(std::move(ctx));
    world_.run.issues.push_back(std::move(issue));
    ++outstanding_;
    ++stats_.admitted;
    if (ext != nullptr) {
      ext->transaction_index = raw->index;
      ext->transaction_index_valid = true;
      ext->effective_id = r.id;
    }
    emit(EventKind::TransactionAccepted, "accepted", true, raw->index,
         std::string(r.write ? "write" : "read") + " beats=" + std::to_string(r.beats) +
             " size=" + std::to_string(r.size) + " id=" + std::to_string(r.id));
    world_.progress.notify(sc_core::SC_ZERO_TIME);
    return raw;
  }

  // @need-ids: SYSTEMC_EVT_001
  void on_classified(ucie::Transaction& tx) {
    if (tx.issue_index < 0 || static_cast<std::size_t>(tx.issue_index) >= contexts_.size()) return;
    // A manager retry policy may re-arm the transaction right after the
    // classification (same delta). Decide finality one delta later.
    pending_finalize_.push_back(world_.slot_index(tx));
    finalize_ev_.notify(sc_core::SC_ZERO_TIME);
  }

  void finalizer() {
    while (true) {
      sc_core::wait(finalize_ev_);
      std::vector<std::uint32_t> slots;
      slots.swap(pending_finalize_);
      for (const std::uint32_t slot : slots) {
        ucie::Transaction& tx = world_.slot(slot);
        Context& ctx = *contexts_.at(static_cast<std::size_t>(tx.issue_index));
        if (ctx.finished || !tx.visible.classified || tx.pending_reissue) continue;
        finish(ctx, tx);
      }
      report_internal_errors();
    }
  }

  // @need-ids: AXI_ISSUE_L_AXI_004, SYSTEMC_TLM_002
  void finish(Context& ctx, ucie::Transaction& tx) {
    ctx.finished = true;
    --outstanding_;
    if (tx.visible.resp_accepted) {
      ctx.resp = detail::from_model(tx.visible.axi_resp);
      ctx.resp_source = detail::from_model(tx.visible.axi_resp_source);
      ctx.completion = ctx.resp_source == ResponseSource::Target ? Completion::TargetResponse : Completion::LocalError;
    } else {
      ctx.resp = AxiResp::None;
      ctx.resp_source = ResponseSource::None;
      ctx.completion = Completion::NoResponse;
    }
    switch (ctx.completion) {
      case Completion::TargetResponse:
        if (ctx.resp == AxiResp::Okay) ++stats_.completed_okay;
        else if (ctx.resp == AxiResp::ExOkay) ++stats_.completed_exokay;
        else if (ctx.resp == AxiResp::SlvErr) ++stats_.completed_slverr;
        else if (ctx.resp == AxiResp::DecErr) ++stats_.completed_decerr;
        break;
      case Completion::LocalError: ++stats_.local_error_responses; break;
      default: ++stats_.no_response; break;
    }
    ++stats_.fate_a[static_cast<int>(detail::from_model(tx.visible.fate_a))];
    ++stats_.fate_d[static_cast<int>(detail::from_model(tx.visible.fate_d))];

    if (tlm::tlm_generic_payload* gp = ctx.gp) {
      tlm::tlm_response_status status = tlm::TLM_GENERIC_ERROR_RESPONSE;
      if (ctx.resp == AxiResp::Okay || ctx.resp == AxiResp::ExOkay) status = tlm::TLM_OK_RESPONSE;
      else if (ctx.resp == AxiResp::DecErr) status = tlm::TLM_ADDRESS_ERROR_RESPONSE;
      if (status == tlm::TLM_OK_RESPONSE && !ctx.request.write && ctx.completion == Completion::TargetResponse)
        detail::copy_read_data(ctx.request, tx.aou.received_responses, *gp);
      gp->set_response_status(status);
      if (AxiExtension* ext = gp->get_extension<AxiExtension>()) {
        ext->resp = ctx.resp;
        ext->resp_source = ctx.resp_source;
        ext->completion = ctx.completion;
        ext->fate[0] = detail::from_model(tx.visible.fate_a);
        ext->fate[1] = detail::from_model(tx.visible.fate_b);
        ext->fate[2] = detail::from_model(tx.visible.fate_c);
        ext->fate[3] = detail::from_model(tx.visible.fate_d);
        ext->software_retries = tx.software_retry_count;
        ext->watchdog_fired = tx.visible.txn_watchdog_fired;
        ext->link_down_observed = tx.visible.fdi_link_down;
        ext->explicit_unknown = tx.visible.explicit_unknown;
      }
      if (ctx.nb) {
        nb_responses_.push_back(NbResponse{gp, &ctx});
        response_ev_.notify(sc_core::SC_ZERO_TIME);
      } else {
        ctx.done.notify(sc_core::SC_ZERO_TIME);
      }
    }
    emit(EventKind::TransactionCompleted, "completed", true, ctx.index,
         std::string(to_string(ctx.completion)) + " " + to_string(ctx.resp) + " fate_a=" +
             to_string(detail::from_model(tx.visible.fate_a)) +
             " fate_d=" + to_string(detail::from_model(tx.visible.fate_d)));
    if (!completion_cbs_.empty()) {
      const TransactionRecord rec = record(ctx);
      for (const auto& cb : completion_cbs_) cb(rec);
    }
    complete_ev_.notify(sc_core::SC_ZERO_TIME);
  }

  void admission() {
    while (true) {
      if (admissions_.empty()) {
        sc_core::wait(admit_ev_);
        continue;
      }
      const sc_core::sc_time now = sc_core::sc_time_stamp();
      auto it = admissions_.begin();
      if (it->first > now) {
        sc_core::wait(it->first - now, admit_ev_);
        continue;
      }
      tlm::tlm_generic_payload* gp = it->second;
      admissions_.erase(it);
      if (admit(*gp, true) == nullptr) {
        nb_responses_.push_back(NbResponse{gp, nullptr});
        response_ev_.notify(sc_core::SC_ZERO_TIME);
      }
    }
  }

  // @need-ids: SYSTEMC_TLM_005, SYSTEMC_TLM_006, SYSTEMC_TLM_007
  void responder() {
    while (true) {
      if (nb_responses_.empty()) {
        sc_core::wait(response_ev_);
        continue;
      }
      NbResponse item = nb_responses_.front();
      nb_responses_.pop_front();
      tlm::tlm_phase phase = tlm::BEGIN_RESP;
      sc_core::sc_time t = sc_core::SC_ZERO_TIME;
      response_in_flight_ = item.gp;
      const tlm::tlm_sync_enum r = owner_.target_socket->nb_transport_bw(*item.gp, phase, t);
      if (r == tlm::TLM_COMPLETED || (r == tlm::TLM_UPDATED && phase == tlm::END_RESP)) {
        response_in_flight_ = nullptr;
        if (t > sc_core::SC_ZERO_TIME) sc_core::wait(t);
      } else {
        // Response exclusion rule: no new BEGIN_RESP before END_RESP.
        while (response_in_flight_ == item.gp) sc_core::wait(end_resp_ev_);
      }
      if (item.ctx != nullptr) item.ctx->gp = nullptr;
      if (item.gp->has_mm()) item.gp->release();
    }
  }

  // @need-ids: NUVUS_MODEL_FLT_001
  void fault_scheduler() {
    while (true) {
      if (timed_faults_.empty()) {
        sc_core::wait(fault_ev_);
        continue;
      }
      const sc_core::sc_time now = sc_core::sc_time_stamp();
      auto it = timed_faults_.begin();
      if (it->first > now) {
        sc_core::wait(it->first - now, fault_ev_);
        continue;
      }
      const std::size_t index = it->second;
      timed_faults_.erase(it);
      world_.apply_timed_fault(timed_specs_[index]);  // logs "fault_time" -> FaultInjected
    }
  }

  void on_model_event(const ucie::TraceEvent& row, const ucie::Transaction* tx) {
    if (tx != nullptr && row.event == "create" && tx->issue_index >= 0 &&
        static_cast<std::size_t>(tx->issue_index) < contexts_.size()) {
      Context& ctx = *contexts_[static_cast<std::size_t>(tx->issue_index)];
      ctx.allocated = true;
      ctx.slot = world_.slot_index(*tx);
    }
    report_internal_errors();
    if (event_cbs_.empty()) return;
    const EventKind kind = classify_event(row.event);
    BridgeEvent ev;
    ev.kind = kind;
    ev.time = sc_core::sc_time_stamp();
    ev.has_transaction = tx != nullptr && tx->issue_index >= 0;
    ev.transaction_index = ev.has_transaction ? static_cast<std::uint64_t>(tx->issue_index) : 0;
    ev.name = row.event;
    ev.message = row.details;
    for (const auto& [cb, trace] : event_cbs_)
      if (kind != EventKind::Trace || trace) cb(ev);
  }

  void emit(EventKind kind, const char* name, bool has_tx, std::uint64_t index, const std::string& message) {
    if (event_cbs_.empty()) return;
    BridgeEvent ev;
    ev.kind = kind;
    ev.time = sc_core::sc_time_stamp();
    ev.has_transaction = has_tx;
    ev.transaction_index = index;
    ev.name = name;
    ev.message = message;
    for (const auto& entry : event_cbs_) entry.first(ev);
  }

  void report_internal_errors() {
    while (internal_errors_seen_ < world_.internal_errors.size()) {
      const std::string text = world_.internal_errors[internal_errors_seen_++];
      emit(EventKind::InternalError, "internal_error", false, 0, text);
    }
  }

  AxiOverUcieBridge& owner_;
  BridgeConfig config_;
  std::vector<std::string> notes_;
  ucie::Config model_;  // as built from config_; world_.cfg starts as a copy
  ucie::World world_;
  ucie::ModelComponents parts_;
  detail::MappingParams params_;

  std::vector<std::unique_ptr<Context>> contexts_;
  std::uint64_t outstanding_ = 0;
  BridgeStatistics stats_;
  std::set<std::string> reasons_;

  std::vector<std::uint32_t> pending_finalize_;
  sc_core::sc_event finalize_ev_;
  sc_core::sc_event complete_ev_;

  std::multimap<sc_core::sc_time, tlm::tlm_generic_payload*> admissions_;
  sc_core::sc_event admit_ev_;
  std::deque<NbResponse> nb_responses_;
  sc_core::sc_event response_ev_;
  tlm::tlm_generic_payload* response_in_flight_ = nullptr;
  sc_core::sc_event end_resp_ev_;

  std::multimap<sc_core::sc_time, std::size_t> timed_faults_;
  std::deque<ucie::FaultSpec> timed_specs_;
  sc_core::sc_event fault_ev_;
  std::uint64_t faults_scheduled_ = 0;

  std::vector<std::pair<EventCallback, bool>> event_cbs_;
  std::vector<CompletionCallback> completion_cbs_;
  std::size_t internal_errors_seen_ = 0;
};

// ---------------------------------------------------------------------------

AxiOverUcieBridge::AxiOverUcieBridge(sc_core::sc_module_name name, const BridgeConfig& config)
    : sc_module(name), target_socket("target_socket"), initiator_socket("initiator_socket") {
  target_socket.bind(*this);
  initiator_socket.bind(*this);
  impl_ = std::make_unique<Impl>(*this, config);
}

AxiOverUcieBridge::~AxiOverUcieBridge() = default;

const BridgeConfig& AxiOverUcieBridge::config() const { return impl_->config(); }
const std::vector<std::string>& AxiOverUcieBridge::configuration_notes() const { return impl_->notes(); }
void AxiOverUcieBridge::set_trace_level(TraceLevel level) { impl_->set_trace_level(level); }
void AxiOverUcieBridge::set_duplicate_commit_policy(DuplicateCommitPolicy policy) {
  impl_->set_duplicate_policy(policy);
}
void AxiOverUcieBridge::set_transaction_timeout(const sc_core::sc_time& timeout) { impl_->set_timeout(timeout); }
std::uint64_t AxiOverUcieBridge::schedule_fault(const FaultRequest& request) { return impl_->schedule_fault(request); }
std::size_t AxiOverUcieBridge::load_fault_scenario(const std::string& path) {
  return impl_->load_fault_scenario(path);
}
std::uint64_t AxiOverUcieBridge::next_transaction_index() const { return impl_->next_index(); }
std::size_t AxiOverUcieBridge::on_event(EventCallback callback, bool include_trace) {
  return impl_->add_event_cb(std::move(callback), include_trace);
}
std::size_t AxiOverUcieBridge::on_transaction_complete(CompletionCallback callback) {
  return impl_->add_completion_cb(std::move(callback));
}
std::optional<TransactionRecord> AxiOverUcieBridge::transaction(std::uint64_t index) const {
  return impl_->transaction(index);
}
std::vector<TransactionRecord> AxiOverUcieBridge::transactions() const { return impl_->transactions(); }
BridgeStatistics AxiOverUcieBridge::statistics() const { return impl_->statistics(); }
LinkState AxiOverUcieBridge::link_state() const { return impl_->link_state(); }
const sc_core::sc_event& AxiOverUcieBridge::transaction_complete_event() const { return impl_->complete_event(); }
void AxiOverUcieBridge::write_report(const std::string& directory) const { impl_->write_report(directory); }

void AxiOverUcieBridge::b_transport(tlm::tlm_generic_payload& trans, sc_core::sc_time& delay) {
  impl_->b_transport(trans, delay);
}
tlm::tlm_sync_enum AxiOverUcieBridge::nb_transport_fw(tlm::tlm_generic_payload& trans, tlm::tlm_phase& phase,
                                                      sc_core::sc_time& delay) {
  return impl_->nb_transport_fw(trans, phase, delay);
}
bool AxiOverUcieBridge::get_direct_mem_ptr(tlm::tlm_generic_payload&, tlm::tlm_dmi& dmi) {
  dmi.set_start_address(0);
  dmi.set_end_address(~sc_dt::uint64(0));
  dmi.set_granted_access(tlm::tlm_dmi::DMI_ACCESS_NONE);
  return false;
}
unsigned int AxiOverUcieBridge::transport_dbg(tlm::tlm_generic_payload& trans) { return impl_->transport_dbg(trans); }
tlm::tlm_sync_enum AxiOverUcieBridge::nb_transport_bw(tlm::tlm_generic_payload&, tlm::tlm_phase&, sc_core::sc_time&) {
  SC_REPORT_WARNING(name(), "nb_transport_bw from the far-side target ignored: the bridge uses b_transport only");
  return tlm::TLM_COMPLETED;
}
void AxiOverUcieBridge::invalidate_direct_mem_ptr(sc_dt::uint64, sc_dt::uint64) {}
void AxiOverUcieBridge::end_of_elaboration() { impl_->end_of_elaboration(); }
void AxiOverUcieBridge::end_of_simulation() { impl_->end_of_simulation(); }

ucie::World& BridgeTestAccess::world(AxiOverUcieBridge& bridge) { return bridge.impl_->world(); }

}  // namespace nuvus::aou
