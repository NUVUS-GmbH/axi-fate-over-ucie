# V0.5 Phase 5 — master retry policy

**Status:** Discrete-bridge policy on `v05_str_experimental` / the Phase 4 bridge. A passing run is not a change of Phase 1 `verification_status` and is not a compliance claim.
**Model path:** `discrete_bridge_v05`. Integration level on every Phase 5 scenario: `discrete_only`.
**SystemC path:** `not_integrated`. `src/axi/axi_master.cpp` was not modified.
**Runs:** `simulation/results/v05_phase5/summary.json`, 24 scenarios, 0 failures, `unexpected_violations` empty. Regression exit codes are in `regression_summary.json`. Phase 2, Phase 3, and Phase 4 result trees were not rewritten.

## Which model does what

Phase 4 write completion and Phase 5 retry decisions run on the discrete bridge in `src/axi_bridge/completion.cpp` and `src/axi_bridge/manager_policy.cpp`. The timed SystemC master is a different interface. This phase does not add address and write-data handshake tracking to that master, so the Phase 5 numbers are not SystemC results.

| Step | Discrete bridge | Timed SystemC `AxiMaster` |
| --- | --- | --- |
| Address | `AWVALID` and `AWREADY` set `address_accepted` and arm the Phase 4 timer | After `axi_handshake_cycles`, sets `axi_accepted` and arms the watchdog |
| Write data | Each beat needs `WVALID` and `WREADY`. `final_data` requires `WLAST` and `data_accepted == beats` | `beats_accepted` is set to `burst_len` at that address step. The comment in `accept()` calls it the address beat |
| Response available | `BVALID` or `RVALID`. The selected watchdog stop is this event | The completion thread wakes from `completion_q` |
| Response accepted | `BREADY`/`RREADY` handshake. Protocol completion is this handshake | `completion_cycles`, plus an optional READY delay, then `complete` / `complete_resp` |
| Automatic retry | `MST_WR_RETRY_MAX` 0. A read retry is a new attempt with mechanism `master_reissue` | `BlindRetry` can set `pending_reissue` after a local SLVERR, with a bound of one. `RetryOnlyIfNotCompleted` is a different branch |

`BlindRetry` and AXI5-MM-P1 stay on their own campaigns. Their exit codes in the regression tree are inventory of those executables. They are not added to the MST pass count.

UCIe transport replay is also a different mechanism. Phase 4 separates it from bridge redelivery, software reissue, and direct sink reinjection. This master does not call the retry buffer. Every Phase 5 policy trace records `ucie_transport_replays: 0`. That zero means this layer did not emit a transport replay. It does not revise the Phase 4 replay record.

## Integrated configuration

The values below are what a default `Master` uses. Draft starts are the explicit start values from the draft and are labeled `draft_start_register_adjustable`. They are not recorded here as confirmed frozen project defaults. Unresolved parameters stay unresolved.

| Parameter | Integrated value | Label |
| --- | --- | --- |
| `MST_RD_RETRY_MAX` | 2 | draft start, register-adjustable |
| `MST_WR_RETRY_MAX` | 0 | draft start, register-adjustable |
| `MST_CONSEC_ERR_MAX` | 3 | draft start, register-adjustable |
| `MST_RETRY_DELAY` | unresolved (`retry_delay_ns < 0`) | not a project default |
| `MST_RETRY_REGION` | empty | not a full-address map |
| DECERR retry bound | 0 | fixed for an injected DECERR |
| `WDT_MST_TIMEOUT` | unimplemented | distinct from the link-side timer |
| `ADDR_WINDOW` | unimplemented | injected DECERR is not this map |

Cells that need a retry to be possible set `experiment.mst_retry_delay_ns = 250` and one inclusive region `0x1000–0x1fff`. 250 ns is not the 1500 ns replay timeout, the 5000 ns study retrain dwell, or the 16 ms LinkError residency. It is not a clock-cycle value, and this run does not show that it exceeds adapter retry time. The region is not a product address map. With either the delay or the region left at the integrated value, a read SLVERR is reported and not retried (`integrated_defaults_block_read_retry`).

## Mechanisms

Each trace row has a mechanism and an action.

| Mechanism | What it is in this phase | Who emits it |
| --- | --- | --- |
| `initial_attempt` | The first issue of a logical operation | `issue` |
| `master_reissue` | Automatic read retry of the same address, AXI ID, and attributes, new simulator generation | `launch_due` after the delay |
| `software_directed` | A caller-invoked `software_reissue`. Separate experiment | not the default policy |
| `ucie_transport_replay` | Same-generation retry-buffer replay | not emitted here |

