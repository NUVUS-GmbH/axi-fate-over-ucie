// Copyright (c) 2026 nuvus GmbH. Noncommercial Use - No Redistribution License; see LICENSE.
#include "nuvus/aou/diagnostics.hpp"
#include "nuvus/aou/types.hpp"

namespace nuvus::aou {

const char* to_string(AxiResp v) {
  switch (v) {
    case AxiResp::Okay: return "OKAY";
    case AxiResp::ExOkay: return "EXOKAY";
    case AxiResp::SlvErr: return "SLVERR";
    case AxiResp::DecErr: return "DECERR";
    case AxiResp::None: return "NONE";
  }
  return "?";
}

const char* to_string(ResponseSource v) {
  switch (v) {
    case ResponseSource::None: return "NONE";
    case ResponseSource::Target: return "TARGET";
    case ResponseSource::Bridge: return "BRIDGE";
    case ResponseSource::Watchdog: return "WATCHDOG";
    case ResponseSource::Recovery: return "RECOVERY";
  }
  return "?";
}

const char* to_string(Completion v) {
  switch (v) {
    case Completion::Pending: return "PENDING";
    case Completion::TargetResponse: return "TARGET_RESPONSE";
    case Completion::LocalError: return "LOCAL_ERROR";
    case Completion::NoResponse: return "NO_RESPONSE";
    case Completion::Rejected: return "REJECTED";
  }
  return "?";
}

const char* to_string(Fate v) {
  switch (v) {
    case Fate::Completed: return "COMPLETED";
    case Fate::NotCompleted: return "NOT_COMPLETED";
    case Fate::Unknown: return "UNKNOWN";
  }
  return "?";
}

const char* to_string(TransactionPhase v) {
  switch (v) {
    case TransactionPhase::Created: return "CREATED";
    case TransactionPhase::AxiAccepted: return "AXI_ACCEPTED";
    case TransactionPhase::AouPacked: return "AOU_PACKED";
    case TransactionPhase::WaitingForCredit: return "WAITING_FOR_CREDIT";
    case TransactionPhase::QueuedForLink: return "QUEUED_FOR_LINK";
    case TransactionPhase::Transmitting: return "TRANSMITTING";
    case TransactionPhase::RemoteReceived: return "REMOTE_RECEIVED";
    case TransactionPhase::TargetAccepted: return "TARGET_ACCEPTED";
    case TransactionPhase::ArchitecturalCommit: return "ARCHITECTURAL_COMMIT";
    case TransactionPhase::ResponseCreated: return "RESPONSE_CREATED";
    case TransactionPhase::ResponseQueued: return "RESPONSE_QUEUED";
    case TransactionPhase::ResponseTransmitting: return "RESPONSE_TRANSMITTING";
    case TransactionPhase::ResponseReceived: return "RESPONSE_RECEIVED";
    case TransactionPhase::Completed: return "COMPLETED";
    case TransactionPhase::Failed: return "FAILED";
  }
  return "?";
}

const char* to_string(FaultKind v) {
  switch (v) {
    case FaultKind::SingleBitError: return "single_bit_error";
    case FaultKind::RepeatedCorruption: return "repeated_corruption";
    case FaultKind::CorruptedRequest: return "corrupted_request";
    case FaultKind::CorruptedResponse: return "corrupted_response";
    case FaultKind::BurstError: return "burst_error";
    case FaultKind::DroppedFlit: return "dropped_flit";
    case FaultKind::DuplicatedFlit: return "duplicated_flit";
    case FaultKind::DelayedFlit: return "delayed_flit";
    case FaultKind::AckNakLoss: return "ack_nak_loss";
    case FaultKind::RetryTimeout: return "retry_timeout";
    case FaultKind::RetryExhaustion: return "retry_exhaustion";
    case FaultKind::ForcedRetrain: return "forced_retrain";
    case FaultKind::ForcedLinkReset: return "forced_link_reset";
    case FaultKind::ForcedLinkError: return "forced_link_error";
    case FaultKind::EndpointReset: return "endpoint_reset";
    case FaultKind::RemoteUnresponsive: return "remote_unresponsive";
    case FaultKind::EmergencyShutdown: return "emergency_shutdown";
    case FaultKind::FastThrottle: return "fast_throttle";
    case FaultKind::RateReduction: return "rate_reduction";
    case FaultKind::CreditLoss: return "credit_loss";
    case FaultKind::TargetSlowdown: return "target_slowdown";
    case FaultKind::EnterL1: return "enter_l1";
    case FaultKind::ExitL1: return "exit_l1";
  }
  return "?";
}

const char* to_string(EventKind v) {
  switch (v) {
    case EventKind::TransactionAccepted: return "TransactionAccepted";
    case EventKind::TransactionRejected: return "TransactionRejected";
    case EventKind::TransactionCompleted: return "TransactionCompleted";
    case EventKind::TargetAccess: return "TargetAccess";
    case EventKind::DuplicateCommitSuppressed: return "DuplicateCommitSuppressed";
    case EventKind::DuplicateCommitForwarded: return "DuplicateCommitForwarded";
    case EventKind::LateTargetAccess: return "LateTargetAccess";
    case EventKind::LinkUp: return "LinkUp";
    case EventKind::LinkStateChanged: return "LinkStateChanged";
    case EventKind::RecoveryCompleted: return "RecoveryCompleted";
    case EventKind::FaultInjected: return "FaultInjected";
    case EventKind::TransactionTimeout: return "TransactionTimeout";
    case EventKind::TimeoutEscalation: return "TimeoutEscalation";
    case EventKind::LocalErrorResponse: return "LocalErrorResponse";
    case EventKind::TransactionAbandoned: return "TransactionAbandoned";
    case EventKind::RetryScheduled: return "RetryScheduled";
    case EventKind::LateResponseDiscarded: return "LateResponseDiscarded";
    case EventKind::InternalError: return "InternalError";
    case EventKind::Trace: return "Trace";
  }
  return "?";
}

}  // namespace nuvus::aou
