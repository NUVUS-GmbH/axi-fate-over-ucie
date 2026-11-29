# V0.5 Phase 6 — independent review

**Status:** Review of the V0.5 investigation against the draft, UCIe 2.0, IHI 0022L A16.1, the discrete bridge, and a fresh run. A passing scenario establishes only the property that scenario asserts.
**Draft:** `UCIe-S_AXI_Fehlerspezifikation (6).pdf`, header Entwurf V0.5, 30 October 2026. SHA-256 `870876d1fd477f1fffb5f0a45688f8052d1da83d21f31591b79aff287188bbf8`, matching `source_register.md`.
**UCIe:** Revision 2.0, Version 1.0, 6 August 2024. Pages below are the printed page numbers in that PDF.
**Code:** git `2d8e6f8c890bfc4d915d40ddcce1849854e87d23`, dirty worktree. The binaries that wrote `simulation/results/v05_final/` include the Phase 6 corrections in `src/axi_bridge/manager_policy.cpp`, `src/axi_bridge/completion.cpp`, and `src/experiments/axi_bridge_discrete/manager_policy_study.cpp`. Phase 2–5 result trees were not rewritten. The Phase 5 summary at `simulation/results/v05_phase5/summary.json` still contains the earlier wording. Binary, source and script names follow the current tree. When these runs were recorded, the study binaries were `ucie_v05_*_tests`, built from `tests/test_v05_*.cpp`; the bridge sources were `src/ucie/v05_*`, and the campaigns were `simulation/experiments/v05_*.py`.
**Master-policy label:** every V0.5 master conclusion below is `discrete_only`. `systemc_integration` is `not_integrated`. `src/axi/axi_master.cpp` still sets `beats_accepted` from the burst length at address acceptance and still arms `BlindRetry` after a local SLVERR. A passing SystemC regression does not integrate the discrete policy into that master.

## What this pass changed in the evidence

Four Phase 5 statements did not match the code that produced them. The fresh run records the corrected statements. The assertions were narrowed onto the measurement. They were not dropped to obtain a pass.

| Phase 5 record | What the code did | Fresh record |
| --- | --- | --- |
| “Same observer result” for a committed lost write, a discarded write, and a target SLVERR | Compared `final_resp` and the knowledge enum only | Compared the AXI-visible handshake logs (`AW*`, `W*`, `B*`). Those three logs match. A log with an extra `BVALID` does not. Response code and `INDETERMINATE` are a separate classification. Origins and byte counts differ and are not in the visible log |
| Software retry “duplicates” because the byte totals are 2 and 1 | `target_bytes` counts accepted beats. It is not a memory image | A repeated store of `0xA5` leaves the cell at `0xA5` after 2 applications. A repeated increment leaves the cell at 2. The byte total is not that distinction |
| 17 ms “exceeds” a one-attempt sum that adds the 16 ms residency | The sum used the minimum residency as the residency duration, and a second product multiplied that sum by 3 | WDT-01 is one open transaction, from address acceptance to `BVALID` or `RLAST`. The 16 ms term is the minimum LinkError residency (UCIe p.500). The sum is not a completion time. No candidate covers recovery completion |
| Post-validation poison because the CRC flag is not failed | The flag was assigned. No CRC function ran. The edited image does not contain a computed CRC | The edited byte is flit byte 6, an accepted protocol byte. CRC bytes are 126–127 and 254–255. `crc_function_called` is false. Clearing the byte changes the decoded write count from 168 to 175 |

`effect_knowledge(resp, origin)` has no byte-count argument. A target OKAY is `SURE_EFFECT` only under the named assumption `assumption_target_okay_certifies_effect_not_exactly_once`. A SLVERR, local or from the target, is `INDETERMINATE`. Protocol completion with SLVERR is not `SURE_EFFECT`. `SURE_EFFECT` on a target OKAY is not exactly-once.

## Reproduction

Commands are in `simulation/results/v05_final/commands.txt`. Counts are in `measured_counts.json`. Exit status 0 means the executable met its own assertions.

