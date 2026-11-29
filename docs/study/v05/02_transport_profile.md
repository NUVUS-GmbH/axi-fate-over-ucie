# V0.5 Phase 2 — transport profile, packing, and latency

Source, binary and script names follow the current tree. When this was recorded, the AXI bridge sources were `src/ucie/v05_*` and `src/sim/v05_runtime.*`, the campaigns were `simulation/experiments/v05_*.py` and `v08_exclusive_mapping.py`, and the bridge experiment was `v05_integrated` with `configs/v05_systemc_integrated.yaml`.

**Status:** Model measurement. Passing runs do not change any Phase 1 requirement to `verified`.
**Profile version:** `v05-phase2`.
**Runs:** `simulation/results/v05_phase2/` (96/96 cells passed). Seed 1. Full-flit delivery only.

Phase 1 checked out against the tree: the executable Format 6 path still accepts all 250 protocol bytes, the bridge cost is still an undifferentiated header, and half delivery still has no `pl_flit_cancel` path. This phase adds a separate zero-optional profile and leaves that capacity-using path runnable.

## Profiles

| Profile | Role | Format | Optional bytes | Bridge encoding |
| --- | --- | --- | --- | --- |
| `v05_format6_zero_optional` | Project profile | 6 | Transmitted as zero, ignored on reception | `v05_axi4_mm_record_p2` |
| `study_format6_use_capacity` | Exploratory control | 6 | Accepted as payload | Same record |
| `study_format5_compare` | Comparative control | 5 | Format 5 has none | Same record |
| `opaque_format6_use` | Historical control | 6 | Accepted | `opaque_header`, 8 bytes |
| `opaque_format6_zero` | Optional-policy control | 6 | Zero and ignored | `opaque_header`, 8 bytes |
| `opaque_format5` | Historical Format 5 control | 5 | None | `opaque_header`, 8 bytes |

YAML: `configs/profiles/axi_bridge/`. Endpoints are AXI4 memory-mapped. FDI width is `experiment.fdi_width_bits=512`. Link width 16 at 32 GT/s is the serialization setting used to read the previous 2 ns / 4 ns results. It is not an FDI clock.

### Where each selected value comes from

| Parameter | Value in the project profile | Origin |
| --- | --- | --- |
| Endpoints | AXI4 memory-mapped | Project-defined |
| Flit format | Streaming Format 6 | Specification-derived (UCIe 2.0 Table 3-6, Figure 3-25) |
| Optional bytes | Zero on the wire, ignored at reception | Project-defined (draft D2D-06 / POI-09). The bytes stay inside the CRC input ranges from §3.3.4 |
| Accepted map | Protocol positions only | Derived from Figure 3-25. Optional positions are not copied from Format 5 |
| FDI width | 512 bits | Experimental assumption. Legal, not a UCIe default. The presentation that would fix it is absent |
| FDI clock and ready/valid | Unresolved | No duration is assigned |
| Delivery | `full` | Project-defined for this phase. Half delivery is unresolved until the cancellation lifecycle is fixed |
| Bridge record | `v05_axi4_mm_record_p2` | Project-defined. The draft does not define the byte layout |
| Opaque 8-byte header | Not used by the project profile | Model assumption, kept only on the `opaque_*` controls |
| Credit | `study_one_per_transport_flit` | Model assumption. Not CRD. Early Credit Return is `not_defined` |
| Retimer | `experiment.retimer_present=false` | Experimental assumption |
| AXI ID width | 1 byte | Experimental assumption |
| Address width | 8 bytes | Experimental assumption |
| Poison | One uncompressed byte per 64-bit granule | Project-defined. Not AXI5 `WPOISON` and not bit-packed |

## Byte map

Figure 3-25 places Streaming Format 6 in four 64-byte rows. Header is bytes 0–1. CRC0 is 126–127. CRC1 is 254–255. Chunk 0 is 62 protocol bytes, chunk 1 is 62, chunk 2 is 64, chunk 3 is 62. The last 4 bytes of chunk 1 and the last 10 bytes of chunk 3 are the optional protocol bytes:

