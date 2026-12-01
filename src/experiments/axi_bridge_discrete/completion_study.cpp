#include "axi_bridge/completion.hpp"
#include "experiments/axi_bridge_discrete/study_profiles.hpp"

#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace {

int fails = 0;
struct Scenario {
  std::string name;
  bool pass = false;
  std::string fields;
};
std::vector<Scenario> scenarios;

void expect(bool cond, const char* text, int line) {
  if (!cond) {
    std::cerr << "FAIL " << line << " " << text << "\n";
    ++fails;
  }
}

#define EXPECT(c) expect((c), #c, __LINE__)

void keep(const std::string& name, bool pass, const std::string& fields) {
  scenarios.push_back(Scenario{name, pass, fields});
  if (!pass) {
    std::cerr << "FAIL scenario " << name << "\n";
    ++fails;
  }
}

int count_ev(const ucie::axi_bridge::Txn& txn, ucie::axi_bridge::Ev ev) {
  int n = 0;
  for (auto item : txn.log)
    if (item == ev) ++n;
  return n;
}

bool before(const ucie::axi_bridge::Txn& txn, ucie::axi_bridge::Ev earlier, ucie::axi_bridge::Ev later) {
  int at_early = -1;
  int at_late = -1;
  for (int i = 0; i < static_cast<int>(txn.log.size()); ++i) {
    if (txn.log[static_cast<std::size_t>(i)] == earlier && at_early < 0) at_early = i;
    if (txn.log[static_cast<std::size_t>(i)] == later && at_late < 0) at_late = i;
  }
  return at_early >= 0 && at_late > at_early;
}

void poison_bytes(ucie::axi_bridge::BurstSpec& spec, std::uint64_t lo, std::uint64_t hi, bool poison) {
  for (std::uint64_t address = lo; address <= hi; ++address) {
    ucie::axi_bridge::ByteOverride byte;
    byte.address = address;
    byte.data = static_cast<std::uint8_t>(address & 0xffu);
    byte.strobe = true;
    byte.poison = poison;
    spec.overrides.push_back(byte);
  }
}

