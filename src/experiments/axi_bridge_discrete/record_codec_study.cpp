#include "ucie/flit_format.hpp"
#include "axi_bridge/record_codec.hpp"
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

std::string jesc(const std::string& text) {
  std::string out;
  for (char ch : text) {
    if (ch == '\\' || ch == '"') out.push_back('\\');
    out.push_back(ch);
  }
  return out;
}

void poison_all(ucie::axi_bridge::BurstSpec& spec, std::uint64_t lo, std::uint64_t hi, bool strobe, bool poison) {
  for (std::uint64_t address = lo; address <= hi; ++address) {
    ucie::axi_bridge::ByteOverride byte;
    byte.address = address;
    byte.data = static_cast<std::uint8_t>(address & 0xffu);
    byte.strobe = strobe;
    byte.poison = poison;
    spec.overrides.push_back(byte);
  }
}

int kept(const ucie::axi_bridge::StreamBeat& beat) {
  int n = 0;
  for (auto bit : beat.tkeep) n += bit ? 1 : 0;
  return n;
}

std::string kept_seq(const std::vector<ucie::axi_bridge::StreamBeat>& beats) {
  std::ostringstream out;
  for (const auto& beat : beats) {
    for (std::size_t i = 0; i < beat.tkeep.size(); ++i) {
      if (!beat.tkeep[i]) continue;
      out << int(beat.tdata[i]) << ":" << int(beat.tstrb[i]) << ":" << int(beat.tuser[i]) << ";";
    }
    if (beat.tlast) out << "|";
  }
  return out.str();
}

bool memory_has(const std::map<std::uint64_t, std::uint8_t>& memory, std::uint64_t address) {
  return memory.find(address) != memory.end();
}

