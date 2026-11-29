# Phase 5 fault campaign

This pass exercises the integrated pair under the fault and pressure mechanisms the selected profile actually implements. The pin is still `701208f6d66b265f5bfae185c542e22a4d449ed7`. The profile is `oca_aou_pair_1x512_sp64` (`FDI_CONFIG=1`, 64-byte beats, one RP). The transport is `oca_fdi_wire_v1`. The target is `oca_pair_mem_v1`. Topology: each die's S port drives `AOU_TOP`, the wire joins the two FDI ports, and each M port drives the paired memory. A die 0 store to `0x1000` executes in die 1 memory. A die 1 store to `0x8000` executes in die 0 memory. Both dies share the 1 ns core clock. There is no PHY and no CDC.

Pin samples in these logs are observations on that topology and that transport profile. They are not a transport-independent result, and they are not a UCIe r1.1 quotation. That text is not in the workspace.

Counts in `F5_SUM`, `F5_SPLIT`, `F5_SLVERR`, `F5_PINS`, `F5_WDT_SAMPLE`, `F5_FILL`, and `F5_FULL` are die 0 then die 1. `RST_*` bit pairs and `REV_EDGE` cycle pairs stay in the Phase 4 order, die 1 then die 0. `F5_POST` and the `now=` field of `F5_OCC` also print die 1 then die 0.

The compliant recovery is the same reset event: the manager and the memory abandon on the posedge that first observes `w_sw_reset`. Delayed abandonment and a reset of die 0 only are separate contract-violation experiments. The scoreboard's software-reset SLVERR exemption was not entered. No target response was forced to SLVERR.

Logs and tables are under `simulation/results/oca_integration_phase5/`. The per-scenario line is `fault_matrix.csv`. Checker counts stayed enabled. A predeclared check that failed would have stayed `DISCREPANCY`. None of the recorded rows did.

`HELD` means the compliant checks passed. `RECORDED` means a labeled contract violation reached its precondition and the shape checks for that violation held. Twenty-two deterministic rows are `HELD`. `f_viol_delay` and `f_viol_uni` are `RECORDED`. Both seeded sequences are `HELD`. No RTL or model change is proposed from these runs.

## Mechanisms and where they are injected

Three classes. A row in one class is not evidence for a mechanism in another class.

### Actual RTL, observed on the pins of this pair

| Mechanism | Where it is driven or observed | What this campaign uses it for |
| --- | --- | --- |
| Early response | `WRITE_EARLY_RESPONSE_RP0` at `0x0028`. Programmed word `32'h0000_8001` sets bit 0 (`early_bresp_en`) and bit 15 (`early_always_en`). `AWCACHE` stays 0, so eligibility comes from `early_always_en`. | Local B cycle versus the remote WLAST cycle |
| Watchdog | Bit 16 of the same register, threshold `WRITE_EARLY_RESPONSE_WDT_CTL` at `0x80` programmed to `32'h40`. Status bit 17 is W1C. `INT_EARLY_WDT_ERR` follows status because the INT mask bit stays 0. | Alarm while a transaction is outstanding and idle. The pending count tracks the remote M-port B handshake, so an early local B does not clear it |
| `AOU_SW_RESET` | `AOU_CON0` `0x0004` written `32'h0000_4010` | Same-edge recovery, and the delayed and unilateral experiments |
| `I_RESETN` | `recover_core` | Core reset while a B is held at the S port after the target write. `I_PRESETN` is not pulsed |
| Bring-up | The bridge's reaction to `pl_state` LinkReset, LinkError, Retrain, and Reset. Observed as `INT_FDI_LINK_DOWN`, `O_FDI_LINK_UP`, `AOU_INIT`, and the activation pins | Recovery sequences the profile can drive |
| Local B stability | S-port `BVALID`, `BID`, `BRESP` while the testbench holds `BREADY` low | The stall is the local agent. The stability is the DUT |

A read of `0x0028` with nothing outstanding returns `32'h0000_4000`. Bit 14 is `WRITE_RESP_DONE`. That bit is a status readback, not a programmed enable. With early response programmed, the same read returns `32'h0000_C001`.

