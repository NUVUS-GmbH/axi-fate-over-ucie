# Phase 4 review

This pass closes the evidence gaps in `04_reset_recovery.md`. The Phase 4 logs and `simulation/results/oca_integration_phase4/reset_summary.csv` are unchanged. New logs are `simulation/results/oca_integration_phase4_review/logs/`. The per-scenario line is `review_summary.csv`. The pin is still `701208f6d66b265f5bfae185c542e22a4d449ed7`. Checkers stayed enabled. No checker was waived and no expected response was forced in order to record a pass.

`early1`, `gap`, and `bp_b` were rerun on this binary into `sanity_early1.log`, `sanity_gap.log`, and `sanity_bp_b.log`. Each printed `PAIR PASS`. Those files do not replace the Phase 3 logs.

Counts written as a pair are die 0 then die 1, except a pin vector such as `bvalid=10`, which is die 1 then die 0 in the bit order used by the existing `RST_*` lines.

## Claim matrix

| Conclusion | Status | Where it is shown |
| --- | --- | --- |
| Attached-agent abandon on the posedge that first observes `w_sw_reset` is the same reset event required by integration guide 3.1.1 and implemented by D19 | Demonstrated | `r_edge`, `r_ar`, `r_rheld`, `r_rpart`: `REV_EDGE` delta 0 |
| The 144-cycle manager abandon is this pair bench waiting for both APB writes. The interval is outside both documented contracts, so `r_delay` is not contract-compliant | Demonstrated | `r_delay`: abandon 144 cycles after die 0's pulse, `REV_GAP` all zero, manager discard at the later pulse |
| Outstanding read with AR accepted and no R yet, R held with `RREADY` low, and a multi-beat read partly accepted, each reached on the pins; the unfinished response was withdrawn or flushed and was not delivered after reset | Demonstrated | `r_ar`, `r_rheld`, `r_rpart` |
| The scoreboard's software-reset SLVERR exemption | Unresolved | `REV_SLVERR` is 0/0 in every review log. No accepted beat had `RRESP` or `BRESP` `2'b10` |
| `lp_valid` and the LP ready/valid pair on the reset edge itself, under the sampling convention below | Demonstrated | `REV_FDI` on every review pulse |
| A beat discarded or retained inside the pipe | Conditional | `WIRE discard` lines are `oca_fdi_wire_v1`. UCIe r1.1 is not in this workspace |
| S-port `VALID` already low at the reset edge, no handshake of the old response, bring-up and activation pins | Demonstrated | `RST_PULSE`, `REV_FATE`, `RST_ACT`. These do not use the pipe rule |
| An old response withdrawn at reset, as distinct from a new response after the same ID is reused | Demonstrated | `r_edge` and `r_delay`: `old_b=0`, `new_b=1`, one later OKAY |
| `r_keep`: M-port `BVALID` high and `BREADY` low, with no B handshake, while a new source write is accepted and no new destination AW appears. Clearing that offer leaves the bounded retry unfinished | Demonstrated as bounded non-progress | `r_keep`. Permanent deadlock is not claimed |
| `r_uni`: first checker event is `MISCOP` on the unreset die. Resetting only that die afterwards still does not reach ENABLED, and the bounded write still gets no B | Demonstrated as bounded non-progress | `r_uni`. The final count 10051 is not the diagnosis |
| `a_early`: local OKAY accepted, then reset before the remote write, and that write's target bytes stayed 0 | Demonstrated for this scenario | `a_early.log`. It is not an AXI-violation finding and it is not a guarantee about every interrupted early-acknowledged write |

`02_evidence_matrix.csv` has `phase4r_status` and `phase4r_note` on every row. The Phase 4 columns are unchanged.

## 1. Same edge and the 144-cycle delay

Integration guide 3.1.1 requires the integrator either to reset the attached AXI agents together with `AOU_CORE` — the same reset event — or to give them a recovery that abandons outstanding transactions, withdraws what they present, and ignores a late response. The alternative recovery has no cycle offset. D19 is a testbench decision. It puts the bench agents on `axi_port_rst_n` and flushes with `bus_reset=1` once the core reset is sampled. D19 is how this project's bench implements the guide. It is not a second protocol requirement, and it does not name a 144-cycle offset.

The same-edge runs assert the manager abandon, and the memory abandon when that mask is on, on the posedge where `w_sw_reset` is first observed. `REV_EDGE` for `r_edge` is `cyc=541/431 pulse=541/431 delta=0/0`. `RST_ABANDON` reports `after_pulse=0` and `mgr_b=1/1`. The held B (ID 7, `BRESP` `00`, `BVALID` held with `BREADY` low for four cycles, both targets already written) is `bvalid=00` on that edge, with `pulse_hs=0`. `REV_FATE` records last location `s_port`, action `withdrawn`, `delivered=0`. The later write that reuses ID 7 completes: `old_b=0`, `new_b=1`, one OKAY B per die. That OKAY is the new write.

`r_delay` uses the same stimulus and the same LinkReset sequence, and it abandons only after both APB writes have returned. Die 0's pulse is cycle 431 and the abandon is cycle 575, 144 core cycles later. Die 1's pulse is cycle 541, so its wait is 34 cycles. `REV_GAP` is zero for AW, W, AR, B, and R handshakes and for new B and R offers, and the log has no `REV_IV` line. `BVALID` is already 0 at the pulse, so the DUT has withdrawn the offer before the testbench abandon. The testbench manager entry is still there until cycle 575, which is when `mgr_b` is counted. Through that interval the attached agent has not abandoned the outstanding entry, so a late response would still have been matched. The interval therefore satisfies neither the same-event requirement nor the alternative recovery. `r_delay` is recorded separately and is not called contract-compliant. After the abandon, the new ID-7 write completes in the same way as `r_edge`.

## 2. Outstanding reads

All three reads use the S port and the target model. None is injected at a response controller. The same-edge reset abandons the manager and the target, which is alternative 1 for these runs. The target model's `RRESP` is hardwired `2'b00`. It was not changed.