void test_poison_and_replay() {
  using namespace ucie::axi_bridge;
  auto agreed = spec_beats(Channel::W, 0, 3, 1, 1);
  poison_bytes(agreed, 0, 7, true);
  const auto mapped = map_burst(agreed);
  const auto report = classify_poison(mapped);
  const auto encoded = encode_packet(agreed, 236);
  const auto trip = transport_roundtrip(agreed, 6, "zero");
  bool one = report.encode_allowed && report.granules.size() == 1 &&
             report.granules[0].decision == PoisonDecision::Aggregated && report.granules[0].value == 1 &&
             !report.or_reduced && encoded.ok && encoded.poison.size() == 1 && encoded.poison[0] == 1 && trip.ok &&
             trip.decoded.linear.size() == 8;
  bool decoded_bits = trip.ok;
  if (decoded_bits) {
    for (const auto& byte : trip.decoded.linear) decoded_bits = decoded_bits && byte.poison;
  }
  keep("poison_replicated_agreement_on_wire", one && decoded_bits && !report.transport_entered,
       std::string("\"decision\": \"aggregated_replicated_bit\", \"poison_bytes\": 1, \"path\": "
                   "\"encode_place_account_decode\", \"or_reduced\": false, \"decoded_poison_bits\": 8"));

  auto mixed = spec_beats(Channel::W, 0, 3, 1, 1);
  poison_bytes(mixed, 0, 0, true);
  poison_bytes(mixed, 1, 1, false);
  const auto mixed_map = map_burst(mixed);
  const auto mixed_report = classify_poison(mixed_map);
  const auto mixed_enc = encode_packet(mixed, 236);
  bool within = mixed_map.ok && !mixed_report.encode_allowed &&
                mixed_report.granules[0].decision == PoisonDecision::RejectedWithinBeat && !mixed_enc.ok &&
                mixed_enc.reason == "inconsistent_user_bits" && mixed_enc.fragments_on_wire.empty() &&
                !mixed_report.or_reduced;
  const std::uint8_t bits[8] = {1, 0, 0, 0, 0, 0, 0, 0};
  keep("poison_within_beat_rejected", within && or_user_bits(bits, 8) == 1,
       "\"decision\": \"rejected_within_beat\", \"transport_entered\": false, \"or_reduced\": false, "
       "\"or_helper_unused\": true");

  auto cross = spec_beats(Channel::W, 0, 0, 8, 1);
  poison_bytes(cross, 7, 7, true);
  const auto cross_map = map_burst(cross);
  const auto cross_report = classify_poison(cross_map);
  const auto cross_enc = encode_packet(cross, 236);
  EncodedPacket unused;
  const auto bypass = consume(cross_map, unused, ConsumeMode::EagerBeat, PoisonReaction::MaskAndSlverr,
                              TargetContract::ProjectWstrbZeroNoWrite);
  bool cross_ok = cross_map.ok && !cross_report.encode_allowed &&
                  cross_report.granules[0].decision == PoisonDecision::RejectedAcrossBeats && !cross_enc.ok &&
                  cross_enc.fragments_on_wire.empty() && bypass.ok && bypass.writes > 0;
  keep("poison_across_beats_rejected", cross_ok,
       std::string("\"decision\": \"rejected_across_beats\", \"transport_entered\": false, \"source_bypass_writes\": ") +
           std::to_string(bypass.writes) +
           ", \"source_bypass_attributed_to_ucie\": false, \"path\": \"source_map_not_transport\"");

  auto same = spec_beats(Channel::W, 0, 0, 8, 1);
  poison_bytes(same, 0, 7, true);
  const auto same_report = classify_poison(map_burst(same));
  const auto same_trip = transport_roundtrip(same, 6, "zero");
  bool collapsed = same_report.encode_allowed && same_report.granules.size() == 1 &&
                   same_report.granules[0].beats == 8 && same_report.granules[0].value == 1 && same_trip.ok &&
                   same_trip.encoded.poison.size() == 1;
  keep("poison_across_beats_aggregated_on_wire", collapsed,
       "\"decision\": \"aggregated_replicated_bit\", \"beats\": 8, \"poison_bytes\": 1, \"path\": "
       "\"encode_place_account_decode\"");

  const auto late = late_poison_on_wire(6, "zero");
  keep("late_poison_uses_wire_decode", late.ok,
       std::string("\"path\": \"") + late.path + "\", \"fragments\": " + std::to_string(late.fragments) +
           ", \"poison_tail_deferred\": " + (late.poison_tail_deferred ? "true" : "false") +
           ", \"unflipped_writes\": " + std::to_string(late.unflipped_writes) + ", \"flipped_writes\": " +
           std::to_string(late.flipped_writes) + ", \"withheld_writes\": " +
           std::to_string(late.fragment0_withheld_writes) + ", \"source_poison_consulted\": false, \"waited\": false, "
           "\"reason\": \"" + late.reason + "\"");

  const auto kinds = redelivery_cases();
  bool kinds_ok = kinds.size() == 4 && std::string(kinds[0].kind) == "ucie_transport_replay" &&
                  kinds[0].target_writes == 1 && kinds[0].attributed_to_ucie && kinds[0].suppression_implemented &&
                  std::string(kinds[1].kind) == "bridge_redelivery" && !kinds[1].suppression_implemented &&
                  !kinds[1].attributed_to_ucie && kinds[1].target_writes == 2 &&
                  std::string(kinds[1].coverage) == "bridge_redelivery_suppression_unimplemented" &&
                  std::string(kinds[2].kind) == "software_reissue" && kinds[2].new_software_issue &&
                  !kinds[2].attributed_to_ucie && std::string(kinds[3].kind) == "direct_sink_reinjection" &&
                  kinds[3].sink_reinjection && !kinds[3].attributed_to_ucie && kinds[3].target_writes == 2;
  keep("replay_kinds_separated", kinds_ok,
       "\"ucie_replay_writes\": 1, \"bridge_redelivery_writes\": 2, \"software_reissue_writes\": 2, "
       "\"sink_reinjection_writes\": 2, \"sink_attributed_to_ucie\": false, "
       "\"bridge_suppression\": \"coverage_gap\"");

  const auto slice = slice_generation_regression();
  keep("delivered_slices_generation_regression",
       slice.same_generation_replay_suppressed && slice.new_generation_allowed && slice.defect_key_suppresses_retry &&
           slice.flush_clears_production_key && !slice.hardware_guarantee,
       "\"same_generation_suppressed\": true, \"new_generation_allowed\": true, "
       "\"defect_key_suppresses_legitimate_retry\": true, \"hardware_guarantee\": false");
}

