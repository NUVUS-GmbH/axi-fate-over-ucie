#include "ucie/flit_format.hpp"

#include <cmath>
#include <utility>

namespace ucie {
namespace {

TransportPlan emit_from(const FormatLayout& layout, int used, std::vector<ProtoSlice>& slices) {
  TransportPlan plan;
  plan.format = layout.number;
  plan.protocol_used = used;
  plan.pad_bytes = layout.protocol_bytes - used;
  plan.reserved_bytes = layout.reserved_bytes;
  plan.optional_ignored_bytes = layout.optional_ignored_bytes;
  plan.header_bytes = layout.header_bytes;
  plan.crc_bytes = layout.crc_bytes;
  plan.slices.swap(slices);
  return plan;
}

}  // namespace

bool streaming_layout(int format, FormatLayout& out) {
  // Figure 3-21 / 3-25. Protocol bytes are only the "from Protocol Layer"
  // bytes. Reserved bytes are not protocol payload. CRC sits at the end of
  // @need-ids: UCIE20_CRC_001, UCIE20_CRC_003
  // each 128B half (bytes 126-127 and 254-255).
  // @need-ids: UCIE20_FMT_001
  if (format == 5) {
    out = FormatLayout{};
    out.number = 5;
    out.official_name = "Latency-Optimized 256B without Optional Bytes Flit";
    out.reserved_bytes = 14;  // 4B in half 0 + 10B in half 1
    out.protocol_bytes = 236;
    out.first_half_protocol = 120;  // 62B + 58B
    out.second_half_protocol = 116;  // 64B + 52B
    out.figure = "UCIe 2.0 Figure 3-21 (Streaming Protocol)";
    return true;
  }
  // @need-ids: UCIE20_FMT_001
  if (format == 6) {
    out = FormatLayout{};
    out.number = 6;
    out.official_name = "Latency-Optimized 256B with Optional Bytes Flit";
    out.reserved_bytes = 0;
    out.protocol_bytes = 250;  // 62+62+64+62
    out.first_half_protocol = 124;
    out.second_half_protocol = 126;
    out.figure = "UCIe 2.0 Figure 3-25 (Streaming Protocol)";
    return true;
  }
  return false;
}

long long wire_time_ps(int nbytes, int width, double speed_gts) {
  // @need-ids: UCIE20_RTY_009
  if (nbytes <= 0 || width <= 0 || !(speed_gts > 0)) return 0;
  const double ps = (static_cast<double>(nbytes) * 8.0 * 1000.0) / (static_cast<double>(width) * speed_gts);
  return static_cast<long long>(std::llround(ps));
}

ProtoSlice slice_from(const Flit& logical, int offset, int bytes, bool completes, bool in_first_half) {
  ProtoSlice s;
  s.logical_id = logical.logical_id;
  s.slot = logical.slot;
  s.guest_id = logical.guest_id;
  s.axi_id = logical.axi_id;
  s.role = logical.role;
  s.beat_index = logical.beat_index;
  s.proto_offset = offset;
  s.proto_bytes = bytes;
  s.completes_logical = completes;
  s.wholly_in_first_half = in_first_half;
  s.axis_segment = logical.axis_segment || logical.role == FlitRole::StreamSegment;
  s.tlast = logical.tlast;
  s.tkeep = logical.tkeep;
  s.tid = logical.tid;
  s.tdest = logical.tdest;
  s.tuser = logical.tuser;
  s.tdata = logical.tdata;
  s.valid_bytes = logical.valid_bytes;
  s.packet_op_id = logical.packet_op_id;
  s.bridge_token = logical.bridge_token;
  s.bridge_generation = logical.bridge_generation;
  s.resp = logical.resp;
  s.parity_error = logical.parity_error;
  return s;
}

Flit flit_from_plan(const TransportPlan& plan, int format) {
  Flit flit;
  flit.transport = true;
  flit.format_number = format;
  flit.proto_bytes = plan.protocol_used;
  flit.pad_bytes = plan.pad_bytes;
  flit.slices = plan.slices;
  flit.crc_ok = true;
  flit.crc0_ok = true;
  flit.crc1_ok = true;
  if (!plan.slices.empty()) {
    const auto& s = plan.slices.front();
    flit.logical_id = s.logical_id;
    flit.slot = s.slot;
    flit.guest_id = s.guest_id;
    flit.axi_id = s.axi_id;
    flit.role = s.role;
    flit.beat_index = s.beat_index;
    flit.axis_segment = s.axis_segment;
    flit.tlast = s.tlast;
    flit.bridge_token = s.bridge_token;
    flit.bridge_generation = s.bridge_generation;
    flit.resp = s.resp;
  }
  bool all_complete = !plan.slices.empty();
  for (const auto& s : plan.slices) {
    if (!s.completes_logical) all_complete = false;
  }
  flit.completes_logical = all_complete;
  return flit;
}

PackAudit audit_plan(const TransportPlan& plan, const FormatLayout& layout) {
  PackAudit audit;
  const int sum = plan.header_bytes + plan.protocol_used + plan.pad_bytes + plan.reserved_bytes +
                  plan.optional_ignored_bytes + plan.crc_bytes;
  if (plan.header_bytes != layout.header_bytes || plan.crc_bytes != layout.crc_bytes ||
      plan.reserved_bytes != layout.reserved_bytes ||
      plan.optional_ignored_bytes != layout.optional_ignored_bytes) {
    audit.reason = "header/crc/reserved/optional-ignored do not match the format layout";
    return audit;
  }
  if (plan.protocol_used < 0 || plan.pad_bytes < 0 || plan.protocol_used + plan.pad_bytes != layout.protocol_bytes) {
    audit.reason = "protocol used+pad != format protocol capacity";
    return audit;
  }
  if (sum != layout.flit_bytes) {
    audit.reason = "flit regions do not sum to 256 bytes";
    return audit;
  }
  int cursor = 0;
  for (const auto& s : plan.slices) {
    if (s.proto_bytes <= 0 || s.proto_offset != cursor) {
      audit.reason = "slice offsets are not a dense prefix of the protocol region";
      return audit;
    }
    const bool expect_half = (s.proto_offset + s.proto_bytes) <= layout.first_half_protocol;
    if (s.wholly_in_first_half != expect_half) {
      audit.reason = "first-half flag does not match the format's first-half capacity";
      return audit;
    }
    cursor += s.proto_bytes;
  }
  if (cursor != plan.protocol_used) {
    audit.reason = "slices do not cover protocol_used";
    return audit;
  }
  audit.ok = true;
  audit.reason = "ok";
  return audit;
}

std::vector<TransportPlan> pack_bytes(const FormatLayout& layout, const Flit& logical, int protocol_bytes,
                                      bool flush_tail) {
  std::vector<TransportPlan> out;
  if (protocol_bytes <= 0) protocol_bytes = 1;
  int left = protocol_bytes;
  int used = 0;
  std::vector<ProtoSlice> slices;
  while (left > 0) {
    const int room = layout.protocol_bytes - used;
    const int take = left < room ? left : room;
    const int offset = used;
    const int message_at = protocol_bytes - left;
    left -= take;
    const bool completes = left == 0;
    const bool in_half = (offset + take) <= layout.first_half_protocol;
    auto slice = slice_from(logical, offset, take, completes, in_half);
    slice.message_offset = message_at;
    slices.push_back(std::move(slice));
    used += take;
    if (used == layout.protocol_bytes) {
      out.push_back(emit_from(layout, used, slices));
      used = 0;
    }
  }
  if (flush_tail && used > 0) {
    out.push_back(emit_from(layout, used, slices));
  }
  return out;
}

std::vector<TransportPlan> pack_separate(const Flit& logical, int protocol_bytes, const FormatLayout& layout) {
  return pack_bytes(layout, logical, protocol_bytes, true);
}

DensePacker::DensePacker(FormatLayout layout) : layout_(std::move(layout)) {}

void DensePacker::rebind(FormatLayout layout) {
  layout_ = std::move(layout);
  used_ = 0;
  open_stream_ = false;
  slices_.clear();
}

std::vector<TransportPlan> DensePacker::append(const Flit& logical, int protocol_bytes) {
  std::vector<TransportPlan> out;
  if (protocol_bytes <= 0) protocol_bytes = 1;
  int left = protocol_bytes;
  const bool stream = logical.axis_segment || logical.role == FlitRole::StreamSegment;
  while (left > 0) {
    const int room = layout_.protocol_bytes - used_;
    const int take = left < room ? left : room;
    const int offset = used_;
    const int message_at = protocol_bytes - left;
    left -= take;
    const bool completes = left == 0;
    const bool in_half = (offset + take) <= layout_.first_half_protocol;
    auto slice = slice_from(logical, offset, take, completes, in_half);
    slice.message_offset = message_at;
    slices_.push_back(std::move(slice));
    used_ += take;
    if (stream && !logical.tlast && completes) open_stream_ = true;
    if (stream && logical.tlast && completes) open_stream_ = false;
    if (!stream && completes) open_stream_ = false;
    if (used_ == layout_.protocol_bytes) out.push_back(emit());
  }
  return out;
}

std::vector<TransportPlan> DensePacker::flush() {
  std::vector<TransportPlan> out;
  if (used_ > 0) out.push_back(emit());
  open_stream_ = false;
  return out;
}

TransportPlan DensePacker::emit() {
  auto plan = emit_from(layout_, used_, slices_);
  used_ = 0;
  return plan;
}

int application_bytes_in_slice(int message_offset, int proto_bytes, int bridge_header_bytes) {
  if (proto_bytes <= 0) return 0;
  const int begin = message_offset < 0 ? 0 : message_offset;
  const int end = begin + proto_bytes;
  const int header_end = bridge_header_bytes > 0 ? bridge_header_bytes : 0;
  const int app_begin = begin > header_end ? begin : header_end;
  const int app_end = end > header_end ? end : header_end;
  return app_end > app_begin ? app_end - app_begin : 0;
}

int user_capacity(const FormatLayout& layout, int bridge_header_bytes) {
  const int n = layout.protocol_bytes - bridge_header_bytes;
  return n > 0 ? n : 0;
}

int first_half_user_capacity(const FormatLayout& layout, int bridge_header_bytes) {
  const int n = layout.first_half_protocol - bridge_header_bytes;
  return n > 0 ? n : 0;
}

TransportTiming time_separate(int format, int protocol_bytes, const char* delivery, int width, double speed_gts,
                              long long prop_ps, long long crc_check_ps) {
  TransportTiming t;
  FormatLayout layout;
  if (!streaming_layout(format, layout) || protocol_bytes <= 0) return t;
  const auto plans = pack_bytes(layout, Flit{}, protocol_bytes, true);
  t.flits = static_cast<int>(plans.size());
  const long long flit_ps = wire_time_ps(layout.flit_bytes, width, speed_gts);
  const long long half_ps = wire_time_ps(layout.half_bytes, width, speed_gts);
  t.tx_finish_ps = flit_ps * t.flits;
  const bool half = delivery != nullptr && std::string(delivery) == "half";
  bool last_on_half = false;
  if (!plans.empty()) {
    const auto& last = plans.back();
    t.pad_bytes = last.pad_bytes;
    t.protocol_bytes = protocol_bytes;
    last_on_half = !last.slices.empty() && last.slices.back().wholly_in_first_half &&
                   last.slices.back().completes_logical;
  }
  t.completes_on_first_half = half && last_on_half && t.flits == 1;
  long long last_eligible = flit_ps;
  if (t.completes_on_first_half) last_eligible = half_ps;
  else last_eligible = flit_ps;
  // Preceding flits are fully serialized before the last flit starts. This
  // scheduler does not pipeline flits; the SystemC model can, when the
  // single-inflight slot is off and credits remain.
  const long long start_of_last = flit_ps * (t.flits > 0 ? t.flits - 1 : 0);
  t.eligible_ps = start_of_last + last_eligible + prop_ps + crc_check_ps;
  return t;
}

namespace {

void fill_slots(BufferProvision& p, const FormatLayout& layout, int slots) {
  p.slots = slots;
  p.wire_bytes_per_slot = layout.flit_bytes;
  p.protocol_bytes_per_slot = layout.protocol_bytes;
  p.wire_bytes = slots * layout.flit_bytes;
  p.protocol_capacity_bytes = slots * layout.protocol_bytes;
  p.application_capacity_bytes = slots * p.application_bytes_per_slot;
}

}  // namespace

BufferProvision provision_buffer(const FormatLayout& layout, const std::string& mode_in, int requested_slots,
                                 int requested_bytes, int bridge_header_bytes) {
  BufferProvision p;
  p.wire_bytes_per_slot = layout.flit_bytes;
  p.protocol_bytes_per_slot = layout.protocol_bytes;
  const int header = bridge_header_bytes > 0 ? bridge_header_bytes : 0;
  p.application_bytes_per_slot = layout.protocol_bytes > header ? layout.protocol_bytes - header : 0;
  std::string mode = mode_in;
  if (mode == "wire_flits") mode = "flit_slots";
  if (mode == "usable_bytes") mode = "usable_at_least";
  p.mode = mode;

  if (mode == "flit_slots") {
    p.budgeted = "flit_slots";
    p.requested_slots = requested_slots;
    p.same_pool_as_flit_slots = true;
    if (requested_slots < 1) {
      p.rounding = "refused";
      p.reason = "flit-slot request is below one slot; no slot allocated";
      return p;
    }
    p.ok = true;
    p.rounding = "exact";
    fill_slots(p, layout, requested_slots);
    p.reason =
        "equal flit-slot capacity; both formats are 256 B on the wire, so the same slot count is the same wire-byte pool";
    return p;
  }

  if (mode == "wire_bytes") {
    p.budgeted = "wire_bytes";
    p.requested_bytes = requested_bytes;
    if (layout.flit_bytes <= 0 || requested_bytes < layout.flit_bytes) {
      p.rounding = "refused";
      p.reason = "wire-byte budget cannot hold one 256 B flit; no slot allocated";
      return p;
    }
    const int slots = requested_bytes / layout.flit_bytes;
    p.ok = true;
    p.rounding = (requested_bytes % layout.flit_bytes == 0) ? "exact" : "floor";
    p.same_pool_as_flit_slots = requested_bytes % layout.flit_bytes == 0;
    fill_slots(p, layout, slots);
    p.reason = p.same_pool_as_flit_slots
                   ? "requested wire bytes are a multiple of 256, so this is the same pool as that many flit slots on both formats"
                   : "floor to whole flits; effective wire bytes are below the request and are not equal to it";
    return p;
  }

  if (mode == "usable_at_least" || mode == "usable_strict") {
    p.budgeted = "allocated_application_bytes";
    p.requested_bytes = requested_bytes;
    p.same_pool_as_flit_slots = false;
    if (p.application_bytes_per_slot <= 0) {
      p.rounding = "refused";
      p.reason = "bridge header leaves no application bytes in the protocol region; no slot allocated";
      return p;
    }
    if (requested_bytes < p.application_bytes_per_slot) {
      if (mode == "usable_strict") {
        p.rounding = "refused";
        p.slots = 0;
        p.reason =
            "strict allocated-application budget cannot hold one transport unit; no slot allocated above the budget";
        return p;
      }
      p.ok = true;
      p.rounding = "ceil";
      fill_slots(p, layout, 1);
      p.reason =
          "at-least provisioning rounds up to one slot; effective application capacity exceeds the request and is not an equal-byte claim";
      return p;
    }
    if (mode == "usable_at_least") {
      const int slots = (requested_bytes + p.application_bytes_per_slot - 1) / p.application_bytes_per_slot;
      p.ok = true;
      p.rounding = (requested_bytes % p.application_bytes_per_slot == 0) ? "exact" : "ceil";
      fill_slots(p, layout, slots);
      p.reason =
          "at least the requested allocated application capacity; a ceil to whole slots can exceed the request and is not equal effective capacity";
      return p;
    }
    const int slots = requested_bytes / p.application_bytes_per_slot;
    p.ok = true;
    p.rounding = (requested_bytes % p.application_bytes_per_slot == 0) ? "exact" : "floor";
    fill_slots(p, layout, slots);
    p.reason =
        "strict floor so allocated application capacity does not exceed the request; unequal per-slot capacities stay unequal";
    return p;
  }

  p.rounding = "refused";
  p.reason = "unknown buffer mode; no slot allocated";
  return p;
}

std::uint8_t odd_parity_bit(std::uint8_t value) {
  // @need-ids: AXIS_ISSUE_B_STR_015
  int ones = 0;
  for (int i = 0; i < 8; ++i) ones += (value >> i) & 1;
  return (ones % 2 == 0) ? 1 : 0;
}

bool tdata_parity_ok(const std::uint8_t* bytes, int n, const std::uint8_t* chk) {
  // @need-ids: AXIS_ISSUE_B_STR_015
  if (bytes == nullptr || chk == nullptr || n < 0) return false;
  for (int i = 0; i < n; ++i) {
    if (odd_parity_bit(bytes[i]) != chk[i]) return false;
  }
  return true;
}

namespace {

void count_roles(FlitByteMap& map) {
  map.header = map.protocol = map.optional = map.reserved = map.crc = 0;
  for (int i = 0; i < 256; ++i) {
    switch (map.role[i]) {
      case ByteRole::Header: ++map.header; break;
      case ByteRole::Protocol: ++map.protocol; break;
      case ByteRole::Optional: ++map.optional; break;
      case ByteRole::Reserved: ++map.reserved; break;
      case ByteRole::Crc: ++map.crc; break;
    }
  }
}

void paint(ByteRole* role, int begin, int end, ByteRole value) {
  for (int i = begin; i < end; ++i) role[i] = value;
}

std::vector<AcceptedSpan> spans_of(const FlitByteMap& map, bool want_optional, bool want_protocol,
                                   bool want_reserved) {
  std::vector<AcceptedSpan> out;
  int i = 0;
  while (i < 256) {
    const ByteRole role = map.role[i];
    const bool take = (want_protocol && role == ByteRole::Protocol) ||
                      (want_optional && role == ByteRole::Optional) ||
                      (want_reserved && role == ByteRole::Reserved);
    if (!take) {
      ++i;
      continue;
    }
    const int begin = i;
    while (i < 256) {
      const ByteRole next = map.role[i];
      const bool still = (want_protocol && next == ByteRole::Protocol) ||
                         (want_optional && next == ByteRole::Optional) ||
                         (want_reserved && next == ByteRole::Reserved);
      if (!still) break;
      ++i;
    }
    AcceptedSpan span;
    span.flit_offset = begin;
    span.length = i - begin;
    span.half = begin < 128 ? 0 : 1;
    out.push_back(span);
  }
  return out;
}

int span_length_in_half(const std::vector<AcceptedSpan>& spans, int half) {
  int n = 0;
  for (const auto& span : spans) {
    if (span.half == half) n += span.length;
  }
  return n;
}

}  // namespace

bool streaming_byte_map(int format, FlitByteMap& out) {
  out = FlitByteMap{};
  out.format = format;
  // @need-ids: PROJECT_V05_FDI_002, PROJECT_V08_DIR_002, UCIE20_FDI_002
  // Both figures are four 64-byte rows. Header is bytes 0-1. CRC0 is bytes
  // 126-127. CRC1 is bytes 254-255. Chunk sizes are the "from Protocol Layer"
  // labels on the Streaming figures.
  if (format == 5) {
    // Figure 3-21 Streaming: chunk0 62, chunk1 58, 4 reserved, chunk2 64,
    // chunk3 52, 10 reserved.
    // @need-ids: UCIE20_FMT_002
    paint(out.role, 0, 2, ByteRole::Header);
    paint(out.role, 2, 64, ByteRole::Protocol);
    paint(out.role, 64, 122, ByteRole::Protocol);
    paint(out.role, 122, 126, ByteRole::Reserved);
    // @need-ids: UCIE20_CRC_001
    paint(out.role, 126, 128, ByteRole::Crc);
    paint(out.role, 128, 192, ByteRole::Protocol);
    paint(out.role, 192, 244, ByteRole::Protocol);
    paint(out.role, 244, 254, ByteRole::Reserved);
    paint(out.role, 254, 256, ByteRole::Crc);
    out.figure = "UCIe 2.0 Figure 3-21 (Streaming Protocol)";
  } else if (format == 6) {
    // Figure 3-25 Streaming: chunk0 62, chunk1 62, chunk2 64, chunk3 62.
    // The 4 bytes at 122-125 and the 10 bytes at 244-253 are the optional
    // protocol bytes. They are not reserved and they are not copied from
    // Format 5's protocol region.
    paint(out.role, 0, 2, ByteRole::Header);
    paint(out.role, 2, 64, ByteRole::Protocol);
    paint(out.role, 64, 122, ByteRole::Protocol);
    // @need-ids: UCIE20_FMT_001
    paint(out.role, 122, 126, ByteRole::Optional);
    paint(out.role, 126, 128, ByteRole::Crc);
    paint(out.role, 128, 192, ByteRole::Protocol);
    paint(out.role, 192, 244, ByteRole::Protocol);
    paint(out.role, 244, 254, ByteRole::Optional);
    paint(out.role, 254, 256, ByteRole::Crc);
    out.figure = "UCIe 2.0 Figure 3-25 (Streaming Protocol)";
  } else {
    return false;
  }
  count_roles(out);
  out.ok = out.header + out.protocol + out.optional + out.reserved + out.crc == 256;
  return out.ok;
}

// @need-ids: PROJECT_V05_DD_006, PROJECT_V05_POI_009, UCIE20_FMT_001
AcceptedGeometry accepted_geometry(int format, const std::string& policy_in) {
  AcceptedGeometry geo;
  geo.policy = policy_in == "zero" ? "zero" : "use";
  FlitByteMap map;
  if (!streaming_byte_map(format, map)) {
    streaming_layout(6, geo.layout);
    geo.derivation = "unknown format; no accepted geometry";
    return geo;
  }
  const bool accept_optional = geo.policy == "use";
  geo.accepted = spans_of(map, accept_optional, true, false);
  geo.optional_spans = spans_of(map, true, false, false);
  geo.optional_positions = map.optional;
  geo.reserved_positions = map.reserved;
  geo.optional_ignored = accept_optional ? 0 : map.optional;
  geo.raw_protocol_positions = map.protocol + map.optional;
  geo.first_half_accepted = span_length_in_half(geo.accepted, 0);
  geo.second_half_accepted = span_length_in_half(geo.accepted, 1);
  int accepted = 0;
  for (const auto& span : geo.accepted) accepted += span.length;
  geo.layout.number = format;
  geo.layout.official_name = format == 6 ? "Latency-Optimized 256B with Optional Bytes Flit"
                                        : "Latency-Optimized 256B without Optional Bytes Flit";
  geo.layout.figure = format == 6 ? "UCIe 2.0 Figure 3-25 (Streaming Protocol)"
                                  : "UCIe 2.0 Figure 3-21 (Streaming Protocol)";
  geo.layout.protocol_bytes = accepted;
  geo.layout.first_half_protocol = geo.first_half_accepted;
  geo.layout.second_half_protocol = geo.second_half_accepted;
  geo.layout.reserved_bytes = map.reserved;
  geo.layout.optional_ignored_bytes = geo.optional_ignored;
  geo.layout.header_bytes = map.header;
  geo.layout.crc_bytes = map.crc;
  geo.ok = accepted + geo.optional_ignored + map.reserved + map.header + map.crc == 256 &&
           geo.first_half_accepted + geo.second_half_accepted == accepted;
  geo.derivation =
      "accepted spans are the Protocol positions on the Streaming byte map"
      + std::string(accept_optional ? ", plus Optional positions" : ", excluding Optional positions");
  return geo;
}

int flit_byte_for_accepted(const AcceptedGeometry& geo, int accepted_offset) {
  if (accepted_offset < 0) return -1;
  int cursor = 0;
  for (const auto& span : geo.accepted) {
    if (accepted_offset < cursor + span.length) return span.flit_offset + (accepted_offset - cursor);
    cursor += span.length;
  }
  return -1;
}

void place_slices_on_flit(TransportPlan& plan, const AcceptedGeometry& geo) {
  plan.optional_ignored_bytes = geo.optional_ignored;
  std::vector<ProtoSlice> placed;
  for (const auto& slice : plan.slices) {
    int off = slice.proto_offset;
    int left = slice.proto_bytes;
    int message = slice.message_offset;
    if (left <= 0) continue;
    while (left > 0) {
      int span_end = -1;
      int cursor = 0;
      for (const auto& span : geo.accepted) {
        if (off < cursor + span.length) {
          span_end = cursor + span.length;
          break;
        }
        cursor += span.length;
      }
      if (span_end < 0 || span_end <= off) break;
      const int take = left < (span_end - off) ? left : (span_end - off);
      ProtoSlice piece = slice;
      piece.proto_offset = off;
      piece.proto_bytes = take;
      piece.message_offset = message;
      piece.flit_byte = flit_byte_for_accepted(geo, off);
      const int end_flit = piece.flit_byte < 0 ? 256 : piece.flit_byte + take;
      // @need-ids: UCIE20_FDI_001
      piece.wholly_in_first_half = piece.flit_byte >= 0 && end_flit <= geo.layout.half_bytes;
      piece.completes_logical = slice.completes_logical && left == take;
      placed.push_back(piece);
      off += take;
      message += take;
      left -= take;
    }
  }
  plan.slices.swap(placed);
}

// @need-ids: UCIE20_CRC_001, UCIE20_FMT_001
ReceiveAccount account_received_flit(const FlitByteMap& map, const std::string& policy,
                                     const std::uint8_t* flit) {
  ReceiveAccount account;
  const bool ignore_optional = policy == "zero";
  for (int i = 0; i < 256; ++i) {
    const std::uint8_t value = flit == nullptr ? 0 : flit[i];
    switch (map.role[i]) {
      case ByteRole::Header: ++account.header; break;
      case ByteRole::Crc: ++account.crc; break;
      case ByteRole::Reserved: ++account.ignored_reserved; break;
      case ByteRole::Optional:
        if (ignore_optional) {
          ++account.ignored_optional;
          if (value != 0) ++account.optional_nonzero;
        } else {
          ++account.accepted;
        }
        break;
      case ByteRole::Protocol: ++account.accepted; break;
    }
  }
  return account;
}

// @need-ids: UCIE20_RTN_001
bool protocol_layer_may_request_fdi_retrain(int format) { return format == 1; }

TimingParts attribute_timing(const AcceptedGeometry& geo, int protocol_bytes, const char* delivery,
                             int link_width, double speed_gts, long long prop_ps, long long crc_check_ps,
                             long long pack_flush_ps, int fdi_width_bits) {
  TimingParts timing;
  timing.delivery = delivery == nullptr ? "full" : delivery;
  timing.pack_flush_ps = pack_flush_ps > 0 ? pack_flush_ps : 0;
  timing.propagation_ps = prop_ps > 0 ? prop_ps : 0;
  timing.integrity_ps = crc_check_ps > 0 ? crc_check_ps : 0;
  // @need-ids: PROJECT_V05_FDI_001
  // FDI transfer count uses the configured datapath width. The profile default is 512 bits.
  timing.fdi_width_bits = fdi_width_bits;
  timing.fdi_duration_status = "unresolved_no_clock_no_handshake";
  timing.schedule = "link_bit_serial_not_fdi";
  timing.half_effect_status =
      timing.delivery == "half" ? "unresolved_cancel_lifecycle" : "not_exercised";
  if (!geo.ok || protocol_bytes <= 0) return timing;
  const auto plans = pack_bytes(geo.layout, Flit{}, protocol_bytes, true);
  timing.flits = static_cast<int>(plans.size());
  timing.protocol_bytes = protocol_bytes;
  const long long flit_ps = wire_time_ps(geo.layout.flit_bytes, link_width, speed_gts);
  const long long half_ps = wire_time_ps(geo.layout.half_bytes, link_width, speed_gts);
  timing.link_serialization_ps = flit_ps * timing.flits;
  bool last_on_half = false;
  if (!plans.empty()) {
    const auto& last = plans.back();
    last_on_half = !last.slices.empty() && last.slices.back().wholly_in_first_half &&
                   last.slices.back().completes_logical;
  }
  // @need-ids: UCIE20_FDI_001
  // The adapter can present a completing first-half slice of the last flit
  // before that flit's second half. Preceding flits are still fully serialized.
  // @need-ids: PROJECT_V08_DIR_004
  // This is a schedule fact. It is not pl_flit_cancel and it is not an
  // effect-safety result. time_separate keeps its single-flit gate.
  timing.completes_on_first_half = timing.delivery == "half" && last_on_half;
  const long long last_eligible = timing.completes_on_first_half ? half_ps : flit_ps;
  const long long start_of_last = flit_ps * (timing.flits > 0 ? timing.flits - 1 : 0);
  timing.receiver_eligible_ps =
      timing.pack_flush_ps + start_of_last + last_eligible + timing.propagation_ps + timing.integrity_ps;
  const int datapath = fdi_width_bits > 0 ? fdi_width_bits / 8 : 0;
  if (datapath > 0 && geo.layout.flit_bytes % datapath == 0) {
    timing.fdi_transfers = (geo.layout.flit_bytes / datapath) * timing.flits;
  }
  return timing;
}

}  // namespace ucie
