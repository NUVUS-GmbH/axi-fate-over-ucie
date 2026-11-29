# V0.5 Phase 3 — stream mapping and poison

**Status:** Experimental profile `v05_str_experimental`. Passing runs do not move a Phase 1 status to a new verdict beyond the coverage columns in `requirements_matrix.csv`.
**Encoding:** `v05_str_record_p3`, beside `v05_axi4_mm_record_p2`. The Phase 2 codec and the `simulation/results/v05_phase2` tree were left in place.
**Attachment:** Internal AXI-Stream segment. Direct FDI is a separate path with no TDATA, TKEEP, TSTRB, or TUSER. Both paths use the UCIe Streaming Protocol on FDI. Neither path is AMBA AXI-Stream.
**Runs:** `simulation/results/v05_phase3/summary.json`, 23 scenarios, 0 failures. Full-flit delivery only. Seed is not used; the stream tests are deterministic.

`v05_axi4_mm_record_p2` stays a proposed bridge encoding. Its 14-byte prefix, 4-byte fragment descriptor, and packing thresholds are model assumptions. Phase 3 calls the same prefix and descriptor from the new codec and names every extra choice below.

## One poison byte and eight USER bits

POI-01 asks for one USER bit per data byte, with the same bit replicated across each 64-bit section. Eight data bytes in one granule therefore carry eight copies of one bit. The information is one bit per granule.

`v05_axi4_mm_record_p2` and `v05_str_record_p3` store that bit as one uncompressed byte per granule. The only legal values are 0 and 1. The byte is not a bitfield: a poisoned granule is `0x01`. It is not `0x80` and not `0xFF`. Decode writes that value onto every retained byte of the granule.

An aligned transfer of eight bytes, one byte per beat, produced one poison byte equal to 1 and restored TUSER=1 on each of the eight kept bytes. Unused lanes on those beats have TKEEP=0 and TUSER=0. The record length matched `encode_record` for `v05_axi4_mm_record_p2`. Link serialization of that one flit is 4000 ps at x16 and 32 GT/s. The unresolved half schedule computes 2000 ps. `half_executed` is false.

If the eight USER bits in a granule disagree, one byte cannot preserve them. The internal stream still accepts the beats, because TUSER is one bit per byte there. `encode_packet` then returns `inconsistent_user_bits`. `or_user_bits` is present and is not called by the encoder. That OR is the POI-10 migration helper. On this datapath it would feed native AXI5 poison, whose width is `ceil(512/64) = 8`, not the 64 TUSER bits.

## Native AXI5 poison

AXI5 poison, when `Poison=True`, is a separate `WPOISON`/`RPOISON` signal. Its width is one bit per aligned 64-bit granule of the data bus. At 512 bits that is 8 bits. IHI 0022L A16.1 leaves the target's commit reaction open and keeps poison independent of the response.

The V0.5 path does not drive that signal. It carries the replicated USER bit in AXI4 WUSER/RUSER, in stream TUSER, and in the ordinary protocol payload. The existing AXI5-MM-P1 policies stay on their own path. A later phase can still OR eight USER bits into one native bit; this profile does not.

## Interface contract

The experimental datapath is 512 bits, so the internal stream has 64 TDATA bytes, 64 TKEEP bits, 64 TSTRB bits, and 64 TUSER bits. `Continuous_Packets` is false. `experiment.tdest_width` is 4. AXI ID values above 8 bits are rejected; there is no truncation table. Wakeup is absent. Parity is off, so STR-08's forward-and-poison reaction was not executed.

Selected USER placement, named as a bilateral contract rather than an Arm index:

| Port | Layout |
| --- | --- |
| WUSER | 64 bits. `WUSER[i]` is the poison bit of byte lane `i`. |
| RUSER | 66 bits. `RUSER[1:0]` is RRESP. `RUSER[2+i]` is the poison bit of byte lane `i`. |
| TUSER | 64 bits. `TUSER[i]` is the poison bit of byte lane `i`. The response is not packed into TUSER. |

A poisoned read checked `RRESP=SLVERR` (`0b10`): `RUSER[0]=0`, `RUSER[1]=1`, and `RUSER[2]=1` for lane 0. The response bits and the poison bits are different positions. Stream TUSER is the 64 poison bits only. The transport record stores the granule byte, not the 66-bit RUSER vector. The bridge expands and repacks at the ports.

Byte mapping inside a transfer window:

