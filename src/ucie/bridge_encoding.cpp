#include "ucie/bridge_encoding.hpp"

#include <algorithm>

namespace ucie {
namespace {

constexpr int kPrefixBytes = 14;
constexpr int kFragmentDescBytes = 4;

void push_n(EncodedRecord& record, RecordByte kind, int n) {
  for (int i = 0; i < n; ++i) record.stream.push_back(kind);
}

int body_overhead(int application, bool carries_data) {
  if (!carries_data || application <= 0) return 0;
  return record_wstrb_bytes(application, true) + record_poison_bytes(application, true);
}

EncodedRecord encode_bridge_record(const EncodeRequest& request) {
  EncodedRecord record;
  record.encoding = "v05_axi4_mm_record_p2";
  record.application_bytes = std::max(0, request.application_bytes);
  const bool data = request.carries_data && record.application_bytes > 0;
  record.byte_enable_bytes = record_wstrb_bytes(record.application_bytes, data);
  // @need-ids: PROJECT_V05_POI_003
  record.poison_bytes = record_poison_bytes(record.application_bytes, data);
  record.prefix_bytes = kPrefixBytes;

  int app_left = record.application_bytes;
  int be_left = record.byte_enable_bytes;
  int poi_left = record.poison_bytes;
  bool first = true;
  const int capacity = std::max(1, request.accepted_per_flit);
  while (first || app_left > 0 || be_left > 0 || poi_left > 0) {
    if (capacity < kFragmentDescBytes + (first ? kPrefixBytes : 0)) break;
    const int before = static_cast<int>(record.stream.size());
    push_n(record, RecordByte::FragmentDesc, kFragmentDescBytes);
    int room = capacity - kFragmentDescBytes;
    if (first) {
      push_n(record, RecordByte::Prefix, kPrefixBytes);
      room -= kPrefixBytes;
      first = false;
    }
    const int app_take = std::min(app_left, room);
    push_n(record, RecordByte::Application, app_take);
    app_left -= app_take;
    room -= app_take;
    const int be_take = std::min(be_left, room);
    push_n(record, RecordByte::ByteEnable, be_take);
    be_left -= be_take;
    room -= be_take;
    const int poi_take = std::min(poi_left, room);
    push_n(record, RecordByte::Poison, poi_take);
    poi_left -= poi_take;
    record.bytes_per_fragment.push_back(static_cast<int>(record.stream.size()) - before);
    ++record.fragments;
    if (record.fragments > 64) break;
  }
  record.fragment_desc_bytes = record.fragments * kFragmentDescBytes;
  record.metadata_bytes = static_cast<int>(record.stream.size()) - record.application_bytes;
  record.fits_one_flit = record.fragments == 1;
  record.fits_first_half =
      record.fragments == 1 && static_cast<int>(record.stream.size()) <= request.first_half_accepted;

  record.fields.push_back(
      {"channel_opcode", 1, "project-defined",
       "One byte: 1 AW, 2 W, 3 B, 4 AR, 5 R. Not an AXI encoding."});
  record.fields.push_back(
      {"axi_id", 1, "experimental-assumption",
       "experiment.axi_id_bytes=1. AXI4 ID width is implementation-defined."});
  record.fields.push_back(
      {"address", 8, "experimental-assumption",
       "experiment.addr_bytes=8. Not a UCIe field and not fixed by the draft."});
  record.fields.push_back(
      {"axlen", 1, "specification-derived",
       "AXI4 AxLEN is 8 bits. Placement in this record is project-defined."});
  record.fields.push_back(
      {"axsize_axburst", 1, "project-defined",
       "AxSIZE is 3 bits and AxBURST is 2 bits. They share one byte; the other 3 bits stay 0."});
  record.fields.push_back(
      {"bridge_txn_tag", 2, "model-assumption",
       "Distinguishes a bridge attempt from AXI ID reuse. Not a UCIe or AXI field."});
  record.fields.push_back(
      {"fragment_descriptor", kFragmentDescBytes, "project-defined",
       "index (1), count (1), application offset (2). Present on every fragment, including a single one."});
  record.fields.push_back(
      {"byte_enable", record.byte_enable_bytes, "specification-derived",
       "AXI WSTRB is one bit per data byte, stored in ceil(application/8) bytes. "
       "This is the signal width, not compression of a wider field. Omitted when the record carries no data."});
  record.fields.push_back(
      {"poison", record.poison_bytes, "project-defined",
       "One uncompressed byte per 64-bit granule (ceil(application/8)). "
       "Not bit-packed. Not AXI5 WPOISON. Omitted when the record carries no data."});
  record.fields.push_back(
      {"application", record.application_bytes, "project-defined",
       "Write or read data. Address-only requests and B responses use a separate application length."});
  return record;
}

EncodedRecord encode_opaque(const EncodeRequest& request) {
  EncodedRecord record;
  record.encoding = "opaque_header";
  record.application_bytes = std::max(0, request.application_bytes);
  record.prefix_bytes = std::max(0, request.opaque_header_bytes);
  push_n(record, RecordByte::Prefix, record.prefix_bytes);
  push_n(record, RecordByte::Application, record.application_bytes);
  record.metadata_bytes = record.prefix_bytes;
  record.fragments = 1;
  record.bytes_per_fragment.push_back(static_cast<int>(record.stream.size()));
  record.fits_one_flit = static_cast<int>(record.stream.size()) <= request.accepted_per_flit;
  record.fits_first_half = static_cast<int>(record.stream.size()) <= request.first_half_accepted;
  record.fields.push_back(
      {"opaque_header", record.prefix_bytes, "model-assumption",
       "Undifferentiated historical header. The study value 8 is not a project fact, "
       "and it does not represent address, strobes, or poison."});
  record.fields.push_back(
      {"byte_enable", 0, "model-assumption",
       "Not represented. Absence is not a claim that WSTRB costs nothing."});
  record.fields.push_back(
      {"poison", 0, "model-assumption",
       "Not represented. Absence is not compression and not a zero-cost poison encoding."});
  record.fields.push_back(
      {"application", record.application_bytes, "model-assumption",
       "Bytes after the opaque header. The historical campaign calls these the user payload."});
  return record;
}

}  // namespace

int record_prefix_bytes() { return kPrefixBytes; }
int record_fragment_desc_bytes() { return kFragmentDescBytes; }

int record_wstrb_bytes(int application_bytes, bool carries_data) {
  // @need-ids: AXI_ISSUE_L_AXI_020
  if (!carries_data || application_bytes <= 0) return 0;
  return (application_bytes + 7) / 8;
}

int record_poison_bytes(int application_bytes, bool carries_data) {
  // @need-ids: PROJECT_V05_POI_001
  if (!carries_data || application_bytes <= 0) return 0;
  return (application_bytes + 7) / 8;
}

int max_application_in_accepted(int accepted, bool carries_data) {
  const int fixed = kPrefixBytes + kFragmentDescBytes;
  if (accepted < fixed) return 0;
  if (!carries_data) return accepted - fixed;
  const int room = accepted - fixed;
  for (int app = room; app >= 0; --app) {
    if (app + body_overhead(app, true) <= room) return app;
  }
  return 0;
}

EncodedRecord encode_record(const EncodeRequest& request) {
  if (request.encoding == "v05_axi4_mm_record_p2") return encode_bridge_record(request);
  return encode_opaque(request);
}

int application_bytes_in_encoded_slice(const EncodedRecord& record, int message_offset, int proto_bytes) {
  if (proto_bytes <= 0 || record.stream.empty()) return 0;
  const int begin = std::max(0, message_offset);
  const int end = std::min(static_cast<int>(record.stream.size()), begin + proto_bytes);
  int count = 0;
  for (int i = begin; i < end; ++i) {
    if (record.stream[static_cast<std::size_t>(i)] == RecordByte::Application) ++count;
  }
  return count;
}

}  // namespace ucie