| Run | Result |
| --- | --- |
| `ucie_axi_bridge_manager_policy_study` | 24 scenarios, fails 0, `unexpected_violations` empty. Expected counterexamples are listed in `summary.json` |
| `ucie_axi_bridge_review_study` | exit 0. Probe values in `review_probes.json` |
| `ucie_axi_bridge_completion_study` | 24 scenarios, fails 0 |
| `ucie_axi_bridge_record_codec_study` | 23 scenarios, fails 0 |
| `ucie_axi_bridge_transport_study` | exit 0 |
| CTest | 58/58, including `blind_retry` and `v05_review` |
| Python unittest | 26/26 |
| Fault handling | 19 automotive, 12 reference, no failed rows |
| AXIS-P1 | 24 automotive, 7 reference |
| AXI5-MM-P1 | 20 automotive, 7 reference |
| Format 5/6 | 111/111 |
| SystemC spot runs | `baseline_unknown`, `precommit`, `observational_equivalence`, `blind_retry`, `fh_diag_ack_loss_after_delivery`, `fh_observer_history_compare`, all exit 0 |
| Latency boundary | nine `fmt_study` cells, seed 1, saved Phase 2 YAML, fresh output under `latency/` |

The 96-cell Phase 2 sweep was not regenerated. The boundary that decides the V0.5 latency claim was.

## Answers

### 1. Which earlier results remain applicable to V0.5?

Applicable as measurements of this model, under the V0.5 zero-optional profile and full delivery:

- Format 6 zero and Format 5 complete at the same time on the reproduced boundary: 174 application bytes at 2033 ns and 3 flits; 175 and 184 application bytes at 2037 ns and 4 flits.
- Local SLVERR after a write that already updated the target. The fresh cell increments a location to 1 and still reports SLVERR / `INDETERMINATE`.
- Same-ID write responses are offered in handshake order. The later response is held until the older handshake.
- A closed transaction discards a late `offer_target`. A newer transaction with the same AXI ID is not completed by that call.
- LinkError in the discrete recovery view preserves the already written byte count and does not reinitialize the study credit pool. That view is a coded table. It is not `World::flush_destructive`.

Applicable only as properties of other profiles:

- SystemC `baseline_unknown`: commit count 1, counter 8, fates A–D `UNKNOWN`, knowledge `INDETERMINATE`, response OKAY with source `NONE`, protocol `OUTSTANDING`. The commit is ground truth. The observer does not report an effect.
- `precommit`: commit count 0, counter 7, fate A `UNKNOWN`, fate D `NOT_COMPLETED`, knowledge D `SURE_NO_EFFECT`.
- `blind_retry`: increment, commit count 2, counter 9, protocol `COMPLETED_OK`, knowledge `SURE_EFFECT`, response OKAY from the target, violations `FALSE_SAFE_RETRY` and `AT_MOST_ONCE_VIOLATION`, `ambiguity_open` true. `SURE_EFFECT` here is not exactly-once. This is automatic retry of an increment. It is the opposite of MST-02.
- Format 5/6 `atomic_blind_*` cells. They pass their own assertions and remain counterexamples to automatic write retry.
- AXIS-P1-Continuous and AXI5-MM-P1. They are not `v05_str_experimental`.

### 2. Which results relied on Optional Bytes, BlindRetry, or other disabled features?

- The 4 ns advantage of Format 6 over Format 5 at 175 and 184 application bytes exists in `study_format6_use_capacity` (2033 ns, 3 flits) and is absent in `v05_format6_zero_optional`.
- The older opaque-header advantage at 229 and 242 application bytes is the same mechanism: those payloads fit in 250 accepted bytes and do not fit in 236. The V0.5 profile does not accept the 14 optional bytes as payload.
- `BlindRetry` and the AXI5 atomic blind-retry cells issue a second operation after SLVERR. The V0.5 discrete master has `MST_WR_RETRY_MAX` 0 and does not call that path.
- Half-delivery schedules, including any 2 ns first-half gap, were not executed. `pl_flit_cancel` is described in UCIe §10.2.5 and is not an executed effect path in the V0.5 profile. Delivery in the latency cells is `full`.
- Read retry in the discrete master runs only when a cell sets a delay and a region. The integrated master leaves the delay unresolved and the region empty, and it does not retry.

### 3. What latency differences remain under the project mapping?

