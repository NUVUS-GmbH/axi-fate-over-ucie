#pragma once

#include "common/enums.hpp"

#include <cstdint>
#include <string>

namespace ucie {

enum class RecoveryCmd : std::uint8_t {
  None,
  Retrain,
  LinkReset,
  LinkError,
  EmergencyShutdown,
  RemoteUnresponsive,
  EnterL1,
  ExitL1,
};

struct FaultSpec {
  int issue_index = 0;  // -1 matches every transaction
  Trigger trigger = Trigger::Phase;
  Phase phase = Phase::ResponseTransmitting;
  FlitRole role = FlitRole::Response;
  FaultKind kind = FaultKind::RepeatedCorruption;
  double at_ns = 0;
  int retry_at = 3;
  int corrupt_bits = 1;
  // 0 = whole flit (legacy). 1 = CRC0 (first 128B). 2 = CRC1 only.
  int crc_half = 0;
  bool fail_retrain = false;
  bool persistent = false;
  // When set, a later attempt may arm the same spec again after a destructive
  // flush cleared the live arm. Without it, `fired` covers only one attempt.
  bool rearm_each_attempt = false;
  int storm_naks = 0;
  // -1 corrupts every guest. A non-negative value corrupts only that guest.
  int guest = -1;
  double extra_delay_ns = 0;
  double throttle_factor = 4;
  double bandwidth_factor = 0.25;
  bool fired = false;
};

struct CorruptionArm {
  bool persistent = false;
  int oneshot = 0;
  int bits = 1;
  int crc_half = 0;
  FlitRole role = FlitRole::Response;
  std::uint64_t logical_id = 0;
  bool any_id = false;
  bool drop_one = false;
  bool duplicate_one = false;
  bool suppress_ack = false;
  double extra_delay_ns = 0;
  int storm_naks = 0;
  int storm_guest = -1;
};

}  // namespace ucie