A logical operation is the record that is reported once. An attempt is one address acceptance and one response lifecycle inside that record. `MST_RD_RETRY_MAX` 2 means two `master_reissue` attempts after the initial attempt, three attempts in total. The failed read's data is marked discarded. The retry copies address, ID, and attributes and takes a new generation.

## Counter and escalation semantics

These are the readings implemented in the discrete master. The draft sentence for escalation is consecutive SLVERR responses after retries. The counter sentences do not say "after retries."

| Question | Reading used here | Label |
| --- | --- | --- |
| What increments the consecutive count? | A reported logical outcome whose response is SLVERR | `draft_reading_final_logical_slverr_after_retries` |
| What resets it? | A reported logical outcome that is not SLVERR, including OKAY and DECERR | same reading of "in Folge" |
| Do failed retry attempts count toward escalation? | They increment `MST_SLVERR_CNT`. They do not increment the consecutive count while a further retry is still queued | `experiment.counter_scope=each_accepted_attempt` |
| When does quiesce start? | The consecutive count reaches 3 | draft start |
| What happens to outstanding transactions? | An attempt that has already been presented still completes. Its completion can be SLVERR. Quiesce does not roll it back | measured in `outstanding_completes_during_quiesce` |
| What about a retry that is only queued? | It has not been issued. Quiesce drops it and reports the SLVERR | `experiment.quiesce_blocks_unissued_retry` |
| What allows new issues? | `software_resume` clears the quiesce flag. It does not clear the consecutive count. The next final SLVERR quiesces again | `experiment.software_clears_quiesce_not_consecutive_count` |

`MST_SLVERR_CNT` and `MST_DECERR_CNT` are 16-bit model integers. They saturate at `0xFFFF`. The saturation flag stays set across `clear_counters` until `clear_saturation_flags`. The last-error log stores address, AXI ID, direction, response, and the attempt mechanism. None of these are databook CSRs. `symbolic_int_axi_err` and `symbolic_int_quiesce` are flags in the same model. No interrupt pin is implemented.

A read that uses both retries and then returns SLVERR records `slverr_cnt == 3` and `consec == 1` (`read_retry_bound`). An OKAY between final SLVERRs resets `consec` and leaves the counter (`consecutive_counts_final_logical_slverr`).

Per AXI ID, the master keeps the last response and a fault bit. ID 2 returning OKAY leaves ID 1's fault set. One ID's error does not abort another ID's open attempt.

## Link check and delay

A retry is queued only while the link phase is Active and `int_link_error` is clear. The same check runs again when the delay expires. `int_link_error` is set on entry to LinkError or Down and stays set until `clear_int_link_error`. That stickiness is `experiment.sticky_until_software_clear`. The pin itself is absent.

| Cell | Result |
| --- | --- |
| Queued on Active, LinkError at the due time | No reissue. The logical operation is reported SLVERR |
| LinkError during the delay, then Active, interrupt still set | No reissue |
| LinkError during the delay, then Active, interrupt cleared | The reissue is issued |

Returning the link to Active is not enough while the modeled interrupt remains set.

## Response availability and acceptance

The Phase 4 watchdog stop remains response availability: `BVALID` or `RVALID`. Acceptance is the later READY handshake. In `response_available_is_not_acceptance` the read becomes available at 10 ns and is accepted at 25 ns. No retry is queued at 10 ns. The retry is armed at acceptance, with due time 275 ns under the experimental 250 ns delay. Backpressure that holds READY low does not, on this stop, create a second watchdog response. It also does not by itself arm a retry.

## Policy results

All of these rows are `integration_level: discrete_only`.

| Scenario | Result |
| --- | --- |
| Write commits (`target_bytes` 1), local abort, SLVERR | One attempt. `master_reissue` 0. Knowledge `INDETERMINATE` |
| Write data discarded (`target_bytes` 0), local SLVERR | One attempt. No automatic retry. Same observer knowledge |
| Target SLVERR after a commit | Same observer result `SLVERR` / `INDETERMINATE`. Ground-truth bytes are 1 |
| Read SLVERR inside the experimental region | One `master_reissue`, then OKAY. Failed data discarded. Consecutive count ends at 0. Counter is 1 |
| Read SLVERR through the bound | 3 attempts, 2 reissues, then the error is reported |
| Read outside the region, or `side_effecting` inside it | No reissue |
| Injected read DECERR and injected write DECERR | No reissue. `decerr_cnt` 2. A prior consecutive SLVERR is cleared because DECERR is not a SLVERR. `addr_window_implemented` is false. The bridge beat used for the handshake is still the Phase 4 SLVERR terminal |
| Three final write SLVERRs | Quiesce. The next issue is refused. No write reissue |
| Resume, then another write SLVERR | Quiesce clears on resume, the count stays 3, the next SLVERR makes it 4 and quiesces again |
| Outstanding read already presented | Completes after quiesce. A new issue is refused |
| Poisoned read (`injected` OKAY plus poison) inside the region | Treated as SLVERR, discarded, retried, then a clean OKAY |
| Poisoned read outside the region | Final SLVERR, no retry |

