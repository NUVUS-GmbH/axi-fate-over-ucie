#pragma once

// Phase 3 experimental internal segment and V0.5 poison policy.
//
// The internal segment is AMBA AXI-Stream (IHI 0051B). UCIe Streaming over FDI
// is a different interface and protocol. This profile is not AXIS-P1-Continuous.
// Direct UCIe Streaming over FDI has no TDATA, TKEEP, TSTRB, or TUSER.
// v05_axi4_mm_record_p2 is not modified. v05_str_record_p3 is a separate
// codec. An empty tail keeps that codec. A non-empty tail is a later encoding.

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace ucie {
namespace axi_bridge {

inline constexpr const char* kProfile = "v05_str_experimental";
inline constexpr const char* kEncodingP3 = "v05_str_record_p3";
inline constexpr const char* kEncodingP2 = "v05_axi4_mm_record_p2";
// @need-ids: PROJECT_V05_STR_001, PROJECT_V08_DIR_001
inline constexpr int kDataWidthBits = 512;
// @need-ids: AXIS_ISSUE_B_STR_001
inline constexpr int kDataWidthBytes = 64;
// @need-ids: AXIS_ISSUE_B_STR_004, PROJECT_V05_POI_001, PROJECT_V05_STR_004
inline constexpr int kTuserBits = 64;       // one bit per byte on that datapath
// @need-ids: PROJECT_V08_IDM_002
inline constexpr int kTdestWidth = 4;       // experiment.tdest_width, not a draft value
// @need-ids: AXI_ISSUE_L_AXI_011, PROJECT_V08_DIR_005
inline constexpr int kAxi5PoisonBits = 8;   // ceil(512/64), not the V0.5 USER width
// @need-ids: AXIS_ISSUE_B_STR_007, PROJECT_V05_STR_007
inline constexpr bool kContinuousPackets = false;
// @need-ids: AXIS_ISSUE_B_STR_012, PROJECT_V05_STR_012
inline constexpr bool kWakeupPresent = false;
// @need-ids: AXIS_ISSUE_B_STR_008
inline constexpr bool kParityEnabled = false;

// Bridge choice: the same integers as the Phase 2 channel_opcode byte.
// @need-ids: PROJECT_V08_IDM_002, PROJECT_V08_IDM_010
enum class Channel : std::uint8_t { Aw = 1, W = 2, B = 3, Ar = 4, R = 5 };

enum class BurstKind : std::uint8_t { Fixed = 0, Incr = 1, Wrap = 2 };

enum class PoisonReaction : std::uint8_t {
  // Project policy. Clear WSTRB on a poisoned granule before any of its
  // bytes are written. BRESP/RRESP = SLVERR. Does not undo an earlier write.
  MaskAndSlverr = 0,
  // Project-policy variant. Write the bytes, mark the granule, response OKAY.
  AcceptMarkedOkay = 1,
};

enum class TargetContract : std::uint8_t {
  // Project contract under study. WSTRB=0 does not update target memory.
  // The draft itself does not confirm this side effect.
  ProjectWstrbZeroNoWrite = 0,
  // Counterexample. Writes in-transfer bytes even when WSTRB=0.
  // A project-contract violation, not a UCIe violation.
  CounterexampleIgnoresStrobe = 1,
};

enum class ConsumeMode : std::uint8_t {
  // Hold every beat of a granule until the burst structure says no later
  // beat can touch it, then mask or mark, then write.
  BufferGranule = 0,
  // Apply each beat when it is consumed. Later poison does not roll back.
  EagerBeat = 1,
  // Apply application bytes of a delivered fragment before a later fragment
  // brings the remaining poison bytes. Later poison does not roll back.
  CutThroughFragment = 2,
};

enum class Life : std::uint8_t {
  Idle = 0,
  AddressAccepted,
  DataOpen,
  DataComplete,
  HeldForReassembly,
  Applied,
  ResponseCreated,
  ResponseDelivered,
  ResetAbandoned,
};

struct ByteOverride {
  std::uint64_t address = 0;
  std::uint8_t data = 0;
  bool strobe = true;
  bool poison = false;
};

struct BurstSpec {
  Channel channel = Channel::W;
  std::uint32_t axi_id = 1;
  std::uint64_t start = 0;
  int axsize = 0;
  int beats = 1;
  BurstKind burst = BurstKind::Incr;
  std::uint16_t tag = 1;
  int bus_bytes = kDataWidthBytes;
  int tuser_bits = kTuserBits;
  bool user_present = true;
  bool continuous_packets = false;
  std::uint8_t packet_resp = 0;  // meaningful on B and R
  std::vector<ByteOverride> overrides;
};

struct StreamBeat {
  std::vector<std::uint8_t> tdata;
  std::vector<std::uint8_t> tkeep;
  std::vector<std::uint8_t> tstrb;
  std::vector<std::uint8_t> tuser;
  std::uint8_t tid = 0;
  std::uint8_t tdest = 0;
  bool tlast = false;
};

struct AppByte {
  std::uint64_t address = 0;
  std::uint8_t data = 0;
  bool strobe = false;
  bool poison = false;
};

struct MappedBurst {
  bool ok = false;
  std::string reason;
  std::vector<StreamBeat> beats;
  std::vector<std::vector<AppByte>> groups;
  std::vector<AppByte> linear;
  int tlast_count = 0;
};

struct Fragment {
  std::vector<std::uint8_t> bytes;
  int application_bytes = 0;
  int wstrb_bytes = 0;
  int poison_bytes = 0;
  int app_offset = 0;
};

struct EncodedPacket {
  bool ok = false;
  std::string reason;
  std::string encoding;
  Channel channel = Channel::W;
  int prefix_bytes = 0;
  int application_bytes = 0;
  int wstrb_bytes = 0;
  int poison_bytes = 0;
  int record_bytes = 0;
  int fragments = 0;
  int p2_record_bytes = 0;
  int p2_poison_bytes = 0;
  int p2_fragments = 0;
  int tail_bytes = 0;
  bool size_matches_p2 = false;
  bool poison_tail_deferred = false;
  std::vector<std::uint8_t> application;
  std::vector<std::uint8_t> wstrb;
  std::vector<std::uint8_t> poison;
  std::vector<Fragment> fragments_on_wire;
  std::uint64_t granule_lo = 0;
  int accepted_capacity = 0;
};

struct DecodedPacket {
  bool ok = false;
  std::string reason;
  BurstSpec spec;
  std::vector<StreamBeat> beats;
  std::vector<AppByte> linear;
  std::uint8_t packet_resp = 0;
};

struct Roundtrip {
  bool ok = false;
  std::string reason;
  EncodedPacket encoded;
  DecodedPacket decoded;
  int full_flits = 0;
  long long full_link_ps = 0;
  long long half_unresolved_ps = 0;
  bool half_executed = false;
  std::string half_effect_status;
  std::string fdi_duration_status;
  int fdi_transfers = 0;
  int fdi_retrain_requests = 0;
  int bytes_in_first_half_image = 0;
  int accepted_recovered = 0;
  int optional_ignored = 0;
  bool end_to_end_from_link = false;
};

struct ByteEffect {
  std::uint64_t address = 0;
  int source_beat = -1;
  int applied_at_beat = -1;
  bool written = false;
  bool position = false;
  bool poison_granule = false;
};

struct ConsumeResult {
  bool ok = false;
  std::string reason;
  std::map<std::uint64_t, std::uint8_t> memory;
  std::map<std::uint64_t, bool> granule_mark;
  std::vector<ByteEffect> effects;
  int peak_beats = 0;
  int peak_bytes = 0;
  int max_close_delay_beats = 0;
  int writes = 0;
  bool same_granule_early_effect = false;
  bool clean_written_before_other_poison = false;
  bool poison_seen = false;
  bool assumed_clean_without_poison_byte = false;
  int poison_events = 0;
  bool interrupt_raised = false;
};

struct ExecuteResult {
  bool ok = false;
  std::string reason;
  Life life = Life::Idle;
  Roundtrip transport;
  ConsumeResult target;
  int bresp = -1;
  bool response_before_apply = false;
  bool local_wlast_creates_bresp = false;
  bool initiator_knows_memory = false;
  bool initiator_knows_mark = false;
  bool initiator_knows_commit = false;
  bool initiator_saw_poison_metadata = false;
  bool project_contract_violation = false;
  bool ucie_violation = false;
  bool clean_region_written = false;
  bool poisoned_region_written = false;
  bool position_written = false;
  bool partial_effect_remains = false;
  int reassembly_bytes = 0;
  long long withheld_tail_link_ps = 0;
  int received_beats_before_processing = 0;
  int writes_at_packet_reception = 0;
};

struct ReadResult {
  bool ok = false;
  std::string reason;
  Roundtrip transport;
  std::uint8_t packet_resp = 0;
  bool ruser_poison_visible = false;
  bool initiator_knows_target_mark = false;
  bool initiator_knows_data_valid = false;
  bool target_memory_written = false;
  bool data_delivered = false;
  int ruser_width = 0;
  std::vector<std::uint8_t> ruser_bits;
  int poison_events = 0;
  bool interrupt_raised = false;
};

struct PathLabel {
  const char* attachment = "";
  const char* fdi_protocol = "";
  bool amba_axi_stream = false;
  bool has_stream_signals = false;
};

struct OrderBeat {
  std::uint8_t tid = 0;
  std::uint8_t tdest = 0;
  int beat_in_packet = 0;
  bool tlast = false;
};

struct CapacityRow {
  std::string profile;
  int format = 0;
  std::string policy;
  int accepted = 0;
  int first_half = 0;
  int p2_one_flit = 0;
  int p2_first_half = 0;
  int p3_aligned_one_flit = 0;
  int p3_aligned_first_half = 0;
  int p3_unaligned_one_flit = 0;
  int p3_unaligned_first_half = 0;
  int p3_read_aligned_one_flit = 0;
  bool aligned_write_matches_p2 = false;
};

struct Pipe {
  bool areset_n = true;
  bool tvalid = false;
  // @need-ids: PROJECT_V08_DIR_003
  bool tready = true;
  std::vector<StreamBeat> accepted;
  std::vector<StreamBeat> partial;
  bool accept(const StreamBeat& beat);
  void reset();
};

int axi5_poison_width(int data_width_bits);
std::uint8_t or_user_bits(const std::uint8_t* user, int n);

const char* life_name(Life life);
PathLabel internal_stream_label();
PathLabel direct_fdi_label();

BurstSpec spec_beats(Channel channel, std::uint64_t start, int axsize, int beats, std::uint32_t id);

MappedBurst map_burst(const BurstSpec& spec);
// tail is appended after poison. An empty tail is v05_str_record_p3.
// Callers that pass a tail name the encoding themselves. p3 sizes stay the
// sizes of the empty-tail call.
EncodedPacket encode_packet(const BurstSpec& spec, int accepted_capacity,
                            const std::vector<std::uint8_t>& tail = {},
                            const char* encoding = kEncodingP3);
DecodedPacket decode_packet(const std::vector<Fragment>& fragments);
bool same_beats(const std::vector<StreamBeat>& a, const std::vector<StreamBeat>& b);

Roundtrip transport_roundtrip(const BurstSpec& spec, int format, const std::string& policy);

ConsumeResult consume(const MappedBurst& mapped, const EncodedPacket& encoded, ConsumeMode mode,
                      PoisonReaction reaction, TargetContract contract);

ExecuteResult execute_write(const BurstSpec& spec, ConsumeMode mode, PoisonReaction reaction,
                            TargetContract contract, int format, const std::string& policy);

ReadResult execute_read(const BurstSpec& spec, PoisonReaction reaction, int format,
                        const std::string& policy);

bool response_allowed(Life life);
std::vector<std::uint8_t> pack_wuser(const std::vector<std::uint8_t>& per_byte);
std::vector<std::uint8_t> pack_ruser(std::uint8_t resp, const std::vector<std::uint8_t>& per_byte);

bool same_stream_reordered(const std::vector<OrderBeat>& seq);
bool axi4_write_beat_interleave(const std::vector<OrderBeat>& seq);

std::vector<StreamBeat> convert_width(const std::vector<StreamBeat>& in, int out_bytes, std::string& reason);

// Capacity of one Format/optional-byte geometry. `profile` is only a label.
CapacityRow capacity_row(const std::string& profile, int format, const std::string& policy);

bool correlate(const EncodedPacket& aw, const EncodedPacket& w, const EncodedPacket& b);

}  // namespace axi_bridge
}  // namespace ucie