Under `v05_format6_zero_optional`, full delivery, x16, 32 GT/s, the reproduced boundary matches Format 5:

| Application bytes | Format 6 use | Format 6 zero | Format 5 |
| ---: | ---: | ---: | ---: |
| 174 | 2033 ns, 3 flits | 2033 ns, 3 flits | 2033 ns, 3 flits |
| 175 | 2033 ns, 3 flits | 2037 ns, 4 flits | 2037 ns, 4 flits |
| 184 | 2033 ns, 3 flits | 2037 ns, 4 flits | 2037 ns, 4 flits |

The remaining difference against the capacity-using profile is one extra 256-byte flit, 4 ns of link serialization. FDI transfer count is not added: the FDI clock and ready/valid handshake are unresolved. These times are this scheduler. They are not a commercial-bridge latency.

### 4. Which duplicate-execution risks are prevented by policy?

On the discrete master, with the integrated defaults:

- No automatic second write after a local SLVERR, whether the beat was applied or discarded.
- No automatic second write after a target SLVERR.
- No automatic retry of an injected DECERR, of an exclusive-tagged read, of a read marked `side_effecting`, or of a read outside the configured region.
- No automatic read retry while the region is empty or the delay is unresolved.
- A queued read retry is dropped if the link is in LinkError at the due time, or if the modeled `INT_LINK_ERROR` flag is still set after the link returns to Active.
- A new issue is refused while quiesce is set. An already presented attempt is not rolled back.

That is a restriction on who may issue a second operation. It is not one of the four conditions below.

### 5. Which remote-effect uncertainty and partial effects remain?

The observer of the three SLVERR writes sees one AXI handshake history and the classification SLVERR / `INDETERMINATE`. Ground truth for those three runs is 1 applied byte, 0 applied bytes, and 1 applied byte with a target SLVERR. The uncertainty is whether an effect occurred. It is not a measurement of how many times it occurred, and the observer is not shown a partial-versus-complete map.

Partial effects that the initiator also does not see:

- Cut-through of a 175-byte write whose last granule is poisoned writes 175 bytes. Reassembly writes 168 and withholds that granule. `initiator_knows_memory` is false. BRESP is SLVERR in both.
- Eager consume of eight 1-byte beats in one granule, the last beat poisoned, writes 7 bytes. Encode refuses the pattern with `inconsistent_user_bits`, so those 7 bytes are not a transport result. The granule buffer writes 0.
- A second software increment is applied while the first write still has no response. The cell is already 2.
- Link recovery in the discrete view keeps bytes already written. It does not add a commit bit.
- SystemC `fh_diag_ack_loss_after_delivery`: commit count 1, `diag_missing_ack` true, response SLVERR from the watchdog, knowledge `INDETERMINATE`, one late response discarded. The read was executed. The missing ACK is not evidence of non-execution. `allow_remote_continue` stays true.

`ambiguity_window_ns` in the SystemC result is `t_completion_ns - commit_time_ns` when a commit time exists, and −1 when it does not. On the ACK-loss run that number is 386 ns and `ambiguity_open` is false. On the history-compare run it is 16005032 ns for the committed increment and the uncommitted increment has fate D `NOT_COMPLETED`. The number is a duration between two model timestamps. It does not say whether an effect occurred, whether the whole intended effect occurred, or how many times it occurred. `ambiguity_open` false means a local completion timestamp was recorded. On `blind_retry` the window stays open after protocol `COMPLETED_OK`.

The history-compare run sets `expose_bridge_diagnostics` and `use_diag_in_classifier`. Both transactions end as SLVERR from the bridge with knowledge A `INDETERMINATE`. Knowledge D is `INDETERMINATE` on the committed increment and `SURE_NO_EFFECT` on the other, because fate D is `NOT_COMPLETED` there. That separation uses the diagnostic classifier. It is not a difference in the AXI response code. The printed `OBSERVATIONAL_EQUIVALENCE` bit is fate equality for A–C, and that bit is true while the commit counts are 1 and 0. The scenario also requires the observer D traces to differ. Fate equality is not that trace comparison.