void test_encoding_and_labels() {
  using namespace ucie::axi_bridge;
  const auto rows = axi_bridge_study::p4_capacities();
  EXPECT(rows.size() == 3);
  const auto& zero = rows[0];
  bool historical = zero.p2_write == 174 && zero.p3_write == 174 && zero.p3_read == 192 && zero.write_unchanged &&
                    zero.read_smaller && zero.profile == "v05_format6_zero_optional";
  bool others = rows[1].write_unchanged && rows[1].read_smaller && rows[2].write_unchanged && rows[2].read_smaller;
  std::ostringstream fields;
  fields << "\"rows\": [";
  for (std::size_t i = 0; i < rows.size(); ++i) {
    if (i) fields << ", ";
    fields << "{\"profile\": \"" << rows[i].profile << "\", \"p2_write\": " << rows[i].p2_write
           << ", \"p3_write\": " << rows[i].p3_write << ", \"p4_write\": " << rows[i].p4_write
           << ", \"p3_read\": " << rows[i].p3_read << ", \"p4_read\": " << rows[i].p4_read
           << ", \"p3_read_first_half\": " << rows[i].p3_read_first_half
           << ", \"p4_read_first_half\": " << rows[i].p4_read_first_half << "}";
  }
  fields << "]";
  keep("p4_per_beat_rresp_capacity", historical && others, fields.str());

  const auto round = p4_read_roundtrip(6, "zero");
  keep("p4_read_roundtrip", round.ok,
       std::string("\"p3_record\": ") + std::to_string(round.p3_record_bytes) + ", \"p4_record\": " +
           std::to_string(round.p4_record_bytes) + ", \"beat_resp_bytes\": " +
           std::to_string(round.beat_resp_bytes) + ", \"p3_rejects_tail\": " +
           (round.p3_rejects_tail ? "true" : "false") + ", \"prefix_distinct\": " +
           (round.prefix_packet_resp_distinct ? "true" : "false") + ", \"fragments_over_max\": " +
           std::to_string(round.fragments_over_max) + ", \"reason\": \"" + round.reason + "\"");

  const auto internal = internal_stream_label();
  const auto direct = direct_fdi_label();
  keep("amba_axi_stream_versus_ucie_streaming",
       internal.amba_axi_stream && !direct.amba_axi_stream && internal.has_stream_signals &&
           !direct.has_stream_signals && std::string(internal.fdi_protocol) == "UCIe Streaming" &&
           std::string(direct.fdi_protocol) == "UCIe Streaming" &&
           std::string(internal.attachment) == "internal_amba_axi_stream" &&
           std::string(direct.attachment) == "ucie_streaming_over_fdi",
       "\"internal\": \"AMBA AXI-Stream\", \"fdi\": \"UCIe Streaming\", \"same_interface\": false");
}

