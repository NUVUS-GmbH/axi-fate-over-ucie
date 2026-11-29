# Phase 4 — reset and recovery

Phase 4 uses the Phase 3 pair: two `AOU_TOP` instances, pin `701208f6d66b265f5bfae185c542e22a4d449ed7`, profile `oca_aou_pair_1x512_sp64`, transport `oca_fdi_wire_v1`, target `oca_pair_mem_v1`. Logs are `simulation/results/oca_integration_phase4/logs/`. The summary is `reset_summary.csv`. A `RECORDED` row is an observation of the sequence that was run. It is not UCIe conformance, not an AoU-specification result, and not evidence of CRC, replay, or mainband retry. This transport has none of those.

The Phase 3 monitor used for these runs counts response codes from accepted `BRESP` and `RRESP`, counts a held `VALID` as one offer, and ties an early local B to the remote WLAST of the same accepted write. That evidence is in `03_topology_and_transport.md`. The cycles cited there were reproduced on this build: die 0 `early1` slot 0 is AW 422, local B 424, remote effect 437, `same=1`.

The review of the evidence gaps is `04_review.md`, with logs in `simulation/results/oca_integration_phase4_review/`. The Phase 4 logs and `reset_summary.csv` are unchanged.

## What the wire does on reset

`oca_fdi_wire_v1` is a simplified pipe plus the bring-up waveform copied from the upstream L2 driver. Its reset rules are model assumptions. They are not a UCIe r1.1 pipe flush. UCIe r1.1 is not in this workspace. The rules below are the ones the results use.

| Event | Accept | Deliver | Pipe | Where it comes from |
| --- | --- | --- | --- | --- |
| `por_n` low, the wire's only `rst_n` | stop | stop | registers clear | power-on of this model |
| `AOU_SW_RESET` or a die's `I_RESETN` | no effect on the wire | no effect | kept | the wire is not in those reset domains |
| cmd 1, `pl_state` LinkReset (`4'h9`) | stop | stop | discarded that cycle | this profile: there is no replay buffer |
| cmd 2, `pl_state` LinkError (`4'hA`) | stop | stop | kept until ToReset | distinct from LinkReset |
| cmd 3, `pl_state` Retrain (`4'hB`) | stop | stop | kept | cmd 5 drives Active again and delivers the same beats. Not a flush, and no `AOU_SW_RESET` |
| cmd 4, ToReset (`pl_state` `4'h0`, presence, clock, and RX dropped) | stop | stop | whatever remains is discarded, including beats LinkError kept | end of the modeled link-down |
| cmd 6, Restart | bring-up from state 0 | resumes when Active | not cleared again | cold-start waveform, not a second discard |
| `hold_deliver` | accept | do not pop | kept | test stall. Not `pl_stallreq`, which stays tied 0 |

`lp_linkerror` from the DUT still forces the wire's error state and fails the run. L1 and Disabled are not driven. A same-cycle pop cannot deliver a beat that the command is discarding.

`oca_pair_mem_v1` is also outside the die reset. Its `rst_n` is `por_n`. Bytes persist across `AOU_SW_RESET` and `I_RESETN`. `abandon`, while `rst_n` stays 1, drops queued and offered B and R and the outstanding AW/W/AR queues, withdraws `VALID`, and does not write `mem[]`. That pulse is the testbench form of the integrator recovery in integration guide 3.1.1. Leaving `abandon` at 0 keeps the response. `hold_b` keeps a completed write's B in the queue so the response is still there at the injection point.

## Sequence that was run

Integration guide 3.1.1 and MAS 7.3.6 were read on this pin before the tests were written. `I_RESETN` and `I_PRESETN` are independent. `I_RESETN` returns the protocol engine, configuration, and activation to DISABLED, clears RX FIFOs, and abandons an in-flight AXI transaction and an in-progress FDI flit. Nothing is completed with an error response, and `VALID` may fall without a handshake. `AOU_SW_RESET` (`AOU_CON0` bit 4, write-only, self-clearing, one `I_CLK`) resets `AOU_CORE`, the AXI port logic, and every RP's RX FIFOs with no drain. The configuration returns to reset, including the bit itself. The integrator resets attached AXI agents with the core, or gives them a recovery that abandons outstanding transactions, withdraws offers, and ignores a late response. Nothing received before the reset is delivered after it.