The poison flag on that read is master input mapped by MST-11 / POI-07. It is not an ECC injection and not a CRC failure.

## Write uncertainty

Observer evidence permitted by this model on a local or target SLVERR is the response code and `INDETERMINATE` knowledge. There is no commit bit (`slverr_cause_visible` stays false).

| Ground truth | Target bytes | Observer |
| --- | ---: | --- |
| Data beats accepted, response replaced by local SLVERR | 1 | SLVERR / INDETERMINATE |
| Data beats discarded, local SLVERR | 0 | SLVERR / INDETERMINATE |
| Data beats accepted, target SLVERR | 1 | SLVERR / INDETERMINATE |

`observer_distinguishes` is false. `MST_WR_RETRY_MAX` 0 stops the master from issuing the automatic second write that would turn the first row into two commits. That is the duplicate this default prevents. The same observer result still fits a write that never executed and a write the target completed with SLVERR. The policy does not reconstruct which of those happened.

## Software-directed retry

`software_retry_separate_experiment` is not the default policy. `master_reissues` stays 0. The checker does not treat `software_directed` as an automatic write retry.

| Prior state | After one software reissue |
| --- | --- |
| Committed write, local SLVERR, 1 byte | Second write commits. Ground-truth total 2 |
| Discarded write, local SLVERR, 0 bytes | Software write commits. Ground-truth total 1 |
| Data beat accepted, no response available, 1 byte | LinkError then Active leaves that byte in place. The software write's data beat is accepted as well. Its response stays unavailable because the older same-ID attempt is still open |

The two SLVERR cases present the same observer knowledge and different totals. A missing response coexists with a committed beat. Link recovery does not add a commit bit and does not issue a retry by itself. None of those signals is used here as permission to retry a write.

## Poison sites

`poison_injection_sites` separates three places a poison bit can come from. The CRC LFSR is not executed in any of them. The model only has a pass/fail flag.

| Site | What the run did | Consumed as poison metadata |
| --- | --- | --- |
| `source_generated_metadata` | Eight source bytes marked poisoned, then encode, place, and decode | 8 poison bits preserved. CRC flag not failed |
| `corruption_on_protected_link` | CRC pass/fail flag forced failed | Decode is not called. The image is not applied |
| `corruption_after_integrity_validation` | Phase 4 `late_poison_on_wire`: the poison byte on the placed image is cleared and the image is decoded again | Decode runs. Write count changes. `source_poison_consulted` is false. CRC flag is not failed |

The Phase 4 late-poison result is the third site. It is an edit after placement, not a protected-link CRC failure and not the source map. Disagreeing USER bits are still rejected before a flit is built. The OR helper is still unused.

## Watchdog candidates

The selected timer stop remains response availability. Acceptance is a different event, measured above.

The comparison composition is named `serial_replay_span_then_study_retrain_then_minimum_linkerror_residency`. It is a sum of model parameters, not a traced UCIe schedule.

| Term | Nanoseconds | What it is |
| --- | ---: | --- |
| Replay-limit span | 4500 | `replay_limit` 3, a parameter, times the 375-flit timeout at 4 ns |
| Study retrain dwell | 5000 | study value, not a UCIe constant |
| LinkError residency | 16000000 | minimum 16 ms, not shortened |
| One open attempt | 16009500 | sum of those three |
| Logical read, delay taken as 0 | 48028500 | 3 attempts, the initial read plus draft-start 2 retries |

| Candidate | Exceeds minimum residency | Exceeds one-attempt sum | Exceeds the three-attempt lower bound | Proven sufficient |
| --- | --- | --- | --- | --- |
| Draft start, about 1 ms | no | no | no | no |
| 2 ms experimental alternative | no | no | no | no |
| 17 ms experimental alternative | yes | yes | no | no |

