#include "sim/wait_probe.hpp"

#include "sim/interfaces.hpp"

namespace ucie {

WaitProbe::WaitProbe(int watched_guest, int interfering_guest)
    : watched_(watched_guest), interfering_(interfering_guest) {}

bool WaitProbe::watches(std::uint32_t guest) const {
  return watched_ >= 0 && guest == static_cast<std::uint32_t>(watched_);
}

WaitCause WaitProbe::slot_block_cause(const LinkStatus& link, const ResourceStats& resources, bool retry_pending) const {
  if (link.destructive || link.state != LinkState::Active) return WaitCause::Recovery;
  const int owner = resources.tx_slot_owner;
  if (owner >= 0 && owner == interfering_) {
    return resources.tx_slot_is_replay ? WaitCause::InterferingReplay : WaitCause::InterferingTraffic;
  }
  if (owner >= 0 && owner == watched_) return WaitCause::OwnReplay;
  // Fallback when owner tracking is momentarily unset.
  if (retry_pending) return WaitCause::InterferingTraffic;
  return WaitCause::None;
}

void WaitProbe::record(const TransactionReadIf& txns, WaitCause cause, double start_ns, double end_ns) {
  if (end_ns <= start_ns) return;
  const double dt = end_ns - start_ns;
  std::size_t index = txns.size();
  for (std::size_t i = 0; i < txns.size(); ++i) {
    if (watches(txns.read(i).guest_id) && !txns.read(i).visible.classified) {
      index = i;
      break;
    }
  }
  if (index == txns.size()) return;
  if (per_tx_.size() <= index) per_tx_.resize(index + 1);
  WaitBreakdown& b = per_tx_[index];
  switch (cause) {
    case WaitCause::Arbitration: b.arbitration_ns += dt; break;
    case WaitCause::InterferingTraffic: b.interfering_traffic_ns += dt; break;
    case WaitCause::InterferingReplay: b.interfering_replay_ns += dt; break;
    case WaitCause::OwnReplay: b.own_replay_ns += dt; break;
    case WaitCause::Credit: b.credit_ns += dt; break;
    case WaitCause::Target: b.target_ns += dt; break;
    case WaitCause::Response: b.response_ns += dt; break;
    case WaitCause::Recovery: b.recovery_ns += dt; break;
    case WaitCause::None: break;
  }
}

WaitBreakdown WaitProbe::watched_total(const std::vector<Transaction>& txns) const {
  WaitBreakdown total;
  for (std::size_t i = 0; i < txns.size(); ++i) {
    if (!watches(txns[i].guest_id)) continue;
    const WaitBreakdown b = i < per_tx_.size() ? per_tx_[i] : WaitBreakdown{};
    total.arbitration_ns += b.arbitration_ns;
    total.interfering_traffic_ns += b.interfering_traffic_ns;
    total.interfering_replay_ns += b.interfering_replay_ns;
    total.own_replay_ns += b.own_replay_ns;
    total.credit_ns += b.credit_ns;
    total.target_ns += b.target_ns;
    total.response_ns += b.response_ns;
    total.recovery_ns += b.recovery_ns;
  }
  return total;
}

}  // namespace ucie
