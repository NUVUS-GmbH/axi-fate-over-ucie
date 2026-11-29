#pragma once

// Executable UCIe 2.0 Flit Format 5 and Format 6 geometry for the Streaming
// protocol. This is not a bit-accurate PHY and it does not execute the CRC
// LFSR. Layout numbers are the protocol-byte capacities read from
// UCIe Specification Revision 2.0, Version 1.0 (6 August 2024):
//   Format 5 streaming: Figure 3-21, §3.3.4
//   Format 6 streaming: Figure 3-25, §3.3.4
//   Names: Table 3-6
//   Half-flit CRC and 128B consumption: §2.2.2, §3.3.4, §10.2.5
//   Flit time: §3.8 (time to transfer 256B at the current width and speed)
//
// CXL.io / PCIe DLP bytes and CXL.cachemem H-slot bytes are a different
// protocol mapping and are not used here. The study carries AXI over the
// Streaming protocol. Where the protocol-layer bytes are placed inside the
// protocol region is a named bridge mapping, not a UCIe conformance claim.

#include "ucie/flit.hpp"

#include <string>
#include <vector>

namespace ucie {

struct FormatLayout {
  int number = 6;
  const char* official_name = "";
  int flit_bytes = 256;
  int half_bytes = 128;
  int header_bytes = 2;
  int crc_bytes = 4;  // CRC0 + CRC1, 2B each
  int reserved_bytes = 0;
  int protocol_bytes = 0;
  int first_half_protocol = 0;
  int second_half_protocol = 0;
  // Optional positions transmitted as zero and excluded from protocol_bytes.
  // Zero on the historical layouts, which fold Format 6 optional bytes into
  // protocol_bytes.
  int optional_ignored_bytes = 0;
  const char* figure = "";
};

// Streaming-protocol layouts only. Returns false for any other format number.
bool streaming_layout(int format, FormatLayout& out);

// Picoseconds to move nbytes on a link of `width` lanes at `speed_gts` GT/s.
// Rounded to the nearest picosecond. x16 at 32 GT/s is exact: 256B = 4 ns.
long long wire_time_ps(int nbytes, int width, double speed_gts);

struct TransportPlan {
  int format = 0;
  int protocol_used = 0;
  int pad_bytes = 0;
  int reserved_bytes = 0;
  int optional_ignored_bytes = 0;
  int header_bytes = 2;
  int crc_bytes = 4;
  std::vector<ProtoSlice> slices;
};

struct PackAudit {
  bool ok = false;
  std::string reason;
};

PackAudit audit_plan(const TransportPlan& plan, const FormatLayout& layout);

// Bridge header is a MODEL byte cost inside the protocol region. It is not a
// UCIe flit-header field. `user_bytes` is the logical payload after that header
// has already been included in `protocol_bytes` by the caller.
std::vector<TransportPlan> pack_separate(const Flit& logical, int protocol_bytes,
                                        const FormatLayout& layout);

class DensePacker {
 public:
  explicit DensePacker(FormatLayout layout);
  void rebind(FormatLayout layout);
  // Emits every flit that became full. A partial flit stays buffered.
  std::vector<TransportPlan> append(const Flit& logical, int protocol_bytes);
  std::vector<TransportPlan> flush();
  bool pending() const { return used_ > 0; }
  int used() const { return used_; }
  bool holds_open_stream() const { return open_stream_; }