void test_completion() {
  using namespace ucie::axi_bridge;
  Bridge write;
  const int w = write.add_write(4, 4, 1000);
  EXPECT(write.address(w, true, true));
  EXPECT(write.write_beat(w, true, true, false, false));
  EXPECT(!write.offer_target(w, 0, 1, 0));
  EXPECT(log_has(*write.get(w), Ev::PrematureRefused));
  EXPECT(!log_has(*write.get(w), Ev::BHandshake));
  EXPECT(write.begin_local_abort(w));
  EXPECT(!write.get(w)->response_valid);
  EXPECT(log_has(*write.get(w), Ev::PoisonWaitAbandoned));
  EXPECT(write.write_beat(w, true, true, false, true));
  EXPECT(write.write_beat(w, true, true, false, true));
  EXPECT(write.write_beat(w, true, true, true, true));
  EXPECT(write.get(w)->response_valid);
  EXPECT(before(*write.get(w), Ev::PrematureRefused, Ev::BValid));
  EXPECT(!write.handshake_response(w, false));
  EXPECT(!write.get(w)->protocol_complete);
  EXPECT(write.handshake_response(w, true));
  const Outcome wr = outcome_of(*write.get(w));
  bool write_ok = wr.local_protocol == "SLVERR" && wr.observer_knowledge == "INDETERMINATE" &&
                  wr.target_bytes == 1 && wr.target_effect == "BYTES_WRITTEN" && handshake_proven(*write.get(w), true) &&
                  count_ev(*write.get(w), Ev::BHandshake) == 1 && count_ev(*write.get(w), Ev::DrainAccept) == 3 &&
                  !write.get(w)->internal_deadlock;
  keep("write_drain_then_slverr", write_ok,
       "\"local_protocol\": \"SLVERR\", \"target_effect\": \"BYTES_WRITTEN\", \"target_bytes\": 1, "
       "\"observer_knowledge\": \"INDETERMINATE\", \"policy\": \"discard_then_slverr\", \"premature_bvalid\": false");

  Bridge read;
  const int r = read.add_read(9, 4, 1000);
  std::vector<BeatRec> beats(4);
  beats[0].rresp = 0;
  beats[0].data_valid = true;
  beats[0].data = 0x11;
  read.load_read(r, beats, 1);
  EXPECT(read.begin_local_abort(r));
  EXPECT(read.get(r)->read_beats[0].data == 0x11);
  EXPECT(read.get(r)->read_beats[0].rresp == 0);
  EXPECT(!read.handshake_response(r, false));
  EXPECT(!read.get(r)->protocol_complete);
  EXPECT(!log_has(*read.get(r), Ev::RLast));
  EXPECT(read.handshake_response(r, true));
  EXPECT(read.handshake_response(r, true));
  EXPECT(read.handshake_response(r, true));
  const auto& done = *read.get(r);
  bool read_ok = done.protocol_complete && done.read_beats[0].data == 0x11 && done.read_beats[0].rresp == 0 &&
                 done.read_beats[0].data_valid && done.read_beats[1].rresp == 2 && !done.read_beats[1].data_valid &&
                 done.read_beats[3].rresp == 2 && done.read_beats[3].rlast && log_has(done, Ev::RLast) &&
                 outcome_of(done).local_protocol == "SLVERR" && outcome_of(done).observer_knowledge == "INDETERMINATE" &&
                 handshake_proven(done, false);
  keep("read_remaining_beats_preserve_prefix", read_ok,
       "\"preserved_rresp\": 0, \"preserved_data\": 17, \"remaining_rresp\": 2, \"rlast_on_final\": true, "
       "\"ready_low_held\": true, \"local_protocol\": \"SLVERR\", \"observer_knowledge\": \"INDETERMINATE\"");

  Bridge order;
  const int older = order.add_write(7, 1, 1000);
  const int newer = order.add_write(7, 1, 10);
  order.address(older, true, true);
  order.address(newer, true, true);
  order.write_beat(older, true, true, true, false);
  order.write_beat(newer, true, true, true, false);
  order.now = 10;
  order.tick_watchdog();
  EXPECT(log_has(*order.get(newer), Ev::TimerFire));
  EXPECT(log_has(*order.get(newer), Ev::ResponseHeldForOrder));
  EXPECT(!order.get(newer)->response_valid);
  EXPECT(!log_has(*order.get(older), Ev::TimerFire));
  EXPECT(order.offer_target(older, 0, 1, 5));
  EXPECT(order.handshake_response(older, true));
  EXPECT(order.get(newer)->response_valid);
  EXPECT(before(*order.get(newer), Ev::ResponseHeldForOrder, Ev::BValid));
  EXPECT(outcome_of(*order.get(older)).local_protocol == "OKAY");
  EXPECT(!order.get(newer)->protocol_complete);
  const int other = order.add_write(8, 1, 10);
  order.address(other, true, true);
  order.write_beat(other, true, true, true, false);
  order.now = 20;
  order.tick_watchdog();
  EXPECT(order.get(other)->response_valid);
  EXPECT(order.handshake_response(other, true));
  EXPECT(order.get(other)->protocol_complete);
  EXPECT(!order.get(newer)->protocol_complete);
  bool order_ok = outcome_of(*order.get(other)).local_protocol == "SLVERR" &&
                  order.get(other)->axi_id != order.get(older)->axi_id;
  keep("same_id_order_without_global_serialization", order_ok && order.get(newer)->response_valid,
       "\"older_completed_first\": true, \"newer_held\": true, \"other_id_completed_while_same_id_pending\": true, "
       "\"global_serialization\": false");

  Bridge cross;
  const int wrid = cross.add_write(7, 1, 100000);
  const int rdid = cross.add_read(7, 1, 100000);
  cross.address(wrid, true, true);
  cross.address(rdid, true, true);
  cross.write_beat(wrid, true, true, true, false);
  std::vector<BeatRec> one(1);
  one[0].rresp = 0;
  one[0].data_valid = true;
  one[0].rlast = true;
  cross.load_read(rdid, one, 0);
  EXPECT(cross.offer_target(rdid, 0, 0, 1));
  EXPECT(cross.handshake_response(rdid, true));
  EXPECT(cross.get(rdid)->protocol_complete);
  EXPECT(!cross.get(wrid)->protocol_complete);
  keep("read_not_ordered_with_write_of_same_id", cross.get(rdid)->protocol_complete && !log_has(*cross.get(wrid), Ev::BHandshake),
       "\"same_id\": 7, \"read_complete\": true, \"write_complete\": false");

  Bridge many;
  const int first = many.add_write(3, 1, 20);
  const int second = many.add_write(3, 1, 20);
  many.address(first, true, true);
  many.address(second, true, true);
  many.write_beat(first, true, true, true, false);
  many.write_beat(second, true, true, true, false);
  many.now = 20;
  many.tick_watchdog();
  EXPECT(many.get(first)->response_valid);
  EXPECT(!many.get(second)->response_valid);
  EXPECT(many.handshake_response(first, true));
  EXPECT(many.get(second)->response_valid);
  EXPECT(many.handshake_response(second, true));
  keep("multiple_same_id_timeouts", many.get(first)->protocol_complete && many.get(second)->protocol_complete &&
                                        count_ev(*many.get(first), Ev::BHandshake) == 1 &&
                                        count_ev(*many.get(second), Ev::BHandshake) == 1,
       "\"order\": \"acceptance\", \"both_slverr\": true");
}