`r_ar`. A completed write is followed by a read with the target holding R in its queue. The precondition line is `REV_AR ar=1/1 rq=1/1 rvalid=00`: both ARs accepted, both target queues holding one read, `RVALID` low, and no R beat accepted. At the pulse `rvalid=00`, `r_hs=0`. `REV_FATE` says last location `target_queue`, action `flushed`, `mem_r=1`, `mgr_r=1`, `seq_r_hs=0`. The post-reset read completes as one OKAY. The old read's response does not arrive.

`r_rheld`. Before the sequence, `RVALID` is 1, `RREADY` is 0, `RID` is 5, `RRESP` is `00`, `RLAST` is 1, stable for four cycles, and no beat has been accepted. On the reset edge `rvalid=00` and `rready=00`, with `r_hs=0`. The RID, RRESP, and RLAST sampled on that edge are 0 while `RVALID` is low, so they are not the held response. The held response's last location is the S port and the action is `withdrawn`. The manager discards one R entry. The target discard is 0 because the beat had already left the target. `seq_r_hs=0`. The new read is one OKAY.

`r_rpart`. A four-beat read accepts 2 beats on die 0 and 1 beat on die 1, with `RLAST` count still 0. The next beat is then held with `RREADY` low, `RID` 6, `RRESP` `00`, and `RLAST` 0 for four cycles. `REV_RPART` records those counts. On the reset edge `rvalid=00`, `rready=00`, `r_hs=0`. The remainder is withdrawn from the S port. The manager discards one R entry. The histogram is three OKAY R beats on die 0 and two on die 1, which is the beats accepted before reset plus the one new read. No further beat of the old burst is accepted. The SLVERR bin is 0.

`REV_SLVERR b=0/0 r=0/0` in every review scenario, and every `RST_RESP` histogram in these logs has zeros in the EXOKAY, SLVERR, and DECERR columns. The exemption in `aou_scoreboard.svh` skips a read beat only when the transaction is marked outstanding at `AOU_SW_RESET` and that beat's `RRESP` is SLVERR. No accepted beat in these runs had that response, so the exemption was not exercised. What remains unresolved is whether any reset window on this DUT, other than the ones produced here, drives SLVERR for an outstanding read. This pair bench does not implement the exemption and did not force the memory or the DUT to drive it. Guide 3.1.1 says nothing is completed with an error response. These runs are consistent with that sentence. They do not prove that no window can emit SLVERR.

