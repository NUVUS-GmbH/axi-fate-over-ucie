# V0.5 Phase 4 — error completion and recovery

**Status:** Experimental completion profile on `v05_str_experimental`. A passing run is not a change of Phase 1 `verification_status`.
**Encodings:** `v05_axi4_mm_record_p2` and `v05_str_record_p3` are unchanged. Per-beat RRESP is `v05_str_record_p4`.
**Runs:** `simulation/results/v05_phase4/summary.json`, 24 scenarios, 0 failures. Regression exit codes are in `regression_summary.json`. Phase 2 and Phase 3 result trees were not rewritten.

The internal segment is AMBA AXI-Stream (IHI 0051B): TDATA, TKEEP, TSTRB, and TUSER. UCIe Streaming over FDI is a different interface. It has no those signals. Both attachments can carry the UCIe Streaming protocol on FDI. The product choice between them is still open. `AXIS-P1-Continuous` is neither of these paths.

## Poison aggregation

One granule is `address >> 3`. Retained bytes are the bytes with TKEEP=1. The record stores one byte, `0x00` or `0x01`, per granule. That byte is a collapsed replica, not a bitfield and not an OR.

| Case | Rule | Transport |
| --- | --- | --- |
| Every retained USER bit of the granule is 0, or every one is 1, including bits on later beats | Aggregate to that one bit | Encode, flit placement, receive account, decode |
| Two retained USER bits in the same beat disagree | Reject, `rejected_within_beat` | Encode returns `inconsistent_user_bits`. No flit is built |
| Beats of the same granule agree internally and disagree with each other | Reject, `rejected_across_beats` | Same refusal. No flit is built |
| POI-10 OR of eight USER bits | Not this rule. `or_user_bits` is not called | Unused |

An 8-byte beat with eight USER ones produced one poison byte `0x01` and restored poison on all eight decoded bytes. Eight 1-byte beats that all carry 1 also produced one poison byte, after the same placement path. A beat whose lane 0 is 1 and lane 1 is 0 is rejected before placement. The OR of that pattern is 1, and this profile does not store it.

The Phase 3 eager consume of a granule whose early beat is clean and whose later beat is poisoned still writes the early byte. That consume reads the source map. Encode refuses the pattern, so the write is not a transport result. It is not attributed to UCIe replay.

### Late poison on the wire

A 175-byte aligned write, poison only on the last granule, encodes as two fragments under Format 6 zero. `poison_tail_deferred` is true. Placement and decode of both fragments write 168 bytes and withhold the 7-byte poisoned granule.

The last poison byte on the second flit image was 1. Setting that image byte to 0 and decoding again writes 175 bytes. The source map still says the granule is poisoned. The effect follows the decoded poison byte. Fragment 0's extracted poison prefix does not include that byte. The withheld decision uses the prefix and does not wait for a poison byte that has not arrived. `source_poison_consulted` is false.

## What “replay writes the beats again” was

The Phase 3 note that reset replay writes an eager beat again called `consume` on the source map a second time. That is direct sink reinjection. It is not a UCIe transport replay.

| Kind | What it is | Second target write in this model | Suppression |
| --- | --- | --- | --- |
| UCIe transport replay | Same generation, from the retry buffer | No. The production slice key matches | Implemented for that key |
| Bridge redelivery | Same generation, not from the retry buffer | Yes | Unimplemented. Coverage gap `bridge_redelivery_suppression_unimplemented` |
| Software reissue | New generation | Yes. The duplicate effect is the software attempt | Not a UCIe duplicate |
| Direct sink reinjection | The test calls the sink again | Yes | Not attributed to UCIe |

`delivered_slice_key` includes `bridge_generation`. A second claim of generation 1 is suppressed. A claim of generation 2 is allowed. The historical key without generation suppresses that generation-2 claim. That is the defect which dropped a legitimate software retry after flush. The production key still includes generation, and flush still clears the set. The generation field is a simulator identity. It is not a hardware guarantee. AXI ID matching alone would accept the late response onto the reused ID. The generation match does not. The negative control records the ID-only result as `SURE_EFFECT` if it were applied. It is not applied.

`pl_flit_cancel` is a lifecycle, not an executed half-flit schedule. `half_timing_executed` stays false. A consumed first half whose second CRC fails is not consumed again. If it was not applied, no effect is emitted. If it was already applied, the effect remains and the replay still does not consume the half again. Withholding the second half does not withdraw the applied half.

## Per-beat RRESP

`v05_str_record_p4` appends one response byte per read beat after the poison bytes. An empty tail is still `v05_str_record_p3`. The p3 decoder rejects a p4 image with `trailing_bytes`.

The prefix `packet_resp` byte remains the p3 packet-level code. On the two-beat read it is 2 while the beat bytes are 0 then 2. Those are different fields. A two-beat record is 22 bytes in p3 and 24 bytes in p4. One byte past the p4 one-flit maximum takes two fragments, and the beat bytes still decode.

Write capacity is unchanged because a write has one BRESP and an empty tail.