void test_watchdog_and_identity() {
  using namespace ucie::axi_bridge;
  Bridge before;
  const int b = before.add_write(1, 1, 100);
  before.address(b, true, true);
  before.write_beat(b, true, true, true, false);
  before.now = 99;
  before.tick_watchdog();
  EXPECT(!log_has(*before.get(b), Ev::TimerFire));
  EXPECT(before.offer_target(b, 0, 1, 90));
  EXPECT(before.handshake_response(b, true));
  const bool before_ok = outcome_of(*before.get(b)).local_protocol == "OKAY" &&
                         outcome_of(*before.get(b)).commit_relation == "before";

  Bridge at_resp;
  const int a = at_resp.add_write(1, 1, 100);
  at_resp.address(a, true, true);
  at_resp.write_beat(a, true, true, true, false);
  at_resp.now = 100;
  EXPECT(at_resp.offer_target(a, 0, 1, 100));
  at_resp.tick_watchdog();
  EXPECT(log_has(*at_resp.get(a), Ev::TimerSuppressed));
  EXPECT(!log_has(*at_resp.get(a), Ev::TimerFire));
  EXPECT(at_resp.handshake_response(a, true));
  const bool at_ok = outcome_of(*at_resp.get(a)).local_protocol == "OKAY" &&
                     outcome_of(*at_resp.get(a)).commit_relation == "at" &&
                     count_ev(*at_resp.get(a), Ev::BHandshake) == 1;

  Bridge at_timer;
  const int t = at_timer.add_write(1, 1, 100);
  at_timer.address(t, true, true);
  at_timer.write_beat(t, true, true, true, false);
  at_timer.now = 100;
  at_timer.tick_watchdog();
  EXPECT(log_has(*at_timer.get(t), Ev::TimerFire));
  EXPECT(!at_timer.offer_target(t, 0, 1, 100));
  EXPECT(log_has(*at_timer.get(t), Ev::LateDiscard));
  EXPECT(at_timer.handshake_response(t, true));
  const bool timer_ok = outcome_of(*at_timer.get(t)).local_protocol == "SLVERR" &&
                        outcome_of(*at_timer.get(t)).observer_knowledge == "INDETERMINATE";

  Bridge after;
  const int f = after.add_write(1, 1, 100);
  after.address(f, true, true);
  after.write_beat(f, true, true, true, false);
  after.now = 101;
  after.tick_watchdog();
  EXPECT(after.handshake_response(f, true));
  after.txns[static_cast<std::size_t>(f)].commit_ns = 150;
  after.txns[static_cast<std::size_t>(f)].target_bytes = 1;
  const Outcome late_commit = outcome_of(*after.get(f));
  const bool after_ok = late_commit.local_protocol == "SLVERR" && late_commit.commit_relation == "after" &&
                        late_commit.observer_knowledge == "INDETERMINATE" && late_commit.target_bytes == 1;
  keep("response_before_at_after_timeout", before_ok && at_ok && timer_ok && after_ok,
       "\"before\": \"OKAY\", \"at_response_available\": \"OKAY\", \"at_timer_first\": \"SLVERR\", "
       "\"after\": \"SLVERR\", \"late_commit_knowledge\": \"INDETERMINATE\"");

  Bridge held;
  const int h = held.add_write(1, 1, 50);
  held.address(h, true, true);
  held.write_beat(h, true, true, true, false);
  EXPECT(held.offer_target(h, 2, 1, 1));
  EXPECT(!held.handshake_response(h, false));
  held.now = 50;
  held.tick_watchdog();
  EXPECT(log_has(*held.get(h), Ev::TimerSuppressed));
  EXPECT(count_ev(*held.get(h), Ev::BValid) == 1);
  held.txn(h)->stop_mode = "response_handshake";
  held.tick_watchdog();
  EXPECT(log_has(*held.get(h), Ev::SecondResponseRejected));
  EXPECT(count_ev(*held.get(h), Ev::BValid) == 1);
  EXPECT(held.handshake_response(h, true));
  keep("backpressure_does_not_mint_a_second_response",
       count_ev(*held.get(h), Ev::BHandshake) == 1 && outcome_of(*held.get(h)).local_protocol == "SLVERR",
       "\"stop_selected\": \"response_available\", \"alternative\": \"response_handshake\", "
       "\"second_response\": false");

  Bridge stall;
  const int s = stall.add_write(1, 2, 30);
  stall.address(s, true, true);
  stall.now = 30;
  stall.tick_watchdog();
  EXPECT(stall.get(s)->terminal == Terminal::UnresolvedMasterData);
  EXPECT(!stall.get(s)->response_valid);
  EXPECT(!stall.wdt_mst_implemented);
  stall.write_beat(s, true, true, false, false);
  stall.write_beat(s, true, true, true, false);
  EXPECT(stall.get(s)->response_valid);
  EXPECT(stall.handshake_response(s, true));
  const bool stall_ok = outcome_of(*stall.get(s)).local_protocol == "SLVERR" && stall.get(s)->target_bytes == 2;

  Bridge missing;
  const int m = missing.add_write(1, 2, 30);
  missing.address(m, true, true);
  missing.write_beat(m, true, true, false, false);
  missing.write_beat(m, true, true, false, false);
  missing.now = 30;
  missing.tick_watchdog();
  const bool missing_ok = missing.get(m)->terminal == Terminal::UnresolvedMasterWlast &&
                          !missing.get(m)->response_valid && !missing.get(m)->protocol_complete &&
                          !missing.wdt_mst_implemented && missing.get(m)->assumption_violated &&
                          !missing.get(m)->internal_deadlock;
  keep("wlast_and_outstanding_beats", stall_ok && missing_ok,
       "\"withheld_until_final_data\": true, \"missing_wlast\": \"UnresolvedMasterWlast\", "
       "\"wdt_mst_timeout\": \"unimplemented\", \"internal_deadlock\": false");

  const auto watch = compare_watchdog();
  keep("watchdog_settings_not_silently_aligned",
       watch.proposed_ns == 1000000 && watch.replay_timeout_ns == 1500 && watch.retrain_model_ns == 5000 &&
           watch.linkerror_residency_ns == 16000000 && watch.proposed_exceeds_replay &&
           watch.proposed_exceeds_retrain_model && !watch.proposed_exceeds_linkerror_residency &&
           !watch.twice_exceeds_linkerror_residency && watch.after_residency_exceeds &&
           !watch.proposed_value_changed && !watch.residency_changed &&
           watch.fires_during_residency_if_timer_keeps_running &&
           std::string(watch.clock_cycles) == "unresolved_no_system_clock",
       "\"proposed_ns\": 1000000, \"replay_timeout_ns\": 1500, \"replay_limit_span_ns\": 4500, "
       "\"retrain_model_ns\": 5000, \"linkerror_residency_ns\": 16000000, \"alt_twice_ns\": 2000000, "
       "\"alt_after_residency_ns\": 17000000, \"proposed_changed\": false, \"residency_changed\": false");

  const auto id = match_late_after_reuse();
  Bridge reuse;
  const int u = reuse.add_write(7, 1, 1000);
  reuse.address(u, true, true);
  reuse.write_beat(u, true, true, true, false);
  EXPECT(reuse.offer_target(u, 0, 1, 1));
  EXPECT(reuse.handshake_response(u, true));
  const int resp_before = reuse.get(u)->resp;
  EXPECT(!reuse.offer_target(u, 2, 0, 2));
  EXPECT(log_has(*reuse.get(u), Ev::LateDiscard));
  EXPECT(reuse.get(u)->resp == resp_before);
  keep("late_response_after_id_reuse",
       id.id_only_accepts && !id.generation_accepts && !id.applied_to_new && !id.hardware_guarantee &&
           id.knowledge_if_id_only == Knowledge::SureEffect && id.knowledge_if_generation == Knowledge::None &&
           reuse.get(u)->generation == 2,
       "\"id_only_would_accept\": true, \"generation_accepts\": false, \"applied_to_new\": false, "
       "\"hardware_guarantee\": false, \"id_only_knowledge_if_applied\": \"SURE_EFFECT\"");

  const auto progress = progress_split();
  keep("progress_assumptions",
       progress.completed_when_master_progresses && progress.unresolved_when_data_never_arrives &&
           progress.unresolved_when_ready_never_rises && !progress.internal_deadlock_when_progress_holds &&
           !progress.poison_wait_used && progress.negative_control_would_deadlock,
       "\"completed_with_progress\": true, \"unresolved_without_data\": true, \"unresolved_without_ready\": true, "
       "\"internal_deadlock\": false, \"poison_wait_used\": false");
}

