#include "ucie/bridge_encoding.hpp"
#include "ucie/flit_format.hpp"

#include <cstdint>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace {

int fails = 0;

void expect(bool cond, const char* expr, int line) {
  if (!cond) {
    std::cerr << "FAIL " << line << " " << expr << "\n";
    ++fails;
  }
}

#define EXPECT(c) expect((c), #c, __LINE__)

int count_role(const ucie::FlitByteMap& map, ucie::ByteRole role) {
  int n = 0;
  for (int i = 0; i < 256; ++i) {
    if (map.role[i] == role) ++n;
  }
  return n;
}

int count_kind(const ucie::EncodedRecord& record, ucie::RecordByte kind) {
  int n = 0;
  for (auto byte : record.stream) {
    if (byte == kind) ++n;
  }
  return n;
}

void dump_geometry(const std::string& path) {
  std::ofstream out(path);
  out << "{\n  \"link_width\": 16,\n  \"speed_gts\": 32,\n";
  out << "  \"flit_wire_ps\": " << ucie::wire_time_ps(256, 16, 32.0) << ",\n";
  out << "  \"half_wire_ps\": " << ucie::wire_time_ps(128, 16, 32.0) << ",\n";
  out << "  \"credit_model\": \"study_one_per_transport_flit\",\n";
  out << "  \"early_credit_return\": \"not_defined\",\n";
  out << "  \"retimer_present\": false,\n";
  out << "  \"profiles\": [\n";
  struct Spec {
    const char* name;
    int format;
    const char* policy;
    const char* encoding;
  };
  const Spec specs[] = {
      {"v05_format6_zero_optional", 6, "zero", "v05_axi4_mm_record_p2"},
      {"study_format6_use_capacity", 6, "use", "v05_axi4_mm_record_p2"},
      {"study_format5_compare", 5, "use", "v05_axi4_mm_record_p2"},
      {"opaque_format6_zero", 6, "zero", "opaque_header"},
      {"opaque_format6_use", 6, "use", "opaque_header"},
      {"opaque_format5", 5, "use", "opaque_header"},
  };
  for (int s = 0; s < 6; ++s) {
    const auto& spec = specs[s];
    const auto geo = ucie::accepted_geometry(spec.format, spec.policy);
    const int max_flit = ucie::max_application_in_accepted(geo.layout.protocol_bytes, true);
    const int max_half = ucie::max_application_in_accepted(geo.first_half_accepted, true);
    const int header = std::string(spec.encoding) == "v05_axi4_mm_record_p2"
                           ? geo.layout.protocol_bytes - max_flit
                           : 8;
    out << "    {\n";
    out << "      \"name\": \"" << spec.name << "\",\n";
    out << "      \"format\": " << spec.format << ",\n";
    out << "      \"policy\": \"" << spec.policy << "\",\n";
    out << "      \"encoding\": \"" << spec.encoding << "\",\n";
    out << "      \"raw_protocol\": " << geo.raw_protocol_positions << ",\n";
    out << "      \"accepted\": " << geo.layout.protocol_bytes << ",\n";
    out << "      \"optional_positions\": " << geo.optional_positions << ",\n";
    out << "      \"optional_ignored\": " << geo.optional_ignored << ",\n";
    out << "      \"reserved\": " << geo.reserved_positions << ",\n";
    out << "      \"first_half_accepted\": " << geo.first_half_accepted << ",\n";
    out << "      \"second_half_accepted\": " << geo.second_half_accepted << ",\n";
    out << "      \"max_application_first_half\": " << max_half << ",\n";
    out << "      \"max_application_one_flit\": " << max_flit << ",\n";
    out << "      \"provision_header_bytes\": " << header << ",\n";
    out << "      \"fdi_width_bits\": 512,\n";
    out << "      \"fdi_duration_status\": \"unresolved_no_clock_no_handshake\",\n";
    out << "      \"spans\": [";
    for (std::size_t i = 0; i < geo.accepted.size(); ++i) {
      const auto& span = geo.accepted[i];
      if (i) out << ", ";
      out << "{\"flit_offset\": " << span.flit_offset << ", \"length\": " << span.length << "}";
    }
    out << "],\n      \"payloads\": [\n";
    ucie::EncodeRequest sample;
    sample.encoding = spec.encoding;
    sample.carries_data = true;
    sample.accepted_per_flit = geo.layout.protocol_bytes;
    sample.first_half_accepted = geo.first_half_accepted;
    sample.opaque_header_bytes = 8;
    bool first_payload = true;
    for (int app = 1; app <= 520; ++app) {
      sample.application_bytes = app;
      const auto record = ucie::encode_record(sample);
      const int protocol = static_cast<int>(record.stream.size());
      const auto full = ucie::attribute_timing(geo, protocol, "full", 16, 32.0, 0, 0, 0, 512);
      const auto half = ucie::attribute_timing(geo, protocol, "half", 16, 32.0, 0, 0, 0, 512);
      if (!first_payload) out << ",\n";
      first_payload = false;
      out << "        {\"application\": " << app << ", \"protocol\": " << protocol
          << ", \"metadata\": " << record.metadata_bytes << ", \"poison\": " << record.poison_bytes
          << ", \"byte_enable\": " << record.byte_enable_bytes << ", \"fragments\": " << record.fragments
          << ", \"flits_full\": " << full.flits << ", \"link_ps\": " << full.link_serialization_ps
          << ", \"eligible_full_ps\": " << full.receiver_eligible_ps
          << ", \"half_status\": \"" << half.half_effect_status << "\""
          << ", \"flits_half_model\": " << half.flits
          << ", \"eligible_half_unresolved_ps\": " << half.receiver_eligible_ps
          << ", \"completes_on_first_half_unresolved\": "
          << (half.completes_on_first_half ? "true" : "false")
          << ", \"fdi_transfers\": " << full.fdi_transfers
          << ", \"fdi_duration_status\": \"" << full.fdi_duration_status << "\"}";
    }
    out << "\n      ]\n    }";
    if (s + 1 != 6) out << ",";
    out << "\n";
  }
  out << "  ]\n}\n";
}

}  // namespace

