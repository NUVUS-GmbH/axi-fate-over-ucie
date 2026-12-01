// Copyright (c) 2026 nuvus GmbH. Noncommercial Use - No Redistribution License; see LICENSE.
// Unit tests of the TLM <-> AoU 0.8 AXI beat mapping (no simulation kernel run).

#include "bridge/axi_mapping.hpp"

#include <systemc>

#include <iostream>
#include <string>

using namespace nuvus::aou;
using namespace nuvus::aou::detail;

namespace {
int failures = 0;
void check(bool ok, const std::string& what) {
  if (!ok) {
    ++failures;
    std::cerr << "FAIL: " << what << "\n";
  }
}

void payload(tlm::tlm_generic_payload& gp, tlm::tlm_command cmd, std::uint64_t address,
             std::vector<unsigned char>& data) {
  gp.set_command(cmd);
  gp.set_address(address);
  gp.set_data_ptr(data.data());
  gp.set_data_length(static_cast<unsigned>(data.size()));
  gp.set_streaming_width(static_cast<unsigned>(data.size()));
}

// Convert mapped write beats into the decoded-message form the far side sees.
std::vector<aou08::Message> as_messages(const std::vector<aou08::AxiBeat>& beats) {
  std::vector<aou08::Message> out;
  for (const auto& b : beats) {
    aou08::Message m;
    m.type = aou08::Type::WriteData;
    m.data = b.data;
    m.strobes = b.strobes;
    out.push_back(m);
  }
  return out;
}

void roundtrip(std::uint64_t address, unsigned length, unsigned data_bytes, unsigned want_size, unsigned want_beats) {
  std::vector<unsigned char> data(length);
  for (unsigned i = 0; i < length; ++i) data[i] = static_cast<unsigned char>(i * 7 + 3);
  tlm::tlm_generic_payload gp;
    payload(gp, tlm::TLM_WRITE_COMMAND, address, data);
  MappingParams p;
  p.data_bytes = data_bytes;
  const auto m = map_request(gp, nullptr, p);
  const std::string tag = "addr=" + std::to_string(address) + " len=" + std::to_string(length);
  check(m.ok, tag + " maps");
  if (!m.ok) return;
  check(m.request.size == want_size, tag + " size " + std::to_string(m.request.size));
  check(m.request.beats == want_beats, tag + " beats " + std::to_string(m.request.beats));
  check(incr_span(address, m.request.size, m.request.beats) == length, tag + " exact span");
  aou08::Message req;
  req.type = aou08::Type::WriteReq;
  req.address = address;
  req.size = m.request.size;
  req.len = m.request.beats - 1;
  const auto far = build_far_payload(req, as_messages(m.writes), true);
  check(far.address == address && far.data == data, tag + " far-side bytes equal initiator bytes");
  check(far.byte_enable.empty(), tag + " all bytes enabled");
}

}  // namespace