`I_SW_LINKERROR_INJECT` stays tied 0. Driving it makes the wire fail the run, so it is unused. `INT_SI0_ID_MISMATCH` and `INT_MI0_ID_MISMATCH` are not the mechanism under test. The RTL outstanding depth of 32 and the RX FIFO depths 44 and 600 were not read. A full pipe in this profile is not that measurement.

No RTL CRC checker and no RTL replay buffer are exercised. The adapter never presents a bad CRC, a cancel, or a replayed beat.

### Modeled adapter behavior (`oca_fdi_wire_v1`)

These are rules of this profile. `LAT` is 2, inside the bench adapter's 1..6 range. That range is not a UCIe number. `pl_flit_cancel` and `pl_stallreq` are tied 0. The pipe depth is 16. One pipe per direction. Nothing in this model is dropped or duplicated except by the discard rules below. `AOU_SW_RESET` and `I_RESETN` do not reset the wire. The wire resets on power-on only.

| Command or stall | Injection | Pipe |
| --- | --- | --- |
| `hold_deliver` | Test stall. Accept, do not pop | Retained. This is not `pl_stallreq` |
| `force_trdy_low` | `pl_trdy` held low on both sides | Source bridge holds its beat |
| LinkReset (cmd 1, `pl_state` `4'h9`) | `fire_cmd` | Discarded on that cycle |
| LinkError (cmd 2, `4'hA`) | `fire_cmd` | Retained until ToReset |
| Retrain (cmd 3, `4'hB`) then exit (cmd 5) | `recover_retrain` | Retained, then the same beats resume |
| ToReset (cmd 4, `4'h0`) | End of the LinkError sequence | Discarded, including beats LinkError retained |
| Restart (cmd 6) | Bring-up | Pipe is not cleared again here |

L1, Disabled, PM entry, and LinkDisable are not driven.

### Synthetic interface injection

These are testbench and target-model actions. They are labeled as such in the scenario that uses them.

| Injection | Where | What it does |
| --- | --- | --- |
| `BREADY` or `RREADY` low | S-port agent | Local backpressure |
| `mem_w_stall_n` | `oca_pair_mem_v1` WREADY | Remote backpressure, 40 cycles in `f_bp_remote` |
| `hold_b` | Target B queue | Response delayed, then released or abandoned |
| Manager abandon and memory abandon | Integrator recovery | On the software-reset edge for the compliant runs. Later, or on one die, only in the two violation runs |
| `effect_en` / `n_effect` | Target model | Test-target contract. See below |
| Byte peek | `mem[]` | Idempotent image of a store |

The target `BRESP` and `RRESP` stay `2'b00`. This campaign does not force SLVERR, does not drop or duplicate a beat inside the DUT, and does not drive `pl_flit_cancel` or `pl_stallreq`.

### Test-target effect counter

`n_effect` increments by 1 on a W handshake that stores at least one byte. That increment is a contract of `oca_pair_mem_v1` for this campaign. It is not an AXI atomic, and it is not a DUT exactly-once property. Abandon does not clear the counter and does not roll back `mem[]`. `effect_en` is 1 for these runs. The idempotent observation is the byte image: byte 0 of address `A` is `A[7:0] ^ A[15:8] ^ beat ^ lane ^ 8'h5A`. Byte 0 of `0x1000` is `8'h4A`.

Every result below keeps three observations apart: the local B handshake, the target effect counter, and the observer's pair of cycles (`observer_b` is the local B cycle, `observer_eff` is the remote WLAST cycle). A local OKAY is not a target write. A target write is not knowledge that the local agent has completed.

### Blocked requirements

These stay blocked. The supported tests above do not stand in for them. `coverage_gaps.csv` is the same list.

| Item | Status | Why it stays blocked |
| --- | --- | --- |
| CRC detection and retry | Blocked | `oca_fdi_wire_v1` has no CRC checker |
| Replay, replay-without-duplicate-effect, link replay versus master reissue | Blocked | No replay buffer. A discarded beat is not replayed. A second software store is a new write |
| Flit-cancel lifecycle | Blocked | `pl_flit_cancel` is tied 0. `sideband_nz` is 0 in every log |
| `pl_stallreq` | Blocked | Tied 0. `pl_trdy` low is a different stall |
| Scoreboard SLVERR exemption | Unresolved | No accepted `BRESP` or `RRESP` was SLVERR. It was not forced, and a forced SLVERR would be a target-model response rather than a reset-generated DUT response |
| L1, Disabled, PM, LinkDisable | Blocked | Not driven |
| RTL outstanding 32, RX FIFO 44 and 600 | Not measured | The wall reached here is the profile pipe depth of 16 |