void test_store_forward_and_sticky_offer() {
  using namespace ucie::axi_bridge;
  Bridge missing;
  const int m = missing.add_write(1, 1, 1000);
  EXPECT(missing.address(m, true, true));
  EXPECT(missing.write_beat(m, true, true, false, false));
  EXPECT(missing.get(m)->data_accepted == 1 && !missing.get(m)->wlast_seen && !missing.get(m)->final_data);
  EXPECT(!missing.offer_target(m, 0, 1, 10));
  EXPECT(log_has(*missing.get(m), Ev::PrematureRefused));
  EXPECT(missing.conclude_stalled_master(m));
  EXPECT(missing.get(m)->terminal == Terminal::UnresolvedMasterWlast);
  EXPECT(missing.get(m)->assumption_violated && !missing.get(m)->internal_deadlock);

  Bridge low;
  const int held = low.add_write(2, 1, 1000);
  EXPECT(low.address(held, true, true));
  EXPECT(!low.write_beat(held, true, false, true, false));
  EXPECT(log_has(*low.get(held), Ev::WValid));
  EXPECT(!log_has(*low.get(held), Ev::WHandshake) && !log_has(*low.get(held), Ev::WLast));
  EXPECT(low.get(held)->data_accepted == 0 && !low.get(held)->final_data);

  Bridge offer;
  const int o = offer.add_write(3, 1, 100);
  EXPECT(offer.address(o, true, true));
  EXPECT(offer.write_beat(o, true, true, true, false));
  EXPECT(offer.get(o)->final_data);
  EXPECT(offer.offer_target(o, 0, 1, 10));
  EXPECT(offer.get(o)->resp == 0 && offer.get(o)->response_valid && offer.get(o)->origin == Origin::Target);
  EXPECT(!offer.offer_target(o, 2, 1, 20));
  EXPECT(log_has(*offer.get(o), Ev::SecondResponseRejected));
  EXPECT(offer.get(o)->resp == 0 && offer.get(o)->origin == Origin::Target);
  offer.now = 1000;
  offer.tick_watchdog();
  EXPECT(offer.get(o)->resp == 0 && offer.get(o)->origin == Origin::Target);
  EXPECT(log_has(*offer.get(o), Ev::TimerSuppressed) && !log_has(*offer.get(o), Ev::TimerFire));

  const bool pass = missing.get(m)->terminal == Terminal::UnresolvedMasterWlast &&
                    !missing.get(m)->internal_deadlock && low.get(held)->data_accepted == 0 &&
                    offer.get(o)->resp == 0 && !log_has(*offer.get(o), Ev::TimerFire);
  keep("store_forward_and_sticky_offer", pass,
       "\"missing_wlast_terminal\": \"UnresolvedMasterWlast\", \"wready_low_accepted\": 0, "
       "\"second_offer_kept\": 0, \"watchdog_replaced_offer\": false");
}

