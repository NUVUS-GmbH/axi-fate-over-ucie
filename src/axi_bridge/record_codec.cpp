#include "axi_bridge/record_codec.hpp"

#include "ucie/bridge_encoding.hpp"
#include "ucie/flit_format.hpp"

#include <array>
#include <algorithm>

namespace ucie {
namespace axi_bridge {
namespace {

int log2_pow2(int n) {
  if (n <= 0 || (n & (n - 1)) != 0) return -1;
  int s = 0;
  while ((1 << s) < n) ++s;
  return s;
}

bool channel_has_resp_byte(Channel channel) {
  return channel == Channel::B || channel == Channel::R;
}

int prefix_len(Channel channel) { return channel_has_resp_byte(channel) ? 15 : 14; }

struct Window {
  std::vector<std::uint64_t> addresses;
};

bool windows_for(const BurstSpec& spec, std::vector<Window>& out, std::string& reason) {
  out.clear();
  if (spec.burst == BurstKind::Wrap) {
    reason = "wrap_not_in_this_profile";
    return false;
  }
  if (spec.beats < 1 || spec.beats > 256) {
    reason = "beat_count";
    return false;
  }
  if (spec.axsize < 0 || spec.axsize > 6) {
    reason = "axsize";
    return false;
  }
  const int size = 1 << spec.axsize;
  if (spec.bus_bytes < size || log2_pow2(spec.bus_bytes) < 0) {
    reason = "bus_width";
    return false;
  }
  const std::uint64_t aligned = spec.start & ~static_cast<std::uint64_t>(size - 1);
  for (int beat = 0; beat < spec.beats; ++beat) {
    Window window;
    std::uint64_t lo = 0;
    std::uint64_t hi = 0;
    if (spec.burst == BurstKind::Fixed || beat == 0) {
      lo = spec.start;
      hi = aligned + static_cast<std::uint64_t>(size - 1);
    } else {
      const std::uint64_t base = aligned + static_cast<std::uint64_t>(beat) * static_cast<std::uint64_t>(size);
      lo = base;
      hi = base + static_cast<std::uint64_t>(size - 1);
    }
    if ((lo / static_cast<std::uint64_t>(spec.bus_bytes)) != (hi / static_cast<std::uint64_t>(spec.bus_bytes))) {
      reason = "beat_crosses_bus";
      return false;
    }
    for (std::uint64_t addr = lo; addr <= hi; ++addr) window.addresses.push_back(addr);
    out.push_back(std::move(window));
  }
  return true;
}

ByteOverride resolve_byte(const BurstSpec& spec, std::uint64_t address) {
  for (const auto& item : spec.overrides) {
    if (item.address == address) return item;
  }
  ByteOverride value;
  value.address = address;
  value.data = static_cast<std::uint8_t>(address & 0xffu);
  value.strobe = true;
  value.poison = false;
  return value;
}

void pack_bits(const std::vector<std::uint8_t>& bits, std::vector<std::uint8_t>& out) {
  out.assign(static_cast<std::size_t>((static_cast<int>(bits.size()) + 7) / 8), 0);
  for (std::size_t i = 0; i < bits.size(); ++i) {
    if (bits[i]) out[i / 8] = static_cast<std::uint8_t>(out[i / 8] | (1u << (i % 8)));
  }
}

std::vector<std::uint8_t> unpack_bits(const std::vector<std::uint8_t>& packed, int n) {
  std::vector<std::uint8_t> bits(static_cast<std::size_t>(n), 0);
  for (int i = 0; i < n; ++i) {
    const std::size_t byte = static_cast<std::size_t>(i / 8);
    if (byte < packed.size() && (packed[byte] & (1u << (i % 8))) != 0) bits[static_cast<std::size_t>(i)] = 1;
  }
  return bits;
}

std::vector<std::uint8_t> prefix_bytes(const BurstSpec& spec) {
  std::vector<std::uint8_t> out(static_cast<std::size_t>(prefix_len(spec.channel)), 0);
  out[0] = static_cast<std::uint8_t>(spec.channel);
  out[1] = static_cast<std::uint8_t>(spec.axi_id & 0xffu);
  for (int i = 0; i < 8; ++i) {
    out[static_cast<std::size_t>(2 + i)] =
        static_cast<std::uint8_t>((spec.start >> (8 * i)) & 0xffu);
  }
  out[10] = static_cast<std::uint8_t>(spec.beats - 1);
  out[11] = static_cast<std::uint8_t>((spec.axsize & 7) | ((static_cast<int>(spec.burst) & 3) << 3));
  out[12] = static_cast<std::uint8_t>(spec.tag & 0xffu);
  out[13] = static_cast<std::uint8_t>((spec.tag >> 8) & 0xffu);
  if (channel_has_resp_byte(spec.channel)) out[14] = spec.packet_resp;
  return out;
}

bool parse_prefix(const std::uint8_t* bytes, int n, BurstSpec& spec, std::string& reason) {
  if (n < 1) {
    reason = "prefix_short";
    return false;
  }
  const auto channel = static_cast<Channel>(bytes[0]);
  const int need = prefix_len(channel);
  if (n < need) {
    reason = "prefix_short";
    return false;
  }
  if (channel != Channel::Aw && channel != Channel::W && channel != Channel::B && channel != Channel::Ar &&
      channel != Channel::R) {
    reason = "channel";
    return false;
  }
  spec.channel = channel;
  spec.axi_id = bytes[1];
  spec.start = 0;
  for (int i = 0; i < 8; ++i) spec.start |= static_cast<std::uint64_t>(bytes[2 + i]) << (8 * i);
  spec.beats = static_cast<int>(bytes[10]) + 1;
  spec.axsize = bytes[11] & 7;
  spec.burst = static_cast<BurstKind>((bytes[11] >> 3) & 3);
  spec.tag = static_cast<std::uint16_t>(bytes[12] | (bytes[13] << 8));
  spec.packet_resp = channel_has_resp_byte(channel) ? bytes[14] : 0;
  // @need-ids: AXIS_ISSUE_B_STR_001, PROJECT_V05_STR_001
  // The internal stream is 512 bits, an integer number of bytes.
  spec.bus_bytes = kDataWidthBytes;
  // @need-ids: AXIS_ISSUE_B_STR_004, PROJECT_V05_STR_004
  // TUSER is one bit per byte, so its width is an integer multiple of the data width.
  spec.tuser_bits = kTuserBits;
  spec.user_present = true;
  // @need-ids: PROJECT_V05_STR_007
  spec.continuous_packets = false;
  if (spec.burst == BurstKind::Wrap) {
    reason = "wrap_not_in_this_profile";
    return false;
  }
  return true;
}

std::uint64_t granule_of(std::uint64_t address) { return address >> 3; }

// @need-ids: PROJECT_V05_POI_001
bool poison_consistent(const std::vector<AppByte>& linear, std::uint64_t& lo, int& count, std::string& reason) {
  if (linear.empty()) {
    lo = 0;
    count = 0;
    return true;
  }
  lo = granule_of(linear.front().address);
  std::uint64_t hi = lo;
  for (const auto& byte : linear) {
    lo = std::min(lo, granule_of(byte.address));
    hi = std::max(hi, granule_of(byte.address));
  }
  if (hi - lo > 100000) {
    reason = "granule_span";
    return false;
  }
  count = static_cast<int>(hi - lo) + 1;
  std::vector<int> seen(static_cast<std::size_t>(count), -1);
  for (const auto& byte : linear) {
    const int index = static_cast<int>(granule_of(byte.address) - lo);
    const int bit = byte.poison ? 1 : 0;
    if (seen[static_cast<std::size_t>(index)] < 0) seen[static_cast<std::size_t>(index)] = bit;
    else if (seen[static_cast<std::size_t>(index)] != bit) {
      reason = "inconsistent_user_bits";
      return false;
    }
  }
  return true;
}

int p2_size(int application, bool carries_data, int accepted) {
  EncodeRequest request;
  request.encoding = kEncodingP2;
  request.application_bytes = application;
  request.carries_data = carries_data;
  request.accepted_per_flit = accepted;
  request.first_half_accepted = accepted;
  const EncodedRecord record = encode_record(request);
  return static_cast<int>(record.stream.size());
}

int p2_poison(int application, bool carries_data) { return record_poison_bytes(application, carries_data); }

int p2_fragments(int application, bool carries_data, int accepted) {
  EncodeRequest request;
  request.encoding = kEncodingP2;
  request.application_bytes = application;
  request.carries_data = carries_data;
  request.accepted_per_flit = std::max(1, accepted);
  request.first_half_accepted = accepted;
  return encode_record(request).fragments;
}

bool take_into(const std::uint8_t*& cursor, int& left, std::vector<std::uint8_t>& dest, int& got, int expect) {
  const int need = expect - got;
  const int take = std::min(need, left);
  dest.insert(dest.end(), cursor, cursor + take);
  cursor += take;
  left -= take;
  got += take;
  return true;
}

bool beat_touches(const std::vector<AppByte>& group, std::uint64_t granule) {
  for (const auto& byte : group) {
    if (granule_of(byte.address) == granule) return true;
  }
  return false;
}

bool granule_closed(const std::vector<std::vector<AppByte>>& groups, std::uint64_t granule, int through) {
  // @need-ids: PROJECT_V05_POI_005
  for (int i = through + 1; i < static_cast<int>(groups.size()); ++i) {
    if (beat_touches(groups[static_cast<std::size_t>(i)], granule)) return false;
  }
  return true;
}

bool any_poison_in_granule(const std::vector<std::vector<AppByte>>& groups, std::uint64_t granule, int through) {
  // @need-ids: PROJECT_V05_POI_005
  for (int i = 0; i <= through && i < static_cast<int>(groups.size()); ++i) {
    for (const auto& byte : groups[static_cast<std::size_t>(i)]) {
      if (granule_of(byte.address) == granule && byte.poison) return true;
    }
  }
  return false;
}

struct WriteEvent {
  std::uint64_t address = 0;
  int source_beat = 0;
  int applied_at = 0;
  bool written = false;
  bool position = false;
  bool poison_granule = false;
};

void apply_group(const std::vector<AppByte>& group, int source_beat, int applied_at,
                 const std::vector<std::vector<AppByte>>& groups, int known_through, PoisonReaction reaction,
                 TargetContract contract, std::map<std::uint64_t, std::uint8_t>& memory,
                 std::map<std::uint64_t, bool>& marks, std::vector<WriteEvent>& log, bool& poison_seen) {
  for (const auto& byte : group) {
    const std::uint64_t granule = granule_of(byte.address);
    const bool poisoned = any_poison_in_granule(groups, granule, known_through);
    if (poisoned) poison_seen = true;
    bool write = byte.strobe;
    // @need-ids: PROJECT_V05_POI_005
    if (poisoned && reaction == PoisonReaction::MaskAndSlverr) write = false;
    if (contract == TargetContract::CounterexampleIgnoresStrobe) write = true;
    if (write) memory[byte.address] = byte.data;
    if (poisoned && reaction == PoisonReaction::AcceptMarkedOkay) marks[granule << 3] = true;
    WriteEvent event;
    event.address = byte.address;
    event.source_beat = source_beat;
    event.applied_at = applied_at;
    event.written = write;
    event.position = !byte.strobe;
    event.poison_granule = poisoned;
    log.push_back(event);
  }
}

}  // namespace

// @need-ids: AXI_ISSUE_L_AXI_011, PROJECT_V08_DIR_005
// Poison is one bit per 64 bits of data. The width is zero when poison is unused.
int axi5_poison_width(int data_width_bits) {
  if (data_width_bits <= 0) return 0;
  return (data_width_bits + 63) / 64;
}

// @need-ids: PROJECT_V05_POI_010
std::uint8_t or_user_bits(const std::uint8_t* user, int n) {
  std::uint8_t bit = 0;
  for (int i = 0; i < n; ++i) {
    if (user != nullptr && user[i]) bit = 1;
  }
  return bit;
}

const char* life_name(Life life) {
  switch (life) {
    case Life::Idle: return "idle";
    case Life::AddressAccepted: return "address_accepted";
    case Life::DataOpen: return "data_open";
    case Life::DataComplete: return "data_complete";
    case Life::HeldForReassembly: return "held_for_reassembly";
    case Life::Applied: return "applied";
    case Life::ResponseCreated: return "response_created";
    case Life::ResponseDelivered: return "response_delivered";
    case Life::ResetAbandoned: return "reset_abandoned";
  }
  return "unknown";
}

PathLabel internal_stream_label() {
  return PathLabel{"internal_amba_axi_stream", "UCIe Streaming", true, true};
}

// @need-ids: PROJECT_V05_FDI_003, PROJECT_V08_ATT_001, PROJECT_V08_DIR_001, UCIE20_NEG_002
PathLabel direct_fdi_label() {
  return PathLabel{"ucie_streaming_over_fdi", "UCIe Streaming", false, false};
}

BurstSpec spec_beats(Channel channel, std::uint64_t start, int axsize, int beats, std::uint32_t id) {
  BurstSpec spec;
  spec.channel = channel;
  spec.start = start;
  spec.axsize = axsize;
  spec.beats = beats;
  spec.axi_id = id;
  spec.burst = BurstKind::Incr;
  return spec;
}

bool Pipe::accept(const StreamBeat& beat) {
  // @need-ids: AXIS_ISSUE_B_STR_011
  if (!areset_n) {
    tvalid = false;
    return false;
  }
  // @need-ids: AXIS_ISSUE_B_STR_013
  tvalid = true;
  // @need-ids: PROJECT_V08_DIR_003
  // Receive data is accepted with TREADY held high. A low TREADY withholds the beat.
  if (!tready) return false;
  accepted.push_back(beat);
  // @need-ids: AXIS_ISSUE_B_STR_002
  if (beat.tlast) partial.clear();
  else partial.push_back(beat);
  tvalid = false;
  return true;
}

// @need-ids: AXIS_ISSUE_B_STR_011, PROJECT_V05_STR_011
void Pipe::reset() {
  areset_n = false;
  tvalid = false;
  partial.clear();
}

MappedBurst map_burst(const BurstSpec& spec) {
  MappedBurst mapped;
  // @need-ids: AXIS_ISSUE_B_STR_006, PROJECT_V05_STR_006, PROJECT_V08_EXC_007, PROJECT_V08_IDM_001, PROJECT_V08_IDM_002, PROJECT_V08_IDM_004, PROJECT_V08_IDM_006, PROJECT_V08_IDO_004
  if (spec.axi_id > 0xffu) {
    mapped.reason = "tid_exceeds_8_bits";
    return mapped;
  }
  if (static_cast<unsigned>(spec.channel) > 15u) {
    mapped.reason = "tdest_exceeds_experiment_width";
    return mapped;
  }
  // @need-ids: AXIS_ISSUE_B_STR_009, PROJECT_V05_STR_009
  if (!spec.user_present || spec.tuser_bits != spec.bus_bytes) {
    mapped.reason = !spec.user_present || spec.tuser_bits < spec.bus_bytes ? "insufficient_tuser" : "tuser_width";
    return mapped;
  }
  if (spec.channel == Channel::Aw || spec.channel == Channel::Ar || spec.channel == Channel::B) {
    if (spec.burst == BurstKind::Wrap) {
      mapped.reason = "wrap_not_in_this_profile";
      return mapped;
    }
    if (spec.beats < 1 || spec.beats > 256 || spec.axsize < 0 || spec.axsize > 6) {
      mapped.reason = "address_attributes";
      return mapped;
    }
    if (!spec.overrides.empty()) {
      mapped.reason = "address_or_response_packet_has_no_data";
      return mapped;
    }
    StreamBeat beat;
    beat.tdata.assign(static_cast<std::size_t>(spec.bus_bytes), 0);
    beat.tkeep.assign(static_cast<std::size_t>(spec.bus_bytes), 0);
    beat.tstrb.assign(static_cast<std::size_t>(spec.bus_bytes), 0);
    beat.tuser.assign(static_cast<std::size_t>(spec.bus_bytes), 0);
    // @need-ids: PROJECT_V08_IDM_003, PROJECT_V08_IDM_008
    beat.tid = static_cast<std::uint8_t>(spec.axi_id);
    // @need-ids: PROJECT_V05_STR_006, PROJECT_V08_IDM_010
    beat.tdest = static_cast<std::uint8_t>(spec.channel);
    beat.tlast = true;
    mapped.beats.push_back(std::move(beat));
    mapped.tlast_count = 1;
    mapped.ok = true;
    return mapped;
  }
  std::vector<Window> windows;
  if (!windows_for(spec, windows, mapped.reason)) return mapped;
  std::vector<std::uint64_t> covered;
  for (const auto& window : windows) {
    covered.insert(covered.end(), window.addresses.begin(), window.addresses.end());
  }
  for (const auto& item : spec.overrides) {
    if (std::find(covered.begin(), covered.end(), item.address) == covered.end()) {
      mapped.reason = "override_outside_transfer";
      return mapped;
    }
  }
  for (std::size_t i = 0; i < windows.size(); ++i) {
    StreamBeat beat;
    beat.tdata.assign(static_cast<std::size_t>(spec.bus_bytes), 0);
    beat.tkeep.assign(static_cast<std::size_t>(spec.bus_bytes), 0);
    beat.tstrb.assign(static_cast<std::size_t>(spec.bus_bytes), 0);
    beat.tuser.assign(static_cast<std::size_t>(spec.bus_bytes), 0);
    // @need-ids: PROJECT_V08_IDM_009
    beat.tid = static_cast<std::uint8_t>(spec.axi_id);
    beat.tdest = static_cast<std::uint8_t>(spec.channel);
    // @need-ids: AXIS_ISSUE_B_STR_002, PROJECT_V05_STR_002, PROJECT_V08_DIR_006
    beat.tlast = i + 1 == windows.size();
    std::vector<AppByte> group;
    for (std::uint64_t address : windows[i].addresses) {
      const ByteOverride value = resolve_byte(spec, address);
      const int lane = static_cast<int>(address % static_cast<std::uint64_t>(spec.bus_bytes));
      // @need-ids: AXIS_ISSUE_B_STR_003, PROJECT_V05_STR_003
      beat.tkeep[static_cast<std::size_t>(lane)] = 1;
      beat.tdata[static_cast<std::size_t>(lane)] = value.data;
      beat.tstrb[static_cast<std::size_t>(lane)] = value.strobe ? 1 : 0;
      // @need-ids: PROJECT_V05_POI_001
      beat.tuser[static_cast<std::size_t>(lane)] = value.poison ? 1 : 0;
      // @need-ids: AXIS_ISSUE_B_STR_007, PROJECT_V05_STR_007
      if (spec.continuous_packets && !value.strobe) {
        mapped.reason = "position_byte_forbidden_when_continuous";
        return mapped;
      }
      AppByte byte;
      byte.address = address;
      byte.data = value.data;
      byte.strobe = value.strobe;
      byte.poison = value.poison;
      group.push_back(byte);
      mapped.linear.push_back(byte);
    }
    // @need-ids: AXIS_ISSUE_B_STR_002
    if (beat.tlast) ++mapped.tlast_count;
    mapped.beats.push_back(std::move(beat));
    mapped.groups.push_back(std::move(group));
  }
  for (const auto& beat : mapped.beats) {
    for (std::size_t lane = 0; lane < beat.tkeep.size(); ++lane) {
      // @need-ids: AXIS_ISSUE_B_STR_005, PROJECT_V05_STR_005
      if (beat.tkeep[lane] == 0 && beat.tuser[lane] != 0) {
        mapped.reason = "poison_on_null_byte";
        return mapped;
      }
    }
  }
  mapped.ok = true;
  return mapped;
}

EncodedPacket encode_packet(const BurstSpec& spec, int accepted_capacity,
                            const std::vector<std::uint8_t>& tail, const char* encoding) {
  EncodedPacket packet;
  packet.encoding = encoding == nullptr ? kEncodingP3 : encoding;
  packet.tail_bytes = static_cast<int>(tail.size());
  packet.channel = spec.channel;
  packet.accepted_capacity = accepted_capacity;
  const MappedBurst mapped = map_burst(spec);
  if (!mapped.ok) {
    packet.reason = mapped.reason;
    return packet;
  }
  std::uint64_t lo = 0;
  int poison_count = 0;
  // @need-ids: PROJECT_V05_POI_001
  if (!poison_consistent(mapped.linear, lo, poison_count, packet.reason)) return packet;
  packet.granule_lo = lo;
  packet.application_bytes = static_cast<int>(mapped.linear.size());
  packet.application.resize(mapped.linear.size());
  std::vector<std::uint8_t> strobe_bits(mapped.linear.size(), 0);
  for (std::size_t i = 0; i < mapped.linear.size(); ++i) {
    packet.application[i] = mapped.linear[i].data;
    strobe_bits[i] = mapped.linear[i].strobe ? 1 : 0;
  }
  const bool read_data = spec.channel == Channel::R;
  if (read_data || spec.channel == Channel::Aw || spec.channel == Channel::Ar || spec.channel == Channel::B) {
    packet.wstrb.clear();
  } else {
    pack_bits(strobe_bits, packet.wstrb);
  }
  packet.wstrb_bytes = static_cast<int>(packet.wstrb.size());
  packet.poison.assign(static_cast<std::size_t>(poison_count), 0);
  for (const auto& byte : mapped.linear) {
    if (!byte.poison) continue;
    const int index = static_cast<int>(granule_of(byte.address) - lo);
    packet.poison[static_cast<std::size_t>(index)] = 1;
  }
  for (std::uint8_t value : packet.poison) {
    if (value > 1) {
      packet.reason = "poison_byte_not_boolean";
      return packet;
    }
  }
  packet.poison_bytes = poison_count;
  if (spec.channel == Channel::B) {
    packet.application.assign(4, 0);
    packet.application[0] = spec.packet_resp;
    packet.application_bytes = 4;
    packet.poison.clear();
    packet.poison_bytes = 0;
    packet.wstrb.clear();
    packet.wstrb_bytes = 0;
  }
  const std::vector<std::uint8_t> prefix = prefix_bytes(spec);
  packet.prefix_bytes = static_cast<int>(prefix.size());
  if (accepted_capacity < 4 + packet.prefix_bytes) {
    packet.reason = "capacity";
    return packet;
  }
  int app_left = packet.application_bytes;
  int be_left = packet.wstrb_bytes;
  int poi_left = packet.poison_bytes;
  int tail_left = static_cast<int>(tail.size());
  int app_at = 0;
  int be_at = 0;
  int poi_at = 0;
  int tail_at = 0;
  bool first = true;
  while (first || app_left > 0 || be_left > 0 || poi_left > 0 || tail_left > 0) {
    Fragment fragment;
    const int room0 = accepted_capacity - 4 - (first ? packet.prefix_bytes : 0);
    if (room0 < 0) {
      packet.reason = "capacity";
      return packet;
    }
    int room = room0;
    const int app_take = std::min(app_left, room);
    fragment.application_bytes = app_take;
    fragment.app_offset = app_at;
    room -= app_take;
    app_left -= app_take;
    const int be_take = std::min(be_left, room);
    fragment.wstrb_bytes = be_take;
    room -= be_take;
    be_left -= be_take;
    const int poi_take = std::min(poi_left, room);
    fragment.poison_bytes = poi_take;
    room -= poi_take;
    poi_left -= poi_take;
    const int tail_take = std::min(tail_left, room);
    tail_left -= tail_take;
    if (app_take == 0 && be_take == 0 && poi_take == 0 && tail_take == 0 &&
        (app_left > 0 || be_left > 0 || poi_left > 0 || tail_left > 0)) {
      packet.reason = "fragment_stall";
      return packet;
    }
    fragment.bytes.reserve(static_cast<std::size_t>(4 + (first ? packet.prefix_bytes : 0) + app_take + be_take +
                                                    poi_take + tail_take));
    fragment.bytes.push_back(0);
    fragment.bytes.push_back(0);
    fragment.bytes.push_back(static_cast<std::uint8_t>(fragment.app_offset & 0xff));
    fragment.bytes.push_back(static_cast<std::uint8_t>((fragment.app_offset >> 8) & 0xff));
    if (first) fragment.bytes.insert(fragment.bytes.end(), prefix.begin(), prefix.end());
    fragment.bytes.insert(fragment.bytes.end(), packet.application.begin() + app_at,
                          packet.application.begin() + app_at + app_take);
    fragment.bytes.insert(fragment.bytes.end(), packet.wstrb.begin() + be_at, packet.wstrb.begin() + be_at + be_take);
    fragment.bytes.insert(fragment.bytes.end(), packet.poison.begin() + poi_at, packet.poison.begin() + poi_at + poi_take);
    if (tail_take > 0) {
      fragment.bytes.insert(fragment.bytes.end(), tail.begin() + tail_at, tail.begin() + tail_at + tail_take);
    }
    app_at += app_take;
    be_at += be_take;
    poi_at += poi_take;
    tail_at += tail_take;
    first = false;
    packet.fragments_on_wire.push_back(std::move(fragment));
    if (packet.fragments_on_wire.size() > 64) {
      packet.reason = "too_many_fragments";
      return packet;
    }
  }
  const int count = static_cast<int>(packet.fragments_on_wire.size());
  for (int i = 0; i < count; ++i) {
    packet.fragments_on_wire[static_cast<std::size_t>(i)].bytes[0] = static_cast<std::uint8_t>(i);
    packet.fragments_on_wire[static_cast<std::size_t>(i)].bytes[1] = static_cast<std::uint8_t>(count);
  }
  packet.fragments = count;
  packet.record_bytes = 0;
  int poison_before_end = 0;
  for (int i = 0; i < count; ++i) {
    packet.record_bytes += static_cast<int>(packet.fragments_on_wire[static_cast<std::size_t>(i)].bytes.size());
    if (i + 1 < count) poison_before_end += packet.fragments_on_wire[static_cast<std::size_t>(i)].poison_bytes;
  }
  packet.poison_tail_deferred = count > 1 && poison_before_end < packet.poison_bytes;
  const bool p2_data = spec.channel == Channel::W || spec.channel == Channel::R;
  const int p2_app = spec.channel == Channel::B ? 4 : (p2_data ? packet.application_bytes : 0);
  packet.p2_poison_bytes = p2_poison(p2_app, spec.channel == Channel::W);
  packet.p2_record_bytes = p2_size(p2_app, spec.channel == Channel::W, accepted_capacity);
  packet.p2_fragments = p2_fragments(p2_app, spec.channel == Channel::W, accepted_capacity);
  packet.size_matches_p2 = packet.record_bytes == packet.p2_record_bytes && packet.poison_bytes == packet.p2_poison_bytes &&
                           packet.fragments == packet.p2_fragments;
  packet.ok = true;
  return packet;
}

DecodedPacket decode_packet(const std::vector<Fragment>& fragments) {
  DecodedPacket decoded;
  if (fragments.empty()) {
    decoded.reason = "empty";
    return decoded;
  }
  int app_got = 0;
  int be_got = 0;
  int poi_got = 0;
  int app_expect = 0;
  int be_expect = 0;
  int poi_expect = 0;
  bool have_prefix = false;
  std::vector<std::uint8_t> application;
  std::vector<std::uint8_t> wstrb;
  std::vector<std::uint8_t> poison;
  for (std::size_t index = 0; index < fragments.size(); ++index) {
    const auto& fragment = fragments[index];
    if (fragment.bytes.size() < 4) {
      decoded.reason = "descriptor_short";
      return decoded;
    }
    if (fragment.bytes[0] != index || fragment.bytes[1] != fragments.size()) {
      decoded.reason = "fragment_descriptor";
      return decoded;
    }
    const int app_offset = fragment.bytes[2] | (fragment.bytes[3] << 8);
    if (app_offset != app_got) {
      decoded.reason = "application_offset";
      return decoded;
    }
    int cursor = 4;
    if (index == 0) {
      if (!parse_prefix(fragment.bytes.data() + 4, static_cast<int>(fragment.bytes.size()) - 4, decoded.spec,
                        decoded.reason)) {
        return decoded;
      }
      cursor += prefix_len(decoded.spec.channel);
      have_prefix = true;
      std::vector<Window> windows;
      if (decoded.spec.channel == Channel::B) {
        app_expect = 4;
        be_expect = 0;
        poi_expect = 0;
      } else if (decoded.spec.channel == Channel::Aw || decoded.spec.channel == Channel::Ar) {
        app_expect = 0;
        be_expect = 0;
        poi_expect = 0;
      } else {
        if (!windows_for(decoded.spec, windows, decoded.reason)) return decoded;
        int bytes = 0;
        std::uint64_t lo = 0;
        std::uint64_t hi = 0;
        bool any = false;
        for (const auto& window : windows) {
          for (std::uint64_t address : window.addresses) {
            if (!any) {
              lo = hi = granule_of(address);
              any = true;
            }
            lo = std::min(lo, granule_of(address));
            hi = std::max(hi, granule_of(address));
            ++bytes;
          }
        }
        app_expect = bytes;
        be_expect = decoded.spec.channel == Channel::R || bytes == 0 ? 0 : (bytes + 7) / 8;
        poi_expect = any ? static_cast<int>(hi - lo) + 1 : 0;
      }
    }
    if (!have_prefix) {
      decoded.reason = "missing_prefix";
      return decoded;
    }
    const std::uint8_t* pointer = fragment.bytes.data() + cursor;
    int left = static_cast<int>(fragment.bytes.size()) - cursor;
    take_into(pointer, left, application, app_got, app_expect);
    take_into(pointer, left, wstrb, be_got, be_expect);
    take_into(pointer, left, poison, poi_got, poi_expect);
    if (left != 0) {
      decoded.reason = "trailing_bytes";
      return decoded;
    }
  }
  if (app_got != app_expect || be_got != be_expect || poi_got != poi_expect) {
    decoded.reason = poi_got != poi_expect ? "poison_missing" : "length";
    return decoded;
  }
  for (std::uint8_t value : poison) {
    if (value > 1) {
      decoded.reason = "poison_byte_not_boolean";
      return decoded;
    }
  }
  if (decoded.spec.channel == Channel::B) {
    if (application.size() != 4 || application[0] != decoded.spec.packet_resp) {
      decoded.reason = "bresp_echo";
      return decoded;
    }
    StreamBeat beat;
    beat.tdata.assign(kDataWidthBytes, 0);
    beat.tkeep.assign(kDataWidthBytes, 0);
    beat.tstrb.assign(kDataWidthBytes, 0);
    beat.tuser.assign(kDataWidthBytes, 0);
    beat.tid = static_cast<std::uint8_t>(decoded.spec.axi_id);
    beat.tdest = static_cast<std::uint8_t>(Channel::B);
    beat.tlast = true;
    decoded.beats.push_back(beat);
    decoded.packet_resp = decoded.spec.packet_resp;
    decoded.ok = true;
    return decoded;
  }
  std::vector<Window> windows;
  if (decoded.spec.channel != Channel::Aw && decoded.spec.channel != Channel::Ar) {
    if (!windows_for(decoded.spec, windows, decoded.reason)) return decoded;
  }
  const auto strobes = unpack_bits(wstrb, app_expect);
  std::uint64_t lo = 0;
  bool any = false;
  std::vector<std::uint64_t> addresses;
  for (const auto& window : windows) {
    for (std::uint64_t address : window.addresses) {
      if (!any) {
        lo = granule_of(address);
        any = true;
      }
      lo = std::min(lo, granule_of(address));
      addresses.push_back(address);
    }
  }
  if (static_cast<int>(addresses.size()) != app_expect) {
    decoded.reason = "address_map";
    return decoded;
  }
  int app_index = 0;
  for (std::size_t w = 0; w < windows.size(); ++w) {
    StreamBeat beat;
    beat.tdata.assign(kDataWidthBytes, 0);
    beat.tkeep.assign(kDataWidthBytes, 0);
    beat.tstrb.assign(kDataWidthBytes, 0);
    beat.tuser.assign(kDataWidthBytes, 0);
    beat.tid = static_cast<std::uint8_t>(decoded.spec.axi_id);
    beat.tdest = static_cast<std::uint8_t>(decoded.spec.channel);
    // @need-ids: PROJECT_V05_STR_002, PROJECT_V05_STR_003, PROJECT_V05_STR_006
    beat.tlast = w + 1 == windows.size();
    for (std::uint64_t address : windows[w].addresses) {
      const int lane = static_cast<int>(address % static_cast<std::uint64_t>(kDataWidthBytes));
      const std::uint8_t data = application[static_cast<std::size_t>(app_index)];
      const bool strobe = decoded.spec.channel == Channel::R ? true : strobes[static_cast<std::size_t>(app_index)] != 0;
      const int poison_index = static_cast<int>(granule_of(address) - lo);
      const bool poisoned = poison_index >= 0 && poison_index < static_cast<int>(poison.size()) &&
                            poison[static_cast<std::size_t>(poison_index)] != 0;
      beat.tkeep[static_cast<std::size_t>(lane)] = 1;
      beat.tdata[static_cast<std::size_t>(lane)] = data;
      beat.tstrb[static_cast<std::size_t>(lane)] = strobe ? 1 : 0;
      beat.tuser[static_cast<std::size_t>(lane)] = poisoned ? 1 : 0;
      AppByte byte;
      byte.address = address;
      byte.data = data;
      byte.strobe = strobe;
      byte.poison = poisoned;
      decoded.linear.push_back(byte);
      ++app_index;
    }
    decoded.beats.push_back(std::move(beat));
  }
  if (decoded.spec.channel == Channel::Aw || decoded.spec.channel == Channel::Ar) {
    StreamBeat beat;
    beat.tdata.assign(kDataWidthBytes, 0);
    beat.tkeep.assign(kDataWidthBytes, 0);
    beat.tstrb.assign(kDataWidthBytes, 0);
    beat.tuser.assign(kDataWidthBytes, 0);
    beat.tid = static_cast<std::uint8_t>(decoded.spec.axi_id);
    beat.tdest = static_cast<std::uint8_t>(decoded.spec.channel);
    beat.tlast = true;
    decoded.beats.push_back(beat);
  }
  decoded.packet_resp = decoded.spec.packet_resp;
  decoded.ok = true;
  return decoded;
}

bool same_beats(const std::vector<StreamBeat>& a, const std::vector<StreamBeat>& b) {
  if (a.size() != b.size()) return false;
  for (std::size_t i = 0; i < a.size(); ++i) {
    if (a[i].tdata != b[i].tdata || a[i].tkeep != b[i].tkeep || a[i].tstrb != b[i].tstrb ||
        a[i].tuser != b[i].tuser || a[i].tid != b[i].tid || a[i].tdest != b[i].tdest || a[i].tlast != b[i].tlast) {
      return false;
    }
  }
  return true;
}

Roundtrip transport_roundtrip(const BurstSpec& spec, int format, const std::string& policy) {
  Roundtrip trip;
  trip.half_executed = false;
  trip.half_effect_status = "unresolved_cancel_lifecycle";
  trip.fdi_duration_status = "unresolved_no_clock_no_handshake";
  trip.end_to_end_from_link = false;
  trip.fdi_retrain_requests = protocol_layer_may_request_fdi_retrain(format) ? 1 : 0;
  const AcceptedGeometry geo = accepted_geometry(format, policy);
  if (!geo.ok) {
    trip.reason = "geometry";
    return trip;
  }
  trip.encoded = encode_packet(spec, geo.layout.protocol_bytes);
  if (!trip.encoded.ok) {
    trip.reason = trip.encoded.reason;
    return trip;
  }
  FlitByteMap map;
  if (!streaming_byte_map(format, map)) {
    trip.reason = "byte_map";
    return trip;
  }
  std::vector<Fragment> recovered;
  int optional_nonzero = 0;
  for (const auto& fragment : trip.encoded.fragments_on_wire) {
    if (static_cast<int>(fragment.bytes.size()) > geo.layout.protocol_bytes) {
      trip.reason = "fragment_exceeds_flit";
      return trip;
    }
    std::array<std::uint8_t, 256> image{};
    for (int i = 0; i < static_cast<int>(fragment.bytes.size()); ++i) {
      const int flit_byte = flit_byte_for_accepted(geo, i);
      if (flit_byte < 0 || flit_byte >= 256) {
        trip.reason = "placement";
        return trip;
      }
      image[static_cast<std::size_t>(flit_byte)] = fragment.bytes[static_cast<std::size_t>(i)];
      if (flit_byte < geo.layout.half_bytes) ++trip.bytes_in_first_half_image;
    }
    const ReceiveAccount account = account_received_flit(map, policy, image.data());
    trip.optional_ignored += account.ignored_optional;
    optional_nonzero += account.optional_nonzero;
    Fragment out;
    out.application_bytes = fragment.application_bytes;
    out.wstrb_bytes = fragment.wstrb_bytes;
    out.poison_bytes = fragment.poison_bytes;
    out.app_offset = fragment.app_offset;
    out.bytes.resize(fragment.bytes.size());
    for (int i = 0; i < static_cast<int>(fragment.bytes.size()); ++i) {
      const int flit_byte = flit_byte_for_accepted(geo, i);
      out.bytes[static_cast<std::size_t>(i)] = image[static_cast<std::size_t>(flit_byte)];
    }
    if (out.bytes != fragment.bytes) {
      trip.reason = "flit_roundtrip";
      return trip;
    }
    recovered.push_back(std::move(out));
    trip.accepted_recovered += static_cast<int>(fragment.bytes.size());
  }
  if (policy == "zero" && optional_nonzero != 0) {
    trip.reason = "optional_nonzero";
    return trip;
  }
  trip.decoded = decode_packet(recovered);
  if (!trip.decoded.ok) {
    trip.reason = trip.decoded.reason;
    return trip;
  }
  const MappedBurst original = map_burst(spec);
  if (!original.ok || !same_beats(original.beats, trip.decoded.beats)) {
    trip.reason = "beat_mismatch";
    return trip;
  }
  const int protocol = trip.encoded.record_bytes;
  const TimingParts full = attribute_timing(geo, protocol, "full", 16, 32.0, 0, 0, 0, 512);
  const TimingParts half = attribute_timing(geo, protocol, "half", 16, 32.0, 0, 0, 0, 512);
  trip.full_flits = full.flits;
  trip.full_link_ps = full.link_serialization_ps;
  trip.half_unresolved_ps = half.receiver_eligible_ps;
  trip.half_effect_status = half.half_effect_status;
  trip.fdi_duration_status = full.fdi_duration_status;
  trip.fdi_transfers = full.fdi_transfers;
  trip.half_executed = false;
  if (full.flits != trip.encoded.fragments && protocol > 0) {
    trip.reason = "flit_count";
    return trip;
  }
  trip.ok = true;
  return trip;
}

ConsumeResult consume(const MappedBurst& mapped, const EncodedPacket& encoded, ConsumeMode mode,
                      PoisonReaction reaction, TargetContract contract) {
  ConsumeResult result;
  if (!mapped.ok) {
    result.reason = mapped.reason.empty() ? "not_mapped" : mapped.reason;
    return result;
  }
  if (mode == ConsumeMode::CutThroughFragment && !encoded.ok) {
    result.reason = encoded.reason.empty() ? "not_encoded" : encoded.reason;
    return result;
  }
  std::vector<WriteEvent> log;
  if (mode == ConsumeMode::BufferGranule) {
    struct Held {
      int index = 0;
      std::vector<AppByte> bytes;
    };
    std::vector<Held> held;
    for (int i = 0; i < static_cast<int>(mapped.groups.size()); ++i) {
      Held item;
      item.index = i;
      item.bytes = mapped.groups[static_cast<std::size_t>(i)];
      held.push_back(item);
      result.peak_beats = std::max(result.peak_beats, static_cast<int>(held.size()));
      int bytes = 0;
      for (const auto& entry : held) bytes += static_cast<int>(entry.bytes.size());
      result.peak_bytes = std::max(result.peak_bytes, bytes);
      std::vector<Held> remain;
      for (const auto& entry : held) {
        bool ready = true;
        for (const auto& byte : entry.bytes) {
          if (!granule_closed(mapped.groups, granule_of(byte.address), i)) ready = false;
        }
        if (!ready) {
          remain.push_back(entry);
          continue;
        }
        result.max_close_delay_beats = std::max(result.max_close_delay_beats, i - entry.index);
        apply_group(entry.bytes, entry.index, i, mapped.groups, i, reaction, contract, result.memory,
                    result.granule_mark, log, result.poison_seen);
      }
      held.swap(remain);
    }
  } else if (mode == ConsumeMode::EagerBeat) {
    result.peak_beats = 1;
    for (int i = 0; i < static_cast<int>(mapped.groups.size()); ++i) {
      result.peak_bytes = std::max(result.peak_bytes, static_cast<int>(mapped.groups[static_cast<std::size_t>(i)].size()));
      apply_group(mapped.groups[static_cast<std::size_t>(i)], i, i, mapped.groups, i, reaction, contract, result.memory,
                  result.granule_mark, log, result.poison_seen);
    }
  } else {
    int poison_arrived = 0;
    int app_arrived = 0;
    std::vector<char> beat_done(mapped.groups.size(), 0);
    for (const auto& fragment : encoded.fragments_on_wire) {
      poison_arrived += fragment.poison_bytes;
      app_arrived += fragment.application_bytes;
      int cursor = 0;
      for (int beat = 0; beat < static_cast<int>(mapped.groups.size()); ++beat) {
        const int beat_end = cursor + static_cast<int>(mapped.groups[static_cast<std::size_t>(beat)].size());
        if (!beat_done[static_cast<std::size_t>(beat)] && app_arrived >= beat_end) {
          std::vector<AppByte> staged = mapped.groups[static_cast<std::size_t>(beat)];
          for (auto& byte : staged) {
            const int poison_index = static_cast<int>(granule_of(byte.address) - encoded.granule_lo);
            if (poison_index >= poison_arrived) {
              if (byte.poison) result.assumed_clean_without_poison_byte = true;
              byte.poison = false;
            }
          }
          std::vector<std::vector<AppByte>> view(static_cast<std::size_t>(beat + 1));
          view[static_cast<std::size_t>(beat)] = staged;
          apply_group(staged, beat, beat, view, beat, reaction, contract, result.memory, result.granule_mark, log,
                      result.poison_seen);
          beat_done[static_cast<std::size_t>(beat)] = 1;
        }
        cursor = beat_end;
      }
    }
    for (const auto& byte : mapped.linear) {
      if (byte.poison) result.poison_seen = true;
    }
    result.peak_bytes = encoded.record_bytes;
    result.peak_beats = encoded.fragments;
  }
  for (const auto& event : log) {
    ByteEffect effect;
    effect.address = event.address;
    effect.source_beat = event.source_beat;
    effect.applied_at_beat = event.applied_at;
    effect.written = event.written;
    effect.position = event.position;
    effect.poison_granule = event.poison_granule;
    result.effects.push_back(effect);
    if (event.written) ++result.writes;
  }
  for (const auto& event : result.effects) {
    if (!event.written) continue;
    int beat_cursor = 0;
    for (const auto& group : mapped.groups) {
      if (beat_cursor > event.applied_at_beat) {
        for (const auto& byte : group) {
          if (byte.poison && granule_of(byte.address) == granule_of(event.address)) {
            result.same_granule_early_effect = true;
          }
        }
      }
      ++beat_cursor;
    }
  }
  int first_poison_beat = -1;
  for (int i = 0; i < static_cast<int>(mapped.groups.size()); ++i) {
    for (const auto& byte : mapped.groups[static_cast<std::size_t>(i)]) {
      if (byte.poison && first_poison_beat < 0) first_poison_beat = i;
    }
  }
  if (first_poison_beat > 0) {
    for (const auto& event : result.effects) {
      if (event.written && !event.poison_granule && event.applied_at_beat < first_poison_beat) {
        result.clean_written_before_other_poison = true;
      }
    }
  }
  if (result.poison_seen) {
    result.poison_events = 1;
    result.interrupt_raised = false;
  }
  result.ok = true;
  return result;
}

bool response_allowed(Life life) {
  return life == Life::Applied || life == Life::ResponseCreated || life == Life::ResponseDelivered;
}

ExecuteResult execute_write(const BurstSpec& spec, ConsumeMode mode, PoisonReaction reaction,
                            TargetContract contract, int format, const std::string& policy) {
  ExecuteResult result;
  result.local_wlast_creates_bresp = false;
  result.initiator_knows_memory = false;
  result.initiator_knows_mark = false;
  result.initiator_knows_commit = false;
  result.ucie_violation = false;
  result.project_contract_violation = contract == TargetContract::CounterexampleIgnoresStrobe;
  BurstSpec data = spec;
  data.channel = Channel::W;
  result.life = Life::AddressAccepted;
  result.life = Life::DataOpen;
  const MappedBurst mapped = map_burst(data);
  if (!mapped.ok) {
    result.reason = mapped.reason;
    return result;
  }
  result.received_beats_before_processing = static_cast<int>(mapped.beats.size());
  result.writes_at_packet_reception = 0;
  result.life = Life::DataComplete;
  result.response_before_apply = response_allowed(result.life);
  result.transport = transport_roundtrip(data, format, policy);
  if (!result.transport.ok) {
    result.reason = result.transport.reason;
    return result;
  }
  if (result.transport.encoded.fragments > 1 && mode != ConsumeMode::CutThroughFragment) {
    result.life = Life::HeldForReassembly;
  }
  result.reassembly_bytes = result.transport.encoded.record_bytes;
  if (result.transport.full_flits > 1) {
    result.withheld_tail_link_ps = result.transport.full_link_ps - (result.transport.full_link_ps / result.transport.full_flits);
  }
  result.target = consume(mapped, result.transport.encoded, mode, reaction, contract);
  if (!result.target.ok) {
    result.reason = result.target.reason;
    return result;
  }
  result.life = Life::Applied;
  if (!response_allowed(result.life)) {
    result.reason = "response_gate";
    return result;
  }
  // @need-ids: PROJECT_V05_POI_006
  result.bresp = result.target.poison_seen && reaction == PoisonReaction::MaskAndSlverr ? 2 : 0;
  result.life = Life::ResponseCreated;
  result.life = Life::ResponseDelivered;
  result.initiator_saw_poison_metadata = false;
  for (const auto& effect : result.target.effects) {
    if (effect.written && effect.poison_granule) result.poisoned_region_written = true;
    if (effect.written && !effect.poison_granule && !effect.position) result.clean_region_written = true;
    if (effect.written && effect.position) result.position_written = true;
  }
  result.partial_effect_remains =
      result.target.same_granule_early_effect || result.target.assumed_clean_without_poison_byte ||
      (result.clean_region_written && result.target.poison_seen && reaction == PoisonReaction::MaskAndSlverr);
  result.ok = true;
  return result;
}

// @need-ids: AXI_ISSUE_L_AXI_010, PROJECT_V05_ERR_001, PROJECT_V05_POI_002
std::vector<std::uint8_t> pack_wuser(const std::vector<std::uint8_t>& per_byte) { return per_byte; }

// @need-ids: AXI_ISSUE_L_AXI_010, PROJECT_V05_POI_002
std::vector<std::uint8_t> pack_ruser(std::uint8_t resp, const std::vector<std::uint8_t>& per_byte) {
  std::vector<std::uint8_t> bits(2 + per_byte.size(), 0);
  bits[0] = static_cast<std::uint8_t>(resp & 1u);
  bits[1] = static_cast<std::uint8_t>((resp >> 1) & 1u);
  for (std::size_t i = 0; i < per_byte.size(); ++i) bits[2 + i] = per_byte[i] ? 1 : 0;
  return bits;
}

ReadResult execute_read(const BurstSpec& spec, PoisonReaction reaction, int format, const std::string& policy) {
  ReadResult result;
  result.initiator_knows_target_mark = false;
  result.target_memory_written = false;
  result.interrupt_raised = false;
  BurstSpec data = spec;
  data.channel = Channel::R;
  data.packet_resp = 0;
  const MappedBurst mapped = map_burst(data);
  if (!mapped.ok) {
    result.reason = mapped.reason;
    return result;
  }
  bool poison = false;
  std::vector<std::uint8_t> lanes(kDataWidthBytes, 0);
  for (const auto& byte : mapped.linear) {
    if (byte.poison) poison = true;
    const int lane = static_cast<int>(byte.address % static_cast<std::uint64_t>(kDataWidthBytes));
    if (lane >= 0 && lane < kDataWidthBytes) lanes[static_cast<std::size_t>(lane)] = byte.poison ? 1 : 0;
  }
  // @need-ids: PROJECT_V05_POI_007
  data.packet_resp = poison && reaction == PoisonReaction::MaskAndSlverr ? 2 : 0;
  result.transport = transport_roundtrip(data, format, policy);
  if (!result.transport.ok) {
    result.reason = result.transport.reason;
    return result;
  }
  result.packet_resp = data.packet_resp;
  result.ruser_bits = pack_ruser(data.packet_resp, lanes);
  result.ruser_width = static_cast<int>(result.ruser_bits.size());
  result.ruser_poison_visible = poison;
  result.data_delivered = true;
  result.initiator_knows_data_valid = data.packet_resp == 0 && !poison;
  result.poison_events = poison ? 1 : 0;
  result.ok = true;
  return result;
}

// @need-ids: AXIS_ISSUE_B_STR_010, PROJECT_V05_STR_010, PROJECT_V08_DIR_006
bool same_stream_reordered(const std::vector<OrderBeat>& seq) {
  std::map<std::uint32_t, int> next_beat;
  for (const auto& beat : seq) {
    const std::uint32_t key = (static_cast<std::uint32_t>(beat.tid) << 8) | beat.tdest;
    const int expect = next_beat[key];
    if (beat.beat_in_packet != expect) return true;
    next_beat[key] = beat.tlast ? 0 : expect + 1;
  }
  return false;
}

bool axi4_write_beat_interleave(const std::vector<OrderBeat>& seq) {
  int open_tid = -1;
  for (const auto& beat : seq) {
    if (beat.tdest != static_cast<std::uint8_t>(Channel::W)) continue;
    if (open_tid >= 0 && open_tid != beat.tid) return true;
    open_tid = beat.tlast ? -1 : beat.tid;
  }
  return false;
}

std::vector<StreamBeat> convert_width(const std::vector<StreamBeat>& in, int out_bytes, std::string& reason) {
  std::vector<StreamBeat> out;
  if (out_bytes <= 0) {
    reason = "width";
    return out;
  }
  struct Kept {
    std::uint8_t data = 0;
    std::uint8_t strb = 0;
    std::uint8_t user = 0;
    std::uint8_t tid = 0;
    std::uint8_t tdest = 0;
    bool tlast = false;
  };
  std::vector<Kept> kept;
  for (const auto& beat : in) {
    if (beat.tkeep.size() != beat.tdata.size() || beat.tstrb.size() != beat.tdata.size() ||
        beat.tuser.size() != beat.tdata.size()) {
      reason = "beat_width";
      return {};
    }
    int kept_in_beat = 0;
    for (std::size_t i = 0; i < beat.tkeep.size(); ++i) {
      // @need-ids: AXIS_ISSUE_B_STR_005, AXIS_ISSUE_B_STR_014
      if (beat.tkeep[i] == 0) {
        if (beat.tuser[i] != 0) {
          reason = "poison_on_null_byte";
          return {};
        }
        continue;
      }
      Kept item;
      item.data = beat.tdata[i];
      item.strb = beat.tstrb[i];
      item.user = beat.tuser[i];
      item.tid = beat.tid;
      item.tdest = beat.tdest;
      item.tlast = false;
      kept.push_back(item);
      ++kept_in_beat;
    }
    if (beat.tlast) {
      if (kept.empty()) {
        reason = "empty_packet";
        return {};
      }
      kept.back().tlast = true;
    }
    (void)kept_in_beat;
  }
  StreamBeat beat;
  auto flush = [&](bool force) {
    if (beat.tdata.empty()) return;
    if (!force && static_cast<int>(beat.tdata.size()) < out_bytes) return;
    beat.tdata.resize(static_cast<std::size_t>(out_bytes), 0);
    beat.tkeep.resize(static_cast<std::size_t>(out_bytes), 0);
    beat.tstrb.resize(static_cast<std::size_t>(out_bytes), 0);
    beat.tuser.resize(static_cast<std::size_t>(out_bytes), 0);
    out.push_back(beat);
    beat = StreamBeat{};
  };
  for (std::size_t i = 0; i < kept.size(); ++i) {
    // @need-ids: AXIS_ISSUE_B_STR_006, PROJECT_V08_IDM_014
    if (!beat.tdata.empty() && (beat.tid != kept[i].tid || beat.tdest != kept[i].tdest)) {
      reason = "tid_tdest_changed_inside_width_group";
      return {};
    }
    if (beat.tdata.empty()) {
      beat.tid = kept[i].tid;
      beat.tdest = kept[i].tdest;
    }
    beat.tdata.push_back(kept[i].data);
    beat.tkeep.push_back(1);
    beat.tstrb.push_back(kept[i].strb);
    beat.tuser.push_back(kept[i].user);
    beat.tlast = kept[i].tlast;
    if (static_cast<int>(beat.tdata.size()) == out_bytes || kept[i].tlast) flush(true);
  }
  reason.clear();
  return out;
}

bool correlate(const EncodedPacket& aw, const EncodedPacket& w, const EncodedPacket& b) {
  if (!aw.ok || !w.ok || !b.ok) return false;
  if (aw.channel != Channel::Aw || w.channel != Channel::W || b.channel != Channel::B) return false;
  const DecodedPacket awd = decode_packet(aw.fragments_on_wire);
  const DecodedPacket wd = decode_packet(w.fragments_on_wire);
  const DecodedPacket bd = decode_packet(b.fragments_on_wire);
  if (!awd.ok || !wd.ok || !bd.ok) return false;
  return awd.spec.tag == wd.spec.tag && wd.spec.tag == bd.spec.tag && awd.spec.axi_id == wd.spec.axi_id &&
         wd.spec.axi_id == bd.spec.axi_id && awd.spec.start == wd.spec.start && awd.spec.beats == wd.spec.beats &&
         awd.spec.axsize == wd.spec.axsize;
}

namespace {

int search_max(Channel channel, std::uint64_t start, int accepted_limit, int flit_capacity) {
  for (int app = accepted_limit; app >= 1; --app) {
    BurstSpec spec = spec_beats(channel, start, 0, app, 1);
    const EncodedPacket packet = encode_packet(spec, flit_capacity);
    if (!packet.ok) continue;
    if (packet.fragments == 1 && packet.record_bytes <= accepted_limit) return app;
  }
  return 0;
}

}  // namespace

CapacityRow capacity_row(const std::string& profile, int format, const std::string& policy) {
  const AcceptedGeometry geo = accepted_geometry(format, policy);
  CapacityRow row;
  row.profile = profile;
  row.format = format;
  row.policy = policy;
  row.accepted = geo.layout.protocol_bytes;
  row.first_half = geo.first_half_accepted;
  row.p2_one_flit = max_application_in_accepted(geo.layout.protocol_bytes, true);
  row.p2_first_half = max_application_in_accepted(geo.first_half_accepted, true);
  row.p3_aligned_one_flit = search_max(Channel::W, 0, geo.layout.protocol_bytes, geo.layout.protocol_bytes);
  row.p3_aligned_first_half = search_max(Channel::W, 0, geo.first_half_accepted, geo.first_half_accepted);
  row.p3_unaligned_one_flit = search_max(Channel::W, 1, geo.layout.protocol_bytes, geo.layout.protocol_bytes);
  row.p3_unaligned_first_half = search_max(Channel::W, 1, geo.first_half_accepted, geo.first_half_accepted);
  row.p3_read_aligned_one_flit = search_max(Channel::R, 0, geo.layout.protocol_bytes, geo.layout.protocol_bytes);
  row.aligned_write_matches_p2 = row.p3_aligned_one_flit == row.p2_one_flit && row.p3_aligned_first_half == row.p2_first_half;
  return row;
}

}  // namespace axi_bridge
}  // namespace ucie