void test_mapping_and_roundtrip() {
  using namespace ucie::axi_bridge;
  EXPECT(axi5_poison_width(kDataWidthBits) == kAxi5PoisonBits);
  EXPECT(kAxi5PoisonBits == 8);
  EXPECT(kTuserBits == 64);
  const std::uint8_t mixed[8] = {1, 0, 0, 0, 0, 0, 0, 0};
  EXPECT(or_user_bits(mixed, 8) == 1);

  auto spec = spec_beats(Channel::W, 0, 0, 8, 3);
  poison_all(spec, 0, 7, true, true);
  const auto trip = transport_roundtrip(spec, 6, "zero");
  int user_ones = 0;
  int kept_bytes = 0;
  if (trip.ok) {
    for (const auto& beat : trip.decoded.beats) {
      for (std::size_t lane = 0; lane < beat.tkeep.size(); ++lane) {
        if (!beat.tkeep[lane]) continue;
        ++kept_bytes;
        if (beat.tuser[lane]) ++user_ones;
        if (beat.tkeep[lane] == 0 && beat.tuser[lane] != 0) user_ones = -100;
      }
    }
  }
  bool bits = trip.ok && trip.encoded.poison.size() == 1 && trip.encoded.poison[0] == 1 && user_ones == 8 &&
              kept_bytes == 8;
  EXPECT(bits);
  EXPECT(trip.encoded.poison[0] != 0x80);
  EXPECT(trip.encoded.size_matches_p2);
  EXPECT(!trip.half_executed);
  EXPECT(trip.half_effect_status == "unresolved_cancel_lifecycle");
  EXPECT(trip.fdi_duration_status == "unresolved_no_clock_no_handshake");
  EXPECT(trip.fdi_retrain_requests == 0);
  EXPECT(!trip.end_to_end_from_link);
  EXPECT(trip.full_link_ps == 4000);
  EXPECT(trip.optional_ignored == 14);
  keep("each_user_bit_roundtrip", bits && trip.encoded.poison[0] == 1,
       std::string("\"poison_byte\": ") + std::to_string(trip.encoded.poison[0]) +
           ", \"user_bits\": 8, \"axi5_poison_bits\": 8, \"tuser_bits\": 64, \"size_matches_p2\": " +
           (trip.encoded.size_matches_p2 ? "true" : "false") + ", \"full_link_ps\": " +
           std::to_string(trip.full_link_ps) + ", \"half_unresolved_ps\": " + std::to_string(trip.half_unresolved_ps) +
           ", \"half_executed\": false, \"fdi_retrain_requests\": 0");

  spec.overrides.clear();
  poison_all(spec, 0, 0, true, true);
  poison_all(spec, 1, 1, true, false);
  const auto bad = encode_packet(spec, 236);
  const auto mapped = map_burst(spec);
  keep("inconsistent_user_rejected", mapped.ok && !bad.ok && bad.reason == "inconsistent_user_bits",
       std::string("\"map\": ") + (mapped.ok ? "true" : "false") + ", \"encode_reason\": \"" + jesc(bad.reason) + "\"");

  auto partial = spec_beats(Channel::W, 0, 0, 3, 1);
  poison_all(partial, 0, 2, true, true);
  const auto part = transport_roundtrip(partial, 6, "zero");
  int keep_sum = 0;
  int partial_users = 0;
  if (part.ok) {
    for (const auto& beat : part.decoded.beats) {
      keep_sum += kept(beat);
      for (std::size_t lane = 0; lane < beat.tkeep.size(); ++lane) {
        if (beat.tkeep[lane] && beat.tuser[lane]) ++partial_users;
      }
    }
  }
  bool partial_ok = part.ok && part.encoded.poison.size() == 1 && part.encoded.poison[0] == 1 && keep_sum == 3 &&
                    partial_users == 3;
  const auto geo = ucie::accepted_geometry(6, "zero");
  const int pad = part.ok ? geo.layout.protocol_bytes - part.encoded.record_bytes : 0;
  keep("partial_granule_padding", partial_ok && pad > 0,
       std::string("\"application\": 3, \"poison_bytes\": 1, \"record_bytes\": ") +
           std::to_string(part.encoded.record_bytes) + ", \"accepted\": " + std::to_string(geo.layout.protocol_bytes) +
           ", \"pad\": " + std::to_string(pad) + ", \"optional_ignored\": " + std::to_string(part.optional_ignored));

  auto sparse = spec_beats(Channel::W, 0, 3, 1, 4);
  poison_all(sparse, 0, 7, true, false);
  sparse.overrides[3].strobe = false;
  sparse.overrides[3].data = 0xab;
  const auto sparse_trip = transport_roundtrip(sparse, 6, "zero");
  bool sparse_ok = sparse_trip.ok && sparse_trip.decoded.beats[0].tkeep[3] == 1 &&
                   sparse_trip.decoded.beats[0].tstrb[3] == 0 && sparse_trip.decoded.beats[0].tdata[3] == 0xab &&
                   sparse_trip.decoded.beats[0].tstrb[0] == 1;
  auto dropped = sparse_trip.encoded.fragments_on_wire;
  if (!dropped.empty()) dropped.back().bytes.pop_back();
  const auto dropped_dec = decode_packet(dropped);
  auto altered = sparse_trip.encoded.fragments_on_wire;
  if (!altered.empty() && altered[0].bytes.size() > 21) altered[0].bytes[21] ^= 0xff;
  const auto altered_dec = decode_packet(altered);
  bool altered_detected = altered_dec.ok && !same_beats(sparse_trip.decoded.beats, altered_dec.beats);
  keep("sparse_wstrb_and_negative_controls",
       sparse_ok && !dropped_dec.ok && dropped_dec.reason == "poison_missing" && altered_detected,
       std::string("\"position_tkeep\": 1, \"position_tstrb\": 0, \"drop_reason\": \"") + jesc(dropped_dec.reason) +
           "\", \"position_alter_detected\": " + (altered_detected ? "true" : "false"));

  auto narrow = spec_beats(Channel::W, 65, 0, 1, 9);
  poison_all(narrow, 65, 65, true, true);
  const auto narrow_trip = transport_roundtrip(narrow, 6, "zero");
  bool narrow_ok = narrow_trip.ok && narrow_trip.decoded.beats[0].tkeep[1] == 1 &&
                   narrow_trip.decoded.beats[0].tuser[1] == 1 && narrow_trip.decoded.beats[0].tkeep[0] == 0 &&
                   narrow_trip.decoded.beats[0].tuser[0] == 0;
  auto unaligned = spec_beats(Channel::W, 1, 2, 2, 2);
  const auto un_trip = transport_roundtrip(unaligned, 6, "zero");
  bool un_ok = un_trip.ok && kept(un_trip.decoded.beats[0]) == 3 && kept(un_trip.decoded.beats[1]) == 4;
  keep("narrow_and_unaligned", narrow_ok && un_ok,
       std::string("\"narrow_lane\": 1, \"unaligned_first_kept\": ") +
           std::to_string(un_trip.ok ? kept(un_trip.decoded.beats[0]) : -1) + ", \"unaligned_second_kept\": " +
           std::to_string(un_trip.ok ? kept(un_trip.decoded.beats[1]) : -1));

  std::string width_reason;
  const auto wide = convert_width(sparse_trip.decoded.beats, 8, width_reason);
  const auto back = convert_width(wide, 64, width_reason);
  keep("width_conversion", sparse_trip.ok && width_reason.empty() && kept_seq(wide) == kept_seq(sparse_trip.decoded.beats) &&
                              kept_seq(back) == kept_seq(sparse_trip.decoded.beats),
       std::string("\"reason\": \"") + jesc(width_reason) + "\", \"null_lanes_dropped\": true");

  StreamBeat poisoned_null = sparse_trip.decoded.beats[0];
  poisoned_null.tkeep[20] = 0;
  poisoned_null.tuser[20] = 1;
  std::string null_reason;
  convert_width({poisoned_null}, 8, null_reason);
  keep("poison_on_null_rejected", null_reason == "poison_on_null_byte",
       std::string("\"reason\": \"") + jesc(null_reason) + "\"");
}

