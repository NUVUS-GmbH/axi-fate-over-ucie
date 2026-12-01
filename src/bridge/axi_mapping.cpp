// Copyright (c) 2026 nuvus GmbH. Noncommercial Use - No Redistribution License; see LICENSE.
#include "bridge/axi_mapping.hpp"

namespace nuvus::aou::detail {
namespace {

// @need-ids: SYSTEMC_TLM_003
bool enabled(const tlm::tlm_generic_payload& gp, std::uint64_t offset) {
  const unsigned char* be = gp.get_byte_enable_ptr();
  const unsigned length = gp.get_byte_enable_length();
  if (be == nullptr || length == 0) return true;
  return be[offset % length] != TLM_BYTE_DISABLED;
}

unsigned log2_exact(unsigned value) {
  unsigned n = 0;
  while ((1u << (n + 1)) <= value) ++n;
  return n;
}

MappedRequest fail(tlm::tlm_response_status status, std::string reason) {
  MappedRequest out;
  out.status = status;
  out.reason = std::move(reason);
  return out;
}

}  // namespace

std::uint64_t incr_span(std::uint64_t address, unsigned size, unsigned beats) {
  const std::uint64_t unit = std::uint64_t{1} << size;
  const std::uint64_t aligned = address & ~(unit - 1);
  return aligned + std::uint64_t(beats) * unit - address;
}

// @need-ids: AXI_ISSUE_L_AXI_003, AXI_ISSUE_L_AXI_020, SYSTEMC_TLM_002, SYSTEMC_TLM_004, NUVUS_MODEL_RUN_003
MappedRequest map_request(const tlm::tlm_generic_payload& gp, const AxiExtension* ext, const MappingParams& p) {
  const auto command = gp.get_command();
  if (command == tlm::TLM_IGNORE_COMMAND)
    return fail(tlm::TLM_COMMAND_ERROR_RESPONSE, "TLM_IGNORE_COMMAND has no AXI equivalent");
  const std::uint64_t length = gp.get_data_length();
  if (length == 0) return fail(tlm::TLM_GENERIC_ERROR_RESPONSE, "zero data length");
  if (gp.get_data_ptr() == nullptr) return fail(tlm::TLM_GENERIC_ERROR_RESPONSE, "null data pointer");
  const unsigned streaming = gp.get_streaming_width();
  if (streaming != 0 && streaming < length)
    return fail(tlm::TLM_BURST_ERROR_RESPONSE,
                "streaming width below data length (FIXED/streaming bursts are not carried by the AoU 0.8 Basic Profile)");
  const std::uint64_t address = gp.get_address();
  if (address + length < address) return fail(tlm::TLM_ADDRESS_ERROR_RESPONSE, "address range wraps");
  // AXI: a burst must not cross a 4 KiB boundary. The bridge does not split
  // transactions because one TLM transaction is one fate-classified AXI
  // transaction.
  if ((address >> 12) != ((address + length - 1) >> 12))
    return fail(tlm::TLM_BURST_ERROR_RESPONSE, "transaction crosses a 4 KiB boundary (AXI burst rule)");

  MappedRequest out;
  AxiRequest& r = out.request;
  r.write = command == tlm::TLM_WRITE_COMMAND;
  r.address = address;
  const unsigned max_size = log2_exact(p.data_bytes);

  if (ext != nullptr && ext->explicit_burst) {
    if (ext->burst == AxiBurst::Wrap || (ext->burst == AxiBurst::Fixed && ext->len != 0))
      return fail(tlm::TLM_BURST_ERROR_RESPONSE, "only INCR bursts are carried by the AoU 0.8 Basic Profile");
    if (ext->len > 255) return fail(tlm::TLM_BURST_ERROR_RESPONSE, "AxLEN exceeds 255");
    if (ext->size > max_size) return fail(tlm::TLM_BURST_ERROR_RESPONSE, "AxSIZE exceeds the data bus width");
    r.size = ext->size;
    r.beats = unsigned(ext->len) + 1;
    if (incr_span(address, r.size, r.beats) != length)
      return fail(tlm::TLM_BURST_ERROR_RESPONSE, "data length does not equal the AxLEN/AxSIZE burst span");
  } else {
    // Largest beat size for which the burst covers exactly [address, address+length).
    bool found = false;
    for (int s = static_cast<int>(max_size); s >= 0 && !found; --s) {
      const std::uint64_t unit = std::uint64_t{1} << s;
      if ((address + length) % unit != 0) continue;
      const std::uint64_t beats = ((address + length) - (address & ~(unit - 1))) / unit;
      if (beats < 1 || beats > 256) continue;
      r.size = static_cast<unsigned>(s);
      r.beats = static_cast<unsigned>(beats);
      found = true;
    }
    if (!found)
      return fail(tlm::TLM_BURST_ERROR_RESPONSE,
                  "transaction cannot be expressed as one INCR burst of at most 256 beats");
  }

  r.id = (ext != nullptr && ext->id_valid) ? ext->id : p.default_id;
  if (r.id > 1023) return fail(tlm::TLM_GENERIC_ERROR_RESPONSE, "AxID exceeds the 10-bit AoU 0.8 Basic Profile ID");
  if (ext != nullptr) {
    if (ext->prot > 7 || ext->cache > 15 || ext->qos > 15)
      return fail(tlm::TLM_GENERIC_ERROR_RESPONSE, "AxPROT/AxCACHE/AxQOS value out of range");
    if (ext->resource_plane >= p.resource_planes)
      return fail(tlm::TLM_GENERIC_ERROR_RESPONSE, "resource plane not configured");
    r.lock = ext->lock;
    r.prot = ext->prot;
    r.cache = ext->cache;
    r.qos = ext->qos;
    r.user = ext->user;
    r.resource_plane = ext->resource_plane;
  }

  if (r.write) {
    const unsigned char* data = gp.get_data_ptr();
    const std::uint64_t unit = std::uint64_t{1} << r.size;
    out.writes.resize(r.beats);
    for (unsigned beat = 0; beat < r.beats; ++beat) {
      auto& b = out.writes[beat];
      b.data.assign(p.data_bytes, 0);
      b.strobes.assign(p.data_bytes / 8, 0);
      const std::uint64_t at = aou08::beat_address(address, r.size, beat);
      const std::uint64_t count = unit - at % unit;
      for (std::uint64_t n = 0; n < count; ++n) {
        const std::uint64_t a = at + n;
        const std::uint64_t offset = a - address;
        const unsigned lane = static_cast<unsigned>(a % p.data_bytes);
        b.data[p.data_bytes - 1 - lane] = data[offset];
        if (enabled(gp, offset)) b.strobes[b.strobes.size() - 1 - lane / 8] |= 1u << (lane % 8);
      }
    }
  }
  out.ok = true;
  return out;
}

// @need-ids: SYSTEMC_TLM_003
void copy_read_data(const AxiRequest& r, const std::vector<aou08::Message>& beats, tlm::tlm_generic_payload& gp) {
  unsigned char* data = gp.get_data_ptr();
  const std::uint64_t length = gp.get_data_length();
  const std::uint64_t unit = std::uint64_t{1} << r.size;
  for (unsigned beat = 0; beat < beats.size() && beat < r.beats; ++beat) {
    const auto& m = beats[beat];
    if (m.data.empty()) continue;
    const std::uint64_t at = aou08::beat_address(r.address, r.size, beat);
    const std::uint64_t count = unit - at % unit;
    for (std::uint64_t n = 0; n < count; ++n) {
      const std::uint64_t a = at + n;
      const std::uint64_t offset = a - r.address;
      if (offset >= length || !enabled(gp, offset)) continue;
      data[offset] = m.data[m.data.size() - 1 - a % m.data.size()];
    }
  }
}

// @need-ids: AXI_ISSUE_L_AXI_017, AXI_ISSUE_L_AXI_020, SYSTEMC_TLM_003
FarPayload build_far_payload(const aou08::Message& req, const std::vector<aou08::Message>& writes, bool is_write) {
  FarPayload out;
  out.address = req.address;
  const unsigned beats = req.len + 1;
  const std::uint64_t span = incr_span(req.address, req.size, beats);
  out.data.assign(span, 0);
  if (!is_write) return out;
  out.byte_enable.assign(span, TLM_BYTE_DISABLED);
  bool all = true;
  const std::uint64_t unit = std::uint64_t{1} << req.size;
  for (unsigned beat = 0; beat < beats; ++beat) {
    if (beat >= writes.size()) {
      all = false;
      continue;
    }
    const auto& m = writes[beat];
    const std::uint64_t at = aou08::beat_address(req.address, req.size, beat);
    const std::uint64_t count = unit - at % unit;
    for (std::uint64_t n = 0; n < count; ++n) {
      const std::uint64_t a = at + n;
      const std::uint64_t offset = a - req.address;
      const std::size_t lane = static_cast<std::size_t>(a % m.data.size());
      const bool strobe = m.type == aou08::Type::WriteDataFull ||
                          ((m.strobes[m.strobes.size() - 1 - lane / 8] >> (lane % 8)) & 1u);
      out.data[offset] = m.data[m.data.size() - 1 - lane];
      out.byte_enable[offset] = strobe ? TLM_BYTE_ENABLED : TLM_BYTE_DISABLED;
      if (!strobe) all = false;
    }
  }
  if (all) out.byte_enable.clear();
  return out;
}

}  // namespace nuvus::aou::detail