`F5_ABSENT crc=1 replay=1 flit_cancel=1 stallreq=1` is printed in every log as that inventory, not as a test of those mechanisms.

## Fault matrix

Fairness assumption, printed as `F5_FAIR` in every log: ready returns, the link is Active, a compliant reset abandons both agents on the software-reset edge, and the wait bound is 20000 core cycles. A ready that stays low is a stall. It is not a progress proof. Under that assumption every `complete` and `delay` row reached `progress=held`. `f_viol_uni` is `progress=fail` because die 1 is left unreset on purpose.

`late` is 0/0 on every row. `slverr_b` and `slverr_r` are 0/0 on every row. `sideband_nz` is 0 on every row. `int_wdt` and `int_early` are 0/0 at the end of every row, including the watchdog rows, because the same-edge recovery clears the sticky status. The watchdog section records the sample taken before that recovery.

| Scenario | Verdict | Injection | Local B | Effect | Old B / new B |
| --- | --- | --- | --- | --- | --- |
| `f_early0` | HELD | Early off. One single-beat store each way | 1/1 | 1/1 | 0/0 / 0/0 |
| `f_early1` | HELD | Early on. One single-beat store each way | 1/1 | 1/1 | 0/0 / 0/0 |
| `f_multi` | HELD | Early off. One 4-beat store each way | 1/1 | 4/4 | 0/0 / 0/0 |
| `f_ids` | HELD | Die 0 IDs 7, 7, 1, 3 with `BREADY` held, then die 1 ID 2 | 4/1 | 1/4 | 0/0 / 0/0 |
| `f_reissue` | HELD | Two software stores of the same address and the same bytes | 2/2 | 2/2 | 0/0 / 0/0 |
| `f_buf_near` | HELD | One store, pipe near empty | 1/1 | 1/1 | 0/0 / 0/0 |
| `f_buf_full` | HELD | `hold_deliver` until pipe occupancy is 16 | 3/3 | 3/3 | 0/0 / 0/0 |
| `f_bp_local` | HELD | `BREADY` low for 40 cycles after B is offered | 1/1 | 1/1 | 0/0 / 0/0 |
| `f_bp_remote` | HELD | Target `WREADY` low for 40 cycles | 1/1 | 1/1 | 0/0 / 0/0 |
| `f_bp_trdy` | HELD | `pl_trdy` low for 40 cycles | 1/1 | 1/1 | 0/0 / 0/0 |
| `f_delay_ret` | HELD | Target B held after the effect, then released | 1/1 | 1/1 | 0/0 / 0/0 |
| `f_lost_before` | HELD | Pipe held before remote AW. Same-edge LinkReset | 1/1 | 1/1 | 0/0 / 1/1 |
| `f_lost_after` | HELD | Effect done, local B not accepted. Same-edge | 1/1 | 2/2 | 0/0 / 1/1 |
| `f_early_before` | HELD | Early B accepted, effect still 0, `pl_trdy` low. Same-edge | 2/2 | 1/1 | 0/0 / 1/1 |
| `f_early_after` | HELD | Early B and effect both done. Same-edge, then a software reissue of the same address | 2/2 | 2/2 | 0/0 / 1/1 |
| `f_mid` | HELD | One beat of a 4-beat burst, no WLAST. Same-edge | 1/1 | 1/1 | 0/0 / 1/1 |
| `f_retrain` | HELD | Pipe held, Retrain retains, exit resumes | 1/1 | 1/1 | 1/1 / 0/0 |
| `f_linkerror` | HELD | Pipe held before remote AW. LinkError, then ToReset. Same-edge | 1/1 | 1/1 | 0/0 / 1/1 |
| `f_core` | HELD | B held at the S port after the effect. `I_RESETN` | 1/1 | 2/2 | 0/0 / 1/1 |
| `f_wdt_before` | HELD | Watchdog with `pl_trdy` low, before any effect. Same-edge | 1/1 | 1/1 | 0/0 / 1/1 |
| `f_wdt_after` | HELD | Watchdog after the effect, B still queued. Same-edge | 1/1 | 2/2 | 0/0 / 1/1 |
| `f_wdt_early` | HELD | Watchdog after the early B, effect still 0. Same-edge | 2/2 | 1/1 | 0/0 / 1/1 |
| `f_viol_delay` | RECORDED | Same stimulus as `f_lost_after`. Abandon after both APB writes | 1/1 | 2/2 | 0/0 / 1/1 |
| `f_viol_uni` | RECORDED | Both targets holding B. Same-edge on die 0 only | 0/0 | 1/1 | 0/0 / 0/0 |