 private:
  TransportPlan emit();
  FormatLayout layout_;
  int used_ = 0;
  bool open_stream_ = false;
  std::vector<ProtoSlice> slices_;
};

ProtoSlice slice_from(const Flit& logical, int offset, int bytes, bool completes, bool in_first_half);
Flit flit_from_plan(const TransportPlan& plan, int format);

// User-payload bytes that fit in one streaming flit / first half after a
// fixed bridge header. Header bytes occupy the start of the protocol region.
int user_capacity(const FormatLayout& layout, int bridge_header_bytes);
int first_half_user_capacity(const FormatLayout& layout, int bridge_header_bytes);

// Application bytes inside one slice. `message_offset` is the slice's offset
// in the logical message. The bridge header occupies [0, bridge_header_bytes)
// of that message. Pad, UCIe header, CRC, and reserved bytes are not included.
int application_bytes_in_slice(int message_offset, int proto_bytes, int bridge_header_bytes);

// Whole-slot provisioning. Formats 5 and 6 are both 256 B on the wire, so an
// integer number of flit slots is the same physical wire-byte pool on both.
// Application-byte modes budget allocated application capacity
// (slots × (protocol payload capacity − bridge header)), not occupied bytes
// and not protocol payload capacity. Whole slots only: floor never exceeds a
// strict budget, and a budget below one slot allocates nothing.
struct BufferProvision {
  bool ok = false;
  std::string mode;
  std::string budgeted;
  std::string rounding;
  int requested_slots = 0;
  int requested_bytes = 0;
  int slots = 0;
  int wire_bytes_per_slot = 256;
  int protocol_bytes_per_slot = 0;
  int application_bytes_per_slot = 0;
  int wire_bytes = 0;
  int protocol_capacity_bytes = 0;
  int application_capacity_bytes = 0;
  bool same_pool_as_flit_slots = false;
  std::string reason;
};

BufferProvision provision_buffer(const FormatLayout& layout, const std::string& mode, int requested_slots,
                                 int requested_bytes, int bridge_header_bytes);

// Transport-only one-way time until the logical message is eligible at the
// receiver, excluding AXI handshake, pack, target, and response.
// delivery: "half" uses CRC0 when the whole message fits in the first half,
// otherwise CRC1 of the last flit. "full" always waits for CRC1 of each flit
// and for the last flit. There is no constant Format-6 offset.
struct TransportTiming {
  int flits = 0;
  int protocol_bytes = 0;
  int pad_bytes = 0;
  bool completes_on_first_half = false;
  long long tx_finish_ps = 0;
  long long eligible_ps = 0;  // from the start of the first flit
};

TransportTiming time_separate(int format, int protocol_bytes, const char* delivery, int width,
                              double speed_gts, long long prop_ps, long long crc_check_ps);

// Odd parity bit for one data byte (IHI 0051B §5.3). Returns 1 when needed
// so that the byte and the check bit together have an odd number of 1s.
std::uint8_t odd_parity_bit(std::uint8_t value);
bool tdata_parity_ok(const std::uint8_t* bytes, int n, const std::uint8_t* chk);

// Byte class on the 256-byte Streaming flit image. Optional is a Format 6
// protocol position (Figure 3-25). Reserved is a Format 5 position that the
// protocol layer does not use (Figure 3-21). The two classes share offsets
// only as a consequence of those figures; the roles are not aliases.
enum class ByteRole : std::uint8_t { Header, Protocol, Optional, Reserved, Crc };

struct FlitByteMap {
  int format = 0;
  bool ok = false;
  ByteRole role[256] = {};
  int header = 0;
  int protocol = 0;
  int optional = 0;
  int reserved = 0;
  int crc = 0;
  std::string figure;
};

struct AcceptedSpan {
  int flit_offset = 0;
  int length = 0;
  int half = 0;
};

// Accepted protocol geometry under an optional-byte policy.
// policy "use": Format 6 optional positions are accepted payload.
// policy "zero": those positions are transmitted as zero and ignored.
// Format 5 has no optional positions; both policies leave it unchanged.
struct AcceptedGeometry {
  bool ok = false;
  std::string policy;
  FormatLayout layout;
  int raw_protocol_positions = 0;
  int optional_positions = 0;
  int optional_ignored = 0;
  int reserved_positions = 0;
  int first_half_accepted = 0;
  int second_half_accepted = 0;
  std::vector<AcceptedSpan> accepted;
  std::vector<AcceptedSpan> optional_spans;
  std::string derivation;
};

bool streaming_byte_map(int format, FlitByteMap& out);
AcceptedGeometry accepted_geometry(int format, const std::string& policy);

// Maps an offset in the accepted stream onto a flit byte. Returns -1 if the
// offset is outside the accepted spans.
int flit_byte_for_accepted(const AcceptedGeometry& geo, int accepted_offset);

// Split slices that cross an accepted-span boundary and record flit_byte.
// A span boundary is a real hole in the 256-byte image (CRC, and optional
// bytes when they are not accepted). This does not change byte counts.
void place_slices_on_flit(TransportPlan& plan, const AcceptedGeometry& geo);

struct ReceiveAccount {
  int accepted = 0;
  int ignored_optional = 0;
  int ignored_reserved = 0;
  int header = 0;
  int crc = 0;
  int optional_nonzero = 0;
};

// policy "zero" does not accept optional positions, including when they are
// nonzero. Nonzero there is a sender that violated the profile; the bytes
// are still not delivered.
ReceiveAccount account_received_flit(const FlitByteMap& map, const std::string& policy,
                                     const std::uint8_t* flit);

// True only for Raw format (format 1). Streaming formats must not request
// FDI Retrain. This is not a statement about adapter retry-threshold retrain.
bool protocol_layer_may_request_fdi_retrain(int format);

struct TimingParts {
  int flits = 0;
  int protocol_bytes = 0;
  bool completes_on_first_half = false;
  long long pack_flush_ps = 0;
  int fdi_width_bits = 0;
  int fdi_transfers = 0;
  std::string fdi_duration_status;
  long long link_serialization_ps = 0;
  long long integrity_ps = 0;
  long long propagation_ps = 0;
  long long receiver_eligible_ps = 0;
  std::string delivery;
  std::string half_effect_status;
  std::string schedule;
};

// Separates link bit-serial time from FDI. FDI transfer count is reported
// for a 256-byte flit on the given datapath. FDI duration stays unresolved
// unless a clock and a ready/valid model are supplied; this function never
// supplies them. Half delivery is computed as a schedule and marked
// unresolved: it is not an effect-safety result.
TimingParts attribute_timing(const AcceptedGeometry& geo, int protocol_bytes, const char* delivery,
                             int link_width, double speed_gts, long long prop_ps, long long crc_check_ps,
                             long long pack_flush_ps, int fdi_width_bits);

}  // namespace ucie