| AXI byte | Stream |
| --- | --- |
| In the transfer, WSTRB=1 | TKEEP=1, TSTRB=1, TUSER=granule bit |
| In the transfer, WSTRB=0 | TKEEP=1, TSTRB=0, TUSER=granule bit |
| Outside the transfer | TKEEP=0, TUSER=0 |

TUSER on a TKEEP=0 lane is rejected (`poison_on_null_byte`). Width conversion from 64 bytes to 8 and back drops TKEEP=0 lanes and keeps the TKEEP=1 sequence, including position bytes and TUSER. Lane index is not a second copy of the address. The address stays in the record prefix. A null lane is not a place the poison bit is allowed to live.

WSTRB in the record is one bit per application byte, bit 0 of the first byte being the earliest byte. That bit order is `bridge_choice.wstrb_bit0_is_earliest_application_byte`.

## Padding, narrow transfers, granules, fragments

Application bytes are the TKEEP=1 bytes in beat order. A short granule does not grow them to 8. A 3-byte transfer is 23 record bytes: 18 of prefix and descriptor, 3 application, 1 WSTRB, 1 poison. Accepted capacity on Format 6 zero is 236, so pad is 213. The 14 optional zeros are a separate region. They are not pad and they are not poison.

Narrow transfer at address 65 uses lane 1 only. That lane carries the poison bit. Lane 0 stays TKEEP=0 and TUSER=0.

Unaligned INCR follows the AXI window. Address 1, AxSIZE of 4 bytes, two beats: the first beat keeps addresses 1–3 and the second keeps 4–7. WRAP is not implemented.

The granule is `address >> 3`, not “every 8 application bytes” once the start address is unaligned or a FIXED burst repeats an address.

| Transfer | Application bytes | p3 poison bytes | p2 poison bytes | p3 record | p2 record |
| --- | ---: | ---: | ---: | ---: | ---: |
| 16 bytes at address 0 | 16 | 2 | 2 | 38 | 38 |
| 16 bytes at address 1 | 16 | 3 | 2 | 39 | 38 |
| FIXED, two beats of the same 8 bytes | 16 | 1 | 2 | 37 | 38 |

`ceil(application/8)` matches the address granule only for an aligned INCR whose addresses do not repeat. The 16-byte unaligned row is the missing granule the Phase 2 count does not store. The FIXED row is the opposite: Phase 2 would store a second poison byte for bytes that touch one granule.

Fragment order is unchanged: descriptor, prefix on fragment 0, application, WSTRB, poison. A 175-byte aligned write is 241 bytes and 2 fragments, the same size as Phase 2. Twenty-one poison bytes ride with the data. The last poison byte is on fragment 1. Full delivery serializes both flits, 8000 ps. The tail after the first flit is 4000 ps of link serialization. FDI duration is `unresolved_no_clock_no_handshake`. Those two times are not added, and neither is an end-to-end bridge latency.

Cut-through of the first fragment wrote the last address, whose poison byte had not arrived, and then returned BRESP SLVERR. Reassembly held the record and did not write that address, and also returned BRESP SLVERR. The late response does not remove the cut-through write.

## Capacity

Aligned INCR write maxima match Phase 2. They are still the maxima of `v05_axi4_mm_record_p2`. Address-1 byte INCR does not move them, because the lengths that sit on the boundary are not multiples of 8, and a multiple of 8 is where the extra granule appears.

| Profile | p2 and p3 aligned, one flit | First half | Address-1 one flit | Aligned read, one flit |
| --- | ---: | ---: | ---: | ---: |
| Format 6 zero | 174 | 80 | 174 | 192 |
| Format 6 use | 184 | 84 | 184 | 205 |
| Format 5 | 174 | 80 | 174 | 192 |

The read maxima are larger because a read record omits WSTRB and adds one `packet_resp` byte. They are not write capacities and they do not replace the Phase 2 write table. A B record is 23 bytes; the Phase 2 response record is 22. The extra byte is the response code in the prefix.

## Channels, packets, and order

TDEST uses the Phase 2 channel numbers: 1 AW, 2 W, 3 B, 4 AR, 5 R. That map is `bridge_choice.tdest_equals_channel_opcode`. TID is the AXI ID. One packet keeps a constant TID and TDEST.

W and R use one stream packet per AXI burst, with one TLAST on the last beat. AW, AR, and B are single-beat packets with no kept data bytes. The address, burst attributes, tag, and response live in the prefix. Calling those one-beat packets is a bridge choice; the draft's burst rule is applied directly to W and R.