void test_recovery() {
  using namespace ucie::axi_bridge;
  Occupied occupied;
  occupied.retry_flits = 5;
  occupied.reassembly_bytes = 40;
  occupied.duplicate_entries = 3;
  occupied.study_credits_held = 2;
  occupied.retimer_present = false;
  occupied.target_bytes = 4;
  occupied.queued_okay = true;
  const auto retrain = recover("Retrain", occupied);
  const auto reset = recover("LinkReset", occupied);
  const auto error = recover("LinkError", occupied);
  bool distinct = retrain.retry_flits == 5 && reset.retry_flits == 0 && error.retry_flits == 0 &&
                  retrain.reassembly_bytes == 40 && retrain.duplicate_entries == 3 &&
                  retrain.study_credits_held == 2 && reset.study_credits_held == 2 && error.study_credits_held == 2 &&
                  !retrain.local_slverr && reset.local_slverr && error.local_slverr && retrain.residency_ns == 0 &&
                  error.residency_ns == kLinkErrorResidencyNs &&
                  reset.reassembly_bytes == 0 && error.reassembly_bytes == 0 && retrain.duplicate_entries == 3 &&
                  reset.duplicate_entries == 0 && error.duplicate_entries == 0 && !retrain.study_credit_reinit &&
                  !reset.study_credit_reinit && !error.study_credit_reinit && !retrain.retimer_credit_reset &&
                  retrain.fdi_protocol_retrain_requests == 0 && error.fdi_protocol_retrain_requests == 0 &&
                  retrain.target_bytes_preserved == 4 && error.target_bytes_preserved == 4 &&
                  retrain.observer_knowledge == "NONE" && error.observer_knowledge == "INDETERMINATE" &&
                  error.local_protocol == "SLVERR" && !error.waited_for_poison && !error.queued_okay_delivered &&
                  std::string(retrain.retry_basis) != std::string(error.retry_basis) &&
                  std::string(reset.retry_basis) != std::string(error.retry_basis) &&
                  !retrain.sequence_zeroed && reset.sequence_zeroed && error.sequence_zeroed;
  keep("recovery_preserves_different_state", distinct,
       std::string("\"occupied_retry_flits\": 5, \"retrain_retry_flits\": ") + std::to_string(retrain.retry_flits) +
           ", \"reset_retry_flits\": 0, \"linkerror_retry_flits\": 0, \"linkerror_residency_ns\": " +
           std::to_string(error.residency_ns) + ", \"retrain_local_slverr\": false, \"linkerror_local_protocol\": "
           "\"SLVERR\", \"linkerror_knowledge\": \"INDETERMINATE\", \"study_credit_reinit\": false, "
           "\"fdi_retrain_requests\": 0, \"queued_okay_delivered\": false");

  const auto plain = cancel_unapplied_half();
  const auto applied = cancel_applied_half();
  keep("pl_flit_cancel_lifecycle",
       plain.cancel && plain.consume_count == 1 && !plain.replay_consumed_again && plain.effect_count == 0 &&
           !plain.half_timing_executed && applied.effect_count == 1 && !applied.replay_consumed_again &&
           !applied.half_timing_executed,
       "\"unapplied_effects\": 0, \"applied_effects_remain\": 1, \"replay_consumed_again\": false, "
       "\"half_timing_executed\": false");

  const auto hooks = phase5_hooks();
  keep("phase5_hooks",
       std::string(hooks.write_abort) == kWriteAbort && !hooks.decerr_implemented && !hooks.global_id_serialization &&
           std::string(hooks.effect_on_slverr) == "INDETERMINATE" &&
           std::string(hooks.wdt_mst_timeout) == "unresolved.WDT_MST_TIMEOUT",
       std::string("\"write_abort\": \"") + hooks.write_abort + "\", \"terminals\": \"" + hooks.terminals +
           "\", \"ordering\": \"" + hooks.ordering + "\", \"decerr\": false, \"effect_on_slverr\": \"INDETERMINATE\"");
}

}  // namespace