MAS 7.3.6's LinkReset software sequence is: read `AOU_INIT`, write `AOU_SW_RESET`, restart the link on the UCIe controller, reprogram configuration, `ACTIVATE_START`. After the local die itself requests LinkReset, activation does not start again until `AOU_SW_RESET`. The bring-up controller does not restart the link. `O_FDI_LINK_UP` is 1 only in Active. LinkError returns to Reset only when `pl_state` is Reset and `I_SW_RESET` was seen while the controller was in LinkError. Retrain returns to Active when `pl_state` is Active, with no software reset. `ACTIVE` can also go to Reset directly when `pl_state_sts` is Reset. That transition is not the LinkReset sequence.

Decision D18 has the bench reset both dies after LinkReset, LinkError, or Disabled, restart the link, reprogram, and activate from DISABLED. The decision still leaves open who resets `AOU_CORE` after a link-down the IP did not request. This campaign injects `pl_state`. The IP did not request the link-down. Applying `AOU_SW_RESET` anyway is the D18 bench hook, and it is labeled as that extension.

The class A sequences were:

1. Stop issuing new AXI. The transaction already in flight is the injection.
2. Drive one wire command. LinkReset, LinkError, Retrain, and the direct `pl_state` Reset used before `I_RESETN` are separate commands. They are not one flush.
3. For LinkReset and LinkError, read `AOU_INIT`, then write `AOU_CON0` as `32'h0000_4010` so bit 4 is set and `TX_LP_MODE_THRESHOLD` stays at its reset `0x4`. Retrain does not write it. The core-reset scenario does not write it.
4. Pulse the manager abandon, and the memory abandon when the scenario says so. The pulse is applied when the APB write has returned. With both dies written, that is 144 core clocks after die 0's `w_sw_reset` sample and 34 clocks after die 1's, because the two writes are sequential. Decision D19 describes the agent reset on the same edge as the bus reset. This bench is later than that edge. The delay is a deviation, recorded in `RST_ABANDON`.
5. Drive ToReset, except Retrain, which drives the exit command and keeps the pipe.
6. Release `force_trdy_low` or `hold_deliver` before Restart. Those stalls hold the injection. They are not part of the recovery contract. Leaving them asserted through activation prevented `ACTIVATE_STATE_ENABLED` on the first runs, with the link already Active. Retrain keeps the stall until the exit command.
7. Rewrite `DEST_RP` (`0x0014`) to `32'h0000_3210` on dies that took `AOU_SW_RESET`. The early-response register is rewritten only for the early-response scenario.
8. Restart. Wait until both `O_FDI_LINK_UP` bits are 1.
9. Reactivate. Die 0 writes `ACTIVATE_START`. Die 1 waits for `INT_ACTIVATE_START`, then writes it. `I_SW_ACTIVATE_START` stays tied 0. `I_PRESETN` is not pulsed. Both clocks keep running.

The core-reset scenario is guide 3.1.1, not MAS 7.3.6. ToReset is driven first, so the controller sees `pl_state` Reset. `I_RESETN` is then low for 20 core clocks. `PSEL` was 0 through that window (`RST_CORE` prints `psel=00`). The manager and both memories are abandoned while reset is low. Bytes are kept. The wire's `rst_n` stays released. Then reprogram, Restart, and reactivate. `AOU_SW_RESET` is not written, and the pulse counters stay 0.

PM entry and LinkDisable are described as draining before any reset. They were not run. L1 and Disabled were not driven.

## How a row is read

`old_b` is a B handshake after the epoch that bound a request accepted before the epoch, and whose offer had not been withdrawn. `new_b` bound a request accepted after the epoch. A pre-epoch slot is closed without a response when the manager abandon runs and that slot's B is not still on the pin, and when `BVALID` falls with no handshake after the epoch. A later B of the same ID then binds the later request. `late` is a B handshake with no open manager entry.