A run that stops at the first read SLVERR, before the experimental delay, records `master_reissues == 0` while a retry is already queued. Advancing to 250 ns records the reissue. The early snapshot misses the later attempt.

### 6. What has been checked against the original specifications?

Re-read in this pass, not taken from the Phase 1 prose:

- UCIe 2.0 p.79–80 and Figure 3-25. Format 6 is the latency-optimized 256-byte layout in which the Protocol Layer fills the optional bytes. CRC0 uses flit bytes 0–125. CRC1 uses 128–253. The optional bytes of Streaming Format 6 sit in those ranges. The draft’s statement that this coverage is unconfirmed is contradicted by that text.
- p.91. The stated polynomial gives a 3-bit detection guarantee for random errors. The model does not execute the LFSR.
- p.92. Differences from the incorporated PCIe retry rules that the text itself states: 8-bit sequence numbers with maximum 255, replay timeout at `REPLAY_TIMEOUT_FLIT_COUNT ≥ 375`, sequence handshake on every Active entry from Reset or Retrain, explicit sequence 0 as an uncorrectable internal error. The PCIe base text is still absent, so duplicate and rollover rules beyond these sentences stay unresolved. The replay-count limit 3 is a recommendation to follow the PCIe rule for speeds at or below 32 GT/s. The integer is not restated.
- §10.2.5, pp.483–484. If the second half fails CRC, the Protocol Layer may already have consumed the first half. Replay must not let that half be consumed again: the adapter asserts `pl_flit_cancel` or withholds `pl_valid`. An effect that the Protocol Layer already took from the first half is not withdrawn by that rule.
- §10.3.3.4. The Protocol Layer must not request FDI Retrain except in Raw Format. Retimer credit, if a retimer is present, is reset on Retrain entry.
- p.500. LinkError has a minimum residency of 16 ms so the remote partner is forced into LinkError by timeout. The sentence is a minimum. It is not an upper bound on how long the state lasts, and it is not a bound on when an AXI transaction completes.
- IHI 0022L A16.1, printed pp.264–265. Poison width is `ceil(DATA_WIDTH/64)`, one bit per aligned 64-bit granule. Poison and the error response are independent. A narrow transfer may poison the granule. The draft’s poison-to-SLVERR coupling is therefore project policy.
- Draft MST-01 through MST-11 and WDT-01, WDT-02, WDT-08, ERR-09, as quoted in the Phase 6 notes below. Those are project requirements. They are not Arm or UCIe requirements.

Header bytes re-read on p.79 carry sequence and Ack/Nak fields. Management-transport CRD bytes are a separate placement. A generic credit-return field in every Format 6 header was not found. The study credit pool remains a model assumption.

### 7. What still requires IP documentation or a project decision?

- Synopsys controller and PHY databook: Format 6 capability, register addresses, retry depth, retry timeout, native counters, runtime-link-test behavior.
- `MST_RETRY_REGION`, in particular which reads have no side effects.
- `MST_RETRY_DELAY` in clock cycles, shown against the adapter retry time.
- Whether software may retry a write or AtomicStore that might already have been applied, and whether the target suppresses a duplicate or returns a commit acknowledgement.
- Direct FDI versus an internal AMBA AXI-Stream segment.
- `DATA_WIDTH`, `ADDR_WINDOW`, `TDEST_WIDTH`, `WDT_MST_TIMEOUT`, the system clock, and the watchdog value that is supposed to exceed real retry and retrain latency.
- EXC-06, before any exclusive monitor is treated as coverage.
- The PCIe Flit Mode retry text incorporated by UCIe §3.8.
- AoU 0.8, before any claim of AoU conformance.
- Whether a retimer is present.

## Central conclusions