// @test-ids: TEST_AXI_BRIDGE_COMPLETION_STUDY
int main(int argc, char** argv) {
  std::string out;
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "--out" && i + 1 < argc) out = argv[++i];
  }
  test_poison_and_replay();
  test_encoding_and_labels();
  test_completion();
  test_watchdog_and_identity();
  test_store_forward_and_sticky_offer();
  test_recovery();
  if (!out.empty()) {
    std::ofstream file(out + "/summary.json");
    file << "{\n  \"profile\": \"v05_str_experimental\",\n  \"encoding\": \"v05_str_record_p4\",\n";
    file << "  \"preserves\": [\"v05_axi4_mm_record_p2\", \"v05_str_record_p3\"],\n";
    file << "  \"fails\": " << fails << ",\n  \"scenarios\": [\n";
    for (std::size_t i = 0; i < scenarios.size(); ++i) {
      const auto& scenario = scenarios[i];
      file << "    {\"name\": \"" << scenario.name << "\", \"pass\": " << (scenario.pass ? "true" : "false");
      if (!scenario.fields.empty()) file << ", " << scenario.fields;
      file << "}" << (i + 1 == scenarios.size() ? "\n" : ",\n");
    }
    file << "  ]\n}\n";
  }
  if (fails) {
    std::cerr << fails << " failure(s)\n";
    return 1;
  }
  std::cout << "v05 error tests passed (" << scenarios.size() << " scenarios)\n";
  return 0;
}