void test_order_reset_and_channels() {
  using namespace ucie::axi_bridge;
  std::vector<OrderBeat> legal = {
      {1, static_cast<std::uint8_t>(Channel::W), 0, false},
      {1, static_cast<std::uint8_t>(Channel::W), 1, true},
      {2, static_cast<std::uint8_t>(Channel::W), 0, true},
  };
  std::vector<OrderBeat> swapped = legal;
  std::swap(swapped[0], swapped[1]);
  swapped[0].beat_in_packet = 1;
  swapped[1].beat_in_packet = 0;
  std::vector<OrderBeat> interleaved = {
      {1, static_cast<std::uint8_t>(Channel::W), 0, false},
      {2, static_cast<std::uint8_t>(Channel::W), 0, false},
      {1, static_cast<std::uint8_t>(Channel::W), 1, true},
  };
  std::vector<OrderBeat> reads = {
      {1, static_cast<std::uint8_t>(Channel::R), 0, false},
      {2, static_cast<std::uint8_t>(Channel::R), 0, true},
      {1, static_cast<std::uint8_t>(Channel::R), 1, true},
  };
  std::vector<OrderBeat> reads_bad = reads;
  std::swap(reads_bad[0], reads_bad[2]);
  keep("ordering", !same_stream_reordered(legal) && same_stream_reordered(swapped) &&
                       axi4_write_beat_interleave(interleaved) && !axi4_write_beat_interleave(legal) &&
                       !same_stream_reordered(reads) && same_stream_reordered(reads_bad),
       "\"same_id_reorder_detected\": true, \"write_interleave_rejected\": true, \"read_interleave_preserved\": true");

  auto burst = spec_beats(Channel::W, 0, 0, 3, 6);
  const auto mapped = map_burst(burst);
  bool one_packet = mapped.ok && mapped.tlast_count == 1 && mapped.beats.size() == 3 && mapped.beats.back().tlast &&
                    !mapped.beats.front().tlast && mapped.beats[0].tid == 6 && mapped.beats[0].tdest == 2;
  auto address = spec_beats(Channel::Aw, 0, 0, 3, 6);
  address.tag = 11;
  const auto aw = map_burst(address);
  bool address_packet = aw.ok && aw.beats.size() == 1 && aw.beats[0].tlast && kept(aw.beats[0]) == 0;
  keep("one_burst_per_packet", one_packet && address_packet,
       "\"w_tlast_count\": 1, \"aw_stream_beats\": 1, \"aw_kept_bytes\": 0, \"address_packet\": "
       "\"bridge_choice.empty_stream_packet\"");

  Pipe pipe;
  pipe.tready = false;
  EXPECT(mapped.ok);
  EXPECT(pipe.accept(mapped.beats[0]) == false);
  EXPECT(pipe.accepted.empty());
  EXPECT(pipe.tvalid);
  pipe.tready = true;
  EXPECT(pipe.accept(mapped.beats[0]));
  EXPECT(pipe.accept(mapped.beats[1]));
  EXPECT(pipe.partial.size() == 2);
  pipe.reset();
  EXPECT(!pipe.areset_n);
  EXPECT(!pipe.tvalid);
  EXPECT(pipe.partial.empty());
  EXPECT(pipe.accept(mapped.beats[2]) == false);
  pipe.areset_n = true;
  EXPECT(pipe.accept(mapped.beats[0]));
  EXPECT(pipe.accept(mapped.beats[1]));
  EXPECT(pipe.accept(mapped.beats[2]));
  EXPECT(pipe.partial.empty());
  EXPECT(pipe.accepted.size() == 5);
  keep("backpressure_reset_replay", pipe.accepted.size() == 5 && !pipe.tvalid,
       "\"held_during_backpressure\": true, \"tvalid_low_in_reset\": true, \"replay_accepted\": true");

  burst.tuser_bits = 0;
  const auto missing = map_burst(burst);
  burst.tuser_bits = 64;
  burst.continuous_packets = true;
  poison_all(burst, 1, 1, false, false);
  const auto continuous = map_burst(burst);
  burst.axi_id = 256;
  burst.continuous_packets = false;
  burst.overrides.clear();
  const auto wide_id = map_burst(burst);
  keep("tuser_continuous_tid", missing.reason == "insufficient_tuser" &&
                                   continuous.reason == "position_byte_forbidden_when_continuous" &&
                                   wide_id.reason == "tid_exceeds_8_bits",
       std::string("\"missing_tuser\": \"") + jesc(missing.reason) + "\", \"continuous\": \"" +
           jesc(continuous.reason) + "\", \"tid\": \"" + jesc(wide_id.reason) + "\"");

  const auto internal = internal_stream_label();
  const auto direct = direct_fdi_label();
  keep("direct_fdi_distinct", internal.amba_axi_stream && !direct.amba_axi_stream && internal.has_stream_signals &&
                                  !direct.has_stream_signals &&
                                  std::string(internal.fdi_protocol) == std::string(direct.fdi_protocol) &&
                                  std::string(internal.fdi_protocol) == "UCIe Streaming" &&
                                  std::string(internal.attachment) == "internal_amba_axi_stream" &&
                                  std::string(direct.attachment) == "ucie_streaming_over_fdi",
       "\"internal_attachment\": \"internal_amba_axi_stream\", \"direct_attachment\": \"ucie_streaming_over_fdi\", "
       "\"fdi_protocol\": \"UCIe Streaming\", \"internal_is_amba_axi_stream\": true, \"fdi_is_amba_axi_stream\": false");

  auto aw_spec = spec_beats(Channel::Aw, 0x20, 3, 2, 4);
  aw_spec.tag = 9;
  auto w_spec = spec_beats(Channel::W, 0x20, 3, 2, 4);
  w_spec.tag = 9;
  auto b_spec = spec_beats(Channel::B, 0x20, 3, 2, 4);
  b_spec.tag = 9;
  b_spec.packet_resp = 2;
  const auto aw_enc = encode_packet(aw_spec, 236);
  const auto w_enc = encode_packet(w_spec, 236);
  const auto b_enc = encode_packet(b_spec, 236);
  auto b_other = b_spec;
  b_other.tag = 10;
  const auto b_enc_other = encode_packet(b_other, 236);
  const bool corr = correlate(aw_enc, w_enc, b_enc) && !correlate(aw_enc, w_enc, b_enc_other);
  keep("channel_correlation", corr && aw_enc.size_matches_p2 && !b_enc.size_matches_p2,
       std::string("\"correlated\": ") + (corr ? "true" : "false") + ", \"aw_matches_p2\": " +
           (aw_enc.size_matches_p2 ? "true" : "false") + ", \"b_record_bytes\": " + std::to_string(b_enc.record_bytes) +
           ", \"b_p2_record_bytes\": " + std::to_string(b_enc.p2_record_bytes) +
           ", \"bresp_placement\": \"bridge_choice.packet_resp_prefix_byte\"");
  EXPECT(response_allowed(Life::DataComplete) == false);
  EXPECT(response_allowed(Life::Applied));
}

