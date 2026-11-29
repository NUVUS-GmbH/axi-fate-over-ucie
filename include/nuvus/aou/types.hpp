// Copyright (c) 2026 nuvus GmbH. Noncommercial Use - No Redistribution License; see LICENSE.
#pragma once

// Plain value types shared by the public API of the NUVUS AXI-over-UCIe bridge.
// This header has no SystemC dependency.

#include <cstdint>
#include <string>

namespace nuvus::aou {

// AXI burst type (AxBURST). The AoU 0.8 Basic Profile carries INCR only.
enum class AxiBurst : std::uint8_t { Fixed = 0, Incr = 1, Wrap = 2 };

// AXI response code (xRESP). None: no response was observed (for example a
// transaction discarded by the recovery policy).
enum class AxiResp : std::uint8_t { Okay = 0, ExOkay = 1, SlvErr = 2, DecErr = 3, None = 255 };

// Who produced the response the initiator received.
enum class ResponseSource : std::uint8_t {
  None,      // no response
  Target,    // the far-side target, carried back over the modeled link
  Bridge,    // local SLVERR by the bridge on LinkError (project requirement ERR-05)
  Watchdog,  // local SLVERR after the transaction watchdog fired (WDT-03)
  Recovery,  // another recovery-policy response
};

// How the bridge finished a transaction towards the initiator.
enum class Completion : std::uint8_t {
  Pending,         // not finished yet
  TargetResponse,  // response from the far-side target (OKAY/EXOKAY/SLVERR/DECERR)
  LocalError,      // SLVERR generated locally (Bridge or Watchdog source)
  NoResponse,      // no AXI response: the recovery policy discarded the transaction
  Rejected,        // never admitted (unsupported attributes, capacity exhausted)
};

// Transaction fate label, as classified by the existing model (see
// README.md "Ground truth ..."). It describes what an observer can conclude,
// not what happened at the target.
enum class Fate : std::uint8_t { Completed, NotCompleted, Unknown };

// What each observer profile may read when it classifies a transaction.
//   A: AXI only
//   B: AXI + FDI link-down state
//   C: B + standardized UCIe status (no AXI id, no commit bit)
//   D: C + hypervisor metadata (ACK/NAK history latched before a retry-buffer flush)
enum class Observer : std::uint8_t { A, B, C, D };

// Transaction phases of the model, usable as fault-injection trigger points.
enum class TransactionPhase : std::uint8_t {
  Created,
  AxiAccepted,
  AouPacked,
  WaitingForCredit,
  QueuedForLink,
  Transmitting,
  RemoteReceived,
  TargetAccepted,
  ArchitecturalCommit,
  ResponseCreated,
  ResponseQueued,
  ResponseTransmitting,
  ResponseReceived,
  Completed,
  Failed,
};

// Link state of the modeled UCIe link.
enum class LinkState : std::uint8_t { Reset, Disabled, Active, Retrain, LinkReset, LinkError, Recovering, L1 };

const char* to_string(AxiResp value);
const char* to_string(ResponseSource value);
const char* to_string(Completion value);
const char* to_string(Fate value);
const char* to_string(TransactionPhase value);

}  // namespace nuvus::aou
