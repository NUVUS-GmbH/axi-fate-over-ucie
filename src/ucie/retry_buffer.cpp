#include "retry_buffer.hpp"

namespace ucie {

// @need-ids: UCIE20_RTY_004
RetryBuffer::RetryBuffer(std::size_t capacity) : capacity_(capacity < 1 ? 1 : capacity) {}

// @need-ids: UCIE20_RTY_004
bool RetryBuffer::push(const Flit& flit) {
  if (entries_.size() >= capacity_) return false;
  entries_.push_back(Entry{flit});
  if (entries_.size() > max_occupancy_) max_occupancy_ = entries_.size();
  return true;
}

// @need-ids: UCIE20_RTY_004
bool RetryBuffer::ack(std::uint8_t seq) {
  for (auto it = entries_.begin(); it != entries_.end(); ++it) {
    if (it->flit.seq == seq) {
      entries_.erase(it);
      return true;
    }
  }
  return false;
}

// @need-ids: UCIE20_RTY_004
std::optional<Flit> RetryBuffer::copy_seq(std::uint8_t seq) const {
  for (const auto& entry : entries_) {
    if (entry.flit.seq == seq) return entry.flit;
  }
  return std::nullopt;
}

// @need-ids: UCIE20_RTY_002
bool RetryBuffer::mark_nak(std::uint8_t seq) {
  for (auto& entry : entries_) {
    if (entry.flit.seq == seq) {
      entry.flit.nak_pending = true;
      return true;
    }
  }
  return false;
}

std::optional<Flit> RetryBuffer::take_nak() {
  // @need-ids: UCIE20_RTY_002
  for (auto& entry : entries_) {
    if (entry.flit.nak_pending) {
      entry.flit.nak_pending = false;
      entry.flit.deadline_ns = -1;
      return entry.flit;
    }
  }
  return std::nullopt;
}

// @need-ids: UCIE20_RTY_002
std::vector<Flit> RetryBuffer::take_nak_replay() {
  std::vector<Flit> out;
  bool from_nak = false;
  for (auto& entry : entries_) {
    if (entry.flit.nak_pending) from_nak = true;
    if (!from_nak) continue;
    entry.flit.nak_pending = false;
    entry.flit.deadline_ns = -1;
    out.push_back(entry.flit);
  }
  return out;
}

// @need-ids: UCIE20_RTY_001
std::optional<Flit> RetryBuffer::take_expired(double now_ns) {
  for (auto& entry : entries_) {
    if (entry.flit.deadline_ns >= 0 && entry.flit.deadline_ns <= now_ns && !entry.flit.nak_pending) {
      entry.flit.deadline_ns = -1;
      return entry.flit;
    }
  }
  return std::nullopt;
}

// @need-ids: UCIE20_RTY_001
void RetryBuffer::set_deadline(std::uint8_t seq, double deadline_ns) {
  for (auto& entry : entries_) {
    if (entry.flit.seq == seq) entry.flit.deadline_ns = deadline_ns;
  }
}

std::vector<Flit> RetryBuffer::snapshot() const {
  std::vector<Flit> out;
  out.reserve(entries_.size());
  for (const auto& entry : entries_) out.push_back(entry.flit);
  return out;
}

// @need-ids: UCIE20_LNK_001
void RetryBuffer::flush() { entries_.clear(); }

}  // namespace ucie
