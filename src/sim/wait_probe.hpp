#pragma once

// Measurement only: how long the watched guest's transactions wait, and why.
// The probe never changes what the simulator does. Protocol code reports where
// a wait started and ended; the probe decides the cause and keeps the totals.

#include "common/transaction.hpp"

#include <cstdint>
#include <vector>

namespace ucie {

struct LinkStatus;
struct TransactionReadIf;
struct ResourceStats;

enum class WaitCause : std::uint8_t {
  None,
  Arbitration,
  InterferingTraffic,  // the shared TX slot holds the interfering guest's flit
  InterferingReplay,   // ... and that flit is a replay
  OwnReplay,           // the shared TX slot holds the watched guest's own flit
  Credit,
  Target,
  Response,
  Recovery,
};

struct WaitBreakdown {
  double arbitration_ns = 0;
  double interfering_traffic_ns = 0;
  double interfering_replay_ns = 0;
  double own_replay_ns = 0;
  double credit_ns = 0;
  double target_ns = 0;
  double response_ns = 0;
  double recovery_ns = 0;
};

class WaitProbe {
 public:
  WaitProbe(int watched_guest, int interfering_guest);

  bool watches(std::uint32_t guest) const;
  // Why a flit of the watched guest cannot take the TX slot on this side now.
  WaitCause slot_block_cause(const LinkStatus& link, const ResourceStats& resources, bool retry_pending) const;
  // Charge [start_ns, end_ns) to the oldest open transaction of the watched guest.
  void record(const TransactionReadIf& txns, WaitCause cause, double start_ns, double end_ns);

  // Indexed like the transaction table. Shorter than txns when later slots never waited.
  const std::vector<WaitBreakdown>& per_transaction() const { return per_tx_; }
  // Sum over every transaction of the watched guest.
  WaitBreakdown watched_total(const std::vector<Transaction>& txns) const;

 private:
  int watched_;
  int interfering_;
  std::vector<WaitBreakdown> per_tx_;
};

}  // namespace ucie