Records that share `bridge_txn_tag`, AXI ID, start address, AxSIZE, and beat count are one transaction. A different tag does not match. The tag remains a model assumption. It separates a bridge attempt from AXI ID reuse. AW is associated with W and B by that key. AR is associated with R the same way. Equal IDs do not order B against R.

Same TID and TDEST stay in order. A swapped pair of the same ID is detected. A read interleave of two IDs is preserved. AXI4 write-beat interleaving is rejected. `Continuous_Packets=false` permits that read interleave and does not require it. The same flag permits position bytes. Forcing it true rejects a position byte. AXIS-P1-Continuous is unchanged.

Backpressure with TREADY low accepts nothing and leaves the beat unconsumed. Reset clears the partial packet and holds TVALID low. A beat offered while reset is still asserted is not accepted. After reset, the same packet can be accepted again.

## What the poison policy guarantees

Project reaction `MaskAndSlverr` clears WSTRB on a granule after every beat the burst structure can still send into that granule has been seen, then writes what remains, then returns BRESP SLVERR if any poison was seen. `AcceptMarkedOkay` writes the bytes, marks the granule in target state, and returns OKAY.

A single 8-byte beat that is already poisoned writes nothing in either the buffer or the eager consumer. The poison bit is known before that beat reaches memory. One log event is counted. `interrupt_raised` stays false. The initiator does not receive the poison bits on the write response.

The granule buffer is required for the suppression policy when a later beat can still mark the granule. Eight 1-byte beats that share an address granule held 8 beats and 8 bytes. The first beat waited 7 beats for the granule to close. There is no clock on this wait, so it is not a nanosecond cost. With the buffer, the early byte was not written. Without it, the early byte was written and the later poison beat did not erase it. Encode of that pattern fails, because the early USER bit is 0 and the later one is 1. The stream can carry that disagreement. The one-byte record cannot, and this profile does not OR it away.

Reassembly is required before a multi-flit record is applied. The alternative is the cut-through result above. Packet reception itself wrote 0 bytes (`writes_at_packet_reception`). Application is a later step. BRESP is created only after `Applied`. `response_allowed(DataComplete)` is false. `local_wlast_creates_bresp` is false.

## Partial effects that remain

Masking a later beat does not undo an earlier write.

| Case | Earlier beat already in target memory | Final BRESP | What the initiator can see |
| --- | --- | --- | --- |
| Buffer, poison on the same beat | No | SLVERR | The response only |
| Buffer, later beat poisons the same granule | No | SLVERR | The response only |
| Eager, later beat poisons the same granule | Yes, the clean prefix of the granule | SLVERR | The response only |
| Cut-through before the poison tail | Yes, the last granule | SLVERR | The response only |
| Two granules, only the second poisoned, buffer | Yes, the first granule | SLVERR | The response only |
| Accept-marked | Yes | OKAY | OKAY, not the target mark |

Reset does not clear a write the eager target already performed. Replay of the same beats writes them again. That second delivery is not cancellation of the first.

A read under the draft coupling returns SLVERR, forwards RUSER, delivers the bytes, and does not change target memory. The initiator flag `knows_target_mark` stays false while `ruser_poison_visible` is true. `knows_data_valid` stays false. An OKAY response with RUSER still set was run as a non-draft variant so the response and the poison metadata stay separate fields. It is not the V0.5 read policy.

## WSTRB=0

The draft leaves the target's treatment of WSTRB=0 open. The project contract under test does not write a position byte. A counterexample target writes it. The counterexample sets `project_contract_violation` and leaves `ucie_violation` false. The position byte itself still round-trips on the stream: TKEEP=1, TSTRB=0, data preserved. Dropping the poison section is detected as `poison_missing`. Changing the position byte's data is detected by the beat compare.

## Timing

Executed delivery is `full`. Half-flit eligibility is computed by `attribute_timing` and stored with `half_effect_status=unresolved_cancel_lifecycle`. It is not applied. FDI transfer counts stay on the 512-bit datapath and have no duration. Link serialization is a separate field. No completion time in this phase is the sum of link serialization and an FDI time, and none of them is an end-to-end bridge latency. The legacy AXI scheduler's 2033 ns and 2037 ns results remain Phase 2 results of the original encoding. Streaming `fdi_protocol_retrain_requests` stayed 0.