`exceeding_residency_is_sufficient` is false. Reasons that remain even for the 17 ms candidate: residency is a minimum; the replay limit is not a restated UCIe integer; the retrain dwell is a study value; the system clock is unknown, so the nanosecond sum is not a programmed cycle count; `MST_RETRY_DELAY` is unresolved; and a deployment that keeps one timer across master retries is outside the one-attempt sum. Under the WDT-01 reading, each attempt arms at its own address handshake, so the one-attempt sum is the relevant span for that reading, and that sum is still not a proof. No candidate is stored as `WDT_TIMEOUT` or as `WDT_MST_TIMEOUT`.

## Generation

`delivered_slice_key` includes `bridge_generation`. The production master inserts that key and does not call `delivered_slice_key_without_generation` (`uses_generationless_key` is false). A read retry stores both generations and issues the second attempt (`new_attempt_suppressed` is false).

The generation-less key of the first attempt equals the generation-less key of the second. That key would suppress the new attempt. The scenario `generationless_key_negative_control` records the equality and does not install the key on the issue path. Generation remains a simulator identity. It is not a verified hardware mechanism. AXI ID matching alone would still accept a late response onto a reused ID; the generation match is the model's stronger rule, as in Phase 4.

## Related controls

| Control | In this phase |
| --- | --- |
| `INT_AXI_ERR`, quiesce interrupt, `INT_LINK_ERROR`, `INT_WDT` | Abstracted as flags or absent. No pin |
| `MST_SLVERR_CNT`, `MST_DECERR_CNT`, `MST_ERR_LOG`, CNT saturation flags | Abstracted model state. Not CSRs |
| ECC / SECDED | Missing. `inject_ecc_event` increments a counter and leaves `secded_validated` false |
| Exclusive Access | Missing while EXC-06 is open. An exclusive-tagged read is not automatically retried. There is no monitor, no EXOKAY, and no exclusive sequence. AtomicStore tests are not this coverage |
| `ADDR_WINDOW`, `Consistent_DECERR` | Missing. Injected DECERR is only a response class |
| `WDT_MST_TIMEOUT` | Missing |
| CHK-01 / AXI5 parity | Not this path |

## Negative controls and unexpected violations

`detect_violations` reports five injected actions that the policy traces do not contain:

- `automatic_write_retry`
- `automatic_side_effecting_read_retry`
- `automatic_decerr_retry`
- `issue_while_quiesced`
- `lost_per_id_error_state`

Those five detections are expected counterexamples. The software-retry totals and the generation-less suppression result are expected counterexamples of the same kind: the run is there to show the checker or the defect, not to treat the behavior as the project policy.

`unexpected_violations` on the policy traces is empty. A future trace that retries a write, retries a side-effecting read, retries DECERR, issues while quiesced, or drops a recorded per-ID fault fails this check.

## What the default prevents

On this discrete path, with `MST_WR_RETRY_MAX` 0:

- An automatic second write after a committed write whose response was replaced by local SLVERR.
- An automatic second write after a write that never reached the target.
- An automatic second write after a target SLVERR.
- An automatic retry of an injected DECERR.
- An automatic read retry outside the configured region, of a side-effecting read, of an exclusive-tagged read, or while the due-time link check fails.
- A new issue, including an unissued queued retry, while quiesce is set.

## What remains

- The observer cannot tell a committed write with a lost response from a write that never executed, or from a target SLVERR.
- A software reissue can still commit a second time. The prior SLVERR, a missing response, and link recovery do not identify which case it is.
- While a same-ID attempt has no response, a later write's data beats can be accepted and the later response held. Same-ID ordering does not withdraw the later data beat.
- Bridge redelivery suppression is still the Phase 4 coverage gap. Direct sink reinjection is still not UCIe replay.
- A read retry repeats the read. An experimental region that is wider than the side-effect-free set would retry a read the product did not mean to repeat. Poisoned data inside that region is retried under MST-11.
- Quiesce leaves an already presented transaction free to complete, including with another SLVERR.
- The 1 ms watchdog start still fires during a 16 ms residency if the timer keeps running. The 17 ms candidate is not a demonstrated sufficient timeout.
- Partial writes, cut-through of an early granule, and bytes preserved across LinkError or LinkReset remain the Phase 4 and Phase 3 results. This policy does not roll them back.

## What still needs software, the target, or IP