On a reset row, `effect` is the final counter. It includes a write that had already landed and the post-recovery write. `old_b` is a B, after the epoch, that the scoreboard still bound to a pre-epoch entry. `new_b` is a B bound to a post-epoch entry. `f_retrain` is the one compliant row with `old_b=1`: the retained beat completes the original transaction, and there is no second transaction.

## Early response, ordering, and the two target contracts

`f_early0` read back `32'h0000_4000`. `observer_b` is 561/564 and `observer_eff` is 517/520, so the local B is after the remote WLAST. Effect is 1/1, one OKAY B, 64 bytes each side.

`f_early1` read back `32'h0000_C001`. `observer_b` is 504/507 and `observer_eff` is 517/520, so the local B is before the remote WLAST. Effect is still 1/1. The early OKAY and the target write are different events. The byte image matches the store on the later read.

`f_multi` issues `AWLEN=3`. One local B per die, four target effects per die, 256 bytes. The effect count is one per stored beat of that one burst.

`f_ids` accepts die 0 writes as ID 7, ID 7, ID 1, ID 3, with `BREADY` low until all four are outstanding, then releases. The B handshakes on die 0 are ID 7 at cycle 561, ID 7 at 595, ID 1 at 629, ID 3 at 663, each `BRESP` 0. The two ID-7 local completions are in accept order, and so are their remote WLAST cycles. Die 1 then completes one ID-2 write. Final local B is 4/1 and effect is 1/4: die 0 issued four writes, which execute in die 1 memory, and die 1 issued one. The reads match. The same-ID order is the guarantee this row checks. The observed order among IDs 7, 1, and 3 is the order after a single `BREADY` release.

`f_reissue` stores the same bytes twice. Local B is 2/2, effect is 2/2, and the byte counter is 128/128, so both the effect counter and the byte counter count both writes. The peeked image is still one store (`8'h4A` at `0x1000`, `8'hDA` at `0x8000`). The log line is `F5_RETRY kind=software_reissue link_replay=absent`. That second execution is a new software write. There is no link replay in this profile to compare it with, and the bridge was not observed to reissue an AW on its own.

## Buffers and backpressure

`f_buf_near` finishes one store with `F5_OCC max=1`. Steady occupancy of 1 is the in-flight beat. It is not a measurement that the pipe was empty.

`f_buf_full` holds delivery and issues single-beat writes, alternating dies, at a 64-byte stride. Occupancy is 7/7 after the first pair, 13/13 after the second, and 16/16 after the third. The wall is the profile pipe depth. Three AXI writes per direction filled it because one AXI beat expands into several LP beats. After the hold is released, local B is 3/3, effect is 3/3, and the byte count is 192/192. Each accepted W beat produced one effect. `late` is 0. This occupancy is the adapter pipe. It is not a measurement that 32 RTL outstanding slots, or the 44/600 RX FIFOs, were full. AW and W were still accepted at the depth of 16, so the wall that was reached is the pipe, not a refused AXI handshake.

`f_bp_local` holds `BREADY` low. Both B offers stay up for 40 cycles with the sampled `BID` and `BRESP` unchanged, then one handshake each. Effect is 1/1. `observer_b` is 605/605, after `observer_eff` 517/520.

`f_bp_remote` stalls target `WREADY` for 40 cycles. One effect and one local B follow the stall.

`f_bp_trdy` holds `pl_trdy` low for 40 cycles. The row requires a blocked presentation on the wire and then one effect and one local B. `pl_stallreq` stays 0. The stall is `force_trdy_low` on the adapter model.

`f_delay_ret` holds the target B after the effect. The precondition is effect 1/1, the B still queued, and no local B yet. Releasing the hold produces one local B. The response was delayed and then returned. It was not lost.

