#pragma once
#include "aou08/protocol.hpp"

namespace aou08 {
// AXI bit vectors use the same MSB-first byte convention as the codec.
struct AxiBeat { Bytes data, strobes; unsigned user = 0; };
struct AxiTransfer {
  unsigned rp = 0, size = 2, data_bytes = 32;
  unsigned user = 0, prot = 0, cache = 0, qos = 0;
  bool lock = false, full_write = false;
  std::vector<AxiBeat> writes;
  // Receive-side evidence and target results, distinct from the local stimulus.
  unsigned accepted_responses = 0, response_error = 0;
  Message received_request;
  std::vector<Message> received_writes, target_responses, received_responses;
};
inline std::uint64_t beat_address(std::uint64_t address, unsigned size, unsigned beat) {
  return beat == 0 ? address : (address & ~((std::uint64_t{1} << size)-1)) + (std::uint64_t(beat) << size);
}
} // namespace aou08