- A write retry needs evidence this model does not have: a target commit acknowledgement, or target duplicate suppression the bridge does not provide. Software has to supply that decision. This run does not.
- Product values for `MST_RETRY_REGION` and for `MST_RETRY_DELAY` in clock cycles, with the delay shown to exceed adapter retry time.
- `ADDR_WINDOW` before DECERR and `Consistent_DECERR` mean a decode map rather than an injected code.
- Databook addresses for the counters, the log, and the interrupt pins.
- ECC geometry and a check that is actually SECDED.
- A project decision on EXC-06 before any exclusive monitor, ordering rule, or EXOKAY path.
- A system clock and a watchdog argument that covers real retrain duration and residency as a minimum, with the timer scope chosen explicitly.
- The PCIe retry text incorporated by UCIe §3.8, and the product choice between direct FDI and the internal AXI-Stream segment.

## Regression

`simulation/experiments/axi_bridge_manager_policy_campaign.py` wrote `simulation/results/v05_phase5/` and `simulation/results/v05_phase5_regression/`. Every recorded exit code in `regression_summary.json` is 0. Phase 2, Phase 3, and Phase 4 result trees were not rewritten.

Binary, source and script names follow the current tree. When these runs were recorded, the study binaries were `ucie_v05_*_tests`, built from `tests/test_v05_*.cpp`; the bridge sources were `src/ucie/v05_*`, and the campaigns were `simulation/experiments/v05_*.py`.

| Run | Role | Result |
| --- | --- | --- |
| `ucie_axi_bridge_manager_policy_study` | Phase 5 MST evidence, discrete bridge only | 24 scenarios, exit 0, `unexpected_violations` empty |
| `ucie_axi_bridge_completion_study` | Phase 4 rerun | 24 scenarios, exit 0, under `v05_phase5/error_rerun` |
| `ucie_axi_bridge_record_codec_study` | Phase 3 rerun | 23 scenarios, exit 0, under `v05_phase5/stream_rerun` |
| `ucie_axi_bridge_transport_study` | Phase 2 rerun | exit 0 |
| CTest | Existing executable inventory, including `blind_retry` and `a5_atomic_blind_retry` | 57/57 |
| Python unittest | Existing unit tests | 26/26 |
| Fault handling | Timed SystemC campaign | 19 automotive, 12 reference, exit 0 |
| AXIS-P1 | Timed SystemC campaign | 24 automotive, 7 reference, exit 0 |
| AXI5-MM-P1 | Separate AXI5 profile | 20 automotive, 7 reference, exit 0 |
| Format 5/6 | Existing geometry campaign, including blind-retry atomic cells | 111/111, exit 0 |

The CTest `blind_retry` test, the AXI5 atomic blind-retry cells, and the Format 5/6 `atomic_blind_*` cells passed their own assertions. They remain counterexamples to automatic write retry. They are not rows of the discrete MST policy. The fault, AXIS, AXI5, and Format exit codes are not added to the 24 scenario pass count.

## Reproduction

From the repository root, with the existing SystemC, CMake, and Python setup:

```bash
cmake -S . -B build
cmake --build build -j
./build/ucie_axi_bridge_manager_policy_study --out simulation/results/v05_phase5
python3 -m simulation.experiments.axi_bridge_manager_policy_campaign
```

The campaign rebuild is unnecessary if `ucie_axi_bridge_manager_policy_study` is already current. It reruns the master tests into the same summary, then the Phase 4 error tests, the stream tests, the Phase 2 transport tests, CTest, the Python unit tests, and the fault, AXIS, AXI5, and Format campaigns under `simulation/results/v05_phase5_regression/`.

## Handoff for Phase 6

Phase 6 can review the discrete master as specified in this file and in `simulation/results/v05_phase5/summary.json`. The review has the following bounds.

- Passing implemented tests are executable evidence for this model. They are not a statement that the draft, UCIe, or Arm is satisfied.
- Do not import a SystemC `BlindRetry` or AXI5 result as a Phase 5 MST result, and do not import a discrete "no second write" result as a property of `AxiMaster::accept`.
- Do not treat 17 ms greater than 16 ms as a sufficient `WDT_TIMEOUT`.
- Do not treat simulator generation as a hardware duplicate key. The generation-less key is the negative control, and the production issue path does not use it.
- Do not treat the injected DECERR as `ADDR_WINDOW` or `Consistent_DECERR`.
- Do not treat `inject_ecc_event` as SECDED, or the exclusive-tagged refusal as Exclusive Access coverage, or the symbolic counter and interrupt flag as a CSR or a pin.
- Do not treat the software-retry experiment as permission to retry a write. Local SLVERR, a missing response, and link recovery do not identify a committed write.
- The Phase 4 poison image edit is post-validation mutation. It is not a CRC failure on the protected link.
- Bridge redelivery suppression, PCIe retry text, FDI versus the internal stream, the databook, and the TBD parameters listed above are still open.