`RST_RESP` counts handshakes. `VALID=0` and `RESP=0` on the pulse sample is idle. `pulse_hs=0` is not "every response was OKAY."

Target bytes and the peek of `mem[0x1000]` on die 1 and `mem[0x8000]` on die 0 are the effect record. Reset does not clear them. An absent local response is not evidence that the write did not execute. A target that keeps `BVALID` high is an external stall. It is not, by itself, an internal deadlock.

`progress=held` means the post-reset operation this scenario required did complete, and on class A the monitor error count did not rise. `progress=fail` means it did not. Class B is a deliberate contract violation. `PROGRESS_FAIL` there is the measured outcome. The log still reaches `RST_DONE`.

## Class A

Every class A precondition was reached. Every class A row is `RECORDED`, `progress=held`, checker violations 0/0, `pulse_hs=0/0`, `old_b=0/0` except Retrain, and `new_b=1/1` except Retrain. The new operation's accepted B and R codes were OKAY. The other bins were 0. Both dies returned to `O_FDI_LINK_UP` and `ACTIVATE_STATE_ENABLED`.

The pulse sample, on every software-reset row, was `BVALID=0` and `RVALID=0`. Where the scenario had been holding `BREADY` low, `BREADY` was still 0. No handshake occurred on the pulse. No SLVERR or DECERR was accepted. The Phase 2 disagreement, guide text versus a scoreboard comment that allows an unchecked SLVERR, is not resolved for a read that is outstanding at the pulse. No such read was in flight. The held write response was withdrawn rather than completed.

`INT_FDI_LINK_DOWN` was 1 on both dies at the LinkReset and LinkError samples. `AOU_INIT` before the software reset was `0x00001608` with no AXI accepted (link-down, DISABLED, both transaction-complete bits), `0x00001508` with a slave transaction outstanding, and `0x00001108` when neither complete bit was set. After recovery, `AOU_CON0` read back `0x00004000`.

