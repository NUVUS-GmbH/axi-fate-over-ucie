#pragma once

#include <cstdint>
#include <tuple>

namespace ucie {

// Production duplicate key. bridge_generation is part of the key so a software
// reissue is not discarded as a replay of the flushed attempt.
inline std::tuple<std::uint64_t, int, int, int, std::uint64_t> delivered_slice_key(
    std::uint64_t logical_id, int role, int beat_index, int proto_offset,
    std::uint64_t bridge_generation) {
  return {logical_id, role, beat_index, proto_offset, bridge_generation};
}

// Historical defect. Omitting generation suppressed a legitimate software retry
// after flush. Production claim_slice does not use this key. Tests keep it.
inline std::tuple<std::uint64_t, int, int, int> delivered_slice_key_without_generation(
    std::uint64_t logical_id, int role, int beat_index, int proto_offset) {
  return {logical_id, role, beat_index, proto_offset};
}

}  // namespace ucie
