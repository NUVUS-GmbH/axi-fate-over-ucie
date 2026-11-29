# Open questions

Source, binary and script names follow the current tree. When this was recorded, the AXI bridge sources were `src/ucie/v05_*` and `src/sim/v05_runtime.*`, the campaigns were `simulation/experiments/v05_*.py` and `v08_exclusive_mapping.py`, and the bridge experiment was `v05_integrated` with `configs/v05_systemc_integrated.yaml`.

Each item states the missing fact. No normative value is invented for it. Experimental values, where later phases need one, are labeled in `implementation_plan.md` and are not answers to these questions.

## Blocking

1. **Product bridge topology.** The draft leaves the choice between direct UCIe Streaming over FDI and an internal AMBA AXI-Stream segment unresolved. STR-01 through STR-12 apply only to the latter.
2. **`DATA_WIDTH`.** POI and STR bit widths cannot be fixed. Native AXI5 poison width additionally uses `ceil(DATA_WIDTH/64)`, which matters when the width is not a multiple of 64.
3. **Half-flit effect rule.** The original cancellation rule is known, but the product’s commit point for a consumed half is not. Until the model suppresses replayed first-half effects, half-delivery runs cannot support an effect-safety claim.
4. **Retry incorporation.** UCIe §3.8 adopts PCIe Flit Mode retry rules with stated exceptions. The PCIe text is absent, so sequence-zero handling, duplicate suppression, and rollover cannot be closed.
5. **Credit mechanism.** It is unknown whether the missing presentation describes a bridge-local credit or misnames retimer, sideband, or management credit. Early Credit Return has no established definition or default.
6. **IP capability.** Format 6 support, runtime link testing, native counter availability, retry depth, and retry timeout require the Synopsys databook.
7. **Retry permission.** MST-02 says writes do not automatically retry. Whether software may retry a write or AtomicStore that might already have committed is a product decision, not a result established by the blind-retry experiments.
8. **Exclusive enablement.** EXC-06 is TBD. Exclusive rules should not be implemented as active behavior while it remains open.
9. **Retry scope and delay.** `MST_RETRY_REGION` and `MST_RETRY_DELAY` are TBD. There is no basis for a full-address or zero-delay default.
10. **Master WLAST timeout.** `WDT_MST_TIMEOUT` is TBD and must remain distinct from `WDT_TIMEOUT`.

## Not blocking for packing experiments

These can proceed under the labeled assumptions in the implementation plan:

- Format 5 and Format 6 byte geometry, zero-fill versus capacity-use comparisons, and full-flit delivery timing.
- Existing AXI4 fate studies, provided they are reported as model results rather than V0.5 conformance.
- A future profile split between AXIS-P1-Continuous and a not-yet-implemented V0.5 stream profile.
- Counter and interrupt names, which can remain symbolic without blocking transport experiments.

## Corrections a later draft revision needs

These are audit results, not edits to the draft:

- Remove “CRC coverage unconfirmed” from POI-03, POI-09, §9, and Annex A.1 item 2.
- Narrow D2D-05 from a mandatory LinkError escalation to an implementation-specific adapter policy.
- State that the Protocol Layer cannot request FDI Retrain in Streaming flit mode.
- Replace the generic header credit-return claim with the specific mechanism once its source is identified.
- Qualify same-ID ordering as same-channel ordering.
- State `BVALID` after the accepted address and accepted final write transfer.
- Complete EXC-01 with alignment, total size, and attribute restrictions.
- Keep `ceil(DATA_WIDTH/64)` wherever native AXI5 poison width is described.
- Say that poison-to-SLVERR coupling, WSTRB suppression, and uniform exclusive SLVERR are bridge policies.

## Phase 4 bounds

These bounds are interpretations for the Phase 4 model. They do not close the questions above.

- Replicated USER bits of one granule aggregate only when every retained bit agrees. Disagreement inside one beat, or across beats of that granule, is rejection. The OR helper is not that rule.
- “Replay writes the beats again” in the Phase 3 eager reset note is direct sink reinjection. UCIe transport replay, bridge redelivery, and software reissue are separate. Bridge-redelivery suppression is unimplemented.
- Per-beat RRESP is encoding `v05_str_record_p4`. The Phase 2 and Phase 3 capacities stay the capacities of their own encodings.
- The experimental internal segment is AMBA AXI-Stream. UCIe Streaming over FDI is a different interface. The product choice between them remains open.
- Watchdog start is the address handshake. The selected stop is response availability. Stopping at the handshake was tested and is not the selected reading, because it would invite a second response while READY is low.
- A later same-ID timeout does not manufacture the older response. The older transaction closes on its own response or its own deadline. Different IDs are not serialized.
- `WDT_MST_TIMEOUT` stays unimplemented. Missing WLAST is a master-progress stall.
- The 1 ms watchdog start and the 16 ms LinkError residency are both unchanged. They are incompatible if the timer keeps running during residency.
- Retrain does not use the LinkReset flush or the LinkError in-flight drop. Local SLVERR on LinkError and LinkReset is project policy. A local SLVERR leaves effect knowledge INDETERMINATE.

## Phase 5 bounds

These bounds are interpretations for the discrete master in `src/axi_bridge/manager_policy.cpp`. They do not close the questions above, and they are not results of the timed SystemC master.

- The Phase 5 policy runs on the discrete bridge. The SystemC master still assigns write `beats_accepted` from the burst length at address acceptance. BlindRetry and AXI5-MM-P1 stay on their own profiles.
- Draft starts 2, 0, and 3 are register-adjustable. `MST_RETRY_DELAY` and `MST_RETRY_REGION` stay unresolved. The integrated configuration therefore does not retry a read. Cells that do retry name an experimental 250 ns delay and an experimental region `0x1000–0x1fff`.
- The consecutive count increments on a final logical SLVERR after the retry decision. The saturating counters increment on each accepted SLVERR or DECERR. An OKAY resets the consecutive count and leaves the counters. Resume clears quiesce and leaves the count. An unissued queued retry is treated as a new issue and is dropped while quiesced.
- `INT_LINK_ERROR` in this model stays set until software clears it. The check is made when a retry is due. The interrupt pin is not implemented.
- Generation in the slice key is a simulator identity. The generation-less key is only a negative control.
- A 17 ms watchdog candidate can exceed the 16 ms minimum residency and still not be a sufficient timeout. Response availability and response acceptance stay separate events.
- Injected DECERR, an injected ECC event, and an exclusive-tagged request do not implement `ADDR_WINDOW`, SECDED, or Exclusive Access.
