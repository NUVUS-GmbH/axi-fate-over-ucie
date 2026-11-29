#pragma once

// Shared enumerations for the timed UCIe simulator.
//
// Tags used throughout this tree:
//   [SPEC]        behavior taken from a cited UCIe or AoU rule
//   [MODEL]       timing or structure that is a simulation abstraction
//   [ASSUMPTION]  a reading the specification text available here does not require
//   [POLICY]      an implementation choice, configurable, not "the" UCIe answer

#include <cstdint>
#include <string_view>

namespace ucie {

enum class Phase : std::uint16_t {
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
  Unknown,
};

enum class OpKind : std::uint8_t {
  MemoryWrite,
  MemoryRead,
  IncrementCounter,
  PushFifo,
  TriggerDma,
  StartAccelerator,
  RingDoorbell,
  AckInterrupt,
  IncrementActuator,
  PopFifo,
};

enum class Criticality : std::uint8_t { BestEffort, SafetyCritical };

enum class LinkState : std::uint8_t {
  Reset,
  Disabled,
  Active,
  Retrain,
  LinkReset,
  LinkError,
  Recovering,
  // [MODEL] L1 low-power residency. Enter/exit dwells are configuration.
  L1,
};

enum class AouState : std::uint8_t { Disabled, Activate, Enabled, Deactivate, Error };

// Classifier label. For OKAY handshakes this is a *transfer-class* COMPLETED
// (handshake observed), mapped to EffectKnowledge::SureEffect. Ground-truth
// architectural effect is checked separately; COMPLETION_INCONSISTENT /
// FALSE_SURE_EFFECT fire when commit_count != 1. SLVERR implies neither
// COMPLETED nor NOT_COMPLETED by itself (default UNKNOWN).
enum class Fate : std::uint8_t { Completed, NotCompleted, Unknown };

// A. AXI protocol completion state (orthogonal to architectural commit).
enum class AxiProtoState : std::uint8_t {
  NotAccepted,
  Outstanding,
  CompletedOk,
  CompletedError,
};

// BRESP/RRESP encoding used by the model (AXI4 §A3.4.4 / Table A3-5).
// None is not a protocol response. It means no code has been observed.
enum class AxiResp : std::uint8_t { Okay, Exokay, Slverr, Decerr, None };

// Who produced the AXI response observed by the manager.
enum class RespSource : std::uint8_t {
  None,
  Target,
  Bridge,      // ERR-05 local completion on LinkError/Link-Down
  Watchdog,    // WDT-03 transaction timeout
  Recovery,    // other recovery-policy response
};

// C. Observer knowledge about the architectural effect (labels only; see Fate).
enum class EffectKnowledge : std::uint8_t {
  SureEffect,
  SureNoEffect,
  Indeterminate,
};

// What the initiator is allowed to read. Ground-truth commit count is never
// an input to these profiles.
enum class ObserverProfile : std::uint8_t {
  A_AxiOnly,
  B_AxiFdi,
  C_AxiFdiUcieStatus,
  D_AxiHypervisorMetadata,
};

// [POLICY] UCIe does not define the AXI completion that follows LinkError.
// LocalSlverr is PROJECT REQUIREMENT ERR-05 from the AXI-over-UCIe-S draft.
enum class RecoveryPolicy : std::uint8_t {
  Discard,          // A: no AXI completion
  PreserveLocal,    // B: deliver a response that already reached the local AoU
  ExplicitUnknown,  // C: a distinct UNKNOWN, not OKAY and not a retry permit
  AutoRetry,        // D: reissue the same logical transaction after the link is up
  NoAutoRetry,      // E: same initiator-visible result as Discard in this model
  LocalSlverr,      // ERR-05: complete outstanding AXI with SLVERR on LinkError
};

// [PROJECT REQUIREMENT] ERR-07 master policy after a local/error completion.
enum class MasterRetryPolicy : std::uint8_t {
  Abort,                 // no software retry
  BlindRetry,            // reissue after SLVERR without commit knowledge
  RetryOnlyIfNotCompleted,  // reissue only when classifier returns NOT_COMPLETED
};

enum class SafetyAction : std::uint8_t {
  Record,
  Continue,
  Retry,
  ResetEndpoint,
  ResetDevice,
  IsolateGuest,
  Degraded,
  SafeState,
  Shutdown,
};

enum class ArbPolicy : std::uint8_t { Fifo, RoundRobin, StrictPriority, WeightedRoundRobin };

enum class FaultKind : std::uint8_t {
  None,
  SingleBit,
  RepeatedCorruption,
  BurstError,
  DroppedFlit,
  DuplicatedFlit,
  DelayedFlit,
  CorruptedResponse,
  CorruptedRequest,
  AckNakLoss,
  RetryTimeout,
  RetryExhaustion,
  ForcedRetrain,
  ForcedLinkReset,
  ForcedLinkError,
  EndpointReset,
  RemoteUnresponsive,
  IncreasedLatency,
  TargetSlowdown,
  QueueCongestion,
  ArbitrationDelay,
  SidebandDelay,
  FastThrottle,
  EmergencyShutdown,
  RateReduction,
  CreditLoss,
  CreditCorruption,
  BufferUnavailable,
  GuestCreditHog,
  EnterL1,
  ExitL1,
};

enum class Trigger : std::uint8_t { AbsoluteTime, Phase, Condition, RandomCampaign };

enum class FlitRole : std::uint8_t {
  Request,
  WriteData,
  Response,
  Ack,
  Nak,
  CreditReturn,
  // AXIS-P1: one UCIe payload message per stream transfer (MODEL PROFILE).
  StreamSegment,
};

enum class TraceLevel : std::uint8_t { None, Errors, Summary, Transactions, Full };

inline constexpr bool is_idempotent(OpKind op) {
  return op == OpKind::MemoryWrite || op == OpKind::MemoryRead;
}

inline constexpr bool is_read(OpKind op) {
  return op == OpKind::MemoryRead || op == OpKind::PopFifo;
}

inline std::string_view to_string(Phase p) {
  switch (p) {
    case Phase::Created: return "CREATED";
    case Phase::AxiAccepted: return "AXI_ACCEPTED";
    case Phase::AouPacked: return "AOU_PACKED";
    case Phase::WaitingForCredit: return "WAITING_FOR_CREDIT";
    case Phase::QueuedForLink: return "QUEUED_FOR_LINK";
    case Phase::Transmitting: return "TRANSMITTING";
    case Phase::RemoteReceived: return "REMOTE_RECEIVED";
    case Phase::TargetAccepted: return "TARGET_ACCEPTED";
    case Phase::ArchitecturalCommit: return "ARCHITECTURAL_COMMIT";
    case Phase::ResponseCreated: return "RESPONSE_CREATED";
    case Phase::ResponseQueued: return "RESPONSE_QUEUED";
    case Phase::ResponseTransmitting: return "RESPONSE_TRANSMITTING";
    case Phase::ResponseReceived: return "RESPONSE_RECEIVED";
    case Phase::Completed: return "COMPLETED";
    case Phase::Failed: return "FAILED";
    case Phase::Unknown: return "UNKNOWN";
  }
  return "?";
}

inline std::string_view to_string(Fate f) {
  switch (f) {
    case Fate::Completed: return "COMPLETED";
    case Fate::NotCompleted: return "NOT_COMPLETED";
    case Fate::Unknown: return "UNKNOWN";
  }
  return "?";
}

inline std::string_view to_string(AxiProtoState s) {
  switch (s) {
    case AxiProtoState::NotAccepted: return "NOT_ACCEPTED";
    case AxiProtoState::Outstanding: return "OUTSTANDING";
    case AxiProtoState::CompletedOk: return "COMPLETED_OK";
    case AxiProtoState::CompletedError: return "COMPLETED_ERROR";
  }
  return "?";
}

inline std::string_view to_string(AxiResp r) {
  switch (r) {
    case AxiResp::Okay: return "OKAY";
    // @need-ids: AXI_ISSUE_L_AXI_009
    case AxiResp::Exokay: return "EXOKAY";
    case AxiResp::Slverr: return "SLVERR";
    case AxiResp::Decerr: return "DECERR";
    case AxiResp::None: return "NONE";
  }
  return "?";
}

inline std::string_view to_string(RespSource s) {
  switch (s) {
    case RespSource::None: return "NONE";
    case RespSource::Target: return "TARGET";
    case RespSource::Bridge: return "BRIDGE";
    case RespSource::Watchdog: return "WATCHDOG";
    case RespSource::Recovery: return "RECOVERY";
  }
  return "?";
}

inline std::string_view to_string(EffectKnowledge k) {
  switch (k) {
    case EffectKnowledge::SureEffect: return "SURE_EFFECT";
    case EffectKnowledge::SureNoEffect: return "SURE_NO_EFFECT";
    case EffectKnowledge::Indeterminate: return "INDETERMINATE";
  }
  return "?";
}

inline std::string_view to_string(LinkState s) {
  switch (s) {
    case LinkState::Reset: return "RESET";
    case LinkState::Disabled: return "DISABLED";
    case LinkState::Active: return "ACTIVE";
    case LinkState::Retrain: return "RETRAIN";
    case LinkState::LinkReset: return "LINK_RESET";
    case LinkState::LinkError: return "LINK_ERROR";
    case LinkState::Recovering: return "RECOVERING";
    case LinkState::L1: return "L1";
  }
  return "?";
}

inline std::string_view to_string(OpKind op) {
  switch (op) {
    case OpKind::MemoryWrite: return "MEMORY_WRITE";
    case OpKind::MemoryRead: return "MEMORY_READ";
    case OpKind::IncrementCounter: return "INCREMENT_COUNTER";
    case OpKind::PushFifo: return "PUSH_FIFO";
    case OpKind::TriggerDma: return "TRIGGER_DMA";
    case OpKind::StartAccelerator: return "START_ACCELERATOR";
    case OpKind::RingDoorbell: return "RING_DOORBELL";
    case OpKind::AckInterrupt: return "ACK_INTERRUPT";
    case OpKind::IncrementActuator: return "INCREMENT_ACTUATOR";
    case OpKind::PopFifo: return "POP_FIFO";
  }
  return "?";
}

inline std::string_view to_string(FlitRole r) {
  switch (r) {
    case FlitRole::Request: return "request";
    case FlitRole::WriteData: return "wdata";
    case FlitRole::Response: return "response";
    case FlitRole::Ack: return "ack";
    case FlitRole::Nak: return "nak";
    case FlitRole::CreditReturn: return "credit";
    case FlitRole::StreamSegment: return "stream_segment";
  }
  return "?";
}

}  // namespace ucie