## 3. Sampling the reset edge

Cycle N is the posedge on which the monitor observes the pin. The reset edge is the first posedge on which `w_sw_reset` is already 1. The DUT sets that signal by nonblocking assignment, so the monitor sees it on the following posedge. The pre-edge values are the levels from the previous posedge. The edge values are the levels on the pulse cycle. The post-edge values are the levels on the next posedge. An LP transfer counts as accepted in a sample when `lp_valid`, `lp_irdy`, and `pl_trdy` are all 1 in that sample. `pl_valid` is the wire model driving into the DUT. This model has no separate DUT-ready for that direction, so `pl_valid` is reported and is not scored as an accepted transfer.

On the software-reset edge of `r_edge`, `r_delay`, `r_ar`, `r_rheld`, `r_rpart`, `r_keep`, and die 0 of `r_uni`, `pl_state` stays `4'h9` (LinkReset) across pre, edge, and post, and the accepted bit is 0 in all three samples. Where `lp_valid` is 1 on the pre-edge, it is 0 on the edge and on the post-edge. Die 0 of `r_edge` is the clear case: pre `lpv=1 irdy=1 trdy=0 plv=0 acc=0`, edge `lpv=0 acc=0`, post `lpv=0 acc=0`, edge cycle 431. The pre-edge `lp_valid` is whatever the DUT was driving one cycle before the pulse. The sample does not identify it as the AXI write.

The later die-1 pulse in the `r_uni` probe is a different point. The link is already Active (`st=1`). The pre-edge sample accepts an LP transfer (`acc=1`). The edge and post samples have `lp_valid=0` and `acc=0`.

## 4. Transport rules and pin evidence

`oca_fdi_wire_v1` discards the pipe on LinkReset and on ToReset, and it keeps the pipe across LinkError until ToReset. Those are profile rules. They were not checked against a UCIe r1.1 text, because that text is not in the workspace. `AOU_SW_RESET` and `I_RESETN` do not reset the wire. The wire's only reset is power-on.

Conclusions that depend on those rules are the ones that say where a beat inside the pipe went: the `WIRE discard` counts, the head word printed with them, and the Phase 4 observation that LinkError kept occupancy until ToReset. The head word is the model's stored beat, not a decoded UCIe header.

Conclusions taken from pins, which do not need those rules, are: `BVALID` or `RVALID` low at the pulse with no handshake; `old_b=0` and `seq_r_hs=0` for the old response; `fdi_fsm`, `O_FDI_LINK_UP`, and `AOU_INIT`; the checker event; and the target-byte peeks. The byte peeks are `oca_pair_mem_v1`. They record that a write which had already landed stayed landed. They are not a DUT rollback.

## 5. Where each old response went

`r_edge` and `r_delay`. Last location of the ID-7 B is the S port. It was withdrawn: `BVALID` is 0 at the pulse and the pulse handshake count is 0. The manager flushes its entry (on the pulse for `r_edge`, 144 cycles later for `r_delay`). The target discard at that moment is 0 because the beat had already been offered. `delivered=0`. The B accepted after recovery binds the post-reset write. It is not the old response arriving after the ID is reused.

`r_ar`. Last location is the target R queue. Both the target and the manager flush it on the same edge. `seq_r_hs=0`.

`r_rheld` and `r_rpart`. Last location is the S port. The offer is withdrawn by the pulse. The beats already accepted in `r_rpart` stay accepted; they are the OKAY beats counted before the new read. The unaccepted remainder is not delivered.

`r_keep`. At the reset the B is in the target queue and the target is deliberately not abandoned. `REV_FATE` says `retained`, `mem_b=0`, `mgr_b=1`. The manager entry is flushed. The response beat is not. The `mem_b=1/1` in the final `RST_SUM` is the later probe, which abandons the target after the failure has been recorded.