// @test-ids: TEST_BRIDGE_AXI_MAPPING
int sc_main(int, char*[]) {
  // Exact INCR derivation for a 256-bit bus.
  roundtrip(0x1000, 4, 32, 2, 1);
  roundtrip(0x1000, 32, 32, 5, 1);
  roundtrip(0x1000, 64, 32, 5, 2);
  roundtrip(0x1000, 256, 32, 5, 8);
  roundtrip(0x2004, 12, 32, 4, 1);  // unaligned start, one 16-byte beat
  roundtrip(0x2001, 3, 32, 2, 1);   // unaligned start, ends on a 4-byte boundary
  roundtrip(0x3003, 5, 32, 3, 1);   // unaligned narrow beat
  roundtrip(0x4000, 4096, 128, 7, 32);
  roundtrip(0x5001, 255, 32, 5, 8);  // unaligned first beat, full beats after
  roundtrip(0x5001, 254, 32, 0, 254);  // odd end: only byte beats fit
  roundtrip(0x6000, 1024, 64, 6, 16);

  {  // 4 KiB crossing is refused, not split
    std::vector<unsigned char> d(16);
    tlm::tlm_generic_payload gp;
    payload(gp, tlm::TLM_WRITE_COMMAND, 0xff8, d);
    const auto m = map_request(gp, nullptr, MappingParams{});
    check(!m.ok && m.status == tlm::TLM_BURST_ERROR_RESPONSE, "4 KiB crossing -> BURST_ERROR");
  }
  {  // more than 256 byte beats needed
    std::vector<unsigned char> d(258);
    tlm::tlm_generic_payload gp;
    payload(gp, tlm::TLM_WRITE_COMMAND, 0x1001, d);
    const auto m = map_request(gp, nullptr, MappingParams{});
    check(!m.ok && m.status == tlm::TLM_BURST_ERROR_RESPONSE, "odd end needing 258 byte beats -> BURST_ERROR");
  }
  {  // streaming width
    std::vector<unsigned char> d(16);
    tlm::tlm_generic_payload gp;
    payload(gp, tlm::TLM_WRITE_COMMAND, 0x1000, d);
    gp.set_streaming_width(4);
    check(map_request(gp, nullptr, MappingParams{}).status == tlm::TLM_BURST_ERROR_RESPONSE, "streaming width");
  }
  {  // ignore command
    std::vector<unsigned char> d(4);
    tlm::tlm_generic_payload gp;
    payload(gp, tlm::TLM_IGNORE_COMMAND, 0x1000, d);
    check(map_request(gp, nullptr, MappingParams{}).status == tlm::TLM_COMMAND_ERROR_RESPONSE, "ignore command");
  }
  {  // explicit burst: WRAP refused, INCR span must match, FIXED len 0 accepted
    std::vector<unsigned char> d(32);
    tlm::tlm_generic_payload gp;
    payload(gp, tlm::TLM_READ_COMMAND, 0x1000, d);
    AxiExtension ext;
    ext.explicit_burst = true;
    ext.burst = AxiBurst::Wrap;
    ext.len = 3;
    ext.size = 3;
    check(map_request(gp, &ext, MappingParams{}).status == tlm::TLM_BURST_ERROR_RESPONSE, "WRAP refused");
    ext.burst = AxiBurst::Incr;
    const auto m = map_request(gp, &ext, MappingParams{});
    check(m.ok && m.request.size == 3 && m.request.beats == 4, "explicit INCR len 3 size 3");
    ext.len = 4;
    check(map_request(gp, &ext, MappingParams{}).status == tlm::TLM_BURST_ERROR_RESPONSE, "span mismatch");
    std::vector<unsigned char> d4(4);
    tlm::tlm_generic_payload gp4;
    payload(gp4, tlm::TLM_READ_COMMAND, 0x1000, d4);
    ext.burst = AxiBurst::Fixed;
    ext.len = 0;
    ext.size = 2;
    check(map_request(gp4, &ext, MappingParams{}).ok, "FIXED single beat");
    ext.size = 6;
    check(map_request(gp4, &ext, MappingParams{}).status == tlm::TLM_BURST_ERROR_RESPONSE, "size > bus");
    ext.size = 2;
    ext.id_valid = true;
    ext.id = 1024;
    check(map_request(gp4, &ext, MappingParams{}).status == tlm::TLM_GENERIC_ERROR_RESPONSE, "ID > 1023");
    ext.id = 5;
    ext.resource_plane = 1;
    check(map_request(gp4, &ext, MappingParams{}).status == tlm::TLM_GENERIC_ERROR_RESPONSE, "unconfigured RP");
  }
  {  // byte enables -> strobes -> far-side byte enables
    std::vector<unsigned char> d(8, 0xee);
    tlm::tlm_generic_payload gp;
    payload(gp, tlm::TLM_WRITE_COMMAND, 0x1000, d);
    unsigned char be[2] = {TLM_BYTE_ENABLED, TLM_BYTE_DISABLED};
    gp.set_byte_enable_ptr(be);
    gp.set_byte_enable_length(2);
    const auto m = map_request(gp, nullptr, MappingParams{});
    check(m.ok, "byte-enable write maps");
    aou08::Message req;
    req.address = 0x1000;
    req.size = m.request.size;
    req.len = m.request.beats - 1;
    const auto far = build_far_payload(req, as_messages(m.writes), true);
    bool pattern = far.byte_enable.size() == 8;
    for (unsigned i = 0; pattern && i < 8; ++i)
      pattern = far.byte_enable[i] == (i % 2 == 0 ? TLM_BYTE_ENABLED : TLM_BYTE_DISABLED);
    check(pattern, "byte enables preserved end to end");
  }
  {  // read data copy honours byte enables
    std::vector<unsigned char> d(4, 0x11);
    tlm::tlm_generic_payload gp;
    payload(gp, tlm::TLM_READ_COMMAND, 0x1000, d);
    unsigned char be[4] = {0xff, 0x00, 0xff, 0x00};
    gp.set_byte_enable_ptr(be);
    gp.set_byte_enable_length(4);
    AxiRequest r;
    r.address = 0x1000;
    r.size = 2;
    r.beats = 1;
    aou08::Message beat;
    beat.type = aou08::Type::ReadData;
    beat.data.assign(32, 0);
    for (unsigned i = 0; i < 4; ++i) beat.data[32 - 1 - i] = static_cast<unsigned char>(0xa0 + i);
    copy_read_data(r, {beat}, gp);
    check(d[0] == 0xa0 && d[1] == 0x11 && d[2] == 0xa2 && d[3] == 0x11, "read byte enables");
  }
  std::cout << (failures == 0 ? "PASS" : "FAIL") << " axi mapping\n";
  return failures == 0 ? 0 : 1;
}