## Faults before and after the target effect

Same-edge rows use `arm_edge` on both dies and `recover_link` with the early-reprogram argument 0. Phase 5 restores `0x0028` from its own programmed word when that word is nonzero. `F5_SUM` `delta` is 0/0 on every same-edge row that pulsed both dies.

`f_lost_before`. `hold_deliver` until both pipes are occupied, both remote AW counts are 0, and both effects are 0. LinkReset discards the pipe: `WIRE discard` reports 8 beats on each side at cycle 508, cmd 1. The old addresses stay `8'h00`. The post-recovery write is the one effect and the one local B. `old_b=0`, `new_b=1`. The beat that was still in the pipe did not execute, and it did not complete the old transaction after the new ID was used.

`f_lost_after`. The effect is already 1 and the local B has not been accepted. Same-edge abandon drops the queued response. The peeked byte remains `8'h4A` / `8'hDA`. The post-recovery write brings the effect to 2 and the byte count to 128. Local B for the whole run is 1, which is the new write. `old_b=0`, `new_b=1`. The first effect is kept. The abandoned response does not complete either transaction.

`f_early_before`. Early response is on and `pl_trdy` is held low. The local B is accepted (`observer_b` 504/507) while `observer_eff` stays unset and the effect is 0. Same-edge recovery. The old addresses stay `8'h00`. The post-recovery write is a different address. Final local B is 2 and effect is 1. The early OKAY was accepted and was not undone. It did not produce the remote write. `old_b=0`, `new_b=1`, so the old early completion is not what completes the new transaction.

`f_early_after`. The precondition is an early local B before the remote WLAST (`observer_b` 504/507, `observer_eff` 517/520) with effect already 1. Same-edge recovery, then a software store of the same address. Final local B is 2, effect is 2, byte count 128. The log line is `F5_RETRY kind=software_reissue_after_reset link_replay=absent`. The second effect is that new store. The profile has no replay that could have produced it.

`f_mid`. One beat of a 4-beat burst is accepted locally, `WLAST` is still 0, and the effect is 0. Same-edge LinkReset discards 1 beat. The old addresses stay `8'h00`. The post-recovery single-beat write is the one effect and the one local B.

`f_linkerror`. The same pre-target pipe hold as `f_lost_before`. LinkError keeps the beats. ToReset then discards 9 beats on each side at cycle 735, cmd 4. The discard is the ToReset rule of this profile, not a discard on the error command itself. Effect of the abandoned write stays 0. The post-recovery write is the one effect. `old_b=0`, `new_b=1`.

`f_retrain`. The pipe is occupied and the effect is 0. Retrain keeps it: occupancy at the command is 7/7, 9/9 while retained, 14/14 at the exit. Those extra beats are further accepts into a pipe whose delivery is stopped, then resumed. The original write then completes once: effect 1, local B 1, `old_b=1`, `new_b=0`. The log line is `F5_RETRY kind=profile_pipe_retain link_replay=absent`. One delivery of the retained beats is the profile rule. It is not a replay and it is not a second target effect.

`f_core`. The target has written (effect 1) and B is offered at the S port with `BREADY` low. `recover_core` pulses `I_RESETN` and abandons while that reset is low. This is a core-reset sequence, not the software-reset same-edge baseline. The held B is withdrawn. The peeked bytes remain. The post-recovery write brings the effect to 2. Local B for the run is 1, the new write. `old_b=0`, `new_b=1`.

## Watchdog

The threshold is `32'h40`. The sample is 120 core cycles with no AW and no completing M-port B. The watchdog sets `INT_EARLY_WDT_ERR` and status bit 17. During the sample the local B count and the effect counter stay at the values named below. The watchdog does not create a B and does not store a byte. The same-edge recovery that follows clears the sticky status, which is why the final `int_wdt` column is 0/0.

`f_wdt_before`. Early response is off, watchdog is on, `pl_trdy` is low. The local W has been accepted, local B is 0, effect is 0. The sample is `int=1/1 status17=1/1 b_hs=0/0 effect=0/0`. After recovery the old addresses stay `8'h00` and the new write is one effect and one local B.