## Regression

Binary, source and script names follow the current tree. When these runs were recorded, the study binaries were `ucie_v05_*_tests`, built from `tests/test_v05_*.cpp`; the bridge sources were `src/ucie/v05_*`, and the campaigns were `simulation/experiments/v05_*.py`.

`simulation/experiments/axi_bridge_record_codec_campaign.py` rewrote `simulation/results/v05_phase3/summary.json` with the same 23 scenarios and wrote `simulation/results/v05_phase3/regression_summary.json`. Every recorded exit code is 0: the stream tests, `ucie_axi_bridge_transport_study`, ctest (55 of 55), the Python unittest suite (26 tests), the fault-handling campaign (19 automotive, 12 reference), the AXIS-P1 campaign (24 automotive, 7 reference), the AXI5-MM-P1 campaign (20 automotive, 7 reference), and the Format 5/6 campaign (111 of 111). Those campaign trees are under `simulation/results/v05_phase3_regression`. The Phase 2 campaign was not invoked, and `simulation/results/v05_phase2` is unchanged. Half-flit cells inside the Format 5/6 regression are that campaign's existing schedule. They do not turn on half delivery for `v05_str_record_p3`.

## Coverage

| Guarantee | Where it stands |
| --- | --- |
| Agreed USER bits survive encode, full-flit placement, and decode | Implemented |
| Position bytes and in-window WSTRB survive packing and width conversion | Implemented |
| Null-lane poison is rejected | Implemented |
| One burst, one TLAST, stable TID/TDEST, same-stream order | Implemented |
| Write poison in WUSER and TUSER; read poison above RRESP in RUSER | Implemented as the contract above |
| Whole-granule WSTRB clear before any byte of that granule is written | Implemented only with the granule buffer, or with reassembly when the poison byte is on a later fragment |
| Target ignores WSTRB=0 | Project contract, tested. A violating target is also tested and is not reported as a UCIe failure |
| SLVERR on any poisoned write or read | Project reaction `MaskAndSlverr`. Accept-marked OKAY is a named variant |
| Initiator sees write poison, the target mark, or which bytes committed | Not provided. BRESP and, on reads, RUSER are the visible fields |
| Interrupt pin | Not implemented. A log count is |
| ECC, parity-to-poison, wakeup, per-beat RRESP, WRAP, half-flit cancel | Not in this profile |

Still assumed or open, and unchanged as product facts: direct FDI versus this segment, FDI clock and ready/valid, `DATA_WIDTH` other than the experimental 512, `TDEST_WIDTH` other than 4, the prefix and fragment descriptor, the tag, the TDEST numbers, the RUSER indices, the empty address packet, read records without WSTRB, PCIe retry text, the credit source, and the databook.

## Phase 4

The life states already in the model are `AddressAccepted`, `DataOpen`, `DataComplete`, `HeldForReassembly`, `Applied`, `ResponseCreated`, `ResponseDelivered`, and `ResetAbandoned`.

Phase 4 should generate responses from these rules:

- A write response is legal only after the address has been accepted and the final write beat has been accepted, and only after a still-held granule has been closed when the mask policy is in force. Source WLAST alone is not that point while a poison byte can still be on a later fragment.
- A local abort may discard beats that have not been applied. It must not withdraw a byte already in target memory. The eager and cut-through rows are the cases where that byte exists. One experimental policy can then return a single SLVERR. This phase did not implement that abort.
- A read still returns every beat and one TLAST. The record has one `packet_resp` for the packet. Per-beat RRESP is missing metadata. Adding it changes the encoding and the capacities above, and the Phase 2 numbers stay the numbers of the old encoding.
- Order responses only within one channel and one ID. Do not add an order between B and R.
- Keep bridge token and generation for stale responses. AXI ID matching is weaker than that, and this phase did not replace it.
- Add `pl_flit_cancel` before any half-delivery effect claim. A first half that was already applied, as in the cut-through row, is not undone by withholding the second half. Duplicate suppression of a later copy is a different mechanism.
- Leave replay sequence state, the 375-flit timeout, and LinkError's 16 ms residency unchanged.
- Leave `WDT_MST_TIMEOUT` unimplemented. Do not split the existing watchdog by substituting a value.
- Leave DECERR unimplemented until `ADDR_WINDOW` exists.
- Keep ground truth and the target poison mark out of the initiator view. A response code and read-side RUSER are observable. They do not identify which bytes were written.