| Profile | p2 and p3 and p4 aligned write, one flit | p3 aligned read, one flit | p4 aligned read, one flit | p3 read, first half | p4 read, first half |
| --- | ---: | ---: | ---: | ---: | ---: |
| Format 6 zero | 174 | 192 | 102 | 89 | 47 |
| Format 6 use | 184 | 205 | 108 | 93 | 49 |
| Format 5 | 174 | 192 | 102 | 89 | 47 |

174, 184, 192, and 205 are the Phase 2 and Phase 3 one-flit numbers of those encodings. The first-half read columns are computed here with the empty-tail p3 codec and with p4. Phase 3 did not publish a read first-half maximum. They do not replace the Phase 3 write table.

## Local protocol, target effect, observer knowledge

These three stay separate fields.

A local SLVERR completes the AXI response with an error. It does not say whether the target write happened. Observer knowledge on that response is `INDETERMINATE` when the commit is before the handshake, at the handshake, or after it. Ground truth can still list the bytes. The initiator does not receive that list.

`experiment.write_abort=discard_then_slverr` accepts the address and the final write beat before BVALID. Remaining source beats are handshaked and discarded. One SLVERR follows. A BVALID attempted after only the first of four beats is refused. There is one B handshake in the log. The completion flag is accepted only when that handshake is in the log. Three discarded beats left the one committed beat in place.

A read keeps beats that have already completed their R handshake, including their RRESP and data. Remaining beats are supplied with RRESP SLVERR and `data_valid` false. RLAST is on the last beat's handshake. RREADY low accepts nothing and does not move RLAST. The overall local protocol result is SLVERR. Knowledge is `INDETERMINATE`.

A local abort records `PoisonWaitAbandoned`. It does not wait for a remote poison byte after the link can no longer deliver it.

## Same-ID ordering

Ordering is one response channel and one AXI ID, in acceptance order. The later watchdog response stays without BVALID until the older same-ID write has completed its B handshake. The older transaction is closed by its own target response or by its own deadline. The later timeout does not invent the older response.

A different ID can complete while the held same-ID response is still outstanding. A read and a write that share an ID are not ordered against each other. There is no global serialization of IDs.

Two same-ID watchdog responses are offered in acceptance order. Each has one B handshake.

## Watchdog timing

Selected reading, named `experiment.wdt_start=address_handshake` and `experiment.wdt_stop=response_available`:

| Event | Meaning used here |
| --- | --- |
| Start | AW or AR handshake. VALID alone does not arm the timer |
| Response available | BVALID or RVALID of the completing beat. The timer does not fire a second response after this |
| Handshake | VALID and READY of that beat, or of RLAST for a read. This is protocol completion |
| Backpressure | READY low leaves the offered response in place. The selected stop does not time out an offered response |
| Write beats still due | The link-side timer may latch. BVALID stays low until the final beat, including WLAST, has been accepted |

The other reading, stop at the handshake, was run while READY was low. It would have been a second response. The model records `SecondResponseRejected` and keeps the single offered response. That reading is not selected.

At the deadline, a response that is already available wins. A timer check that runs first at that same timestamp latches SLVERR, and a target response after that is discarded. One nanosecond before the deadline, the target OKAY completes and the timer does not fire. One nanosecond after, the timer fires.

Missing WLAST, with every data beat already accepted, is `UnresolvedMasterWlast`. It is a master-side progress problem. `WDT_MST_TIMEOUT` is not implemented and is not given the link-side value.

### Settings

One flit at x16 and 32 GT/s is 4 ns. The UCIe replay timeout of 375 flit-times is 1500 ns. Three of those timeouts, using the model parameter `replay_limit=3` and not a restated UCIe integer, are 4500 ns. The study retrain dwell is 5000 ns. LinkError residency is 16 ms and was not shortened.

| Value | Nanoseconds | Against 16 ms residency |
| --- | ---: | --- |
| Draft start, about 1 ms | 1000000 | Shorter. Unchanged |
| One replay timeout | 1500 | The 1 ms start is longer than this |
| Study retrain dwell | 5000 | The 1 ms start is longer than this dwell. The dwell is not a UCIe constant |
| `experiment.wdt_mst_timeout_ns` at twice the study watchdog | 2000000 | Still shorter than residency. Not stored as the project value |
| Explicit alternative | 17000000 | Longer than residency. Not stored as the project value |

If the timer keeps running during LinkError residency, the 1 ms start fires while residency still has 15 ms left. The two numbers are not edited to remove that. The system-clock conversion of 1 ms remains unresolved.

## Lifecycle

Late responses after local close are discarded. The completing generation is not overwritten. AXI ID reuse with the same token and a new generation does not take the old response.

Reset clears a partial AMBA AXI-Stream packet and holds TVALID low, as in Phase 3. It does not roll back a target byte that was already written. A reissue is a new generation.

Simulator token and generation are stronger than the draft's AXI-ID sentence. They are labeled `model_assumption`. A bridge that only matches AXI ID would mis-attribute the late OKAY. This model does not treat that stronger match as a property of the hardware.

## Recovery