| Conclusion | Class |
| --- | --- |
| Optional Bytes of Streaming Format 6 are inside the CRC input ranges | Specification-derived |
| Zero-fill removes the Format 6 capacity advantage; at 175 and 184 bytes the fresh runs show +4 ns and one extra flit | Directly measured |
| Half-flit consumption is allowed by §10.2.5; replay must not consume that half again; an already applied effect is not withdrawn by the cancel rule | Specification-derived |
| The V0.5 profile does not execute half delivery, so it supplies no effect-safety result for a consumed half | Directly measured |
| 375 flit-times, 8-bit sequence numbers, and the Active-entry sequence handshake are stated UCIe differences | Specification-derived |
| Exhaustive duplicate and rollover behavior | Unresolved. The PCIe text is absent |
| One credit per transport flit, and conservation of that pool | Inferred under stated assumptions. It is not CRD |
| Local SLVERR after LinkError | Inferred under stated assumptions. Project policy ERR-05. UCIe does not define the AXI response |
| Three SLVERR writes share one AXI-visible handshake history and differ in ground-truth bytes | Directly measured, `discrete_only` |
| `MST_WR_RETRY_MAX` 0 prevents an automatic second write issue | Directly measured, `discrete_only` |
| That prevention confirms prior execution, proves non-execution with no future effect, establishes an idempotent contract, or supplies target duplicate suppression | Unresolved. All four are false in this model |
| A repeated store of the same value leaves the cell unchanged; a repeated increment changes it; a second increment can land before the first response | Directly measured, `discrete_only` |
| An unmarked read inside an experimental region is retried and the hidden counter reaches 2 | Directly measured, `discrete_only` |
| Integrated defaults retry no read, because delay and region are unresolved | Directly measured, `discrete_only` |
| WDT-01’s timer is one open transaction | Inferred under stated assumptions. The draft sentence says so. The three-attempt product is a different span |
| Any candidate timeout is sufficient, including 17 ms | Unresolved. Minimum residency is not a completion bound, replay limit 3 is a parameter, retrain dwell is a study value, and the longest expected latency was not measured |
| Poison and SLVERR are independent in AXI5 | Specification-derived |
| Poison-to-SLVERR, and the granule buffer that drops a whole granule | Inferred under stated assumptions. Project policy. The buffer and the eager path were measured |
| The poison-byte edit is after a CRC checker because a CRC flag is false | Unsupported. The flag is not computed. The edit is flit byte 6 |
| Same-ID write response overtake | Directly measured as absent on the discrete bridge for the probed pair |
| Stale response completing a newer request | The bridge call does not do it. An AXI-ID-only comparison would. Generation is a simulator identity, not a hardware mechanism |
| Recovery view preserves study credits and prior bytes | Directly measured as the contents of `recover()`. Not a run of the SystemC retry buffer |
| `flush_destructive` is the same as that view | Unsupported. The SystemC flush clears retry buffers, queues, and sequence state, and does not call `reinit_credits` |
| Quiesce or a missing WLAST deadlocks progress | An older write with a missing beat ends as `UnresolvedMasterData` with `internal_deadlock` false, and the newer same-ID response never becomes available. The flag does not describe that stall. Completing the older write without WLAST would conflict with ERR-08. Releasing the newer response first would conflict with ERR-09. `WDT_MST_TIMEOUT` is unresolved |
| Target OKAY means `SURE_EFFECT` and exactly once | Inferred under stated assumptions for the effect, and false for exactly-once. The historical SystemC classifier still maps an unpoisoned OKAY to `SURE_EFFECT` without reading the commit count. That path is not the discrete master |
| Passing finite scenarios show universal safety, exhaustive conformance, or commercial-IP validity | Unsupported |

## Profile comparison