| Scenario | Injection the pins showed | What was discarded, and where | Target effect | After recovery |
| --- | --- | --- | --- | --- |
| `a_before_req` | no AW accepted, `AWVALID` 0 | LinkReset discarded 1 pipe beat each way (`head` low 32 bits 0) with no AXI request. Manager and memory discarded nothing | none before reset. The post write stored 64 bytes; peek of `0x1000`/`0x8000` is `4a`/`da` | new ID 1 write and read completed, `new_b=1` |
| `a_mid_w` | AW accepted, one W beat, no WLAST, no B | LinkReset discarded 1 beat (die 0 `head=5e5f00c0`). At the LinkReset sample `lp_valid` was still 1 and `pl_trdy` was 0. `lp_valid` was not sampled on the pulse itself | old address peek stays `00`. No WLAST, so no target write of the partial burst | new single-beat write to `0x1800`/`0x8800` completed. `m_aw` of that run is the new write |
| `a_queued` | local WLAST accepted, remote AW count 0, `lp_valid=1`, `pl_trdy=0`, wire occupancy 0 | the beat was at the LP/PL pins, not in the pipe (`discard=0`). The manager dropped the outstanding B entry (`mgr_b=1`). The memory had nothing queued | old address peek stays `00` | new write to `0x1400`/`0x8400` stored 64 bytes and completed |
| `a_wire` | both pipe occupancies nonzero, remote AW count 0 | LinkReset discarded 8 beats each way. The manager dropped the B entry. The memory discarded nothing | old address peek stays `00` | the new write stored 64 bytes and completed |
| `a_after_exec` | both targets had taken WLAST, both B queues held a beat, local `BVALID` was 0 | LinkReset discarded 1 pipe beat each way. The manager and the memory each dropped the queued B (`mgr_b=1`, `mem_b=1`). The 2000-cycle window after abandon saw no local B and `m_bvalid=0` | 64 bytes were already stored and stayed. The post write raised the byte count to 128. Peek of the old addresses stays `4a`/`da` | `new_b=1`. The old response was not delivered |
| `a_b_held` | `BVALID=1`, `BREADY=0`, `BID=7`, `BRESP=00`, stable for 4 cycles, remote WLAST already done | at the LinkReset sample, 6 cycles after the command, `BVALID` was still 1. At the pulse it was 0, with no handshake. The manager dropped that B entry. The memory no longer held it (`mem_b=0`): it had already been offered at the S port. LinkReset also discarded 1 pipe beat each way | 64 bytes stay. The post write of the same ID to `0x1400`/`0x8400` raises the count to 128. Old peek stays `4a`/`da` | one new OKAY B and one new OKAY R. `old_b=0`, `late=0`. The held offer was not accepted |
| `a_early` | local B already matched the write at cycle 424, remote WLAST count 0, target bytes 0, effect slot unset | the data beat was held with `pl_trdy` low. The pipe discarded nothing. The local B had already completed, so the manager had no B entry left to drop | the early-acked address stays `00`. The post write stored 64 bytes at the other address | histogram is two OKAY B handshakes: the early one, which was not undone, and the new one. `new_b=1` |
| `a_stale` | same held-B precondition as `a_b_held`, ID 7 | same withdrawal and the same manager discard | same: old bytes remain, new bytes are added | ID 7 reused at `0x1400`/`0x8400`. The new B bound the new request. `old_b=0`, `new_b=1`, `late=0`, both codes OKAY |
| `a_linkerror` | pipe occupancy 9/9, remote AW not accepted | occupancy and the discard count were unchanged through `AOU_SW_RESET`. `O_FDI_FSM_STATE` stayed `4'hA`. ToReset then discarded those 9 beats and the state became 0 | old address peek stays `00` | the new write completed after Restart and reactivation |
| `a_retrain` | pipe occupancy nonzero, both dies still ENABLED | discard stayed 0. Occupancy was 7 at the command and 9 four cycles later, then 14 at the exit. The pipe kept the beats and accepted more. No software reset | the original write then stored 64 bytes. Effect cycles 320 and 317 | `O_FDI_LINK_UP` fell during Retrain and was 1 again at the exit. Activation stayed enabled. The original B is `old_b=1` because it is the pre-command request completing, not a second transaction. One OKAY |
| `a_core_rst` | same held-B precondition | ToReset discarded 1 beat each way while `BVALID` was high. `I_RESETN` was then low for 20 clocks with `PSEL` 0. The manager dropped the B entry during that window. The wire was not reset | old bytes remain. The post write adds 64 | `new_b=1`, `old_b=0`, one OKAY. Link and activation returned |

`a_stale` is the central experiment. The old write was accepted and executed. Its OKAY response was on the S-port pins, held by `BREADY=0`, which is a real stage of the path and not an injection into the response controller. The documented LinkReset sequence withdrew that offer before the pulse and dropped the manager entry. The new write reused AXI ID 7 at a different address. Its B and R were OKAY, bound the new request, and the old offer was not handshaken. The first write's bytes were still in memory.

`a_early` is the other half of that distinction. The early OKAY at cycle 424 had already been handshaken. Reset did not reverse it, and it also did not create the remote write: the target byte count was 0 until the later, different-address write.

## Class B

These two runs break the integration contract on purpose. The LinkReset command, the wire restart, and the reactivation attempt are the same sequence. The missing piece is the attached participant.

`b_keep_b` resets both bridges and both managers, and does not abandon the targets. The precondition was a completed remote write whose B was queued and not yet offered. After reactivation the queue had drained onto the pins: `m_bvalid` was 1 on both dies, `tgt_bq` was 0, and it was still 1 at the end of the run. The local S port never saw a B (`b_delta=0`, histogram all zeros, `late=0`). The new write was accepted at the source: there was no AW or W timeout. It was not accepted at the destination. `m_aw` and `tgt_wlast` stayed at the original write, and the byte count stayed 64. Peek of the old addresses stayed `4a`/`da`. Progress did not hold. The target is sitting on an offered B that the reset bridge is not taking. That stall is the external participant. It is not recorded as an internal deadlock. The absent local response is not a claim that the first write did not execute.

`b_uni` resets die 0 only. Die 1 gets no `AOU_SW_RESET`, no manager abandon, and no memory abandon. The wire still takes both PL sides to LinkReset, because this model has one pipe. That part is a model limit, not a second violation. The violation under test is die 1.

