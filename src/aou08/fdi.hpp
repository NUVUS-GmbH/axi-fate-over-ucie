#pragma once
#include "aou08/protocol.hpp"
#include <algorithm>
#include <optional>
#include <stdexcept>

namespace aou08 {
// Clock-step FDI receive boundary. Calls correspond to rising edges. Bytes
// remain speculative until a complete flit is accepted without cancellation.
// Integrity detection and replay belong to the UCIe adapter, not this class.
class FdiReceiver {
 public:
  explicit FdiReceiver(unsigned bytes=64) : bytes_(bytes) {
    if (bytes!=32 && bytes!=64 && bytes!=128 && bytes!=256)
      throw std::invalid_argument("FDI width must be 32, 64, 128 or 256 bytes");
  }
  // @need-ids: UCIE20_FDI_001, AOU08_ACT_004
  std::optional<Wire> tick(const Bytes& beat, bool valid, bool active, bool cancel) {
    if (!active) { reset(); return {}; }
    if (cancel) { reset(); return {}; }
    if (!valid) return {};
    if (beat.size()!=bytes_) throw std::invalid_argument("FDI beat width mismatch");
    std::copy(beat.begin(),beat.end(),pending_.begin()+offset_); offset_+=bytes_;
    if (offset_!=256) return {};
    offset_=0; return pending_;
  }
  void reset() { offset_=0; pending_={}; }
  unsigned pending_bytes() const { return offset_; }
 private:
  unsigned bytes_, offset_=0;
  Wire pending_{};
};
} // namespace aou08
