# Phase 6 evidence audit

This audit reads Phases 1–5 and re-runs the central cases. It records which end-to-end observations the tested configurations support, which observations depend on a stated model, and which mechanisms were never entered.

The bounded study of profile `oca_aou_pair_1x512_sp64`, together with the one-bridge T1 sanity seed, can be closed as an evidence record of those configurations. Closure of a conformance claim, of a single-execution claim for a non-idempotent target, or of a statement about commercial IP still lacks the evidence listed at the end. Historical Phase 1–5 documents and result trees are left as they were.

## Pins and reproducibility

| Item | Value |
| --- | --- |
| AoU pin | `701208f6d66b265f5bfae185c542e22a4d449ed7` (2026-11-06, “sdc update for cdc path and reset path (#144)”) |
| AoU tree | `/tmp/tt-oca-harness-aou`, clean |
| Forbidden vendor pin | `080724cadbed25fccf24a61ed893d40d7d6ab97c` is 22 commits behind and was not combined with this pin |
| uvm-core | `78c06547a2a0a29b3dc9dcafae62b75b2ff61544` |
| ocah_lib | `1391eb24074976e694660372281e4d84c5483a7f` |
| Z3 | 4.15.3 |
| Verilator | 5.054, 2026-11-01 |
| GNU Make | 4.4.1 |
| Host Python | 3.14.7. The phase 6 binaries did not invoke it. The phase 1 manifest records CI Python 3.12 for `uvm-smoke`, and PeakRDL 1.5.0, which phase 6 did not re-invoke |
| Local repository | `cefb3ba5749d198a7f7b2586fba2261a8e8f834d`, dirty: 116 porcelain lines, and the study trees under `docs/study/oca_integration/`, `simulation/oca_integration/`, and `simulation/results/oca_integration_final/` are untracked |

The pair reproductions used `simulation/results/oca_integration_phase5/obj/Vtb_aou_pair`, the binary from before the phase 6 monitor overlays. The checker probes used a new binary at `simulation/results/oca_integration_final/obj/Vtb_aou_pair`, built from the current pair testbench and the same AoU pin. The sanity rerun used the existing T1 binary through `gmake run` with `RID=phase6` and did not rebuild. Commands, the copied sanity log, and the pair logs are in `simulation/results/oca_integration_final/`.

Reproduced `F5_SUM` lines match the phase 5 logs for the same plusargs. The sanity scoreboard line matches the phase 2 record: 5 writes and 3 reads each way, 9 at the M ports, 0 mismatches, 0 error responses, `UVM_ERROR=0`, `UVM_FATAL=0`. One `UVM_WARNING` (`SEQPRTZMB`) is present and is outside that grade.

## Verdict words

**PASS** is the upstream T1 grade on one seed: `UVM_ERROR=0` and `UVM_FATAL=0`, and the run is outside an expected-fail window. The reproduced `aou_sanity_test` seed 1 is PASS on that definition. PASS is a different word from HELD.

**HELD** is the `F5_SUM` word only. `p5_finish` prints it when the judge is `complete`, the precondition flag is ok, `p5_bad` stays 0, and the finish checks hold: progress is `held`, monitor error counts are 0, `late_b` is 0, the FDI checker count is 0, `pl_flit_cancel` and `pl_stallreq` stayed 0, the early and watchdog interrupt bits are clear at the end, a held VALID payload did not change, the B histogram’s OKAY bin equals the local B handshake count, and the effect count equals the target W-beat count. When the scenario sets expected counts, those counts match too. The printed fairness line is: ready returns, the link is Active, a compliant reset abandons both agents on the software-reset edge, and the wait bound is 20000 core cycles. A ready that stays low through that bound is a stall at the bound. It is a separate statement from a proof that ready returns in general.

For every HELD row the finish rule itself requires the precondition flag, the assertion checks above, and an end of the window. Two kinds of precondition share the flag:

- Rows with a `PRECONDITION OK` line reached the injection the scenario named (accepted write with no B and no target store, local B already accepted, target store already done, beat held in the pipe, and the watchdog samples). The reproduced rows of this kind are `f_early_before`, `f_wdt_early`, `f_wdt_before`, and `f_lost_after`. Their windows end at `p5_finish` after the recovery sequence and the post-recovery operation, with `bad=0` and `progress=held`.
- Rows without an injection line take `pre=ok` from bring-up (`p4_pre_ok` set by `p5_bringup`). That flag is the link-up and activation flag. It is a separate fact from an injection precondition. This covers `f_early0`, `f_early1`, `f_multi`, `f_ids`, `f_reissue`, `f_buf_near`, `f_buf_full`, the three `f_bp_*` rows, and both seeds. Completion for those rows is the wait for the expected B, RLAST, or WLAST inside the 20000-cycle bound, then the same finish equalities.

Phase 6 re-executed the first group’s four rows, both early rows, and both seeds. The other HELD rows remain the phase 5 logs from the same binary and the same finish rule. Phase 5 recorded 22 HELD rows and 2 RECORDED rows.

**RECORDED**, in this claim matrix, is the `F5_SUM` word for a labeled contract violation whose shape checks held. Phase 5 has two such rows, and phase 6 did not re-execute them:

- `f_viol_delay`: judge `delay`, contract `violates`, `delta=144/34` (die 0 waits 144 core cycles after the software-reset edge, die 1 waits 34). That delay sits outside the same-edge rule used for the compliant rows.
- `f_viol_uni`: judge `uni`, one die receives `AOU_SW_RESET`, `progress=fail`, effect stays at the mark, local B stays 0. The first FDI-checker event on the unreset die is `MISCOP` at cycle 932, and the final checker count is `0/10040`. The row ends at the scenario bound. The wire model cannot leave one direction Active while the other is in LinkReset, so this is an injected split, and the bounded non-progress is the observation inside that window.

`finish_rst()` also prints `RST_SUM ... verdict=RECORDED` for every finished reset observation, including compliant rows whose `F5_SUM` is HELD. `f_wdt_early` shows both lines. Claim text uses `F5_SUM`. The `RST_SUM` word means the reset printer ran.

**BLOCKED** means the mechanism is absent from the profile or the scenario never entered it. A HELD row leaves a blocked mechanism blocked. The phase 5 gap list is carried into `06_requirements_matrix.csv`: CRC, replay and mainband retry, flit cancel, `pl_stallreq`, L1, Disabled, PM entry, LinkDisable, the SLVERR scoreboard exemption, RTL outstanding depth 32, RX FIFO depths 44 and 600, and the statement that two seeded sequences are two exercised sequences.

**DISCREPANCY** is the finish word when `p5_bad` is nonzero or the precondition flag is clear. No reproduced compliant row printed it. The checker probes print `NEG_SUM` (`CAUGHT` or `MISSED`) and are a separate class.

## What phase 6 executed

| Run | Configuration | Result |
| --- | --- | --- |
| `aou_sanity_test` seed 1, `TB=t1`, `CONFIG=1x512-sp64` | One `AOU_TOP`, L1–L4 remote, early response and watchdog at reset 0, planned `num_txns=8` | PASS. Scoreboard 5 writes + 3 reads each way. S-port monitor 5 writes + 3 reads. M-port monitor 6 writes + 3 reads. Attribute match 8/9 is a third counter. Drain 50 cycles. `$finish` at 925 ns |
| `f_early0` | Pair, early off (`reg28=00004000`), no reset | HELD. Local B at 561/564, target effect at 517/520 |
| `f_early1` | Pair, early on (`reg28=0000c001`), no reset | HELD. Local B at 504/507, target effect at 517/520 |
| `f_early_before` | Pair, early on, reset after local B and before the target store | HELD. See the timestamp table |
| `f_wdt_early` | Pair, early on, watchdog threshold `32'h40`, reset after the alarm sample | HELD on `F5_SUM`. `RST_SUM` also prints RECORDED |
| `f_wdt_before` | Pair, early off, watchdog armed, reset before B and before the store | HELD |
| `f_lost_after` | Pair, early off, reset after the target store and before local B | HELD. Final effect 2/2 is the pre-reset store plus the post-recovery store |
| `f_random` seed 1, 6 operations, early off | One seeded sequence | HELD. Effect 7/7, local B 4/4, bytes 448/448 |
| `f_random` seed 2, 6 operations, early on | One seeded sequence | HELD. Effect 8/8, local B 5/5, bytes 512/512 |
| `n_extra_b`, `n_wrong_id`, `n_extra_effect`, `n_stale` | Scoreboard inputs substituted. DUT pins not forced | `NEG_SUM verdict=CAUGHT`, class `monitor_mutation` |

These are distinct configurations where the programming or the injection differs: one-bridge sanity, pair with early off, pair with early on, pair reset-before-effect, pair reset-after-effect, watchdog-before, watchdog-after-early-B, and four monitor substitutions. Re-running the same binary on the same plusargs reproduced the same summary lines. That repeat is a reproducibility check. The two seeds are two sequences of six operations. They are an exercised sample, and the phase 5 `minimized_failures.txt` records no failing prefix. A sample of two sequences is a separate fact from a reliability estimate.

Phase 6 left unexecuted: the rest of the phase 2 plan list, the other 16 HELD pair rows, and both RECORDED contract rows. Those stay on their original logs.

## Early response and reset, with timestamps

Cycles are core cycles. The pair `F5_SPLIT` order is die 0 / die 1. A reset pulse prints die 1 / die 0 in `RST_PULSE`, so both orders are written out below.

Normal early response has no reset timestamp.

| Scenario | Local B accepted | Target effect | Reset pulse | What the final counters are |
| --- | --- | --- | --- | --- |
| `f_early0` (early off) | 561 / 564 | 517 / 520 | none | One local B and one storing W beat. B is after the store. `reg28=00004000` |
| `f_early1` (early on) | 504 / 507 | 517 / 520 | none | One local B and one storing W beat. B is before the store. `reg28=0000c001`. The early OKAY and the later store are both present |
| `f_early_before` | 504 / 507 on the early write. `observer_eff=-1` because the correlation slot closed before a WLAST bind | The early write does not store. Final effect 1/1 is a later write to a different address, at 1500 / 1497, peek `00` at the old address | Die 0 at 591, die 1 at 701. Same-edge abandon, delta 0. `mgr_b=0`, `mem_b=0` at the abandon | Final local B 2/2 is the early B plus the post-recovery B. The early OKAY stays accepted and the old address stays unwritten through the reset |
| `f_wdt_early` sample, before recovery | Sample `b_hs=1/1` | Sample `effect=0/0` | Die 0 at 1041, die 1 at 1151, after the sample | During the sample the B count and the effect count do not change. `int=1/1`, status bit 17 is 1. Final `int_wdt=0` because the same-edge recovery clears the sticky status. Final local B 2/2 and effect 1/1 are the post-recovery write (`observer_b=744/747`, `observer_eff=-1` on the early slot) |
| `f_wdt_before` sample | Sample `b_hs=0` | Sample `effect=0` | Die 0 at 1041, die 1 at 1151 | The alarm is present with no local B and no store. Final 1/1 is the post-recovery write |
| `f_lost_after` | Local B of the first write is still outstanding at the pulse (`b_hs=0` at the pulse, `bvalid=0`) | First store already counted; `observer_eff=517/520` | Die 0 at 601, die 1 at 711 | Final effect 2/2 and bytes 128/128. One of those stores is the pre-reset store, which remains. Local B of the window is the post-recovery write (`b_hs=1/1` at the end) |

`f_wdt_after` was not re-run. Its phase 5 record is: the target effect is already 1, local B is still 0, recovery abandons the queued B, the peeked byte remains, and a new write brings the effect to 2.

## Effect counters

These quantities are separate. A row can match on one of them and differ on the others.

| Counter | Unit |
| --- | --- |
| `n_effect`, printed as `tgt_neffect` and as `F5_SUM effect` | Storing W beats on `oca_pair_mem`. `effect_en` arms it. Each W handshake that stores at least one byte increments it by 1. Abandon does not roll back `mem[]` or this counter |
| `m_wbeat_n`, printed as `wbeat` | W beats accepted at that die’s M port |
| `s_b_n`, printed as `b_hs` and as `F5_SPLIT local_b` | Local B handshakes. One handshake closes one write burst, whatever the burst length |
| `tgt_bytes`, printed as `F5_SPLIT bytes` | Bytes written into the byte array. At `SIZE=6` each beat is 64 bytes |
| T1 scoreboard “5 writes 3 reads” | Bursts completed each way on the one-bridge bench |
| T1 “9 at M ports” | M-port monitor total (6 writes + 3 reads on seed 1), a different total from the 8 scoreboard bursts |
| T1 attribute “8/9” | Attribute-check matches, a third counter |

Seed 1, early off, operations in order kind 0, 0, 2, 0, 2, 1. Kind 0 is a one-beat store, kind 1 is a four-beat store, kind 2 is a read. That is 4 write operations (3 single-beat and 1 four-beat), 7 storing W beats, 4 local B handshakes, and 2 reads. Expected and observed effect are 7 and 7 because both numbers count storing W beats. Bytes are 448 = 7 × 64. Local B is 4, which is the write-operation count, and it is a different total from 7.

Seed 2, early on, operations kind 1, 0, 0, 0, 0, 2. That is 5 write operations (1 four-beat and 4 single-beat), 8 storing W beats, 5 local B handshakes, and 1 read. Effect 8 and 8 are the W-beat totals. Bytes are 512 = 8 × 64. Local B is 5.

`f_reissue` in the phase 5 log is effect 2/2, wbeat 2/2, and 128 bytes each way, with the check line “byte image matches one store; the counter counts both writes.” Both counters move together, so the equality check holds. The second execution there is a second software store. The log marks `link_replay=absent`. An equality of `n_effect` and `m_wbeat` therefore accepts a second software store. It does not identify a repeated store of one address.

## Checker audit

The pair scoreboard is active on the HELD rows: the finish task fails the row when the counts disagree, and the reproduced rows reached those comparisons with `bad=0`. The comparisons are non-vacuous on the traffic that ran, because each completed row had at least one B and one storing W beat to count, and the histogram check compares the OKAY bin with the handshake count.

What the checkers do on the integrated path:

- An extra B with no open write increments `n_err_b` when `p4_mode` is 0, and increments `late_b` when `p4_mode` is 1. HELD rows use the `late_b` path and require it to stay 0.
- A B is matched by AXI ID to the oldest open write with that ID. A second OKAY with the same ID is indistinguishable on B alone. Read data compares the returned beat with the expected beat, so a swapped read payload is a data mismatch.
- A wrong B ID that matches no open write takes the same “no open write” branch as an extra B. The real ID stays open.
- A read whose RID is not the oldest outstanding read ID increments `n_err_mon`.
- After a compliant reset, an unmatched slot is dropped unless the offer is still on the pin. If `p4_mode` is set, `epoch_cyc` is in the past, and a B binds a slot whose AW was before the epoch and was not dropped, `old_resp_after` increments.
- The effect check compares storing W beats with accepted M-port W beats. It passes when both counts include a second software store.

DUT decisions on these runs use the pin values. The scoreboard pairs by AXI ID and per-ID order already on the pins. No identity field was added to a DUT port. `oca_pair_mem` has no testbench tag. The FDI checker’s peer-activation inputs are tied 0. The T1 scoreboard likewise pairs from the monitors. The phase 6 probes do not change that: they add a parallel sample into the scoreboard, and the continuous assigns from `O_AOU_RX_AXI_S_*` stay in place.

Controlled negative tests, all class `monitor_mutation`, `dut_path=not_driven`. FDI checker counts stayed 0. These logs are checker evidence. They are a separate class from DUT-path evidence. Details are in `simulation/results/oca_integration_final/negative_tests.csv`.

| Probe | Detection |
| --- | --- |
| `n_extra_b` | BID 3 with no open write, `p4_mode=0`: `n_err_b=2`. BID 4 with no open write, `p4_mode=1`: `late_b=1/1`. Sampled pins had `bvalid=0` and `bid=0` |
| `n_wrong_id` | Open write ID 1 stayed open. Injected BID 7 raised `late_b` on die 0. Injected RID 9 against expected RID 4 raised `n_err_mon` to 1. Pins showed valid=0 and id=0 |
| `n_extra_effect` | After one real storing beat each way, raw `n_effect` still equals `m_wbeat` (1/1, 64 bytes). Adding 1 to the compared effect on each die fails `p5_check_effect` |
| `n_stale` | AW at cycle 502, epoch 505, injected BID 5. `old_resp_after` became 1, `late_b` stayed 0, and the pin B handshake count stayed 0 |

Expected integrated failures stay in the RECORDED rows above (`f_viol_delay`, `f_viol_uni`) and in the phase 4 rows that withdraw a held offer (`b_keep_b`, `b_uni`, `r_keep`, `r_uni`). Those drive the integrated path and are labeled as contract observations. A `CAUGHT` line is a checker result on a substituted input.

The probes do not show address-level detection of a duplicate store, and they do not show a DUT that emitted an extra response. The stale probe shows that the epoch comparison counts a substituted B whose AW is before the epoch. A generation bit inside the DUT was not part of this probe. The component study’s finding stands for its own interface: that probe could not tell an injected old response from a new response of the same ID, and it had no generation bit.

## Integrated topology

Real RTL in the pair profile, from the AoU pin:

- Two `AOU_TOP` instances, `FDI_CONFIG=1` (64-byte / 512-bit datapath), one RDI protocol layer.
- `AOU_FDI_CHECKER`.

Models and bench components:

- Transport `oca_fdi_wire_v1`: in-order pipe, depth 16, latency 2. `pl_flit_cancel` and `pl_stallreq` are tied 0. No CRC, no replay buffer, no drop or duplicate except the profile’s discard rules. Those reset and discard rules are profile assumptions.
- Target `oca_pair_mem_v1`: byte memory, `BRESP` and `RRESP` hardwired OKAY, response latency 32. The effect counter is defined above. Abandon does not roll the array back.
- Directed tasks replace the T1 UVM agents. The L2 sequence text is present; the L2 UVM driver is not instantiated in the pair.
- Shared 1 ns core clock and 10 ns APB clock. No PHY and no CDC in this profile.

The one-bridge sanity configuration is a different integration: one `AOU_TOP` against the L1–L4 UVM remote and the AXI agents. Phase 6 reproduced that configuration for seed 1. It is evidence for one bridge plus those models. It is a separate configuration from the pair.

Absent from both tested configurations:

- CRC, replay, mainband retry, flit cancel, and `pl_stallreq`.
- L1, Disabled as a driven state, PM entry, and LinkDisable.
- A second vendor adapter, a PHY, and a CDC.
- UCIe r1.1 chapter 8 text, and AoU v0.7 / v0.8 specification text, in this workspace.
- `aou_id_mismatch_test`, the Arm BP063 bench, and VCS.
- Upstream issues #131, #132, #136, #146, and #127 were not in this profile’s windows and were not closed by these runs.
- A non-idempotent application target. The byte memory can show a second store only as another W beat or as the same bytes written again.

## Reset sequence that was executed

The compliant pair rows drive `pl_state` to the link-down encoding, pulse `AOU_SW_RESET` for one core cycle on both dies on that edge, then bring the wire back and activate again. On the reproduced rows the abandon cycle equals the pulse cycle (delta 0). At the pulse, `bvalid` and `rvalid` were 0, and no B or R handshake was counted during the pulse. `I_PRESETN` was not pulsed. `AOU_SW_RESET` and `I_RESETN` do not reset the wire model or the byte memory; the memory reset is `por_n`.

Integration guide 3.1.1 and the scoreboard’s citation of MAS 7.3.6 say a reset completes nothing with an error response. The scoreboard comment also allows an unchecked SLVERR on a read that was outstanding at `AOU_SW_RESET`. In the tested windows `n_reset_err` stayed 0, `REV_SLVERR` stayed 0, and no accepted `BRESP` or `RRESP` was SLVERR. The exemption was not entered. That disagreement stays unresolved.

Decision D18 stays open: who resets `AOU_CORE` after a link-down the IP did not request. This campaign injects `pl_state` and applies `AOU_SW_RESET` as the bench hook. The same-edge abandon is the rule the compliant rows were judged against. The 144-cycle and 34-cycle delays in `f_viol_delay` are outside that rule and stay RECORDED.

Required endpoint recovery, as exercised here, is the bench sequence: both agents see the software-reset edge, unmatched slots are dropped when the offer is off the pin, the wire returns to the reset encoding, and software issues a new operation after reactivation. A peer that keeps an old ID and accepts a late response without its own reset was not the endpoint under test. The 10 µs stale window in the T1 AXI monitor was not the mechanism used by the pair; the pair uses `epoch_cyc`.

## Watchdog

On `f_wdt_early` the watchdog is bit 16 of register `0x0028`, with `WRITE_EARLY_RESPONSE_WDT_CTL` at `0x80` programmed to `32'h40`. The sample, after 120 idle cycles and before recovery, is `int=1/1`, status bit 17 set, `b_hs=1/1`, `effect=0/0`. `INT_EARLY_WDT_ERR` follows status because the interrupt mask stays 0. The pending count tracks the remote M-port B, so the early local B does not clear it.

In that sampled window the watchdog raised the status bit. It did not add a local B, and it did not add a storing W beat: both counters are unchanged across the sample, and the abandon record shows `mgr_b=0` and `mem_b=0`. The final effect of 1 and the second local B belong to the write that software issues after recovery.

The same limit applies to `f_wdt_before`, where the sample itself is `b_hs=0` and `effect=0`. An outstanding write that has not executed at the sample can still execute later. The post-recovery writes in these logs are examples of a later execution. The watchdog result does not say that a write which is outstanding when the alarm fires is prevented from executing afterwards.

## Comparison with the earlier studies

The component study in `docs/study/oca_reference/03_boundary_review.md` is unchanged: 27 evaluations of 26 stimulus sequences, on the isolated early-response controller and watchdog, at this same AoU pin. Those runs did not instantiate `AOU_TOP`, the FDI, or activation. Where the pair now shows a local B before the remote store, that observation is on `AOU_TOP` with the feature programmed (`reg28` bit set, `0000c001`). The component result remains the evidence for same-ID early-versus-non-early ordering inside that controller, including a non-bufferable write holding a later early response. The pair did not repeat that same-ID hold. The component reset interface could not separate an injected old response from a new response of the same ID. The pair’s epoch check is a testbench comparison of AW time against `epoch_cyc`, demonstrated on a substituted B by `n_stale`. It does not add a generation bit to the DUT.

The V0.5 record in `docs/study/v05/07_systemc_integration.md` is unchanged and was not overwritten. It is this repository’s master, bridge, and flit model: local SLVERR, an attempt generation, a serial target, and a 16 ms LinkError residency. Those cells are evidence for that model. They are a separate body of evidence from `AOU_TOP`.

Differences that explain the gap between the three records:

- Configuration. The component probe drives the controller pins and uses 4 slots. Sanity uses one `AOU_TOP` and the L1–L4 remote with early response left at reset 0. The pair uses two `AOU_TOP` instances, programs early response only in named scenarios, and uses a 64-byte in-order wire.
- Implementation. `AOU_TOP` contains the early-response table, the watchdog, the credit and FIFO machinery, and the FDI bring-up controller. The component probe instantiates the controller and watchdog. V0.5 instantiates this repository’s SystemC models.
- Abstraction. The pair wire has no CRC, replay, cancel, or `pl_stallreq`. The pair target is an idempotent byte memory with OKAY hardwired. V0.5 has a different timeout policy and a different target. A result that holds for one of these does not transfer to the others without the configuration and the model being the same.

## What the tested scenarios support

Supported on the tested integrated scenarios, inside the limits in the matrix:

- One `AOU_TOP`, seed 1, carries the planned 8 transactions per direction as 5 writes and 3 reads each way, against the L1–L4 remote, with the scoreboard reporting 0 mismatches. The base-sequence default of 100 transactions was not this plan.
- With early response programmed, a local B handshake can occur before the remote storing W beat (`f_early1`, seed 2). With early response left off, the local B in `f_early0` occurs after that beat.
- On a same-edge `AOU_SW_RESET` after an early local B and before the remote store, the early OKAY remains, the old address stays unwritten, and a later software write after reactivation stores a byte.
- On a same-edge reset after the remote store, the stored byte remains.
- In the watchdog sample window, the alarm is set and the watchdog adds neither a B nor a storing beat.
- The pair scoreboard counts an extra B, a wrong B ID, a wrong R ID, a substituted stale B, and an effect count that no longer matches the W-beat count, when those inputs are substituted. The FDI checker stayed at 0 on those probes.

Conditional on the stated models:

- In-order wire behavior, including same-edge discard and the absence of replay.
- An idempotent OKAY byte target, so two software stores of the same bytes still match the byte image.
- The bench hook that injects `pl_state` and pulses `AOU_SW_RESET`, which is the D18 stand-in used here.
- The fairness assumptions printed by `F5_FAIR`.

Unsupported on this evidence:

- CRC, replay, flit cancel, `pl_stallreq`, L1, Disabled, PM entry, LinkDisable.
- Occupancy of the 32-deep outstanding limits and of the 44/600 RX FIFOs.
- An accepted SLVERR on software reset, and any use of the scoreboard’s SLVERR exemption.
- `I_PRESETN` as a separate reset.
- A DUT generation bit, and `aou_id_mismatch_test`.
- Single execution of a non-idempotent side effect.
- AoU conformance against v0.7 or v0.8 text, and a UCIe conformance statement. Those texts were not in the workspace, and the transport that ran is the wire model.
- A statement about commercial IP. The tested RTL is the pinned open `AOU_TOP` in the two configurations above.
- The upstream issues named above.

No tested row contradicted the compliant same-edge observations. The phase 1 sentence that sanity sends 100 transactions each way is the one claim the executed plan contradicts: the sanity class planned 8, and both the phase 2 log and the phase 6 rerun executed 5 writes and 3 reads each way. The phase 1 sentence that no integrated test had been run is the phase 1 record; phases 2–6 did run the scenarios named here, and that phase 1 document is left in place.

## Recommendation

Close the bounded study as the evidence record of these configurations. Further runs of the same two-bridge pipe, and further seeds of the same generator, do not supply the missing mechanisms.

The evidence that would have to be added before a broader claim could be closed:

1. A transport that includes CRC, replay or mainband retry, flit cancel, and `pl_stallreq`, with those inputs actually moving.
2. Driven L1, Disabled, PM entry, and LinkDisable, and a recorded answer to D18 that names who resets `AOU_CORE` when the IP did not request the link-down.
3. An outstanding read that completes at `AOU_SW_RESET`, so the SLVERR exemption is either entered or shown to be unreachable, plus a pulse of `I_PRESETN` if that domain stays in the claim.
4. Measurements of the 32-deep outstanding limits and of RX depths 44 and 600 on this FDI width.
5. A non-idempotent target, or an explicit restriction of every execution claim to idempotent byte stores.
6. The AoU specification text the bench says it implements, and the UCIe revision the FDI checks cite, before any conformance wording.
7. For a statement about commercial IP: that IP, its configuration, and its adapter, PHY, and reset sequence, tested as themselves.