| Flit bytes | Format 6 class | Format 5 class |
| --- | --- | --- |
| 2–121 | Protocol | Protocol |
| 122–125 | Optional | Reserved |
| 128–243 | Protocol | Protocol |
| 244–253 | Optional | Reserved |

Counts from that map:

| | Format 6 zero | Format 6 use | Format 5 |
| --- | ---: | ---: | ---: |
| Raw protocol positions | 250 | 250 | 236 |
| Accepted protocol bytes | 236 | 250 | 236 |
| Optional bytes ignored | 14 | 0 | 0 |
| Reserved | 0 | 0 | 14 |
| First-half accepted | 120 | 124 | 120 |
| Second-half accepted | 116 | 126 | 116 |
| Wire bytes | 256 | 256 | 256 |

Format 6 zero keeps format number 6. The 14 bytes are still protocol-layer bytes inside the CRC ranges. Reception ignores them, including when a sender puts nonzero data there (`account_received_flit` counts those 14 as ignored and leaves the 236 protocol positions as the accepted payload). Format 5 classifies the same offsets as reserved. Same accepted length is not the same byte class and not the same raw protocol capacity.

Accepted spans, in order:

- Format 6 zero and Format 5: flit offset 2 length 120, then flit offset 128 length 116.
- Format 6 use: flit offset 2 length 124, then flit offset 128 length 126. Bytes 122–125 carry payload.

A slice that crosses a span boundary is split so each piece is contiguous on the flit. Pad is unused accepted capacity. Optional zeros are a separate region on every Format 6 zero flit, including a short one. The unit test rejects a plan whose regions do not sum to 256, and dropping any application-bearing slice fails reassembly.

## Bridge record `v05_axi4_mm_record_p2`

The record occupies accepted protocol bytes. Simulator sideband fields are the structured view of the same record.

Every fragment starts with a 4-byte descriptor: fragment index, fragment count, application offset. Fragment 0 then carries a 14-byte prefix:

| Field | Bytes | Origin |
| --- | ---: | --- |
| `channel_opcode` | 1 | Project-defined. 1 AW, 2 W, 3 B, 4 AR, 5 R |
| `axi_id` | 1 | Experimental assumption `experiment.axi_id_bytes=1` |
| `address` | 8 | Experimental assumption `experiment.addr_bytes=8` |
| `axlen` | 1 | AXI4 AxLEN is 8 bits. Placement here is project-defined |
| `axsize_axburst` | 1 | AxSIZE is 3 bits and AxBURST is 2 bits, packed in one byte. The other 3 bits stay 0 |
| `bridge_txn_tag` | 2 | Model assumption. Separates a bridge attempt from AXI ID reuse |

After that prefix the fragment carries, in order, application bytes, then WSTRB, then poison.

| Field | Bytes | Origin |
| --- | ---: | --- |
| Application | The payload length | Project-defined placement |
| `byte_enable` | `ceil(application/8)` when the record carries data | AXI WSTRB is one bit per data byte. That width is stored directly. It is not compression of a wider field |
| `poison` | `ceil(application/8)` when the record carries data | Project-defined. One byte per 64-bit granule, value 0 or 1, not bit-packed |

Address-only requests use application length 0 and omit WSTRB and poison. Responses use `format.response_bytes` (default 4) and also omit them. Write data uses `format.data_bytes` and includes both.

A 16-byte write record is 38 accepted bytes: 14 prefix + 4 descriptor + 16 application + 2 WSTRB + 2 poison. The opaque control would call the same payload 24 bytes and would not account for strobes or poison. Those 24 bytes are `model_assumption.bridge_header_bytes=8` plus the payload. They are not a project fact.

Maximum application that fits one data-carrying flit, after the fixed 18 bytes and the two `ceil(n/8)` tails:

| Profile | First-half maximum | One-flit maximum |
| --- | ---: | ---: |
| Format 6 zero, this encoding | 80 | 174 |
| Format 6 use, this encoding | 84 | 184 |
| Format 5, this encoding | 80 | 174 |
| Format 6 use, opaque 8-byte header | 116 | 242 |
| Format 6 zero and Format 5, opaque 8-byte header | 112 | 228 |

