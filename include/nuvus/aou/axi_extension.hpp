// Copyright (c) 2026 nuvus GmbH. Noncommercial Use - No Redistribution License; see LICENSE.
#pragma once

// TLM-2.0 extension carrying the AXI attributes that tlm_generic_payload cannot
// represent, plus the bridge's per-transaction outcome.
//
// Direction of use
// ----------------
// * Initiator -> bridge (target socket): optional. Without the extension the
//   bridge derives an exact INCR burst from address/length (see
//   docs/integration/tlm_interface.md) and uses BridgeConfig::axi.default_id.
//   With the extension, the request fields below are used as given and are
//   validated; a value that the AoU 0.8 Basic Profile cannot carry makes the
//   bridge reject the transaction (it never drops or rewrites an attribute
//   silently).
// * Bridge -> initiator: if the initiator attached the extension, the bridge
//   fills the "outcome" fields before returning the response. If it did not,
//   no extension is added (the payload is the initiator's).
// * Bridge -> far-side target (initiator socket): the bridge always attaches an
//   AxiExtension with the request fields as decoded from the modeled wire. A
//   target may set `resp` to report EXOKAY for an exclusive access, or OKAY
//   for a failed exclusive write. Otherwise the TLM response status decides.
//
// Memory management: the extension is a normal tlm_extension. The bridge
// never takes ownership of an extension it did not create, and removes the one
// it attaches on the far side before the payload is destroyed.

#include "nuvus/aou/types.hpp"

#include <tlm>

#include <cstdint>

namespace nuvus::aou {

class AxiExtension : public tlm::tlm_extension<AxiExtension> {
 public:
  // ---- Request attributes -------------------------------------------------
  // When false, burst geometry (len/size/burst) is derived from the payload.
  bool explicit_burst = false;
  std::uint16_t len = 0;              // AxLEN: beats - 1 (0..255)
  std::uint8_t size = 0;              // AxSIZE: bytes per beat = 1 << size
  AxiBurst burst = AxiBurst::Incr;    // only INCR (and FIXED with len == 0)
  // When false, BridgeConfig::axi.default_id is used.
  bool id_valid = false;
  std::uint32_t id = 0;               // AxID, 0..1023 (AoU 0.8 Basic Profile)
  bool lock = false;                  // AxLOCK: exclusive access
  std::uint8_t prot = 0;              // AxPROT (3 bits)
  std::uint8_t cache = 0;             // AxCACHE (4 bits)
  std::uint8_t qos = 0;               // AxQOS (4 bits)
  std::uint32_t user = 0;             // AxUSER (as carried by the AoU encoding)
  std::uint8_t resource_plane = 0;    // AoU resource plane (0 .. resource_planes-1)

  // ---- Outcome (filled by the bridge on the target socket) ----------------
  AxiResp resp = AxiResp::None;
  ResponseSource resp_source = ResponseSource::None;
  Completion completion = Completion::Pending;
  // Fate labels per observer profile (A..D), see types.hpp.
  Fate fate[4] = {Fate::Unknown, Fate::Unknown, Fate::Unknown, Fate::Unknown};
  // Bridge transaction index (0, 1, 2, ... in admission order). Usable as
  // FaultRequest::transaction_index and with AxiOverUcieBridge::transaction().
  std::uint64_t transaction_index = 0;
  bool transaction_index_valid = false;
  std::uint32_t effective_id = 0;     // AxID actually used on the link
  int software_retries = 0;           // reissues performed by the model's manager policy
  bool watchdog_fired = false;        // WDT-03 transaction timeout fired
  bool link_down_observed = false;    // FDI link-down was visible to this transaction
  bool explicit_unknown = false;      // recovery policy ExplicitUnknown applied
  // Human-readable reason when completion == Rejected.
  const char* reject_reason = nullptr;

  Fate fate_for(Observer o) const { return fate[static_cast<int>(o)]; }

  void clear_outcome() {
    resp = AxiResp::None;
    resp_source = ResponseSource::None;
    completion = Completion::Pending;
    for (auto& f : fate) f = Fate::Unknown;
    transaction_index = 0;
    transaction_index_valid = false;
    effective_id = 0;
    software_retries = 0;
    watchdog_fired = false;
    link_down_observed = false;
    explicit_unknown = false;
    reject_reason = nullptr;
  }

  tlm::tlm_extension_base* clone() const override { return new AxiExtension(*this); }
  void copy_from(const tlm::tlm_extension_base& other) override {
    *this = static_cast<const AxiExtension&>(other);
  }
};

}  // namespace nuvus::aou