void test_poison_effects() {
  using namespace ucie::axi_bridge;
  EncodedPacket unused;

  auto one = spec_beats(Channel::W, 0, 3, 1, 1);
  poison_all(one, 0, 7, true, true);
  const auto mapped_one = map_burst(one);
  const auto before_b = consume(mapped_one, unused, ConsumeMode::BufferGranule, PoisonReaction::MaskAndSlverr,
                                TargetContract::ProjectWstrbZeroNoWrite);
  const auto before_e = consume(mapped_one, unused, ConsumeMode::EagerBeat, PoisonReaction::MaskAndSlverr,
                                TargetContract::ProjectWstrbZeroNoWrite);
  keep("poison_before_forwarding", mapped_one.ok && before_b.ok && before_e.ok && before_b.writes == 0 &&
                                       before_e.writes == 0 && !before_b.same_granule_early_effect &&
                                       before_b.poison_events == 1 && !before_b.interrupt_raised,
       "\"buffer_writes\": 0, \"eager_writes\": 0, \"interrupt_raised\": false");

  auto shared = spec_beats(Channel::W, 0, 0, 8, 1);
  poison_all(shared, 7, 7, true, true);
  const auto mapped_shared = map_burst(shared);
  const auto encoded_shared = encode_packet(shared, 236);
  const auto buffer = consume(mapped_shared, unused, ConsumeMode::BufferGranule, PoisonReaction::MaskAndSlverr,
                              TargetContract::ProjectWstrbZeroNoWrite);
  const auto eager = consume(mapped_shared, unused, ConsumeMode::EagerBeat, PoisonReaction::MaskAndSlverr,
                             TargetContract::ProjectWstrbZeroNoWrite);
  bool eager_partial = eager.same_granule_early_effect && memory_has(eager.memory, 0) && !memory_has(eager.memory, 7);
  bool buffer_holds = buffer.writes == 0 && !buffer.same_granule_early_effect && buffer.max_close_delay_beats == 7 &&
                      buffer.peak_beats == 8 && buffer.peak_bytes == 8;
  keep("shared_granule_later_beat", mapped_shared.ok && !encoded_shared.ok &&
                                        encoded_shared.reason == "inconsistent_user_bits" && eager_partial && buffer_holds,
       std::string("\"encode_reason\": \"") + jesc(encoded_shared.reason) + "\", \"buffer_peak_beats\": " +
           std::to_string(buffer.peak_beats) + ", \"buffer_peak_bytes\": " + std::to_string(buffer.peak_bytes) +
           ", \"max_close_delay_beats\": " + std::to_string(buffer.max_close_delay_beats) +
           ", \"eager_wrote_early_byte\": " + (memory_has(eager.memory, 0) ? "true" : "false") +
           ", \"buffer_wrote_early_byte\": " + (memory_has(buffer.memory, 0) ? "true" : "false") +
           ", \"delay_unit\": \"beats_not_nanoseconds\"");

  auto memory_after_eager = eager.memory;
  Pipe pipe;
  pipe.accept(mapped_shared.beats[0]);
  pipe.reset();
  const auto replay = consume(mapped_shared, unused, ConsumeMode::EagerBeat, PoisonReaction::MaskAndSlverr,
                              TargetContract::ProjectWstrbZeroNoWrite);
  keep("reset_does_not_undo_eager_effect", !pipe.tvalid && pipe.partial.empty() && memory_has(memory_after_eager, 0) &&
                                               replay.writes == eager.writes && replay.writes > 0,
       "\"reset_clears_partial\": true, \"eager_bytes_remain\": true, \"replay_writes_again\": true");

  auto regions = spec_beats(Channel::W, 0, 3, 2, 5);
  poison_all(regions, 8, 15, true, true);
  const auto run = execute_write(regions, ConsumeMode::BufferGranule, PoisonReaction::MaskAndSlverr,
                                 TargetContract::ProjectWstrbZeroNoWrite, 6, "zero");
  bool region_flags = run.ok && run.clean_region_written && !run.poisoned_region_written && run.bresp == 2 &&
                      !run.target.same_granule_early_effect && run.target.clean_written_before_other_poison &&
                      !run.initiator_knows_memory && !run.initiator_knows_mark && !run.initiator_knows_commit &&
                      !run.initiator_saw_poison_metadata && !run.response_before_apply && !run.local_wlast_creates_bresp &&
                      run.writes_at_packet_reception == 0 && run.received_beats_before_processing == 2;
  keep("clean_and_poisoned_regions", region_flags,
       std::string("\"bresp\": ") + std::to_string(run.bresp) + ", \"clean_written\": " +
           (run.clean_region_written ? "true" : "false") + ", \"poisoned_written\": " +
           (run.poisoned_region_written ? "true" : "false") + ", \"initiator_knows_memory\": false, \"initiator_saw_poison_metadata\": false");

  auto marked = execute_write(one, ConsumeMode::BufferGranule, PoisonReaction::AcceptMarkedOkay,
                              TargetContract::ProjectWstrbZeroNoWrite, 6, "zero");
  keep("accept_marked_hides_mark_from_initiator",
       marked.ok && marked.bresp == 0 && marked.target.writes == 8 && !marked.target.granule_mark.empty() &&
           !marked.initiator_knows_mark && !marked.initiator_saw_poison_metadata,
       "\"bresp\": 0, \"target_mark\": true, \"initiator_knows_mark\": false");

  auto position = spec_beats(Channel::W, 0, 3, 1, 1);
  poison_all(position, 0, 7, true, false);
  position.overrides[2].strobe = false;
  position.overrides[2].data = 0x5a;
  const auto project = execute_write(position, ConsumeMode::BufferGranule, PoisonReaction::MaskAndSlverr,
                                     TargetContract::ProjectWstrbZeroNoWrite, 6, "zero");
  const auto counter = execute_write(position, ConsumeMode::BufferGranule, PoisonReaction::MaskAndSlverr,
                                     TargetContract::CounterexampleIgnoresStrobe, 6, "zero");
  keep("wstrb_zero_contract",
       project.ok && !project.position_written && !memory_has(project.target.memory, 2) && counter.ok &&
           counter.position_written && memory_has(counter.target.memory, 2) && counter.project_contract_violation &&
           !counter.ucie_violation && !project.project_contract_violation,
       "\"project_writes_position\": false, \"counterexample_writes_position\": true, \"ucie_violation\": false");

  auto read = spec_beats(Channel::R, 0, 3, 1, 8);
  poison_all(read, 0, 7, true, true);
  const auto slverr = execute_read(read, PoisonReaction::MaskAndSlverr, 6, "zero");
  const auto okay = execute_read(read, PoisonReaction::AcceptMarkedOkay, 6, "zero");
  bool ruser_split = slverr.ok && slverr.ruser_width == 66 && slverr.packet_resp == 2 && slverr.ruser_bits[0] == 0 &&
                     slverr.ruser_bits[1] == 1 && slverr.ruser_bits[2] == 1 && slverr.ruser_poison_visible &&
                     !slverr.initiator_knows_target_mark && !slverr.initiator_knows_data_valid &&
                     !slverr.target_memory_written && okay.ok && okay.packet_resp == 0 && okay.ruser_poison_visible &&
                     okay.ruser_bits[2] == 1 && !okay.initiator_knows_data_valid;
  keep("read_poison_observer", ruser_split,
       "\"draft_rresp\": 2, \"ruser_poison_above_resp\": true, \"okay_with_ruser_is_not_the_draft_policy\": true, "
       "\"initiator_knows_target_mark\": false");

  const auto rows = axi_bridge_study::capacity_report();
  EXPECT(!rows.empty());
  const auto& zero = rows[0];
  auto tail = spec_beats(Channel::W, 0, 0, zero.p3_aligned_one_flit + 1, 1);
  const std::uint64_t last = static_cast<std::uint64_t>(zero.p3_aligned_one_flit);
  const std::uint64_t granule = (last & ~std::uint64_t{7});
  poison_all(tail, granule, last, true, true);
  const auto cut = execute_write(tail, ConsumeMode::CutThroughFragment, PoisonReaction::MaskAndSlverr,
                                 TargetContract::ProjectWstrbZeroNoWrite, 6, "zero");
  const auto held = execute_write(tail, ConsumeMode::BufferGranule, PoisonReaction::MaskAndSlverr,
                                  TargetContract::ProjectWstrbZeroNoWrite, 6, "zero");
  keep("fragment_poison_tail",
       cut.ok && held.ok && cut.transport.encoded.poison_tail_deferred && memory_has(cut.target.memory, last) &&
           !memory_has(held.target.memory, last) && cut.target.assumed_clean_without_poison_byte &&
           !cut.transport.half_executed && cut.withheld_tail_link_ps > 0 && !cut.transport.end_to_end_from_link &&
           zero.aligned_write_matches_p2,
       std::string("\"fragments\": ") + std::to_string(cut.transport.encoded.fragments) +
           ", \"cut_through_wrote_last\": " + (memory_has(cut.target.memory, last) ? "true" : "false") +
           ", \"reassembly_wrote_last\": " + (memory_has(held.target.memory, last) ? "true" : "false") +
           ", \"withheld_tail_link_ps\": " + std::to_string(cut.withheld_tail_link_ps) + ", \"full_link_ps\": " +
           std::to_string(cut.transport.full_link_ps) + ", \"cut_bresp\": " + std::to_string(cut.bresp) +
           ", \"reassembly_bresp\": " + std::to_string(held.bresp) + ", \"half_executed\": false, \"fdi_duration_status\": \"" +
           jesc(cut.transport.fdi_duration_status) + "\", \"aligned_matches_p2\": " +
           (zero.aligned_write_matches_p2 ? "true" : "false") + ", \"p2_one_flit\": " + std::to_string(zero.p2_one_flit) +
           ", \"p3_aligned_one_flit\": " + std::to_string(zero.p3_aligned_one_flit) + ", \"p3_unaligned_one_flit\": " +
           std::to_string(zero.p3_unaligned_one_flit) + ", \"p3_aligned_first_half\": " +
           std::to_string(zero.p3_aligned_first_half) + ", \"p3_unaligned_first_half\": " +
           std::to_string(zero.p3_unaligned_first_half) + ", \"p3_read_aligned_one_flit\": " +
           std::to_string(zero.p3_read_aligned_one_flit));

  auto fixed = spec_beats(Channel::W, 0, 3, 2, 1);
  fixed.burst = BurstKind::Fixed;
  const auto fixed_enc = encode_packet(fixed, 236);
  keep("fixed_repeat_recalculates_poison",
       fixed_enc.ok && fixed_enc.application_bytes == 16 && fixed_enc.poison_bytes == 1 && fixed_enc.p2_poison_bytes == 2 &&
           !fixed_enc.size_matches_p2,
       std::string("\"application\": ") + std::to_string(fixed_enc.application_bytes) + ", \"p3_poison\": " +
           std::to_string(fixed_enc.poison_bytes) + ", \"p2_poison\": " + std::to_string(fixed_enc.p2_poison_bytes) +
           ", \"p3_record\": " + std::to_string(fixed_enc.record_bytes) + ", \"p2_record\": " +
           std::to_string(fixed_enc.p2_record_bytes));

  std::ostringstream capacity;
  capacity << "\"rows\": [";
  for (std::size_t i = 0; i < rows.size(); ++i) {
    const auto& row = rows[i];
    if (i) capacity << ", ";
    capacity << "{\"profile\": \"" << row.profile << "\", \"p2_one_flit\": " << row.p2_one_flit
             << ", \"p3_aligned_one_flit\": " << row.p3_aligned_one_flit
             << ", \"p3_unaligned_one_flit\": " << row.p3_unaligned_one_flit
             << ", \"p2_first_half\": " << row.p2_first_half
             << ", \"p3_aligned_first_half\": " << row.p3_aligned_first_half
             << ", \"p3_unaligned_first_half\": " << row.p3_unaligned_first_half
             << ", \"p3_read_aligned_one_flit\": " << row.p3_read_aligned_one_flit
             << ", \"aligned_write_matches_p2\": " << (row.aligned_write_matches_p2 ? "true" : "false") << "}";
  }
  capacity << "]";
  bool all_aligned = true;
  for (const auto& row : rows) {
    if (!row.aligned_write_matches_p2) all_aligned = false;
  }
  auto unaligned16 = spec_beats(Channel::W, 1, 0, 16, 1);
  const auto unaligned_enc = encode_packet(unaligned16, 236);
  keep("capacity",
       all_aligned && unaligned_enc.ok && unaligned_enc.poison_bytes == unaligned_enc.p2_poison_bytes + 1 &&
           zero.p3_aligned_one_flit == 174 && zero.p3_aligned_first_half == 80,
       capacity.str() + ", \"unaligned_16_poison\": " + std::to_string(unaligned_enc.poison_bytes) +
           ", \"p2_16_poison\": " + std::to_string(unaligned_enc.p2_poison_bytes) + ", \"unaligned_16_record\": " +
           std::to_string(unaligned_enc.record_bytes) + ", \"p2_16_record\": " +
           std::to_string(unaligned_enc.p2_record_bytes));
}

}  // namespace

// @test-ids: TEST_AXI_BRIDGE_RECORD_CODEC_STUDY
int main(int argc, char** argv) {
  std::string out;
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "--out" && i + 1 < argc) out = argv[++i];
  }
  test_mapping_and_roundtrip();
  test_order_reset_and_channels();
  test_poison_effects();
  if (!out.empty()) {
    std::ofstream file(out + "/summary.json");
    file << "{\n  \"profile\": \"v05_str_experimental\",\n  \"encoding\": \"v05_str_record_p3\",\n";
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
  std::cout << "v05 stream tests passed (" << scenarios.size() << " scenarios)\n";
  return 0;
}