`r_uni`. Die 0's target and manager both flush the B on the same edge. Die 1's B stays in the target queue (`retained`, `mem_b=0`, `mgr_b=0`). After that hold is released, die 1's M-port B handshake count goes from 0 to 1, and no S-port B is observed (`b_delta=0`, histogram all zeros). The last observed location of that beat is the M-port handshake on the die that was not reset. The log does not print that beat's `BRESP` on its own line. The target model drives `BRESP` OKAY.

## 6. The two contract breaks

`r_keep` leaves both targets holding B and resets both bridges. The checker count stays 0/0, so the failure is not a checker event. After reactivation the targets present B. At that point `m_bvalid=11`, `m_bready=00`, `mb_hs=0/0`, `m_awvalid=00`, and `lp_valid` and `pl_trdy` are both high. A new write is then accepted at each source (`s_aw` goes from 1/1 to 2/2; there is no AW or W timeout) and no new destination AW appears (`m_aw` stays 1/1). No local B arrives within the 4000-cycle bound.

The probe then abandons only the targets. `m_bvalid` falls to 00 and `mb_hs` stays 0, so the offer is withdrawn without ever being accepted. A second source write is accepted (`s_aw` 3/3). `m_aw` stays 1/1 and the local B still does not arrive. The unaccepted target offer is the handshake that is stuck during the first failure. Removing it does not let the bounded retry finish, so that offer is not a sufficient cause of the continued non-progress. The run shows bounded non-progress. It does not show a permanent deadlock.

`r_uni` resets and abandons only die 0. The wire still takes both PL sides to LinkReset, because this model has one pipe. That is a limit of `oca_fdi_wire_v1`, and it is separate from the checker event. The first checker event is on die 1 at cycle 592, the first cycle the count is nonzero:

`code=1 name=MISCOP vec=0002 dir=0 cnt=1`

Direction 0 is the checker's outbound LP side, the side driven by the die under observation. The vector bit is the `MISCOP` class (reserved or undefined miscellaneous opcode). In that sample an LP transfer is accepted (`lp_valid`, `lp_irdy`, and `pl_trdy` all 1), `pl_valid` is 1, the bring-up state is Active, and both activation state pins are 0. The later `RST_SUM` count is `chk=0/10051` (die 0 / die 1). The diagnosis uses the first event.

Activation then stops with die 0 `AOU_INIT=0x601` (`ACTIVATE_START` and both completion bits) and die 1 `AOU_INIT=0x101` (`ACTIVATE_START` and `INT_ACTIVATE_START`). Neither enable pin rises. The bounded post accepts a new source AW (`s_aw` 2/2) and produces no local B and no new destination AW.

The probe resets and reprograms only die 1, at cycle 40791, and does not reset die 0 again. Reactivation reports an ENABLED timeout on die 0 with `AOU_INIT=0x401` (`ACTIVATE_START` and `MST_TR_COMPLETE`) and an `INT_ACTIVATE_START` timeout on die 1. The following read is die 0 `0x401` and die 1 `0x508` (`ACTIVATE_STATE_DISABLED`, `INT_ACTIVATE_START`, and `MST_TR_COMPLETE`). The enable pins stay 0. The bounded write that follows is accepted at the source (`s_aw` increases by 1/1) and gets no B. `m_aw` stays 1/1. Recovering the omitted die does not restore this run. The result is bounded non-progress.

## 7. Early response

`a_early.log` is the Phase 4 run, left as it was. The local B of the write to `0x1000` / `0x8000` was accepted at cycle 424. At that point the remote WLAST count was 0, the effect slot was unset, and the target byte count was 0. Reset ran before that remote write. The peek of those addresses after the run is `00`. The 64 bytes present at the end are the later write to `0x1400` / `0x8400`. The histogram's two OKAY B responses are the early response and that later write.

This scenario records that one early OKAY had already been accepted, that the reset came before the remote write, and that the target of that write stayed unchanged. It does not, by itself, establish an AXI violation. It also does not establish that every early-acknowledged write interrupted by reset has no effect.