The one-flit and first-half cuts move when the encoding changes. They also move when optional bytes are accepted, because the accepted first half is 124 rather than 120 and the accepted flit is 250 rather than 236.

## Byte categories

For one Format 6 zero flit under the project encoding, with a 16-byte write that fits:

| Category | Bytes | What it is |
| --- | ---: | --- |
| Wire | 256 | Whole flit |
| Raw protocol capacity | 250 | Protocol positions, including the 14 optional bytes |
| Accepted protocol capacity | 236 | Positions the receiver accepts |
| Application | 16 | Write data inside the record |
| Metadata | 22 on that record | Prefix, descriptor, WSTRB, poison |
| Optional zeros | 14 | Transmitted, ignored, not application and not pad |
| Pad | 236 − 38 | Unused accepted capacity on that flit |
| Allocated buffer | Slots × the budgeted quantity | See the pool table. A slot is one 256-byte flit |

Poison is in the metadata count. Removing it shortens the record. The opaque header does not gain that shortening by compressing poison; it never represents poison.

## Timing abstraction

| Layer | What this phase does |
| --- | --- |
| FDI acceptance | Counts four ordered 64-byte transfers per 256-byte flit at 512-bit width (Figure 10-26). No clock and no ready/valid handshake, so the count has no duration |
| Pack / flush | `separate` emits a record when it is packed. Pure-model pack delay is 0. Dense flush is not used |
| Link serialization | `wire_time` of 256 bytes at `format.link_width` and `format.speed_gts`. x16 at 32 GT/s is 4 ns per flit and 2 ns per 128 bytes. This is not the FDI time |
| Integrity | CRC pass/fail flag plus `format_crc_check_cycles` (1). The LFSR is not executed. Optional bytes sit inside the §3.3.4 CRC input ranges |
| Receiver delivery | `full` waits for both halves before delivery. `half` is computed only as an unresolved schedule |
| Target and response | Existing AXI target, then a response record in the other direction. Completion includes that path |

`attribute_timing` keeps those terms in separate fields. `fdi_duration_status` is `unresolved_no_clock_no_handshake` on every row. Four FDI transfers are not given a nanosecond value.

Half delivery is not run. The pure schedule still says a completing slice that lies wholly in the first half of the last flit would become eligible after 128 bytes of that flit, with earlier flits fully serialized. `half_effect_status` is `unresolved_cancel_lifecycle`. Duplicate suppression of an already accepted sequence is a different mechanism: it avoids forwarding the same sequence again. It does not undo an architectural effect that already happened. `pl_flit_cancel` is not implemented. Half-flit effect claims wait until that lifecycle is specified.

The streaming path does not increment `fdi_protocol_retrain_requests`. Adapter retry-threshold retrain is unchanged and is not an FDI Protocol Layer request. Every Phase 2 cell recorded 0 FDI protocol retrain requests. Retry sequence state was not modified.

## What the runs measured

Full delivery, one outstanding write, separate mapping. Completion is `t_completion_ns`. A data record that fits in one flit finishes in 3 transport flits (request, data, response) at 2033 ns. One extra data flit finishes at 2037 ns. The difference is 4 ns, one link-serialization time of a 256-byte flit. Request and response sizes are the same inside a series, so they do not create the delta.

### Previous 2 ns and 4 ns gaps

Opaque header, which is the encoding the earlier study used:

| Application bytes | Format 6 use | Format 6 zero | Format 5 | Use minus Format 5 | Zero minus Format 5 | Mechanism |
| ---: | ---: | ---: | ---: | ---: | ---: | --- |
| 113, 116 | 2033 ns, 3 flits | 2033 ns, 3 flits | 2033 ns, 3 flits | 0 | 0 | No flit-count change under full delivery |
| 229, 242 | 2033 ns, 3 flits | 2037 ns, 4 flits | 2037 ns, 4 flits | −4 ns | 0 | One extra full flit on Format 5 and on Format 6 zero |
| 16, 112, 117, 228, 243, 500 | same flit count across the three | same | same | 0 | 0 | No flit-count change |

