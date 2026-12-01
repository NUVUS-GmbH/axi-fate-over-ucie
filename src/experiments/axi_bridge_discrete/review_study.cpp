#include "axi_bridge/completion.hpp"
#include "axi_bridge/manager_policy.hpp"
#include "axi_bridge/record_codec.hpp"

#include <fstream>
#include <iostream>
#include <string>

namespace {

int fails = 0;

void expect(bool cond, const char* text, int line) {
  if (!cond) {
    std::cerr << "FAIL " << line << " " << text << "\n";
    ++fails;
  }
}

#define EXPECT(c) expect((c), #c, __LINE__)

ucie::axi_bridge::Request read_req(int axi_id, std::uint64_t address) {
  ucie::axi_bridge::Request req;
  req.axi_id = axi_id;
  req.address = address;
  req.attributes = 0x11;
  req.beats = 1;
  return req;
}

ucie::axi_bridge::Request write_req(int axi_id, std::uint64_t address) {
  ucie::axi_bridge::Request req = read_req(axi_id, address);
  req.is_write = true;
  return req;
}

}  // namespace

// @test-ids: TEST_AXI_BRIDGE_REVIEW_STUDY
int main(int argc, char** argv) {
  using namespace ucie::axi_bridge;
  std::string out;
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "--out" && i + 1 < argc) out = argv[++i];
  }

  const IntegratedConfig config = integrated_config();
  EXPECT(std::string(config.integration_level) == "discrete_only");
  EXPECT(std::string(config.systemc_integration) == "not_integrated");

  Master early = Master{};
  early.retry_delay_ns = 250;
  early.regions.push_back({0x1000ull, 0x1fffull});
  const int early_id = early.issue(read_req(1, 0x1000));
  EXPECT(early.present_read(early_id, kSlverr, false));
  EXPECT(early.accept(early_id));
  const bool retry_live_if_stopped_at_slverr = early.has_live_retry() && early.master_reissues == 0;
  early.advance_to(early.retry_delay_ns);
  const bool retry_observed_only_after_delay = retry_live_if_stopped_at_slverr && early.master_reissues == 1;
  EXPECT(retry_observed_only_after_delay);

  Master unmarked;
  unmarked.retry_delay_ns = 250;
  unmarked.regions.push_back({0x1000ull, 0x1fffull});
  int device_reads = 0;
  Request unmarked_req = read_req(2, 0x1100);
  unmarked_req.side_effecting = false;
  const int unmarked_id = unmarked.issue(unmarked_req);
  EXPECT(unmarked.present_read(unmarked_id, kSlverr, false));
  EXPECT(unmarked.accept(unmarked_id));
  ++device_reads;
  unmarked.advance_to(unmarked.retry_delay_ns);
  if (unmarked.master_reissues == 1) ++device_reads;
  const bool unmarked_region_retried_a_side_effect =
      !unmarked.attempts[0].side_effecting && unmarked.master_reissues == 1 && device_reads == 2 &&
      unmarked.attempts[1].side_effecting == false;
  EXPECT(unmarked_region_retried_a_side_effect);

  Master forbidden;
  const int forbid = forbidden.issue(write_req(1, 0x1000));
  EXPECT(forbidden.present_write(forbid, true, WriteEnd::LocalSlverr, kOkay));
  EXPECT(forbidden.accept(forbid));
  forbidden.advance_to(100000);
  const bool write_not_reissued = forbidden.master_reissues == 0 && forbidden.software_reissues == 0;
  EXPECT(write_not_reissued);

  Bridge order;
  const int older = order.add_write(1, 1, 1000);
  const int newer = order.add_write(1, 1, 1000);
  EXPECT(order.address(older, true, true));
  EXPECT(order.address(newer, true, true));
  EXPECT(order.write_beat(older, true, true, true, false));
  EXPECT(order.write_beat(newer, true, true, true, false));
  const bool newer_not_offered_first = !order.offer_target(newer, kOkay, 1, 0);
  const bool older_offered = order.offer_target(older, kOkay, 1, 0);
  EXPECT(newer_not_offered_first && older_offered);
  EXPECT(order.handshake_response(older, true));
  const bool newer_after_older = order.txn(newer)->response_valid && !order.txn(newer)->protocol_complete;
  EXPECT(newer_after_older);

  Bridge stall;
  const int stalled_old = stall.add_write(1, 2, 10);
  const int stalled_new = stall.add_write(1, 1, 10);
  EXPECT(stall.address(stalled_old, true, true));
  EXPECT(stall.write_beat(stalled_old, true, true, false, false));
  EXPECT(stall.address(stalled_new, true, true));
  EXPECT(stall.write_beat(stalled_new, true, true, true, false));
  stall.now = 10;
  stall.tick_watchdog();
  const bool newer_held = !stall.offer_target(stalled_new, kSlverr, 1, 10);
  const Txn* old_txn = stall.get(stalled_old);
  const Txn* new_txn = stall.get(stalled_new);
  const bool progress_stall =
      newer_held && old_txn->terminal == Terminal::UnresolvedMasterData && !old_txn->protocol_complete &&
      !old_txn->internal_deadlock && !new_txn->protocol_complete && !new_txn->response_valid;
  EXPECT(progress_stall);

  Bridge stale;
  const int closed = stale.add_write(7, 1, 100);
  EXPECT(stale.address(closed, true, true));
  EXPECT(stale.write_beat(closed, true, true, true, false));
  EXPECT(stale.offer_target(closed, kOkay, 1, 0));
  EXPECT(stale.handshake_response(closed, true));
  const bool late_discarded = !stale.offer_target(closed, kOkay, 1, 5);
  const int reused = stale.add_write(7, 1, 100);
  EXPECT(stale.address(reused, true, true));
  EXPECT(stale.write_beat(reused, true, true, true, false));
  const bool newer_not_completed_by_late = late_discarded && !stale.get(reused)->protocol_complete;
  const IdentityMatch id_only = match_late_after_reuse();
  EXPECT(newer_not_completed_by_late && id_only.id_only_accepts && !id_only.applied_to_new &&
         !id_only.hardware_guarantee);

  WriteEffect inc;
  inc.enabled = true;
  inc.address = 0x80;
  inc.increment = true;
  Master local;
  const int local_id = local.issue(write_req(1, 0x80));
  EXPECT(local.present_write(local_id, true, WriteEnd::LocalSlverr, kOkay, inc));
  EXPECT(local.accept(local_id));
  const bool effect_survives_slverr = local.bridge.arch[0x80].applications == 1 && local.bridge.arch[0x80].value == 1 &&
                                       local.logicals[0].knowledge == Knowledge::Indeterminate &&
                                       local.logicals[0].final_resp == kSlverr;
  EXPECT(effect_survives_slverr);

  BurstSpec granule = spec_beats(Channel::W, 0, 0, 8, 1);
  for (std::uint64_t address = 0; address < 8; ++address) {
    ByteOverride byte;
    byte.address = address;
    byte.data = 1;
    byte.strobe = true;
    byte.poison = address == 7;
    granule.overrides.push_back(byte);
  }
  const MappedBurst mapped = map_burst(granule);
  const EncodedPacket encoded = encode_packet(granule, 236, {}, kEncodingP3);
  const ConsumeResult eager =
      consume(mapped, encoded, ConsumeMode::EagerBeat, PoisonReaction::MaskAndSlverr,
              TargetContract::ProjectWstrbZeroNoWrite);
  const ConsumeResult buffered =
      consume(mapped, encoded, ConsumeMode::BufferGranule, PoisonReaction::MaskAndSlverr,
              TargetContract::ProjectWstrbZeroNoWrite);
  const bool encode_refused = !encoded.ok && encoded.reason == "inconsistent_user_bits";
  const bool eager_kept_prefix = eager.ok && eager.writes > 0 && eager.same_granule_early_effect;
  const bool buffer_withheld = buffered.ok && buffered.writes == 0;
  EXPECT(encode_refused && eager_kept_prefix && buffer_withheld);

  BurstSpec wide = spec_beats(Channel::W, 0, 0, 175, 1);
  const std::uint64_t tail = 174;
  for (std::uint64_t address = tail & ~std::uint64_t{7}; address <= tail; ++address) {
    ByteOverride byte;
    byte.address = address;
    byte.data = 1;
    byte.strobe = true;
    byte.poison = true;
    wide.overrides.push_back(byte);
  }
  const ExecuteResult cut = execute_write(wide, ConsumeMode::CutThroughFragment, PoisonReaction::MaskAndSlverr,
                                           TargetContract::ProjectWstrbZeroNoWrite, 6, "zero");
  const ExecuteResult held = execute_write(wide, ConsumeMode::BufferGranule, PoisonReaction::MaskAndSlverr,
                                            TargetContract::ProjectWstrbZeroNoWrite, 6, "zero");
  EXPECT(cut.ok && held.ok && cut.bresp == kSlverr && held.bresp == kSlverr);
  EXPECT(!cut.initiator_knows_memory && !held.initiator_knows_commit);
  const bool partial_before_poison_byte = cut.target.writes > held.target.writes;
  EXPECT(partial_before_poison_byte);

  const WirePoison late = late_poison_on_wire(6, "zero");
  EXPECT(late.ok && !late.crc_function_called && !late.mutated_byte_is_crc && late.mutated_flit_byte >= 0 &&
         late.flipped_writes != late.unflipped_writes);

  Occupied occupied;
  occupied.retry_flits = 5;
  occupied.reassembly_bytes = 40;
  occupied.duplicate_entries = 3;
  occupied.study_credits_held = 2;
  occupied.retimer_present = false;
  occupied.target_bytes = 4;
  const RecoveryView link_error = recover("LinkError", occupied);
  const RecoveryView retrain = recover("Retrain", occupied);
  EXPECT(link_error.study_credits_held == 2 && !link_error.study_credit_reinit &&
         link_error.target_bytes_preserved == 4 && link_error.observer_knowledge == "INDETERMINATE" &&
         retrain.study_credits_held == 2 && retrain.retry_flits == 5 && !retrain.local_slverr);

  const TimeoutEvaluation timing = evaluate_timeouts();
  EXPECT(!timing.minimum_residency_is_maximum_completion_bound && !timing.one_attempt_sum_is_completion_time &&
         !timing.wdt01_span_is_logical_operation && !timing.candidate_covers_recovery_completion &&
         timing.one_attempt_ns == 16009500 && timing.logical_read_lower_ns == 48028500);

  const bool okay_assumption =
      effect_knowledge(kOkay, Origin::Target) == Knowledge::SureEffect &&
      std::string(effect_knowledge_basis(kOkay, Origin::Target)).find("not_exactly_once") != std::string::npos &&
      effect_knowledge(kSlverr, Origin::LocalAbort) == Knowledge::Indeterminate;

  if (!out.empty()) {
    std::ofstream file(out + "/review_probes.json");
    file << "{\n";
    file << "  \"integration_level\": \"discrete_only\",\n";
    file << "  \"systemc_integration\": \"not_integrated\",\n";
    file << "  \"fails\": " << fails << ",\n";
    file << "  \"stopped_at_slverr_misses_live_retry\": " << (retry_live_if_stopped_at_slverr ? "true" : "false")
         << ",\n";
    file << "  \"retry_visible_after_delay\": " << (retry_observed_only_after_delay ? "true" : "false") << ",\n";
    file << "  \"unmarked_read_retried\": " << (unmarked_region_retried_a_side_effect ? "true" : "false") << ",\n";
    file << "  \"device_read_executions_hidden_from_policy\": " << device_reads << ",\n";
    file << "  \"automatic_write_reissues\": " << forbidden.master_reissues << ",\n";
    file << "  \"same_id_newer_offered_before_older\": " << (newer_not_offered_first ? "false" : "true") << ",\n";
    file << "  \"same_id_newer_offered_after_older_handshake\": " << (newer_after_older ? "true" : "false") << ",\n";
    file << "  \"progress_stall_internal_deadlock_flag\": " << (old_txn->internal_deadlock ? "true" : "false")
         << ",\n";
    file << "  \"progress_stall_neither_completes\": " << (progress_stall ? "true" : "false") << ",\n";
    file << "  \"older_terminal\": \"" << terminal_name(old_txn->terminal) << "\",\n";
    file << "  \"stale_response_applied_to_newer\": " << (newer_not_completed_by_late ? "false" : "true") << ",\n";
    file << "  \"id_only_rule_would_accept\": " << (id_only.id_only_accepts ? "true" : "false") << ",\n";
    file << "  \"id_only_rule_applied\": " << (id_only.applied_to_new ? "true" : "false") << ",\n";
    file << "  \"local_slverr_applications\": " << local.bridge.arch[0x80].applications << ",\n";
    file << "  \"local_slverr_cell\": " << local.bridge.arch[0x80].value << ",\n";
    file << "  \"local_slverr_knowledge\": \"" << knowledge_name(local.logicals[0].knowledge) << "\",\n";
    file << "  \"same_granule_encode_reason\": \"" << encoded.reason << "\",\n";
    file << "  \"same_granule_eager_writes\": " << eager.writes << ",\n";
    file << "  \"same_granule_buffer_writes\": " << buffered.writes << ",\n";
    file << "  \"same_granule_early_effect\": " << (eager.same_granule_early_effect ? "true" : "false") << ",\n";
    file << "  \"cut_through_writes\": " << cut.target.writes << ",\n";
    file << "  \"reassembly_writes\": " << held.target.writes << ",\n";
    file << "  \"initiator_knows_cut_through_memory\": " << (cut.initiator_knows_memory ? "true" : "false") << ",\n";
    file << "  \"poison_mutated_flit_byte\": " << late.mutated_flit_byte << ",\n";
    file << "  \"poison_mutated_byte_is_crc\": " << (late.mutated_byte_is_crc ? "true" : "false") << ",\n";
    file << "  \"poison_crc_function_called\": " << (late.crc_function_called ? "true" : "false") << ",\n";
    file << "  \"poison_unflipped_writes\": " << late.unflipped_writes << ",\n";
    file << "  \"poison_flipped_writes\": " << late.flipped_writes << ",\n";
    file << "  \"linkerror_study_credits_held\": " << link_error.study_credits_held << ",\n";
    file << "  \"linkerror_credit_reinit\": " << (link_error.study_credit_reinit ? "true" : "false") << ",\n";
    file << "  \"recovery_view_is_systemc_flush\": false,\n";
    file << "  \"retrain_retry_flits_kept\": " << retrain.retry_flits << ",\n";
    file << "  \"minimum_residency_is_maximum_completion_bound\": "
         << (timing.minimum_residency_is_maximum_completion_bound ? "true" : "false") << ",\n";
    file << "  \"wdt01_span_is_logical_operation\": " << (timing.wdt01_span_is_logical_operation ? "true" : "false")
         << ",\n";
    file << "  \"target_okay_knowledge\": \"" << knowledge_name(effect_knowledge(kOkay, Origin::Target)) << "\",\n";
    file << "  \"target_okay_basis\": \"" << effect_knowledge_basis(kOkay, Origin::Target) << "\",\n";
    file << "  \"target_okay_is_exactly_once\": false,\n";
    file << "  \"okay_assumption_recorded\": " << (okay_assumption ? "true" : "false") << "\n";
    file << "}\n";
  }

  if (fails) {
    std::cerr << fails << " review probe failure(s)\n";
    return 1;
  }
  std::cout << "v05 review probes passed\n";
  return 0;
}