`f_wdt_after`. The effect is already 1 and the local B is 0, with the target still holding B. The sample is `int=1/1 status17=1/1 b_hs=0/0 effect=1/1`. Recovery abandons the queued B. The peeked byte remains `8'h4A`. The new write brings the effect to 2. Local B is 1, the new write. `old_b=0`, `new_b=1`.

`f_wdt_early`. Early response and the watchdog are both on, `pl_trdy` is low. The local B is already 1 and the effect is 0. The sample is `int=1/1 status17=1/1 b_hs=1/1 effect=0/0`: the interrupt rises without a further B and without an effect. The address `0x1000` stays `8'h00`. The new write brings local B to 2 and effect to 1. The early OKAY that was already accepted is left accepted. It is not evidence that the remote write occurred.

## The two contract violations

`f_viol_delay` uses the `f_lost_after` stimulus and abandons only after both APB writes have returned. `F5_SUM` `delta` is 144/34: die 0's abandon is 144 core cycles after its pulse, die 1's is 34. That interval is the same one Phase 4 recorded, and it is outside both documented contracts. The row is `contract=violates` and `RECORDED`. After the late abandon the new write does complete: `old_b=0`, `new_b=1`, effect 2, `late=0`, checker 0. Completion of the new write does not make the delayed abandon compliant.

`f_viol_uni` holds B on both targets after both effects, then takes the same-edge path on die 0 only. `REV_EDGE`, in die-1/die-0 order, is `cyc=0/601 pulse=0/601 delta=0/0`: die 0's delta is 0, die 1 has no pulse. The post-recovery write does not finish inside the 20000-cycle bound. Local B stays 0, `old_b` and `new_b` stay 0, and the effect stays 1/1, which is the value marked before the one-sided reset. The first checker event is `MISCOP` on die 1 at cycle 932. The final checker count is 0/10040. Die 0's checker stays 0. `sideband_nz` is 0 and both SLVERR bins are 0. The row records bounded non-progress of a one-sided reset. It does not record a permanent deadlock, and the checker count is not waived.

## Seeded sequences

Random runs started only after every deterministic verdict was `HELD` or `RECORDED`. Each sequence has length 6. That length is the number of operations drawn for that seed. It is not a statistical reliability estimate. `seeds.csv` records the seeds. `random_summary.csv` records the outcomes. `minimized_failures.txt` records that neither seed had a failing prefix, so there was no shorter failing sequence to keep.

The generator is deterministic from the seed. Kind 0 is a single-beat store, kind 1 is a four-beat store, kind 2 is a read, and a read of a slot that has not been written is replaced by a single-beat store. Both dies take the operation. `BREADY` is held low for `stall` cycles (0 through 4) before the operation. Addresses are `0x1000 + slot*0x400` and `0x8000 + slot*0x400`.

Seed 1, early off, operations `0,0,2,0,2,1`. Four writes: three single-beat and one four-beat. Effect 7/7, local B 4/4, `late` 0, checker 0. `HELD`.

Seed 2, early on (`32'h0000_8001`), operations `1,0,0,0,0,2`. Five writes: one four-beat and four single-beat, then a read. Effect 8/8, local B 5/5, `late` 0, checker 0. `HELD`.

## Coverage gaps

`coverage_gaps.csv` is the list. CRC detection, replay and retry, flit cancel, and `pl_stallreq` are blocked because the adapter does not implement them. The SLVERR scoreboard exemption is unresolved and was not forced. L1, Disabled, PM entry, and LinkDisable were not driven. The RTL outstanding depth and the RX FIFO depths were not measured. A seeded operation count is not a reliability estimate.

## Reproduction

From the repository root, with the AOU checkout at the pin above:

```text
python3.12 simulation/experiments/oca_phase5_fault.py --jobs 8
```

One scenario, after that build:

```text
simulation/results/oca_integration_phase5/obj/Vtb_aou_pair +scn=f_early0
```

The two seeds:

```text
simulation/results/oca_integration_phase5/obj/Vtb_aou_pair +scn=f_random +p5_seed=1 +p5_n=6 +p5_cut=6
simulation/results/oca_integration_phase5/obj/Vtb_aou_pair +scn=f_random +p5_seed=2 +p5_n=6 +p5_cut=6 +p5_early
```

The same commands are in `simulation/results/oca_integration_phase5/reproduce.txt`.