The 4 ns gap persists for Format 6 with optional bytes used, at 229 and 242 application bytes. It does not persist once those bytes are zeroed: Format 6 zero matches Format 5 at every opaque payload in this matrix. The mechanism is link serialization of one extra 256-byte flit, because 229+8 and 242+8 fit in 250 accepted bytes and do not fit in 236.

The 2 ns gap does not appear in the full-delivery runs. At 113 and 116 application bytes the three opaque profiles have the same flit count and the same completion. The unresolved half schedule still computes −2000 ps for opaque Format 6 use against Format 5 at those two payloads, and −2000 ps at 229 and 242 (the second flit’s one-byte tail would be eligible at the first half). Format 6 zero against Format 5 is 0 ps in that same unresolved schedule. That schedule was not executed, and it is not an effect-safety result.

### Project encoding

With `v05_axi4_mm_record_p2`, full-delivery completion moves only at the one-flit boundary:

| Application bytes | Format 6 use | Format 6 zero | Format 5 | Use minus zero |
| ---: | ---: | ---: | ---: | ---: |
| 16, 79–85, 173, 174 | 2033 ns, 3 flits | 2033 ns, 3 flits | 2033 ns, 3 flits | 0 |
| 175, 183, 184 | 2033 ns, 3 flits | 2037 ns, 4 flits | 2037 ns, 4 flits | −4 ns, one extra full flit |
| 185, 500 | same flit count | same | same | 0 |

The first-half cuts (80 versus 84 application bytes) are real on the byte map and do not move full-delivery completion, because delivery waits for both halves. Format 6 zero and Format 5 match each other at every payload in this encoding. The remaining differences are format number, raw protocol capacity (250 versus 236), and the class of the 14 bytes (optional zero versus reserved).

No cell in either series left a completion delta that was not explained by the flit count. The model does not predict a commercial bridge. These times are this scheduler at x16 and 32 GT/s plus the existing AXI path.

### Pools

Four flit slots, project encoding. Requested slot count is 4.

| | Format 6 zero | Format 6 use | Format 5 |
| --- | ---: | ---: | ---: |
| Effective slots | 4 | 4 | 4 |
| Wire bytes | 1024 | 1024 | 1024 |
| Raw protocol bytes | 1000 | 1000 | 944 |
| Accepted protocol bytes | 944 | 1000 | 944 |
| Application bytes at the one-flit maximum | 696 | 736 | 696 |

Wire bytes match. Raw protocol matches between the two Format 6 policies and differs from Format 5. Accepted protocol and application bytes match between Format 6 zero and Format 5 and differ from Format 6 use. Those are different quantities.

| Budget | Rounding | Effective application bytes, zero / use / Format 5 | Wire bytes |
| --- | --- | --- | --- |
| 1024 wire bytes | Exact | 696 / 736 / 696 | 1024 / 1024 / 1024 |
| 700 wire bytes | Floor | 348 / 368 / 348 | 512 / 512 / 512 |
| 700 application, strict | Floor | 696 / 552 / 696 | 1024 / 768 / 1024 |
| 700 application, at least | Ceil | 870 / 736 / 870 | 1280 / 1024 / 1280 |
| 10 application, strict | Refused | 0 / 0 / 0 | no slot |

700 wire bytes allocate 512. That is not 700. Strict 700 application bytes allocate 696, 552, and 696. Those three numbers are not equal to each other and not equal to 700. A budget of 10 bytes is below one slot on every profile and allocates nothing. Credits consumed equalled credits returned on every cell, including the empty refusal. That is conservation of `study_one_per_transport_flit`. It is not a verified UCIe credit rule.

### Replay and backpressure

At the one-flit boundary plus one byte (`175` for Format 6 zero and Format 5, `185` for Format 6 use), a single CRC0 fault on the write data replayed once. Five transmissions were counted and four credit acquires were counted: the replay is the retained flit, not a new credit. Format 6 zero recorded 56 ignored optional bytes, which is 14 bytes on each of the four distinct flit images. Completion moved from 2037 ns to 2058 ns, with 17 ns in the transmit-slot wait. No retry-sequence parameter was changed. This does not close the PCIe duplicate or rollover questions.

The same boundary with four outstanding writes and two slots stalled: 14 ns on credit and 270 ns on the retry cap, 16 credits consumed and returned, completion 2151 ns on all three project-encoding profiles. The queue depth dominates that comparison; the single-write 4 ns packing gap is not what this cell measures.

