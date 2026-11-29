#pragma once

// Phase 2 bridge record for AXI4 memory-mapped traffic over UCIe Streaming.
// The draft does not define this byte layout. Every field below is named so
// a later phase can replace it without treating the historical 8-byte header
// as a project fact.
//
// Phase 3 does not change these sizes. v05_str_record_p3 is a separate codec.
//
// The record occupies accepted protocol bytes. Simulator sideband fields are
// a structured view of the same record, not a second free copy.

#include <string>
#include <vector>

namespace ucie {

enum class RecordByte : std::uint8_t { Prefix, FragmentDesc, Application, ByteEnable, Poison };

struct FieldNote {
  std::string name;
  int bytes = 0;
  std::string origin;
  std::string note;
};

struct EncodeRequest {
  std::string encoding = "opaque_header";
  int application_bytes = 0;
  bool carries_data = false;
  int accepted_per_flit = 236;
  int first_half_accepted = 120;
  int opaque_header_bytes = 8;
};

struct EncodedRecord {
  std::string encoding;
  std::vector<RecordByte> stream;
  int application_bytes = 0;
  int metadata_bytes = 0;
  int poison_bytes = 0;
  int byte_enable_bytes = 0;
  int fragment_desc_bytes = 0;
  int prefix_bytes = 0;
  int fragments = 0;
  bool fits_first_half = false;
  bool fits_one_flit = false;
  std::vector<int> bytes_per_fragment;
  std::vector<FieldNote> fields;
};

EncodedRecord encode_record(const EncodeRequest& request);

// Largest application payload whose data-carrying record fits in `accepted`
// bytes, including explicit poison and WSTRB. Returns 0 when the fixed
// prefix and fragment descriptor do not fit.
int max_application_in_accepted(int accepted, bool carries_data);

int application_bytes_in_encoded_slice(const EncodedRecord& record, int message_offset, int proto_bytes);

// Project encoding constants. Changing them changes packing boundaries.
int record_prefix_bytes();
int record_fragment_desc_bytes();
int record_wstrb_bytes(int application_bytes, bool carries_data);
int record_poison_bytes(int application_bytes, bool carries_data);

}  // namespace ucie