| | Historical exploratory profiles | V0.5 default |
| --- | --- | --- |
| Packing and Optional Bytes | Format 6 may occupy all 250 protocol bytes. Older opaque runs use an 8-byte header and can show a 4 ns gap at 229 and 242 bytes. Half schedules are computed and not executed | Format number 6, 14 optional bytes transmitted as zero and ignored, 236 accepted protocol bytes. Bridge record `v05_axi4_mm_record_p2` / stream record `v05_str_record_p3`. Full delivery. The 8-byte opaque header is not this profile |
| Master retry | SystemC `BlindRetry` rearms one reissue after local SLVERR. AXI5 atomic blind-retry cells do the same for their own assertions | Discrete master. `MST_RD_RETRY_MAX` 2, `MST_WR_RETRY_MAX` 0, `MST_CONSEC_ERR_MAX` 3, all draft starts and register-adjustable. Delay unresolved. Region empty. Experimental cells that do retry use 250 ns and `0x1000–0x1fff` |
| Stream and poison | AXIS-P1-Continuous is 128-bit and `Continuous_Packets=True`. AXI5-MM-P1 uses native poison width on its own path | `v05_str_experimental` only: 512-bit datapath, `Continuous_Packets=false`, one USER bit per byte collapsed to one 0/1 poison byte per granule when the bits agree. Disagreement is rejected. `MaskAndSlverr` is project policy. Native AXI5 width at 512 bits is 8, and this path does not drive `WPOISON` |
| Protocol outcomes | Fate `COMPLETED` / `NOT_COMPLETED` / `UNKNOWN`. Local SLVERR is `COMPLETED_ERROR` with knowledge `INDETERMINATE` | Same separation on the discrete bridge: protocol SLVERR, knowledge `INDETERMINATE`, terminal `ProtocolSlverr`. A target OKAY is `SURE_EFFECT` only under the named assumption |
| Full and partial effects | Commit can exist before the local error response. `blind_retry` applies an increment twice | Applied, discarded, and target-SLVERR writes share the observer history. Cut-through can write a poisoned tail granule (175 versus 168). Eager same-granule consume can write a clean prefix that encode will not transport |
| Observer evidence | `OBSERVATIONAL_EQUIVALENCE` compares fates A–C. In `fh_observer_history_compare` those fates match as `UNKNOWN` while D is `UNKNOWN` versus `NOT_COMPLETED`, and the commit counts are 1 and 0. Diagnostics are enabled in that classifier, so D is not the AXI response | Discrete comparison is the AXI-visible handshake log plus the response code. It matches for the three SLVERR writes. It does not include the byte count, the origin, or the knowledge enum as a substitute for the log |
| Conditions for a safe retry | A missing ACK, a local SLVERR, and link recovery do not establish them. `BlindRetry` produces commit count 2 on an increment | Automatic second issue is prevented for writes. Confirmed prior execution, proven non-execution with no future effect, an idempotent contract, and target duplicate suppression are all absent |
| Limitations | Not the V0.5 zero-optional profile and not MST-02 | `discrete_only`. No databook, no product region, no measured retry or retrain latency, no PCIe retry text, no half-flit effect path, no integration into `AxiMaster` |

## Counterexamples that were run

| Probe | Observed | What is uncertain, if anything |
| --- | --- | --- |
| Read executed, ACK suppressed, response delayed 5000 ns, watchdog 400 ns | Commit count 1, SLVERR from the watchdog, knowledge `INDETERMINATE`, one late response discarded | Whether an effect occurred, from the observer’s side. Ground truth says it occurred once. The 386 ns window is the time from that commit to local completion |
| Effect after local SLVERR | Increment cell is 1, response SLVERR, knowledge `INDETERMINATE` | The observer cannot tell this from a discarded write |
| Poisoned tail, cut-through versus reassembly | 175 bytes versus 168. BRESP SLVERR. Initiator does not know the memory | Whether the tail granule was written |
| Same granule, last byte poisoned | Encode refused. Eager writes 7. Buffer writes 0 | The 7 bytes are a source-map consume, not a flit delivery |
| Poison metadata byte cleared after placement | Flit byte 6 changed from 1 to 0. Decoded writes 168 then 175. CRC function not called | The physical position relative to a CRC checker. A pass flag does not answer it |
| Write retry | `master_reissues` stays 0 after a long advance | — |
| Unmarked read inside `0x1000–0x1fff` | Reissued once. Harness counter 2. The master never reads that counter | The region flag is not proof that the read is free of side effects |
| Same-ID response | Newer B channel not offered first. Offered after the older handshake | — |
| Stale response | `offer_target` on the closed index returns false. The new index stays incomplete. An ID-only match would accept the late generation | The hardware duplicate key. Generation is not one |
| Recovery view | LinkError keeps study credits at 2 and prior bytes at 4. Retrain keeps 5 retry flits. No local SLVERR on Retrain | Live credit and fragment state in the SystemC adapter. This view does not run that adapter |
| Missing beat, then a newer same-ID write | Older terminal `UnresolvedMasterData`, `internal_deadlock` false, newer response never available | Progress. The stall is real in the model. The deadlock flag does not report it |
| Stop at the first SLVERR | Retry is queued and `master_reissues` is 0 until 250 ns | A short run hides the later attempt |
| Software store versus increment | Store cell stays `0xA5` across 2 applications. Increment cell becomes 2. A second increment lands while the first response is absent | Effect multiplicity and architectural change are different facts. The byte counter does not separate them |