The SystemC `flush_destructive` path is unchanged. It is the historical model, and CRD-06 stays `contradictory` because that flush is broader than the cited clauses. The Phase 4 profile does not send Retrain, LinkReset, and LinkError through one flush.

Occupied input used below: 5 retry flits, 40 reassembly bytes, 3 duplicate entries, 2 study credits held, retimer absent, 4 target bytes already written, one queued OKAY.

| | Retrain | LinkReset | LinkError |
| --- | --- | --- | --- |
| Retry buffer | Kept. No stated flush | Flushed. The flush is stated for pipelines and retry buffers | Emptied because in-flight packets may be dropped. Different basis from LinkReset |
| Reassembly | Kept | Dropped with the pipeline flush | Dropped as upper-layer datapath cleanup |
| Duplicate state | Kept | Cleared with the pipeline flush | Cleared as upper-layer cleanup |
| Sequence | Unchanged. Active-entry handshake text is still unresolved without the PCIe source | Model sets it to zero. PCIe text is absent | In-flight context dropped. Same unresolved PCIe limit, different basis |
| Study credits | Not reinitialized | Not reinitialized | Not reinitialized. This is not adopted as CRD-06 |
| Retimer credit | Reset only if a retimer is present. This run has none | Not a retimer event | Not a retimer event |
| FDI Protocol Layer retrain requests | 0 | 0 | 0 |
| Residency | None | None | 16 ms, unchanged |
| Local response | None | Project-policy SLVERR | Project-policy SLVERR after residency |
| Queued remote OKAY | Not delivered as the completion | Not delivered | Not delivered |
| Prior target bytes | Preserved | Preserved | Preserved |
| Observer knowledge | NONE while the transaction is still open | INDETERMINATE | INDETERMINATE |
| Poison wait | No | No | No |

Streaming still does not request FDI Retrain. DECERR stays unimplemented until `ADDR_WINDOW` exists.

## Progress assumptions

The bridge can complete when the master supplies the required write beats, including WLAST, and accepts the response. Under those conditions the model reaches one handshake and `internal_deadlock` is false.

If the master never supplies the write beats, the terminal is `UnresolvedMasterData`. If it never raises response READY, the terminal is `UnresolvedMasterReady`. If WLAST never arrives, the terminal is `UnresolvedMasterWlast`. Each of those sets `assumption_violated` and leaves `internal_deadlock` false. A control that waited forever for remote poison after the link was dead would be an internal deadlock. The abort path does not take that wait.

## Phase 5 hooks

| Hook | Value |
| --- | --- |
| `experiment.write_abort` | `discard_then_slverr` |
| `experiment.wdt_start` | `address_handshake` |
| `experiment.wdt_stop` | `response_available` |
| `WDT_MST_TIMEOUT` | Unresolved. Not implemented |
| Ordering | `same_channel_same_id_handshake_order` |
| Global ID serialization | Not applied |
| DECERR | Not implemented |
| Effect knowledge on local SLVERR | `INDETERMINATE` |

Terminals: `ProtocolOkay`, `ProtocolSlverr`, `UnresolvedMasterData`, `UnresolvedMasterWlast`, `UnresolvedMasterReady`, `BlockedOnOlderSameId`, `ResetAbandoned`, `DiscardedLate`.

Phase 5 still owns read-retry limits, write-retry refusal, consecutive-error quiesce, and `MST_RETRY_DELAY`. This phase does not retry.

## Regression

`simulation/experiments/axi_bridge_completion_campaign.py` wrote `simulation/results/v05_phase4/` and `simulation/results/v05_phase4_regression/`. Every recorded exit code is 0.

Binary, source and script names follow the current tree. When these runs were recorded, the study binaries were `ucie_v05_*_tests`, built from `tests/test_v05_*.cpp`; the bridge sources were `src/ucie/v05_*`, and the campaigns were `simulation/experiments/v05_*.py`.

| Run | Result |
| --- | --- |
| `ucie_axi_bridge_completion_study` | 24 scenarios, exit 0 |
| `ucie_axi_bridge_record_codec_study` | 23 scenarios, exit 0, output under `v05_phase4/stream_rerun` |
| `ucie_axi_bridge_transport_study` | exit 0 |
| CTest | 56/56, including `v05_error` |
| Python unittest | 26/26 |
| Fault handling | 19 automotive, 12 reference |
| AXIS-P1 | 24 automotive, 7 reference |
| AXI5-MM-P1 | 20 automotive, 7 reference |
| Format 5/6 | 111/111, including the blind-retry cells that depend on `delivered_slices` generation |

`simulation/results/v05_phase2` and `simulation/results/v05_phase3` were not rewritten. The stream rerun records the corrected AMBA AXI-Stream label. The Phase 3 summary remains the Phase 3 record, including its earlier label text.

These passes show that the current executables still meet their own assertions. They do not close PCIe duplicate rules, FDI ready/valid timing, the databook, `ADDR_WINDOW`, `WDT_MST_TIMEOUT`, or the product choice between direct FDI and the internal AMBA AXI-Stream segment. The SystemC AXI master still counts write beats accepted at the address handshake. The Phase 4 write rule is the discrete bridge above, not a retrofit of that master.
