// Copyright (c) 2026 nuvus GmbH. Noncommercial Use - No Redistribution License; see LICENSE.
#pragma once

// Mapping between tlm_generic_payload (+ AxiExtension) and the AoU 0.8 Basic
// Profile AXI request/beat representation used by the model. Pure functions,
// no SystemC process context required.
//
// Byte-lane convention (same as src/sim/aou_runtime.cpp): a beat vector of
// `data_bytes` bytes is MSB first, so the byte for address `a` sits at index
// data_bytes - 1 - (a % data_bytes); WSTRB bit for lane L is bit L % 8 of
// strobes[strobes.size() - 1 - L / 8].

#include "aou08/axi.hpp"
#include "nuvus/aou/axi_extension.hpp"

#include <tlm>

#include <cstdint>
#include <string>
#include <vector>

namespace nuvus::aou::detail {

struct AxiRequest {
  bool write = false;
  std::uint64_t address = 0;
  unsigned size = 0;   // AxSIZE
  unsigned beats = 1;  // AxLEN + 1
  std::uint32_t id = 0;
  bool lock = false;
  unsigned prot = 0, cache = 0, qos = 0, user = 0, resource_plane = 0;
};

// Bytes covered by an INCR burst: from `address` to the end of the last beat.
std::uint64_t incr_span(std::uint64_t address, unsigned size, unsigned beats);

struct MappingParams {
  unsigned data_bytes = 32;
  unsigned resource_planes = 1;
  std::uint32_t default_id = 0;
};

struct MappedRequest {
  bool ok = false;
  tlm::tlm_response_status status = tlm::TLM_OK_RESPONSE;
  std::string reason;
  AxiRequest request;
  std::vector<aou08::AxiBeat> writes;  // one per beat for writes
};

// Translate an incoming payload. On failure `status` is the TLM response the
// initiator must receive and `reason` says why; nothing is silently dropped.
MappedRequest map_request(const tlm::tlm_generic_payload& gp, const AxiExtension* ext, const MappingParams& p);

// Copy read data beats (as received over the link) into the payload. Only
// bytes inside the payload and enabled by its byte enables are written.
void copy_read_data(const AxiRequest& request, const std::vector<aou08::Message>& beats,
                    tlm::tlm_generic_payload& gp);

// Far side: contiguous payload for a decoded request and its write beats.
struct FarPayload {
  std::uint64_t address = 0;
  std::vector<unsigned char> data;
  std::vector<unsigned char> byte_enable;  // empty when every byte is enabled
};
FarPayload build_far_payload(const aou08::Message& request, const std::vector<aou08::Message>& writes,
                             bool is_write);

}  // namespace nuvus::aou::detail