## Retry safety, kept as four separate statements

All four are false for the discrete observer. The policy result that is true is narrower: the integrated master does not issue the second write itself.

| Condition | What would establish it | What this model has |
| --- | --- | --- |
| Confirmed prior execution | A target commit acknowledgement the initiator is allowed to read | SLVERR carries no cause and no commit bit. `slverr_cause_visible` is false |
| Proven non-execution, and no future effect | Evidence the operation did not start and cannot still complete | A discarded beat is ground truth. A late target response after local close is discarded in the bridge. `allow_remote_continue` remains true on the SystemC ACK-loss run |
| Idempotent operation contract | The operation’s contract, for this address | A store of the same value was idempotent in the cell. An increment was not. The master does not know which one it issued |
| Target duplicate suppression | The target drops or merges a repeated operation | A new generation is a new attempt. Bridge redelivery suppression is still unimplemented |

## Watchdog scope

WDT-01 in the draft times each open transaction from address acceptance until `BVALID` or `RLAST`. A read retry after a completed SLVERR is a new transaction and arms again. The product `16009500 ns × 3 = 48028500 ns` is a lower-bound composition for three serial attempts that each include a full minimum residency. It is not the WDT-01 register.

The fresh record stores `one_attempt_lower_ns` 16009500 and `logical_read_lower_ns` 48028500. The first figure adds a replay-limit parameter, a 5 µs study retrain dwell, and the 16 ms minimum residency. UCIe p.500 makes 16 ms a minimum stay. The saved candidates are the draft start at 1000000 ns and the 17 ms experiment at 17000000 ns. `any_proven_sufficient` is false, and `candidate_covers_recovery_completion` is false. The evaluator also scores a doubled study watchdog and forces `proven_sufficient` false on that row. That row is not copied into `summary.json`. Being numerically larger than 16 ms, or larger than 16009500 ns, is the `exceeds_*` comparison. Those flags are duration comparisons, not coverage. The 1 ms draft start is shorter than the minimum residency, so a timer that keeps running fires while LinkError still has 15 ms of its minimum left. `WDT_MST_TIMEOUT` is a different register and is not implemented.

## Traceability notes

Requirement text, interpretation, configuration, code, test, and report were checked for the rows marked `rechecked_in_phase6=yes` in `06_requirements_matrix.csv`. Rows with `rechecked_in_phase6=no` keep their Phase 1 status as an inventory label. That label was not re-executed here.

Circular checks that this pass rejected:

- Using `final_resp` plus the knowledge enum as if that were a comparison of observable histories.
- Using the sum of `target_bytes` as a duplicate architectural effect.
- Using `crc_gate_failed == false` as the location of a corrupted byte.
- Treating a SystemC pass, including `blind_retry`, as evidence that `AxiMaster` implements MST-02.
- Treating the Phase 5 sentence “automatic retry prevents a duplicate” as any of the four safety conditions.

TBD parameters were left unresolved: `MST_RETRY_DELAY`, `MST_RETRY_REGION`, `ADDR_WINDOW`, `WDT_MST_TIMEOUT`, `DATA_WIDTH`, `TDEST_WIDTH`, databook depths and timeouts, and the system clock. Experimental values used in cells are labeled in the scenario records and are not project defaults.

## Preserved failures of interpretation

The Phase 5 summary is unchanged on disk and still says `automatic_retry_prevents_duplicate: true`, `committed_then_retried_bytes: 2`, and classifies the image edit as post-validation. Those sentences are not the result of the fresh run. The fresh fields are in `simulation/results/v05_final/summary.json`.

No candidate watchdog value was stored as `WDT_TIMEOUT`. No exclusive monitor, SECDED checker, DECERR map, or CSR was added in order to make a row pass.

The German note for Torsten is `docs/study/v05/06_email_torsten.md`. It was not sent.