## Regressions

Shared code was rebuilt and rerun. Historical result trees were not overwritten.

| Run | Result |
| --- | --- |
| CTest | 54/54 passed, including `core`, `v05_transport`, and the existing scenarios |
| `python3 -m unittest discover -s simulation/tests` | 26/26 OK |
| Fault-handling campaign | 19 automotive and 12 reference, all pass, under `simulation/results/v05_phase2_regression/` |
| AXIS-P1 campaign | All pass, same tag |
| AXI5-MM-P1 campaign | 20 automotive and 7 reference, all pass, same tag |
| Format 5/6 campaign | 111/111, `constant_bonus_invariant` held, output `simulation/results/v05_phase2_regression/format56_extension` |

## Still unresolved

These stay unresolved. The passing cells do not close them.

- FDI clock, ready/valid bubble rules, and any duration for the four 64-byte transfers.
- Product choice between direct Streaming over FDI and an internal AXI-Stream segment. This profile does not implement STR-01 through STR-12.
- `DATA_WIDTH` of the AXI fabric. The 512-bit value here is the FDI datapath used to count transfers.
- Half-flit cancellation lifecycle: whether a consumed first half is withheld, cancelled before an effect, or has an effect that must be undone. Duplicate suppression is not that lifecycle.
- PCIe Flit Mode retry text incorporated by UCIe §3.8: sequence zero, duplicate rules beyond the model’s current check, rollover.
- Whether the missing presentation’s credit is bridge-local, retimer, sideband, or management credit. Early Credit Return has no definition here.
- Synopsys databook: Format 6 capability, retry depth, retry timeout, registers.
- Retimer presence as a product fact. The experiment flag is false.
- `ADDR_WINDOW`, `MST_RETRY_REGION`, `MST_RETRY_DELAY`, `TDEST_WIDTH`, `WDT_MST_TIMEOUT`.
- The project bridge record itself. It is a named layout so Phase 3 has something to call. It is not in the draft and not in UCIe.

## Phase 3 handoff

Phase 3 builds `v05_str_experimental` beside this profile. It does not edit `v05_format6_zero_optional`, AXIS-P1-Continuous, or the opaque historical header.

Use these interfaces:

- `accepted_geometry(format, policy)` with `policy` `zero` or `use`. Read `layout.protocol_bytes` as accepted capacity, `raw_protocol_positions` as the figure’s protocol positions, and `optional_ignored` separately.
- `streaming_byte_map` for the class of each of the 256 flit bytes. Optional bytes on Format 6 are 122–125 and 244–253.
- `encode_record` with `encoding = "v05_axi4_mm_record_p2"` for memory-mapped traffic. Field order is fragment descriptor, prefix on fragment 0, application, WSTRB, poison. Poison stays one byte per 8 application bytes unless a later named encoding explicitly bit-packs it.
- `place_slices_on_flit` before treating a slice as contiguous on the wire.
- `attribute_timing` when reporting latency. Leave `fdi_duration_status` unresolved until a clock and a ready/valid model exist. Do not add the FDI transfer count to the link-serialization time.
- Config keys: `format.profile`, `format.number`, `format.optional_bytes`, `format.bridge_encoding`, `format.delivery`, `format.fdi_width_bits`.
- Delivery stays `full` until the cancellation lifecycle is written down. A consumed half that later fails CRC must not be delivered twice, and suppression of a replay must not be described as cancelling an effect that already committed.
- `protocol_layer_may_request_fdi_retrain` is true only for Raw format 1. Streaming must keep `fdi_protocol_retrain_requests` at 0.
- Credit accounting stays `study_one_per_transport_flit`. Do not rename it to CRD and do not change retry sequence, the 375-flit timeout, or the 16 ms LinkError residency.

Phase 3’s 512-bit datapath, 64 byte enables, and `ceil(512/64)=8` native AXI5 poison width belong only inside `v05_str_experimental`. They do not replace the poison bytes in this memory-mapped record, and they do not turn AXI4 `USER` into AXI5 `WPOISON`.