// @test-ids: TEST_AXI_BRIDGE_TRANSPORT_STUDY
int main(int argc, char** argv) {
  if (argc >= 3 && std::string(argv[1]) == "--dump") {
    dump_geometry(argv[2]);
    return 0;
  }

  ucie::FlitByteMap map5;
  ucie::FlitByteMap map6;
  EXPECT(ucie::streaming_byte_map(5, map5));
  EXPECT(ucie::streaming_byte_map(6, map6));
  EXPECT(!ucie::streaming_byte_map(3, map5));
  EXPECT(ucie::streaming_byte_map(5, map5));
  EXPECT(count_role(map5, ucie::ByteRole::Header) == 2);
  EXPECT(count_role(map5, ucie::ByteRole::Crc) == 4);
  EXPECT(count_role(map5, ucie::ByteRole::Protocol) == 236);
  EXPECT(count_role(map5, ucie::ByteRole::Reserved) == 14);
  EXPECT(count_role(map5, ucie::ByteRole::Optional) == 0);
  EXPECT(count_role(map6, ucie::ByteRole::Protocol) == 236);
  EXPECT(count_role(map6, ucie::ByteRole::Optional) == 14);
  EXPECT(count_role(map6, ucie::ByteRole::Reserved) == 0);
  EXPECT(count_role(map5, ucie::ByteRole::Header) + count_role(map5, ucie::ByteRole::Crc) +
             count_role(map5, ucie::ByteRole::Protocol) + count_role(map5, ucie::ByteRole::Reserved) ==
         256);
  EXPECT(count_role(map6, ucie::ByteRole::Header) + count_role(map6, ucie::ByteRole::Crc) +
             count_role(map6, ucie::ByteRole::Protocol) + count_role(map6, ucie::ByteRole::Optional) ==
         256);
  for (int i = 122; i <= 125; ++i) {
    EXPECT(map6.role[i] == ucie::ByteRole::Optional);
    EXPECT(map5.role[i] == ucie::ByteRole::Reserved);
  }
  for (int i = 244; i <= 253; ++i) {
    EXPECT(map6.role[i] == ucie::ByteRole::Optional);
    EXPECT(map5.role[i] == ucie::ByteRole::Reserved);
  }
  EXPECT(map6.role[121] == ucie::ByteRole::Protocol);
  EXPECT(map6.role[128] == ucie::ByteRole::Protocol);

  ucie::FormatLayout hist5;
  ucie::FormatLayout hist6;
  EXPECT(ucie::streaming_layout(5, hist5));
  EXPECT(ucie::streaming_layout(6, hist6));
  const auto use6 = ucie::accepted_geometry(6, "use");
  const auto zero6 = ucie::accepted_geometry(6, "zero");
  const auto use5 = ucie::accepted_geometry(5, "use");
  const auto zero5 = ucie::accepted_geometry(5, "zero");
  EXPECT(use6.ok && zero6.ok && use5.ok && zero5.ok);
  EXPECT(use6.layout.protocol_bytes == hist6.protocol_bytes);
  EXPECT(use6.layout.first_half_protocol == hist6.first_half_protocol);
  EXPECT(use6.layout.second_half_protocol == hist6.second_half_protocol);
  EXPECT(use6.layout.reserved_bytes == hist6.reserved_bytes);
  EXPECT(use6.optional_ignored == 0);
  EXPECT(use5.layout.protocol_bytes == hist5.protocol_bytes);
  EXPECT(use5.layout.first_half_protocol == hist5.first_half_protocol);
  EXPECT(use5.layout.reserved_bytes == 14);
  EXPECT(zero5.layout.protocol_bytes == hist5.protocol_bytes);
  EXPECT(zero5.optional_ignored == 0);

  int protocol_first = 0;
  int optional_first = 0;
  for (int i = 0; i < 128; ++i) {
    if (map6.role[i] == ucie::ByteRole::Protocol) ++protocol_first;
    if (map6.role[i] == ucie::ByteRole::Optional) ++optional_first;
  }
  EXPECT(zero6.layout.number == 6);
  EXPECT(zero6.layout.reserved_bytes == 0);
  EXPECT(zero6.optional_ignored == 14);
  EXPECT(zero6.first_half_accepted == protocol_first);
  EXPECT(use6.first_half_accepted == protocol_first + optional_first);
  EXPECT(zero6.layout.protocol_bytes + zero6.optional_ignored == hist6.protocol_bytes);
  EXPECT(zero6.raw_protocol_positions == hist6.protocol_bytes);
  EXPECT(use5.raw_protocol_positions == hist5.protocol_bytes);
  EXPECT(flit_byte_for_accepted(zero6, 0) == 2);
  EXPECT(flit_byte_for_accepted(zero6, protocol_first - 1) == 121);
  EXPECT(flit_byte_for_accepted(zero6, protocol_first) == 128);
  EXPECT(flit_byte_for_accepted(use6, protocol_first) == 122);
  EXPECT(flit_byte_for_accepted(use6, protocol_first + optional_first) == 128);

  ucie::Flit logical;
  logical.role = ucie::FlitRole::WriteData;
  logical.logical_id = 7;
  auto plans = ucie::pack_separate(logical, 200, zero6.layout);
  EXPECT(!plans.empty());
  int covered = 0;
  for (auto plan : plans) {
    ucie::place_slices_on_flit(plan, zero6);
    const auto audit = ucie::audit_plan(plan, zero6.layout);
    EXPECT(audit.ok);
    EXPECT(plan.optional_ignored_bytes == 14);
    EXPECT(plan.protocol_used + plan.pad_bytes == zero6.layout.protocol_bytes);
    EXPECT(plan.header_bytes + plan.protocol_used + plan.pad_bytes + plan.reserved_bytes +
               plan.optional_ignored_bytes + plan.crc_bytes ==
           256);
    for (const auto& slice : plan.slices) {
      covered += slice.proto_bytes;
      EXPECT(slice.flit_byte >= 0);
      for (int i = 0; i < slice.proto_bytes; ++i) {
        EXPECT(ucie::flit_byte_for_accepted(zero6, slice.proto_offset + i) == slice.flit_byte + i);
        const int flit_at = slice.flit_byte + i;
        EXPECT(map6.role[flit_at] == ucie::ByteRole::Protocol);
      }
    }
  }
  EXPECT(covered == 200);
  plans[0].protocol_used += 1;
  EXPECT(!ucie::audit_plan(plans[0], zero6.layout).ok);

  std::uint8_t image[256] = {};
  int optional_marked = 0;
  for (int i = 0; i < 256; ++i) {
    if (map6.role[i] == ucie::ByteRole::Optional) {
      image[i] = 0xA5;
      ++optional_marked;
    }
  }
  const auto ignored = ucie::account_received_flit(map6, "zero", image);
  const auto accepted = ucie::account_received_flit(map6, "use", image);
  EXPECT(optional_marked == 14);
  EXPECT(ignored.ignored_optional == 14);
  EXPECT(ignored.optional_nonzero == 14);
  EXPECT(ignored.accepted == count_role(map6, ucie::ByteRole::Protocol));
  EXPECT(accepted.accepted == count_role(map6, ucie::ByteRole::Protocol) + 14);
  EXPECT(accepted.ignored_optional == 0);
  int protocol_nonzero = 0;
  for (int i = 0; i < 256; ++i) {
    if (map6.role[i] == ucie::ByteRole::Protocol && image[i] != 0) ++protocol_nonzero;
  }
  EXPECT(protocol_nonzero == 0);

  ucie::EncodeRequest request;
  request.encoding = "v05_axi4_mm_record_p2";
  request.carries_data = true;
  request.application_bytes = 16;
  request.accepted_per_flit = zero6.layout.protocol_bytes;
  request.first_half_accepted = zero6.first_half_accepted;
  const auto data = ucie::encode_record(request);
  EXPECT(data.poison_bytes == ucie::record_poison_bytes(16, true));
  EXPECT(data.byte_enable_bytes == ucie::record_wstrb_bytes(16, true));
  EXPECT(data.poison_bytes == 2);
  EXPECT(data.byte_enable_bytes == 2);
  EXPECT(data.prefix_bytes == 14);
  EXPECT(data.metadata_bytes + data.application_bytes == static_cast<int>(data.stream.size()));
  EXPECT(count_kind(data, ucie::RecordByte::Poison) == data.poison_bytes);
  EXPECT(count_kind(data, ucie::RecordByte::ByteEnable) == data.byte_enable_bytes);
  EXPECT(count_kind(data, ucie::RecordByte::Prefix) == 14);
  EXPECT(count_kind(data, ucie::RecordByte::Application) == 16);
  int seen_app = -1;
  int seen_be = -1;
  int seen_poi = -1;
  for (int i = 0; i < static_cast<int>(data.stream.size()); ++i) {
    if (seen_app < 0 && data.stream[static_cast<std::size_t>(i)] == ucie::RecordByte::Application) seen_app = i;
    if (seen_be < 0 && data.stream[static_cast<std::size_t>(i)] == ucie::RecordByte::ByteEnable) seen_be = i;
    if (seen_poi < 0 && data.stream[static_cast<std::size_t>(i)] == ucie::RecordByte::Poison) seen_poi = i;
  }
  EXPECT(seen_app > 0 && seen_be > seen_app && seen_poi > seen_be);
  request.carries_data = false;
  const auto no_poison = ucie::encode_record(request);
  EXPECT(no_poison.poison_bytes == 0);
  EXPECT(no_poison.stream.size() < data.stream.size());

  ucie::EncodeRequest opaque;
  opaque.encoding = "opaque_header";
  opaque.application_bytes = 16;
  opaque.opaque_header_bytes = 8;
  opaque.accepted_per_flit = use6.layout.protocol_bytes;
  opaque.first_half_accepted = use6.first_half_accepted;
  const auto old = ucie::encode_record(opaque);
  EXPECT(old.stream.size() == 24);
  EXPECT(old.poison_bytes == 0);
  EXPECT(old.byte_enable_bytes == 0);
  EXPECT(static_cast<int>(data.stream.size()) != 24);

  const int fit = ucie::max_application_in_accepted(zero6.layout.protocol_bytes, true);
  request.carries_data = true;
  request.application_bytes = fit;
  const auto at_fit = ucie::encode_record(request);
  EXPECT(at_fit.fragments == 1);
  EXPECT(static_cast<int>(at_fit.stream.size()) <= zero6.layout.protocol_bytes);
  request.application_bytes = fit + 1;
  const auto over = ucie::encode_record(request);
  EXPECT(over.fragments >= 2);
  int reassembled = 0;
  int metadata = 0;
  auto split = ucie::pack_separate(logical, static_cast<int>(over.stream.size()), zero6.layout);
  for (auto plan : split) {
    ucie::place_slices_on_flit(plan, zero6);
    EXPECT(ucie::audit_plan(plan, zero6.layout).ok);
    for (const auto& slice : plan.slices) {
      reassembled += ucie::application_bytes_in_encoded_slice(over, slice.message_offset, slice.proto_bytes);
      metadata += slice.proto_bytes -
                  ucie::application_bytes_in_encoded_slice(over, slice.message_offset, slice.proto_bytes);
    }
  }
  EXPECT(reassembled == fit + 1);
  EXPECT(metadata == over.metadata_bytes);
  int dropped = -1;
  for (const auto& plan : split) {
    for (const auto& slice : plan.slices) {
      const int in_slice =
          ucie::application_bytes_in_encoded_slice(over, slice.message_offset, slice.proto_bytes);
      if (in_slice > 0) dropped = reassembled - in_slice;
    }
  }
  EXPECT(dropped >= 0);
  EXPECT(dropped != reassembled);

  const auto full = ucie::attribute_timing(zero6, static_cast<int>(data.stream.size()), "full", 16, 32.0, 2000,
                                           1000, 0, 512);
  EXPECT(full.fdi_duration_status == "unresolved_no_clock_no_handshake");
  EXPECT(full.half_effect_status == "not_exercised");
  EXPECT(full.fdi_transfers == 4 * full.flits);
  EXPECT(full.link_serialization_ps == ucie::wire_time_ps(256, 16, 32.0) * full.flits);
  EXPECT(full.receiver_eligible_ps == full.link_serialization_ps + 2000 + 1000);
  EXPECT(full.fdi_transfers != 0);
  const auto half = ucie::attribute_timing(use6, 121, "half", 16, 32.0, 0, 0, 0, 512);
  EXPECT(half.half_effect_status == "unresolved_cancel_lifecycle");
  EXPECT(half.fdi_duration_status == "unresolved_no_clock_no_handshake");
  const int spill = zero6.layout.protocol_bytes + 1;
  const auto tail = ucie::attribute_timing(zero6, spill, "half", 16, 32.0, 0, 0, 0, 512);
  EXPECT(tail.flits == 2);
  EXPECT(tail.completes_on_first_half);
  EXPECT(tail.half_effect_status == "unresolved_cancel_lifecycle");
  const long long flit_ps = ucie::wire_time_ps(256, 16, 32.0);
  const long long half_ps = ucie::wire_time_ps(128, 16, 32.0);
  EXPECT(tail.link_serialization_ps == flit_ps * 2);
  EXPECT(tail.receiver_eligible_ps == flit_ps + half_ps);

  const auto slots_zero = ucie::provision_buffer(zero6.layout, "flit_slots", 4, 0, 8);
  const auto slots_use = ucie::provision_buffer(use6.layout, "flit_slots", 4, 0, 8);
  EXPECT(slots_zero.ok && slots_use.ok);
  EXPECT(slots_zero.slots == 4 && slots_use.slots == 4);
  EXPECT(slots_zero.wire_bytes == 1024 && slots_use.wire_bytes == 1024);
  EXPECT(slots_zero.wire_bytes == slots_use.wire_bytes);
  EXPECT(slots_zero.protocol_capacity_bytes != slots_use.protocol_capacity_bytes);
  const auto odd = ucie::provision_buffer(zero6.layout, "wire_bytes", 0, 700, 8);
  EXPECT(odd.ok && odd.slots == 2 && odd.wire_bytes == 512 && odd.rounding == "floor");
  EXPECT(odd.wire_bytes != 700);
  const int record_header = zero6.layout.protocol_bytes - fit;
  const auto strict = ucie::provision_buffer(zero6.layout, "usable_strict", 0, 700, record_header);
  EXPECT(strict.ok);
  EXPECT(strict.application_capacity_bytes <= 700);
  EXPECT(strict.application_bytes_per_slot == fit);
  if (strict.rounding != "exact") {
    EXPECT(strict.application_capacity_bytes != 700);
  }

  EXPECT(!ucie::protocol_layer_may_request_fdi_retrain(5));
  EXPECT(!ucie::protocol_layer_may_request_fdi_retrain(6));
  EXPECT(ucie::protocol_layer_may_request_fdi_retrain(1));
  EXPECT(!ucie::protocol_layer_may_request_fdi_retrain(2));

  if (fails) {
    std::cerr << fails << " assertion(s) failed\n";
    return 1;
  }
  std::cout << "v05 transport tests passed\n";
  return 0;
}