The link came back on both sides (`fsm=1`, `link=1`). Neither die reached ENABLED. Die 0's `AOU_INIT` was `0x00000601`: `ACTIVATE_START` still set, both transaction-complete bits set, ENABLED and DISABLED both clear. Die 1's was `0x00000101`: `ACTIVATE_START` and `INT_ACTIVATE_START` set, both complete bits clear, ENABLED and DISABLED both clear. Die 0's `w_sw_reset` was sampled at cycle 381. Die 1's pulse cycle stayed 0. The checker on die 0 counted 0 violations. The checker on die 1 counted 11038. `AOU_SW_RESET` does not reset the checker; `I_RESETN` does, and it was not pulsed. The count is reported and not waived. It is not a conformance score, and the checker did not print a per-rule cause.

The new write and read produced no local B or R. Destination AW and WLAST counts stayed at the original write. Bytes stayed 64. No response code was accepted. Die 0's target response was discarded by its memory abandon. Die 1's was not. At the end, `m_bvalid` was 0 and `tgt_bq` was 0, and no local B had been observed, so the die 1 response left the target queue without a recorded S-port delivery. This run does not satisfy the integration contract.

## Requirements this phase moves

`02_evidence_matrix.csv` has `phase4_result`, `phase4_evidence`, and `phase4_still_open` on every row. The requirement text in `01_requirements_matrix.csv` is unchanged.

| ID | What Phase 4 adds |
| --- | --- |
| `RST-DOMAINS` | `AOU_SW_RESET` and `I_RESETN` were pulsed separately. `I_PRESETN` was not. The wire and the byte memory are in neither domain |
| `RST-LINK` | LinkReset, LinkError, and Retrain were separate commands. LinkError kept 9 beats through the software reset and dropped them on ToReset. Retrain dropped none |
| `RST-RESP` | The held B offer was withdrawn with no handshake and no error code. An outstanding read at the pulse was not tested, so the SLVERR comment stays open |
| `REACT` | After the class A sequence, both links were up and both activation FSMs were ENABLED. The unilateral run reached Active and did not reach ENABLED |
| `STALE-CONTRACT` | On the compliant path the retained S-port offer was withdrawn and the ID reuse completed as a new OKAY. On `b_keep_b` the target kept the response and the new transaction did not complete |
| `STALE-WINDOW` | Not used. Classification is by accepted-request order and by whether the offer stayed on the pin |
| `STALE-ID-CHECK` | Not programmed and not the mechanism under test |

## Unresolved

- UCIe r1.1 is not in the workspace. The pipe discard is a property of `oca_fdi_wire_v1`.
- PM entry, LinkDisable, L1, and Disabled were not driven. The first two are specified to drain before reset. That drain was not observed.
- D18's open question stands: this campaign applied `AOU_SW_RESET` after a `pl_state` the test injected, including where the IP had not requested the link-down.
- The scoreboard's unchecked-SLVERR comment was not confirmed or refuted. No read was outstanding at the pulse, and no handshake carried a non-OKAY code.
- `lp_valid` was still 1 at the LinkReset sample for `a_mid_w` and `a_queued`. It was not sampled on the `w_sw_reset` cycle, so the cycle on which that presentation fell was not recorded. The old addresses received no bytes.
- The abandon pulse is 144 core clocks after die 0's software-reset sample when both dies are written, not on the same edge as D19.
- The wire cannot leave one direction Active while the other is in LinkReset. `b_uni` therefore drops both PL sides. The labeled violation is die 1's core and memory.
- Die 1's 11038 checker violations in `b_uni` have no per-rule print.
- `aou_id_mismatch_test` was not run. ID reuse was matched on the monitor, not by `INT_SI0_ID_MISMATCH`.
- A single clock, no PHY, and no CDC. Retrain here is the bring-up encoding and the pipe retain. It is not a UCIe retrain.
- An early OKAY that has already been handshaken is not undone. A missing later response does not prove the remote write did not happen. The byte peeks are the effect record.
