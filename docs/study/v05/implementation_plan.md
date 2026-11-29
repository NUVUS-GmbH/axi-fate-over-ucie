# Implementation handoff for Phases 2–5

Phase 1 does not add protocol behavior. Later phases must keep the current AXI4, AXIS-P1, and AXI5-MM-P1 baselines runnable and write only to fresh output directories. None of the following is a compliance target.

## Blocking before the affected phase

| Blocker | Phase affected | What may still proceed |
| --- | --- | --- |
| Direct FDI versus internal AXI-Stream choice | 3 | Phase 2 packing, using neither STR signal map |
| `DATA_WIDTH` | 3 | An experimental 512-bit datapath, explicitly labeled and not applied to AXIS-P1 |
| Half-flit cancellation | 4 | Full-delivery packing and latency runs |
| PCIe retry text | 4 | Do not add or retune sequence, duplicate, or rollover behavior |
| Credit source | 2 | Keep the current credit model labeled as an assumption; do not call it CRD |
| Databook | 2–5 | No symbolic register becomes a real CSR |
| MST region, delay, and write-retry permission | 5 | Read-retry experiments only in a synthetic region |
| EXC-06 | 5 | Leave exclusives out of scope |
| `WDT_MST_TIMEOUT` | 4 | Do not split the timer until a value is supplied |

## Phase 2 — packing and project profile

Add a named profile, `v05_format6_zero_optional`, without changing historical Format 6 results:

- Select Streaming Format 6 geometry.
- Reserve the 14 Optional Bytes, fill them with zero, and exclude them from accepted payload.
- Compare it with `study_format6_use_capacity`, the current behavior that may occupy all 250 protocol bytes.
- Keep the 8-byte bridge header as `model_assumption.bridge_header_bytes=8`.
- Run both profiles with `format_delivery=full` until Phase 4 adds cancellation.
- Add a negative test that a Streaming bridge does not emit an FDI Retrain request.

The expected consequence is that the zero-fill profile loses the current Format 6 capacity and first-half eligibility advantage. That result tests D2D-06; it does not falsify the earlier capacity study.

Experimental buffer values, if a comparison is required before the presentation arrives:

- `experiment.retimer_present=false`
- `experiment.credit_model=study_one_per_transport_flit`
- `experiment.early_credit_return=not_defined`
- depths taken from the existing scenario, reported as model depths rather than CRD-02.

## Phase 3 — stream mapping and poison

Create `v05_str_experimental`; do not alter AXIS-P1-Continuous.

- Experimental datapath `experiment.data_width_bits=512` only inside this profile. That is 64 bytes, matching FDI-01 and STR-01. Derive 64 byte enables and 64 TUSER bits from it. Native AXI5 poison width is `ceil(512/64)=8`, not 64.
- Set `Continuous_Packets=false` so position bytes are representable.
- Map an inactive WSTRB byte to `TKEEP=1,TSTRB=0`.
- For a narrow transfer, attach each 64-bit granule’s poison to at least one byte that remains represented. Record the unstated choice explicitly.
- Keep poison-to-SLVERR and WSTRB suppression as `project_policy.poison_reaction`, with reject and accept-marked variants.
- Do not describe AXI5 `WPOISON` as the implementation of POI-01. A separate migration experiment may OR replicated USER bits using `ceil(DATA_WIDTH/64)`.
- Leave `TDEST_WIDTH` unset. An experimental value of 4 may be reported only as `experiment.tdest_width=4`.
- AXI5-Stream wakeup and parity remain off unless a test names CHK-01 or STR-08 and states that its error reaction is implementation-defined.

## Phase 4 — error completion and recovery

Correct the response lifecycle without claiming new UCIe recovery behavior:

- Require both the address handshake and the final write handshake before a write response.
- On a local abort, define one experimental write policy: accept and discard remaining source beats, then emit one SLVERR. Label it `experiment.write_abort=discard_then_slverr`.
- Continue returning every read beat and `RLAST`, with data marked invalid.
- Order only same-channel, same-ID responses. Do not add a cross-channel ordering rule.
- Keep token and generation for stale responses, and state that this is stronger than literal AXI-ID matching.
- Add `pl_flit_cancel` behavior before any new half-delivery effect claim: a consumed first half is not consumed again, and no sink effect is emitted from data that is later canceled.
- Do not change replay sequence state, the 375-flit timeout, or LinkError’s 16 ms residency.
- Leave `WDT_MST_TIMEOUT` unimplemented. If a sensitivity test is unavoidable, use `experiment.wdt_mst_timeout_ns=2x study watchdog` and never store it as the project value.
- DECERR remains unimplemented until `ADDR_WINDOW` exists. `Consistent_DECERR` is then applied per cache line.

## Phase 5 — master retry and escalation

Replace the single global software retry with explicit project rules:

- Reads: `MST_RD_RETRY_MAX=2`, but only for SLVERR and only when an experimental region is configured.
- Writes and AtomicStore: no automatic retry, matching MST-02. Retain blind retry only as a named counterexample.
- DECERR: no retry once a DECERR path exists.
- Exclusives: no automatic retry and no active exclusive implementation while EXC-06 is open.
- Do not implement `MST_RETRY_DELAY` by substituting retrain or residency time.
- Consecutive-error quiesce uses the draft start value 3 and remains separate from watchdog escalation.
- Link status may gate read retry, but SLVERR itself still has no cause or commit bit.

## Required regression

Before and after each later phase, rerun the fresh-directory procedure in `baseline_verification.md`. Existing passing campaigns are regression evidence for the current model, not acceptance evidence for V0.5.
