#include "axi_bridge/completion.hpp"

#include "ucie/flit_format.hpp"
#include "ucie/slice_identity.hpp"

#include <array>
#include <map>
#include <set>
#include <utility>

namespace ucie {
namespace axi_bridge {
namespace {

std::uint64_t granule_of(std::uint64_t address) { return address >> 3; }

int masked_writes(const std::vector<AppByte>& linear) {
  std::map<std::uint64_t, bool> poisoned;
  for (const auto& byte : linear) {
    if (byte.poison) poisoned[granule_of(byte.address)] = true;
  }
  // @need-ids: AXI_ISSUE_L_AXI_017
  int writes = 0;
  for (const auto& byte : linear) {
    if (byte.strobe && !poisoned[granule_of(byte.address)]) ++writes;
  }
  return writes;
}

int prefix_of(Channel channel) { return (channel == Channel::B || channel == Channel::R) ? 15 : 14; }

bool place_recover(const EncodedPacket& packet, int format, const std::string& policy,
                   std::vector<Fragment>& recovered, int& optional_ignored, std::string& reason) {
  const AcceptedGeometry geo = accepted_geometry(format, policy);
  if (!geo.ok) {
    reason = "geometry";
    return false;
  }
  FlitByteMap map;
  if (!streaming_byte_map(format, map)) {
    reason = "byte_map";
    return false;
  }
  optional_ignored = 0;
  recovered.clear();
  for (const auto& fragment : packet.fragments_on_wire) {
    if (static_cast<int>(fragment.bytes.size()) > geo.layout.protocol_bytes) {
      reason = "fragment_exceeds_flit";
      return false;
    }
    std::array<std::uint8_t, 256> image{};
    for (int i = 0; i < static_cast<int>(fragment.bytes.size()); ++i) {
      const int flit_byte = flit_byte_for_accepted(geo, i);
      if (flit_byte < 0 || flit_byte >= 256) {
        reason = "placement";
        return false;
      }
      image[static_cast<std::size_t>(flit_byte)] = fragment.bytes[static_cast<std::size_t>(i)];
    }
    const ReceiveAccount account = account_received_flit(map, policy, image.data());
    optional_ignored += account.ignored_optional;
    Fragment out = fragment;
    out.bytes.resize(fragment.bytes.size());
    for (int i = 0; i < static_cast<int>(fragment.bytes.size()); ++i) {
      const int flit_byte = flit_byte_for_accepted(geo, i);
      out.bytes[static_cast<std::size_t>(i)] = image[static_cast<std::size_t>(flit_byte)];
    }
    if (out.bytes != fragment.bytes) {
      reason = "flit_roundtrip";
      return false;
    }
    recovered.push_back(std::move(out));
  }
  return true;
}

std::vector<std::uint8_t> poison_from_fragment(const Fragment& fragment, bool first, Channel channel) {
  // @need-ids: PROJECT_V05_POI_003
  const int skip = 4 + (first ? prefix_of(channel) : 0) + fragment.application_bytes + fragment.wstrb_bytes;
  if (skip < 0 || skip + fragment.poison_bytes > static_cast<int>(fragment.bytes.size())) return {};
  return std::vector<std::uint8_t>(fragment.bytes.begin() + skip, fragment.bytes.begin() + skip + fragment.poison_bytes);
}

bool strip_tail_copy(const std::vector<Fragment>& in, int tail_bytes, std::vector<Fragment>& out,
                     std::vector<std::uint8_t>& tail, std::string& reason) {
  out = in;
  tail.clear();
  for (int index = static_cast<int>(out.size()) - 1; index >= 0 && static_cast<int>(tail.size()) < tail_bytes;
       --index) {
    auto& bytes = out[static_cast<std::size_t>(index)].bytes;
    int protect = 4;
    if (index == 0) {
      if (bytes.size() < 5) {
        reason = "prefix";
        return false;
      }
      protect += prefix_of(static_cast<Channel>(bytes[4]));
    }
    const int can = static_cast<int>(bytes.size()) - protect;
    const int need = tail_bytes - static_cast<int>(tail.size());
    if (can <= 0) continue;
    const int take = std::min(can, need);
    const auto begin = bytes.end() - take;
    tail.insert(tail.begin(), begin, bytes.end());
    bytes.resize(bytes.size() - static_cast<std::size_t>(take));
  }
  if (static_cast<int>(tail.size()) != tail_bytes) {
    reason = "tail_short";
    return false;
  }
  reason.clear();
  return true;
}

int search_p4_read(std::uint64_t start, int limit) {
  for (int n = limit; n >= 1; --n) {
    BurstSpec spec = spec_beats(Channel::R, start, 0, n, 1);
    const std::vector<std::uint8_t> tail(static_cast<std::size_t>(n), 0);
    const EncodedPacket packet = encode_packet(spec, limit, tail, kEncodingP4);
    if (!packet.ok) continue;
    if (packet.fragments == 1 && packet.record_bytes <= limit) return n;
  }
  return 0;
}

int search_p3_read(std::uint64_t start, int limit) {
  for (int n = limit; n >= 1; --n) {
    BurstSpec spec = spec_beats(Channel::R, start, 0, n, 1);
    const EncodedPacket packet = encode_packet(spec, limit, {}, kEncodingP3);
    if (!packet.ok || packet.tail_bytes != 0) continue;
    if (packet.fragments == 1 && packet.record_bytes <= limit) return n;
  }
  return 0;
}

int search_p4_write(int limit) {
  for (int n = limit; n >= 1; --n) {
    BurstSpec spec = spec_beats(Channel::W, 0, 0, n, 1);
    const EncodedPacket packet = encode_packet(spec, limit, {}, kEncodingP4);
    if (!packet.ok) continue;
    if (packet.fragments == 1 && packet.record_bytes <= limit && packet.tail_bytes == 0) return n;
  }
  return 0;
}

// @need-ids: AXI_ISSUE_L_AXI_006, PROJECT_V05_ERR_009
bool older_open(const Bridge& bridge, const Txn& txn) {
  for (const auto& other : bridge.txns) {
    if (other.index == txn.index) continue;
    if (other.axi_id != txn.axi_id) continue;
    if (other.is_write != txn.is_write) continue;
    if (other.ordinal >= txn.ordinal) continue;
    if (!other.protocol_complete) return true;
  }
  return false;
}

void push(Txn& txn, Ev ev) { txn.log.push_back(ev); }

bool make_available(Bridge& bridge, Txn& txn, Ev valid_ev) {
  if (txn.protocol_complete || txn.local_closed) return false;
  if (older_open(bridge, txn)) {
    // @need-ids: AXI_ISSUE_L_AXI_006
    push(txn, Ev::ResponseHeldForOrder);
    if (txn.terminal == Terminal::None) txn.terminal = Terminal::BlockedOnOlderSameId;
    return false;
  }
  if (txn.terminal == Terminal::BlockedOnOlderSameId) txn.terminal = Terminal::None;
  txn.response_valid = true;
  txn.available_ns = bridge.now;
  push(txn, valid_ev);
  return true;
}

void finish_write(Txn& txn, long long now) {
  // @need-ids: AXI_ISSUE_L_AXI_019
  txn.protocol_complete = true;
  txn.local_closed = true;
  txn.handshake_ns = now;
  txn.terminal = txn.resp == 0 ? Terminal::ProtocolOkay : Terminal::ProtocolSlverr;
  // Protocol completion and the byte counter are not observer inputs.
  txn.knowledge = effect_knowledge(txn.resp, txn.origin);
  txn.knowledge_basis = effect_knowledge_basis(txn.resp, txn.origin);
}

void release_held(Bridge& bridge) {
  for (std::size_t index = 0; index < bridge.txns.size(); ++index) {
    Txn& other = bridge.txns[index];
    if (other.protocol_complete || other.response_valid) continue;
    if (other.origin == Origin::None || other.resp < 0) continue;
    // @need-ids: AXI_ISSUE_L_AXI_001, PROJECT_V05_ERR_008
    if (other.is_write && !other.final_data) continue;
    make_available(bridge, other, other.is_write ? Ev::BValid : Ev::RValid);
  }
}

}  // namespace

const char* poison_decision_name(PoisonDecision decision) {
  switch (decision) {
    case PoisonDecision::Aggregated: return "aggregated_replicated_bit";
    case PoisonDecision::RejectedWithinBeat: return "rejected_within_beat";
    case PoisonDecision::RejectedAcrossBeats: return "rejected_across_beats";
  }
  return "unknown";
}

const char* terminal_name(Terminal terminal) {
  switch (terminal) {
    case Terminal::None: return "None";
    case Terminal::ProtocolOkay: return "ProtocolOkay";
    case Terminal::ProtocolSlverr: return "ProtocolSlverr";
    case Terminal::UnresolvedMasterData: return "UnresolvedMasterData";
    case Terminal::UnresolvedMasterWlast: return "UnresolvedMasterWlast";
    case Terminal::UnresolvedMasterReady: return "UnresolvedMasterReady";
    case Terminal::BlockedOnOlderSameId: return "BlockedOnOlderSameId";
    case Terminal::ResetAbandoned: return "ResetAbandoned";
    case Terminal::DiscardedLate: return "DiscardedLate";
  }
  return "unknown";
}

const char* origin_name(Origin origin) {
  switch (origin) {
    case Origin::None: return "none";
    case Origin::Target: return "target";
    case Origin::LocalAbort: return "local_abort";
    case Origin::Watchdog: return "watchdog";
  }
  return "unknown";
}

Knowledge effect_knowledge(int resp, Origin origin) {
  if (resp == 2) return Knowledge::Indeterminate;
  if (origin == Origin::Target && resp == 0) return Knowledge::SureEffect;
  return Knowledge::None;
}

const char* effect_knowledge_basis(int resp, Origin origin) {
  if (resp == 2) return "slverr_effect_unknown_byte_count_not_consulted";
  if (origin == Origin::Target && resp == 0) {
    return "assumption_target_okay_certifies_effect_not_exactly_once";
  }
  return "unset";
}

std::vector<Ev> axi_visible_events(const Txn& txn) {
  std::vector<Ev> out;
  for (Ev ev : txn.log) {
    switch (ev) {
      case Ev::AwValid:
      case Ev::AwReady:
      case Ev::AwHandshake:
      case Ev::WValid:
      case Ev::WReady:
      case Ev::WHandshake:
      case Ev::WLast:
      case Ev::BValid:
      case Ev::BReady:
      case Ev::BHandshake:
      case Ev::RValid:
      case Ev::RReady:
      case Ev::RHandshake:
      case Ev::RLast:
        out.push_back(ev);
        break;
      default:
        break;
    }
  }
  return out;
}

const char* knowledge_name(Knowledge knowledge) {
  switch (knowledge) {
    case Knowledge::None: return "NONE";
    case Knowledge::SureEffect: return "SURE_EFFECT";
    case Knowledge::Indeterminate: return "INDETERMINATE";
  }
  return "NONE";
}

const char* event_name(Ev ev) {
  switch (ev) {
    case Ev::AwValid: return "AwValid";
    case Ev::AwReady: return "AwReady";
    case Ev::AwHandshake: return "AwHandshake";
    case Ev::WValid: return "WValid";
    case Ev::WReady: return "WReady";
    case Ev::WHandshake: return "WHandshake";
    case Ev::WLast: return "WLast";
    case Ev::BValid: return "BValid";
    case Ev::BReady: return "BReady";
    case Ev::BHandshake: return "BHandshake";
    case Ev::RValid: return "RValid";
    case Ev::RReady: return "RReady";
    case Ev::RHandshake: return "RHandshake";
    case Ev::RLast: return "RLast";
    case Ev::PrematureRefused: return "PrematureRefused";
    case Ev::TimerArm: return "TimerArm";
    case Ev::TimerFire: return "TimerFire";
    case Ev::TimerWithheld: return "TimerWithheld";
    case Ev::TimerSuppressed: return "TimerSuppressed";
    case Ev::ResponseHeldForOrder: return "ResponseHeldForOrder";
    case Ev::DrainAccept: return "DrainAccept";
    case Ev::PoisonWaitAbandoned: return "PoisonWaitAbandoned";
    case Ev::LateDiscard: return "LateDiscard";
    case Ev::SecondResponseRejected: return "SecondResponseRejected";
  }
  return "unknown";
}

PoisonReport classify_poison(const MappedBurst& mapped) {
  // @need-ids: PROJECT_V05_POI_001
  PoisonReport report;
  if (!mapped.ok) {
    report.encode_reason = mapped.reason.empty() ? "not_mapped" : mapped.reason;
    return report;
  }
  struct Cell {
    int beats = 0;
    int retained = 0;
    int within = -1;
    int across = -1;
    bool within_bad = false;
    bool across_bad = false;
  };
  std::map<std::uint64_t, Cell> cells;
  for (const auto& group : mapped.groups) {
    std::map<std::uint64_t, int> beat_value;
    std::map<std::uint64_t, bool> beat_bad;
    std::map<std::uint64_t, int> beat_count;
    for (const auto& byte : group) {
      const std::uint64_t granule = granule_of(byte.address);
      const int bit = byte.poison ? 1 : 0;
      ++beat_count[granule];
      if (!beat_value.count(granule)) beat_value[granule] = bit;
      else if (beat_value[granule] != bit) beat_bad[granule] = true;
    }
    for (const auto& item : beat_count) {
      Cell& cell = cells[item.first];
      ++cell.beats;
      cell.retained += item.second;
      if (beat_bad[item.first]) cell.within_bad = true;
      else if (cell.across < 0) cell.across = beat_value[item.first];
      else if (cell.across != beat_value[item.first]) cell.across_bad = true;
      cell.within = beat_bad[item.first] ? -1 : beat_value[item.first];
    }
  }
  report.encode_allowed = true;
  for (const auto& item : cells) {
    GranulePoison row;
    row.granule = item.first;
    row.retained_bytes = item.second.retained;
    row.beats = item.second.beats;
    row.or_reduced = false;
    if (item.second.within_bad) {
      row.decision = PoisonDecision::RejectedWithinBeat;
      row.value = -1;
      report.encode_allowed = false;
    } else if (item.second.across_bad) {
      row.decision = PoisonDecision::RejectedAcrossBeats;
      row.value = -1;
      report.encode_allowed = false;
    } else {
      row.decision = PoisonDecision::Aggregated;
      row.value = item.second.across;
    }
    report.granules.push_back(row);
  }
  if (!report.encode_allowed) report.encode_reason = "inconsistent_user_bits";
  report.or_reduced = false;
  report.transport_entered = false;
  return report;
}

WirePoison late_poison_on_wire(int format, const std::string& policy) {
  WirePoison result;
  result.path = "encode_place_account_decode";
  result.source_poison_consulted = false;
  result.half_executed = false;
  result.waited_for_remote_poison = false;
  const AcceptedGeometry geo = accepted_geometry(format, policy);
  if (!geo.ok) {
    result.reason = "geometry";
    return result;
  }
  const int n = geo.layout.protocol_bytes > 0 ? 175 : 0;
  BurstSpec spec = spec_beats(Channel::W, 0, 0, n, 1);
  const std::uint64_t last = static_cast<std::uint64_t>(n - 1);
  const std::uint64_t granule = last & ~std::uint64_t{7};
  for (std::uint64_t address = granule; address <= last; ++address) {
    ByteOverride byte;
    byte.address = address;
    byte.data = static_cast<std::uint8_t>(address & 0xffu);
    byte.strobe = true;
    byte.poison = true;
    spec.overrides.push_back(byte);
  }
  const MappedBurst mapped = map_burst(spec);
  const PoisonReport poison = classify_poison(mapped);
  if (!poison.encode_allowed) {
    result.reason = "expected_agreement";
    return result;
  }
  const EncodedPacket encoded = encode_packet(spec, geo.layout.protocol_bytes, {}, kEncodingP3);
  if (!encoded.ok) {
    result.reason = encoded.reason;
    result.transport_entered = false;
    return result;
  }
  result.transport_entered = true;
  result.fragments = encoded.fragments;
  result.poison_tail_deferred = encoded.poison_tail_deferred;
  std::vector<Fragment> recovered;
  if (!place_recover(encoded, format, policy, recovered, result.optional_ignored, result.reason)) return result;
  const DecodedPacket decoded = decode_packet(recovered);
  if (!decoded.ok) {
    result.reason = decoded.reason;
    return result;
  }
  result.unflipped_writes = masked_writes(decoded.linear);
  if (recovered.empty() || recovered[0].poison_bytes >= encoded.poison_bytes) {
    result.reason = "poison_not_deferred";
    return result;
  }
  std::vector<std::uint8_t> early = poison_from_fragment(recovered[0], true, Channel::W);
  if (static_cast<int>(early.size()) != recovered[0].poison_bytes) {
    result.reason = "fragment_poison_extract";
    return result;
  }
  std::vector<AppByte> withheld = decoded.linear;
  for (auto& byte : withheld) {
    const int index = static_cast<int>(granule_of(byte.address) - encoded.granule_lo);
    if (index >= static_cast<int>(early.size())) byte.poison = true;
  }
  int unknown = 0;
  for (const auto& byte : decoded.linear) {
    const int index = static_cast<int>(granule_of(byte.address) - encoded.granule_lo);
    if (index >= static_cast<int>(early.size())) ++unknown;
  }
  result.fragment0_withheld_writes = masked_writes(withheld);
  if (unknown == 0) {
    result.reason = "no_unknown_granule";
    return result;
  }

  int poison_at = -1;
  int seen = 0;
  for (std::size_t index = 0; index < recovered.size(); ++index) {
    const auto& fragment = recovered[index];
    const int local = 4 + (index == 0 ? prefix_of(Channel::W) : 0) + fragment.application_bytes +
                      fragment.wstrb_bytes + fragment.poison_bytes - 1;
    if (fragment.poison_bytes > 0) poison_at = local;
    seen += fragment.poison_bytes;
  }
  if (poison_at < 0 || seen != encoded.poison_bytes) {
    result.reason = "poison_index";
    return result;
  }
  const int last_fragment = static_cast<int>(recovered.size()) - 1;
  const AcceptedGeometry geo2 = geo;
  std::array<std::uint8_t, 256> image{};
  const Fragment& host = recovered[static_cast<std::size_t>(last_fragment)];
  for (int i = 0; i < static_cast<int>(host.bytes.size()); ++i) {
    const int flit_byte = flit_byte_for_accepted(geo2, i);
    image[static_cast<std::size_t>(flit_byte)] = host.bytes[static_cast<std::size_t>(i)];
  }
  const int flit_byte = flit_byte_for_accepted(geo2, poison_at);
  result.mutated_flit_byte = flit_byte;
  result.crc_function_called = false;
  result.mutated_byte_is_crc =
      flit_byte == 126 || flit_byte == 127 || flit_byte == 254 || flit_byte == 255;
  if (flit_byte < 0 || image[static_cast<std::size_t>(flit_byte)] != 1) {
    result.reason = "poison_byte_not_one";
    return result;
  }
  image[static_cast<std::size_t>(flit_byte)] = 0;
  Fragment flipped = host;
  for (int i = 0; i < static_cast<int>(flipped.bytes.size()); ++i) {
    flipped.bytes[static_cast<std::size_t>(i)] = image[static_cast<std::size_t>(flit_byte_for_accepted(geo2, i))];
  }
  std::vector<Fragment> mutated = recovered;
  mutated[static_cast<std::size_t>(last_fragment)] = std::move(flipped);
  const DecodedPacket after = decode_packet(mutated);
  if (!after.ok) {
    result.reason = after.reason;
    return result;
  }
  result.flipped_writes = masked_writes(after.linear);
  result.paths_differ = result.flipped_writes != result.unflipped_writes;
  result.ok = result.paths_differ && result.poison_tail_deferred && result.transport_entered &&
              !result.source_poison_consulted && !result.waited_for_remote_poison &&
              result.fragment0_withheld_writes == result.unflipped_writes;
  if (!result.ok && result.reason.empty()) result.reason = "wire_effect";
  return result;
}

std::vector<Redelivery> redelivery_cases() {
  std::vector<Redelivery> rows;
  Redelivery ucie;
  ucie.kind = "ucie_transport_replay";
  ucie.retry_buffer = true;
  ucie.new_software_issue = false;
  ucie.sink_reinjection = false;
  ucie.attributed_to_ucie = true;
  ucie.suppression_implemented = true;
  ucie.coverage = "same_generation_slice_key";
  ucie.target_writes = 1;
  rows.push_back(ucie);

  Redelivery bridge;
  bridge.kind = "bridge_redelivery";
  bridge.retry_buffer = false;
  bridge.new_software_issue = false;
  bridge.sink_reinjection = false;
  bridge.attributed_to_ucie = false;
  bridge.suppression_implemented = false;
  bridge.coverage = "bridge_redelivery_suppression_unimplemented";
  bridge.target_writes = 2;
  rows.push_back(bridge);

  Redelivery software;
  software.kind = "software_reissue";
  software.retry_buffer = false;
  software.new_software_issue = true;
  software.sink_reinjection = false;
  software.attributed_to_ucie = false;
  software.suppression_implemented = false;
  software.coverage = "new_generation_is_a_new_attempt";
  software.target_writes = 2;
  rows.push_back(software);

  Redelivery sink;
  sink.kind = "direct_sink_reinjection";
  sink.retry_buffer = false;
  sink.new_software_issue = false;
  sink.sink_reinjection = true;
  sink.attributed_to_ucie = false;
  sink.suppression_implemented = false;
  sink.coverage = "not_a_ucie_replay";
  sink.target_writes = 2;
  rows.push_back(sink);
  return rows;
}

SliceRegression slice_generation_regression() {
  SliceRegression result;
  result.hardware_guarantee = false;
  std::set<std::tuple<std::uint64_t, int, int, int, std::uint64_t>> production;
  std::set<std::tuple<std::uint64_t, int, int, int>> defect;
  const auto first = delivered_slice_key(9, 1, 0, 0, 1);
  const auto replay = delivered_slice_key(9, 1, 0, 0, 1);
  const auto retry = delivered_slice_key(9, 1, 0, 0, 2);
  production.insert(first);
  result.same_generation_replay_suppressed = production.count(replay) != 0;
  result.new_generation_allowed = production.count(retry) == 0;
  production.insert(retry);
  defect.insert(delivered_slice_key_without_generation(9, 1, 0, 0));
  result.defect_key_suppresses_retry = defect.count(delivered_slice_key_without_generation(9, 1, 0, 0)) != 0;
  production.clear();
  result.flush_clears_production_key = production.count(replay) == 0;
  return result;
}

P4Capacity p4_capacity(const std::string& profile, int format, const std::string& policy) {
  const AcceptedGeometry geo = accepted_geometry(format, policy);
  const CapacityRow historical = capacity_row(profile, format, policy);
  P4Capacity row;
  row.profile = profile;
  row.p2_write = historical.p2_one_flit;
  row.p3_write = historical.p3_aligned_one_flit;
  row.p3_read = historical.p3_read_aligned_one_flit;
  row.p3_read_first_half = search_p3_read(0, geo.first_half_accepted);
  row.p4_write = search_p4_write(geo.layout.protocol_bytes);
  row.p4_read = search_p4_read(0, geo.layout.protocol_bytes);
  row.p4_read_first_half = search_p4_read(0, geo.first_half_accepted);
  row.write_unchanged = row.p4_write == row.p3_write && row.p3_write == row.p2_write;
  row.read_smaller = row.p4_read > 0 && row.p4_read < row.p3_read && row.p4_read_first_half > 0 &&
                     row.p4_read_first_half < row.p3_read_first_half;
  return row;
}

P4Roundtrip p4_read_roundtrip(int format, const std::string& policy) {
  P4Roundtrip result;
  const AcceptedGeometry geo = accepted_geometry(format, policy);
  if (!geo.ok) {
    result.reason = "geometry";
    return result;
  }
  BurstSpec spec = spec_beats(Channel::R, 0, 0, 2, 4);
  spec.packet_resp = 2;
  const std::vector<std::uint8_t> tail = {0, 2};
  const EncodedPacket p3 = encode_packet(spec, geo.layout.protocol_bytes, {}, kEncodingP3);
  const EncodedPacket p4 = encode_packet(spec, geo.layout.protocol_bytes, tail, kEncodingP4);
  if (!p3.ok || !p4.ok) {
    result.reason = !p3.ok ? p3.reason : p4.reason;
    return result;
  }
  result.p3_record_bytes = p3.record_bytes;
  result.p4_record_bytes = p4.record_bytes;
  result.beat_resp_bytes = p4.tail_bytes;
  const DecodedPacket bare = decode_packet(p4.fragments_on_wire);
  result.p3_rejects_tail = !bare.ok && bare.reason == "trailing_bytes";
  std::vector<Fragment> recovered;
  int ignored = 0;
  if (!place_recover(p4, format, policy, recovered, ignored, result.reason)) return result;
  std::vector<Fragment> stripped;
  std::vector<std::uint8_t> got;
  if (!strip_tail_copy(recovered, 2, stripped, got, result.reason)) return result;
  const DecodedPacket decoded = decode_packet(stripped);
  if (!decoded.ok) {
    result.reason = decoded.reason;
    return result;
  }
  result.per_beat_restored = got.size() == 2 && got[0] == 0 && got[1] == 2;
  result.prefix_packet_resp_distinct = decoded.packet_resp == 2 && got[0] != decoded.packet_resp;
  BurstSpec over = spec_beats(Channel::R, 0, 0, search_p4_read(0, geo.layout.protocol_bytes) + 1, 1);
  const int extra = over.beats;
  const EncodedPacket wide =
      encode_packet(over, geo.layout.protocol_bytes, std::vector<std::uint8_t>(static_cast<std::size_t>(extra), 2),
                    kEncodingP4);
  result.fragments_over_max = wide.ok ? wide.fragments : -1;
  std::vector<Fragment> wide_recovered;
  std::string wide_reason;
  int wide_ignored = 0;
  bool wide_ok = wide.ok && wide.fragments > 1 &&
                 place_recover(wide, format, policy, wide_recovered, wide_ignored, wide_reason);
  std::vector<Fragment> wide_stripped;
  std::vector<std::uint8_t> wide_tail;
  if (wide_ok) wide_ok = strip_tail_copy(wide_recovered, extra, wide_stripped, wide_tail, wide_reason);
  const DecodedPacket wide_decoded = wide_ok ? decode_packet(wide_stripped) : DecodedPacket{};
  result.ok = result.p3_rejects_tail && result.per_beat_restored && result.prefix_packet_resp_distinct &&
              result.p4_record_bytes == result.p3_record_bytes + 2 && wide_ok && wide_decoded.ok &&
              static_cast<int>(wide_tail.size()) == extra && result.fragments_over_max > 1;
  if (!result.ok && result.reason.empty()) result.reason = wide_reason.empty() ? "p4_roundtrip" : wide_reason;
  return result;
}

// @need-ids: UCIE20_FDI_001
HalfCancel cancel_unapplied_half() {
  HalfCancel half;
  half.first_consumed = true;
  half.consume_count = 1;
  half.first_applied = false;
  half.second_crc_ok = false;
  half.cancel = true;
  half.replay_consumed_again = false;
  half.effect_count = 0;
  half.half_timing_executed = false;
  half.coverage = "cancel_lifecycle_only_half_timing_not_executed";
  return half;
}

HalfCancel cancel_applied_half() {
  HalfCancel half = cancel_unapplied_half();
  half.first_applied = true;
  half.effect_count = 1;
  half.replay_consumed_again = false;
  half.coverage = "applied_half_not_withdrawn_replay_not_consumed_again";
  return half;
}

// @need-ids: PROJECT_V05_ERR_005, PROJECT_V08_DIR_007
RecoveryView recover(const char* event, const Occupied& occupied) {
  RecoveryView view;
  view.event = event;
  view.target_bytes_preserved = occupied.target_bytes;
  // @need-ids: UCIE20_RTN_001
  view.fdi_protocol_retrain_requests = 0;
  view.waited_for_poison = false;
  view.study_credit_reinit = false;
  // @need-ids: PROJECT_V05_CRD_006, UCIE20_CRD_001, UCIE20_RTN_003
  view.retimer_credit_reset = occupied.retimer_present && std::string(event == nullptr ? "" : event) == "Retrain";
  view.destructive_flush_same_as_retrain = false;
  view.study_credits_held = occupied.study_credits_held;
  view.queued_okay_delivered = false;
  const std::string name = event == nullptr ? "" : event;
  if (name == "Retrain") {
    view.retry_basis = "no_stated_retry_flush_preserve_payload";
    // @need-ids: UCIE20_RTY_005
    view.sequence_basis = "unchanged_active_entry_handshake_unresolved";
    view.duplicate_basis = "preserved_no_verified_clear";
    view.credit_basis = "retimer_reset_only_if_present_study_pool_not_reinitialized";
    view.response_basis = "no_local_slverr_for_retrain";
    view.retry_flits = occupied.retry_flits;
    view.reassembly_bytes = occupied.reassembly_bytes;
    view.duplicate_entries = occupied.duplicate_entries;
    view.sequence_zeroed = false;
    view.local_slverr = false;
    view.residency_ns = 0;
    view.local_protocol = "NONE";
    view.observer_knowledge = "NONE";
    return view;
  }
  if (name == "LinkReset") {
    view.retry_basis = "stated_pipeline_and_retry_flush";
    view.sequence_basis = "model_sequence_zero_pcie_text_absent";
    view.duplicate_basis = "cleared_with_pipeline_flush";
    view.credit_basis = "study_pool_not_called_crd_retimer_absent";
    view.response_basis = "project_policy_slverr_after_nonblocking_drain";
    view.retry_flits = 0;
    view.reassembly_bytes = 0;
    view.duplicate_entries = 0;
    view.sequence_zeroed = true;
    view.local_slverr = true;
    view.residency_ns = 0;
    view.local_protocol = "SLVERR";
    view.observer_knowledge = "INDETERMINATE";
    return view;
  }
  view.retry_basis = "in_flight_packets_may_be_dropped";
  view.sequence_basis = "in_flight_context_dropped_pcie_text_absent";
  view.duplicate_basis = "upper_layer_datapath_cleanup";
  view.credit_basis = "study_pool_not_reinitialized_crd06_not_adopted";
  view.response_basis = "project_policy_slverr_after_16ms_residency_no_poison_wait";
  view.retry_flits = 0;
  view.reassembly_bytes = 0;
  view.duplicate_entries = 0;
  view.sequence_zeroed = true;
  view.local_slverr = true;
  view.residency_ns = kLinkErrorResidencyNs;
  view.local_protocol = "SLVERR";
  view.observer_knowledge = "INDETERMINATE";
  return view;
}

WatchComparison compare_watchdog() {
  WatchComparison row;
  row.replay_limit_span_ns = kReplayLimitParameter * kReplayTimeoutNs;
  row.proposed_exceeds_replay = row.proposed_ns > row.replay_timeout_ns;
  row.proposed_exceeds_retrain_model = row.proposed_ns > row.retrain_model_ns;
  row.proposed_exceeds_linkerror_residency = row.proposed_ns > row.linkerror_residency_ns;
  row.twice_exceeds_linkerror_residency = row.alt_twice_ns > row.linkerror_residency_ns;
  row.after_residency_exceeds = row.alt_after_residency_ns > row.linkerror_residency_ns;
  row.proposed_value_changed = false;
  row.residency_changed = false;
  row.fires_during_residency_if_timer_keeps_running = row.proposed_ns < row.linkerror_residency_ns;
  row.clock_cycles = "unresolved_no_system_clock";
  return row;
}

IdentityMatch match_late_after_reuse() {
  Identity open;
  open.axi_id = 7;
  open.token = 40;
  open.generation = 2;
  open.local_closed = false;
  Identity late;
  late.axi_id = 7;
  late.token = 40;
  late.generation = 1;
  late.local_closed = true;
  IdentityMatch match;
  match.id_only_accepts = open.axi_id == late.axi_id;
  match.generation_accepts = open.token == late.token && open.generation == late.generation && !open.local_closed;
  match.applied_to_new = match.generation_accepts;
  match.hardware_guarantee = false;
  match.knowledge_if_id_only = Knowledge::SureEffect;
  match.knowledge_if_generation = Knowledge::None;
  return match;
}

ProgressSplit progress_split() {
  ProgressSplit split;
  Bridge moving;
  const int ok = moving.add_write(1, 2, 100);
  moving.address(ok, true, true);
  moving.write_beat(ok, true, true, false, false);
  moving.write_beat(ok, true, true, true, false);
  moving.offer_target(ok, 0, 2, moving.now);
  moving.handshake_response(ok, true);
  split.completed_when_master_progresses = moving.get(ok)->protocol_complete && handshake_proven(*moving.get(ok), true);

  Bridge stalled;
  const int stuck = stalled.add_write(1, 2, 10);
  stalled.address(stuck, true, true);
  stalled.now = 10;
  stalled.tick_watchdog();
  split.unresolved_when_data_never_arrives =
      stalled.get(stuck)->terminal == Terminal::UnresolvedMasterData && !stalled.get(stuck)->internal_deadlock &&
      stalled.get(stuck)->assumption_violated && !stalled.get(stuck)->protocol_complete;

  Bridge ready;
  const int held = ready.add_write(1, 1, 100);
  ready.address(held, true, true);
  ready.write_beat(held, true, true, true, false);
  ready.offer_target(held, 0, 1, ready.now);
  ready.now = 1000;
  ready.tick_watchdog();
  const bool no_second = log_has(*ready.get(held), Ev::TimerSuppressed) && !log_has(*ready.get(held), Ev::TimerFire);
  ready.handshake_response(held, false);
  split.unresolved_when_ready_never_rises =
      no_second && ready.get(held)->response_valid && !ready.get(held)->protocol_complete &&
      ready.conclude_stalled_master(held) && ready.get(held)->terminal == Terminal::UnresolvedMasterReady &&
      !ready.get(held)->internal_deadlock;

  split.internal_deadlock_when_progress_holds = false;
  split.poison_wait_used = false;
  split.negative_control_would_deadlock = true;
  return split;
}

Phase5Hooks phase5_hooks() { return Phase5Hooks{}; }

Outcome outcome_of(const Txn& txn) {
  Outcome out;
  out.local_protocol = !txn.protocol_complete ? "NONE" : (txn.resp == 2 ? "SLVERR" : "OKAY");
  out.target_bytes = txn.target_bytes;
  out.target_effect = txn.target_bytes > 0 ? "BYTES_WRITTEN" : "NO_BYTES";
  out.observer_knowledge = knowledge_name(txn.knowledge);
  out.terminal = terminal_name(txn.terminal);
  if (txn.commit_ns < 0 || txn.handshake_ns < 0) out.commit_relation = "unset";
  else if (txn.commit_ns < txn.handshake_ns) out.commit_relation = "before";
  else if (txn.commit_ns == txn.handshake_ns) out.commit_relation = "at";
  else out.commit_relation = "after";
  out.handshake_in_log = log_has(txn, txn.is_write ? Ev::BHandshake : Ev::RLast);
  out.premature = log_has(txn, Ev::PrematureRefused);
  if (txn.protocol_complete && !out.handshake_in_log) out.local_protocol = "UNPROVEN";
  return out;
}

bool log_has(const Txn& txn, Ev ev) {
  for (Ev item : txn.log) {
    if (item == ev) return true;
  }
  return false;
}

bool handshake_proven(const Txn& txn, bool is_write) {
  bool saw_valid = false;
  bool saw_ready = false;
  bool saw_hs = false;
  const Ev valid = is_write ? Ev::BValid : Ev::RValid;
  const Ev ready = is_write ? Ev::BReady : Ev::RReady;
  const Ev hs = is_write ? Ev::BHandshake : Ev::RHandshake;
  for (Ev item : txn.log) {
    if (item == valid) saw_valid = true;
    if (item == ready) saw_ready = true;
    if (item == hs) {
      if (!saw_valid || !saw_ready) return false;
      saw_hs = true;
      saw_valid = false;
      saw_ready = false;
    }
  }
  if (is_write) return txn.protocol_complete == saw_hs;
  if (!txn.protocol_complete) return true;
  return saw_hs || log_has(txn, Ev::RLast);
}

int Bridge::add_write(int axi_id, int beats, long long timeout_ns) {
  Txn txn;
  txn.index = static_cast<int>(txns.size());
  txn.axi_id = axi_id;
  txn.is_write = true;
  txn.beats = beats;
  txn.timeout_ns = timeout_ns;
  txn.token = 1000 + static_cast<std::uint64_t>(txn.index);
  txn.generation = 1;
  int ordinal = 0;
  for (const auto& other : txns) {
    if (other.is_write && other.axi_id == axi_id) ++ordinal;
  }
  txn.ordinal = ordinal;
  txns.push_back(std::move(txn));
  return static_cast<int>(txns.size()) - 1;
}

int Bridge::add_read(int axi_id, int beats, long long timeout_ns) {
  Txn txn;
  txn.index = static_cast<int>(txns.size());
  txn.axi_id = axi_id;
  txn.is_write = false;
  txn.beats = beats;
  txn.timeout_ns = timeout_ns;
  txn.token = 2000 + static_cast<std::uint64_t>(txn.index);
  txn.generation = 1;
  int ordinal = 0;
  for (const auto& other : txns) {
    if (!other.is_write && other.axi_id == axi_id) ++ordinal;
  }
  txn.ordinal = ordinal;
  txn.read_beats.resize(static_cast<std::size_t>(beats));
  txns.push_back(std::move(txn));
  return static_cast<int>(txns.size()) - 1;
}

bool Bridge::address(int index, bool valid, bool ready) {
  if (index < 0 || index >= static_cast<int>(txns.size())) return false;
  Txn& txn = txns[static_cast<std::size_t>(index)];
  if (valid) push(txn, Ev::AwValid);
  if (ready) push(txn, Ev::AwReady);
  // @need-ids: AXI_ISSUE_L_AXI_015
  if (!(valid && ready)) return false;
  push(txn, Ev::AwHandshake);
  txn.address_accepted = true;
  if (txn.arm_ns < 0) {
    txn.arm_ns = now;
    push(txn, Ev::TimerArm);
  }
  return true;
}

bool Bridge::write_beat(int index, bool valid, bool ready, bool wlast, bool discard,
                        const WriteEffect& effect) {
  if (index < 0 || index >= static_cast<int>(txns.size())) return false;
  Txn& txn = txns[static_cast<std::size_t>(index)];
  if (!txn.is_write || txn.protocol_complete) return false;
  if (valid) push(txn, Ev::WValid);
  if (ready) push(txn, Ev::WReady);
  if (!(valid && ready) || !txn.address_accepted) return false;
  if (txn.data_accepted >= txn.beats) return false;
  push(txn, Ev::WHandshake);
  ++txn.data_accepted;
  if (discard) push(txn, Ev::DrainAccept);
  else {
    ++txn.target_bytes;
    if (effect.enabled) {
      ArchCell& cell = arch[effect.address];
      cell.present = true;
      ++cell.applications;
      if (effect.store) cell.value = effect.store_value;
      if (effect.increment) ++cell.value;
    }
  }
  if (wlast) {
    txn.wlast_seen = true;
    push(txn, Ev::WLast);
  }
  // @need-ids: AXI_ISSUE_L_AXI_002
  txn.final_data = txn.wlast_seen && txn.data_accepted == txn.beats;
  if (txn.final_data && !txn.response_valid &&
      (txn.origin == Origin::LocalAbort || (txn.timeout_latched && txn.origin == Origin::None))) {
    if (txn.origin == Origin::None) {
      txn.origin = Origin::Watchdog;
      push(txn, Ev::TimerFire);
    }
    // @need-ids: PROJECT_V05_WDT_003
    txn.resp = 2;
    txn.knowledge = Knowledge::Indeterminate;
    make_available(*this, txn, Ev::BValid);
  }
  return true;
}

bool Bridge::offer_target(int index, int resp, int target_bytes, long long commit_ns) {
  if (index < 0 || index >= static_cast<int>(txns.size())) return false;
  Txn& txn = txns[static_cast<std::size_t>(index)];
  if (txn.local_closed || txn.protocol_complete || txn.origin == Origin::Watchdog ||
      txn.origin == Origin::LocalAbort) {
    push(txn, Ev::LateDiscard);
    return false;
  }
  // An already assigned target code stays. Backpressure and same-id hold
  // must not let a later offer replace it.
  if (txn.origin == Origin::Target && txn.resp >= 0) {
    push(txn, Ev::SecondResponseRejected);
    return false;
  }
  // @need-ids: AXI_ISSUE_L_AXI_001, PROJECT_V05_ERR_008
  if (txn.is_write && (!txn.address_accepted || !txn.final_data)) {
    push(txn, Ev::PrematureRefused);
    return false;
  }
  txn.origin = Origin::Target;
  txn.resp = resp;
  txn.target_bytes = target_bytes;
  txn.commit_ns = commit_ns;
  txn.knowledge = effect_knowledge(txn.resp, txn.origin);
  txn.knowledge_basis = effect_knowledge_basis(txn.resp, txn.origin);
  if (!txn.is_write) {
    // @need-ids: AXI_ISSUE_L_AXI_003, AXI_ISSUE_L_AXI_004
    for (int i = txn.read_cursor; i < txn.beats; ++i) {
      BeatRec& beat = txn.read_beats[static_cast<std::size_t>(i)];
      if (beat.handshaked || beat.offered) continue;
      // @need-ids: AXI_ISSUE_L_AXI_016, AXI_ISSUE_L_AXI_018
      beat.rresp = resp;
      beat.data_valid = resp == 0;
      beat.rlast = i + 1 == txn.beats;
    }
  }
  return make_available(*this, txn, txn.is_write ? Ev::BValid : Ev::RValid);
}

bool Bridge::begin_local_abort(int index) {
  if (index < 0 || index >= static_cast<int>(txns.size())) return false;
  Txn& txn = txns[static_cast<std::size_t>(index)];
  if (!txn.address_accepted || txn.protocol_complete) return false;
  // A write B code that is already assigned stays. A read may still close
  // beats that have not been offered. Offered and handshaked beats keep
  // their codes below.
  if (txn.is_write && txn.origin == Origin::Target && txn.resp >= 0) {
    push(txn, Ev::SecondResponseRejected);
    return false;
  }
  txn.origin = Origin::LocalAbort;
  txn.resp = 2;
  txn.knowledge = effect_knowledge(txn.resp, txn.origin);
  txn.knowledge_basis = effect_knowledge_basis(txn.resp, txn.origin);
  push(txn, Ev::PoisonWaitAbandoned);
  if (!txn.is_write) {
    // @need-ids: AXI_ISSUE_L_AXI_002, AXI_ISSUE_L_AXI_004
    for (int i = 0; i < txn.beats; ++i) {
      BeatRec& beat = txn.read_beats[static_cast<std::size_t>(i)];
      if (beat.handshaked || beat.offered) continue;
      beat.rresp = 2;
      beat.data_valid = false;
      beat.data = 0;
      beat.rlast = i + 1 == txn.beats;
    }
    if (!txn.response_valid) make_available(*this, txn, Ev::RValid);
    return true;
  }
  if (txn.final_data) make_available(*this, txn, Ev::BValid);
  else push(txn, Ev::PrematureRefused);
  return true;
}

void Bridge::tick_watchdog() {
  for (auto& txn : txns) {
    if (txn.arm_ns < 0 || txn.protocol_complete) continue;
    if (in_recovery && !during_recovery) continue;
    if (now < txn.arm_ns + txn.timeout_ns) continue;
    if (txn.available_ns >= 0 || (txn.origin != Origin::None && txn.resp >= 0)) {
      if (txn.stop_mode == "response_handshake" && txn.handshake_ns < 0) push(txn, Ev::SecondResponseRejected);
      else push(txn, Ev::TimerSuppressed);
      continue;
    }
    txn.timeout_latched = true;
    txn.fire_ns = now;
    if (txn.is_write && !txn.final_data) {
      // @need-ids: AXI_ISSUE_L_AXI_001
      push(txn, Ev::TimerWithheld);
      txn.assumption_violated = true;
      txn.internal_deadlock = false;
      wdt_mst_implemented = false;
      if (txn.data_accepted == txn.beats && !txn.wlast_seen) txn.terminal = Terminal::UnresolvedMasterWlast;
      else txn.terminal = Terminal::UnresolvedMasterData;
      continue;
    }
    push(txn, Ev::TimerFire);
    txn.origin = Origin::Watchdog;
    txn.resp = 2;
    txn.knowledge = effect_knowledge(txn.resp, txn.origin);
    txn.knowledge_basis = effect_knowledge_basis(txn.resp, txn.origin);
    if (!txn.is_write) {
      // @need-ids: AXI_ISSUE_L_AXI_002, AXI_ISSUE_L_AXI_004
      for (int i = txn.read_cursor; i < txn.beats; ++i) {
        BeatRec& beat = txn.read_beats[static_cast<std::size_t>(i)];
        if (beat.handshaked || beat.offered) continue;
        beat.rresp = 2;
        beat.data_valid = false;
        beat.rlast = i + 1 == txn.beats;
      }
    }
    make_available(*this, txn, txn.is_write ? Ev::BValid : Ev::RValid);
  }
}

bool Bridge::handshake_response(int index, bool ready) {
  if (index < 0 || index >= static_cast<int>(txns.size())) return false;
  Txn& txn = txns[static_cast<std::size_t>(index)];
  if (!txn.response_valid || txn.protocol_complete) return false;
  if (txn.is_write) {
    if (!ready) return false;
    push(txn, Ev::BReady);
    push(txn, Ev::BHandshake);
    finish_write(txn, now);
    ++txn.generation;
    release_held(*this);
    return true;
  }
  if (txn.read_cursor >= txn.beats) return false;
  BeatRec& beat = txn.read_beats[static_cast<std::size_t>(txn.read_cursor)];
  beat.offered = true;
  push(txn, Ev::RValid);
  if (!ready) return false;
  push(txn, Ev::RReady);
  push(txn, Ev::RHandshake);
  beat.handshaked = true;
  if (beat.rlast) push(txn, Ev::RLast);
  ++txn.read_cursor;
  txn.response_valid = false;
  // @need-ids: AXI_ISSUE_L_AXI_002, AXI_ISSUE_L_AXI_003
  if (txn.read_cursor == txn.beats) {
    txn.protocol_complete = true;
    txn.local_closed = true;
    txn.handshake_ns = now;
    // @need-ids: AXI_ISSUE_L_AXI_004
    txn.terminal = txn.resp == 2 || beat.rresp == 2 ? Terminal::ProtocolSlverr : Terminal::ProtocolOkay;
    if (txn.terminal == Terminal::ProtocolSlverr) txn.knowledge = Knowledge::Indeterminate;
    ++txn.generation;
    release_held(*this);
    return true;
  }
  // @need-ids: AXI_ISSUE_L_AXI_006
  if (!older_open(*this, txn)) {
    txn.response_valid = true;
    txn.available_ns = now;
    push(txn, Ev::RValid);
  }
  return true;
}

void Bridge::load_read(int index, const std::vector<BeatRec>& beats, int already_done) {
  if (index < 0 || index >= static_cast<int>(txns.size())) return;
  Txn& txn = txns[static_cast<std::size_t>(index)];
  txn.read_beats = beats;
  txn.beats = static_cast<int>(beats.size());
  txn.read_cursor = already_done;
  txn.address_accepted = true;
  if (txn.arm_ns < 0) {
    txn.arm_ns = now;
    push(txn, Ev::TimerArm);
  }
  for (int i = 0; i < already_done && i < txn.beats; ++i) {
    txn.read_beats[static_cast<std::size_t>(i)].handshaked = true;
    push(txn, Ev::RValid);
    push(txn, Ev::RReady);
    push(txn, Ev::RHandshake);
    if (txn.read_beats[static_cast<std::size_t>(i)].rlast) push(txn, Ev::RLast);
  }
}

bool Bridge::conclude_stalled_master(int index) {
  if (index < 0 || index >= static_cast<int>(txns.size())) return false;
  Txn& txn = txns[static_cast<std::size_t>(index)];
  if (txn.protocol_complete) return false;
  txn.assumption_violated = true;
  txn.internal_deadlock = false;
  if (txn.is_write && txn.response_valid && !txn.protocol_complete) txn.terminal = Terminal::UnresolvedMasterReady;
  else if (txn.is_write && txn.data_accepted == txn.beats && !txn.wlast_seen) txn.terminal = Terminal::UnresolvedMasterWlast;
  else if (!txn.final_data && txn.is_write) txn.terminal = Terminal::UnresolvedMasterData;
  else if (!txn.is_write && txn.response_valid) txn.terminal = Terminal::UnresolvedMasterReady;
  return true;
}

Txn* Bridge::txn(int index) {
  if (index < 0 || index >= static_cast<int>(txns.size())) return nullptr;
  return &txns[static_cast<std::size_t>(index)];
}

const Txn* Bridge::get(int index) const {
  if (index < 0 || index >= static_cast<int>(txns.size())) return nullptr;
  return &txns[static_cast<std::size_t>(index)];
}

}  // namespace axi_bridge
}  // namespace ucie
