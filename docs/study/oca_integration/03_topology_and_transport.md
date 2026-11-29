# Phase 3 topology and transport

Two `AOU_TOP` instances ran against each other on the Phase 2 pin, `tenstorrent/tt-oca-harness-aou` at `701208f6d66b265f5bfae185c542e22a4d449ed7`. The profile is `oca_aou_pair_1x512_sp64`: `FDI_CONFIG=1` (64-byte / 512-bit streaming), one RP, outstanding limits left at the RTL defaults. The transport is the named profile `oca_fdi_wire_v1`. The target is the named contract `oca_pair_mem_v1`. All ten scenarios passed. Logs, the summary, and the coverage bins are in `simulation/results/oca_integration_phase3/`. The runner is `simulation/experiments/oca_phase3_pair.py`.

The pin was not modified. The harness snapshot `080724c` was not combined with it. This phase does not claim CRC, replay, mainband retry, UCIe conformance, or AoU specification conformance. Those mechanisms are not in this transport, and the AoU v0.7 / v0.8 texts and UCIe r1.1 chapter 8 are still absent.

## Carried forward from the one-bridge baseline

The passing one-`AOU_TOP` run stays the reference for a bridge against the L1–L4 models: `TB=t1`, `CONFIG=1x512-sp64`, seed 1. Phase 3 does not replace that result and does not treat it as two-bridge evidence.

Planned and executed traffic on that sanity run stay separate.

| Count | Where it comes from | Value |
| --- | --- | --- |
| Planned | sanity class `num_txns=8`, announced at 325000 ps as "8 transactions per RP and direction" | 8 per direction |
| Not this plan | base-sequence default | 100, not executed |
| Executed scoreboard, 924500 ps | local→remote and remote→local | 5 writes + 3 reads = 8, and 5 writes + 3 reads = 8 |
| Executed S-port monitor `s_mgr0` | local manager | 5 writes + 3 reads = 8 |
| Executed M-port monitor `m_sub0` | local subordinate | 6 writes + 3 reads = 9 |
| Scoreboard phrase "9 at M ports" | the M-port total above | 9 |
| `attr_chk` matched L2R/R2L | attribute matches, a different counter | 8/9 |

The software-reset SLVERR question is still unexercised. On `aou_reset_test` seed 1, `+reset=sw +when=traffic +loops=1 +T1_TXN=80`, FST timescale 1 ps:

- Pulse samples at 1189500 ps and 1190000 ps: S-port `BVALID=0` and `RVALID=0`. Offers = 0 and handshakes = 0. `BRESP` and `RRESP` read 0 while VALID was 0. That is idle encoding, not an observed OKAY.
- Release sample at 1190500 ps: both VALIDs still 0.
- Surrounding window 500000–1600000 ps, outside the pulse: 22 B handshakes with `BRESP` 0 and 83 R handshakes with `RRESP` 0. Those handshakes do not describe the pulse.
- At the pulse the subordinate model offered `I_AOU_TX_AXI_M_RVALID` with `RRESP` 0 and DUT `RREADY` 0, then withdrew it at 1190500 ps without a handshake. That offer is not a DUT S-port response.
- `n_reset_err` stayed 0, so the scoreboard exemption was not entered.

Zero handshakes are not evidence that every response was OKAY. Phase 3 does not pulse `AOU_SW_RESET`. The directed test is specified under Phase 4 below and was not run.

## What the modeled peer becomes

Decision D3 rejected wiring two DUTs to each other with no adapter. Both `AOU_TOP` instances are FDI protocol-layer (LP) clients. Each expects a physical-layer (PL) partner on `pl_*`. Connecting one die's `lp_*` to the other die's `lp_*` does not satisfy that.

| Modeled piece | Role on the one-bridge bench | Pair bench |
| --- | --- | --- |
| L1 `aou_fdi_pkg` | Generates FDI beats and flits, including cancel and bubble stimulus | Replaced. Flits come from the other die's `lp_data` through `oca_fdi_wire`. Cancel and bubble stimulus are not kept. |
| L2 `aou_lsm_pkg` | Plays the adapter link-state machine for one LP | The sequence is kept, reimplemented in `oca_fdi_wire`. The UVM driver is not instantiated. Two L2 agents cannot be wired LP-to-LP: both bridges are LP and both wait for PL. |
| L3 remote AoU protocol | Remote-die message behavior | Replaced by the second `AOU_TOP`. |
| L4a remote AXI | Remote subordinate model | Replaced by `oca_pair_mem` on each die's manager port. |
| L4b local AXI agents | UVM managers and subordinates around one DUT | The manager/subordinate split is kept. The agents are directed tasks in `tb_aou_pair`, because the UVM env builds one DUT. |
| `aou_scoreboard` | ID, order, and byte checks, plus a stale window and a reset SLVERR exemption | ID, per-ID order, and byte checks are kept. The stale window and the SLVERR exemption are not implemented. |
| `AOU_FDI_CHECKER` | Passive wire checker | Kept, one instance per die. A zero violation count is this checker's result. It is not AoU or UCIe conformance. |

## Topology

```
die0 S-port  -->  AOU_TOP[0]  --lp-->  oca_fdi_wire  --pl-->  AOU_TOP[1]  -->  oca_pair_mem[1]
die1 S-port  -->  AOU_TOP[1]  --lp-->  oca_fdi_wire  --pl-->  AOU_TOP[0]  -->  oca_pair_mem[0]
```

Each bridge's manager port (`O_AOU_RX_AXI_M_*`) drives that die's `oca_pair_mem`. A write accepted on die 0's subordinate port is executed by die 1's memory, and the response returns on die 0's subordinate B or R channel. Die 1 to die 0 is the same path in the other direction.

Both dies share `I_CLK` (1 ns) and `I_PCLK` (10 ns). Sharing the clocks is a project assumption. There is no PHY and no CDC. Reset is one power-on epoch: `rst_n` and `prst_n` are held low for 30 core clocks, then released together. The log prints that release at cycle 0. No later reset is applied.

`I_SW_ACTIVATE_START` is tied 0. Activation is APB `AOU_INIT` at `0x0008`, following the shape of `aou_t1_sw_isr` and `aou_reg_activation_seq`. Both links are Active before the APB writes. Die 0 writes `32'h1` (initiator). Die 1 waits for `INT_ACTIVATE_START`, then writes bit 0 without the bit-8 write-1-to-clear, then clears bit 8 after `activate_state_enabled` (bit 2) reads 1. On `early0` the enables landed at cycles 191 and 221. AXI `USER` is tied 0. The driver's loop index is not placed on any DUT pin.

## Transport profile `oca_fdi_wire_v1`

Source of the link-state sequence: `aou_lsm_driver.do_bringup` with `clk_req_hold_bringup` at its default 1. Per side the wire drives:

1. `pl_state_sts = Reset`
2. `pl_clk_req` until `lp_clk_ack`
3. hold `pl_clk_req`, set `pl_inband_pres`
4. wait until `lp_state_req == Active` (`4'h1`)
5. `pl_rx_active_req` until `lp_rx_active_sts`
6. `pl_state_sts = Active`
7. drop `pl_clk_req` and wait for `lp_clk_ack` low

Two details of the UVM task are not copied. `active_entry` waits for `lp_rx_active_sts` to read 0 before it raises `pl_rx_active_req`, and it owns mainband gates that open only after Active. The wire raises `pl_rx_active_req` after the LAT gap and has no gates. Both DUT `O_FDI_LINK_UP` pins still went to 1.

The gap between steps is `LAT` cycles. `LAT` is 2, inside the L2 agent's `lat_min..lat_max` of 1..6. That range is the bench adapter model. It is not a number taken from a UCIe text in this workspace. The driver's comments cite UCIe r1.1; that text is not in the workspace, and a link that reached Active under this sequence is not a conformance result. `pl_wake_ack` is `lp_wake_req` delayed by `LAT` cycles, so the ack is the previous request, which is what the bring-up controller samples. Both sides printed Active at cycle 26. The DUT pins `O_FDI_LINK_UP` were both 1 at cycle 25.

Mainband: a 512-bit beat is accepted when that side is Active, `lp_valid` and `lp_irdy` are 1, `pl_trdy` is 1, and the pipe has a free slot. It is presented once, in order, as `pl_valid`/`pl_data` on the other side, one cycle after it is stored. Depth is 16 beats. `pl_flit_cancel` and `pl_stallreq` are tied 0. The wire does not drop a beat and does not duplicate one. `force_trdy_low` withholds `pl_trdy` in both directions; the source bridge holds its beat. Reset clears the pipe and abandons beats not yet delivered. That reset rule belongs to this profile. It is not UCIe replay.

`lp_linkerror` sends that side to an error state and fails the test. The wire does not implement LinkError recovery, LinkReset, L1, Retrain, or Disabled. The bring-up controller does not retrain; a restarted link is outside this profile.

At the end of every scenario the accept count on a side is one greater than the deliver count on the other side, `left=1,1`, and both `lp_valid` pins are still 1. Maximum occupancy observed was 1. The bridges are still presenting LP beats when the test finishes, and one registered beat sits in each direction of the pipe. That is the one-cycle latency of a stream that has not gone idle. It is not a counted drop, and it is not retry.

### Specification, assumption, unsupported

| Item | Class |
| --- | --- |
| Each bridge waits for PL presence, wake ack, Active status, and rx-active before `O_FDI_LINK_UP` | DUT RTL (`AOU_FDI_BRINGUP_CTRL`), exercised by this sequence |
| Step order and `clk_req` held through presence | Taken from the L2 bench driver |
| `LAT=2` and the 1..6 window | Bench model, not a UCIe number from a text in this workspace |
| In-order beat pipe, `pl_trdy` flow control, no drop and no duplicate | This profile |
| Reset abandons undelivered beats | This profile, not replay |
| Shared core clock and APB clock, no PHY | Project assumption |
| CRC, replay buffer, retry sequencing | Unsupported. Not substituted with random drop or duplication |
| `pl_stallreq`, `pl_flit_cancel` | Tied 0. Not exercised |
| LinkError, LinkReset, L1, Retrain, Disabled | Unsupported. `lp_linkerror` fails the test |
| UCIe conformance, AoU specification conformance | Not claimed |

## Target contract `oca_pair_mem_v1`

One AXI subordinate per die. It executes every request the bridge presents. It has no testbench tag, no duplicate filter, and no stale-response window.

- Byte memory `[0:65535]`, indexed by `addr[15:0]`. Bursts are INCR. `AxSIZE` selects the beat width. `WSTRB` selects written bytes.
- A write updates memory on the W handshake, before B is offered. B is offered `RESP_LAT` cycles after WLAST, in WLAST order, `BRESP` OKAY. `RESP_LAT` is 32.
- R data starts `RESP_LAT` cycles after AR, in AR order, from the bytes then in memory. `RLAST` is 1 on the last beat. VALID drops for one cycle between R beats.
- `AWREADY`, `WREADY`, and `ARREADY` stay 1 except for one programmed stall. `bp_w` holds `WREADY` low for 40 cycles starting at the first `WVALID`.
- Reset withdraws VALID and drops a response that has not been offered. Bytes already written stay. Phase 3 does not pulse reset after traffic.

The same-cycle case the bridge actually uses is an AW handshake in the same cycle as the first W of that burst, and a WLAST in the same cycle as a later AW. The memory applies both updates in that cycle. Addresses in these scenarios (`0x1000` and `0x8000` plus stride `0x400`) do not alias in the low 16 bits.

## Checking

The scoreboard pairs by AXI ID and per-ID order. Those fields are already on the AXI interface. Two OKAY write responses with the same ID are not distinguishable on B alone. The check that fails a swap is the read data for that ID, matched to the oldest outstanding read of the ID, together with W data matched to AW order. Different IDs may complete out of order and are matched by ID.

An offer is `VALID && (!VALID_prev || handshake_prev)`. A rising `VALID`, including a handshake in that same cycle, is one offer. `VALID` held while `READY` is low is that same offer, not another. A handshake followed by `VALID` still high, with no gap, is a new offer. The rising-only count is printed beside it, so a gapless beat shows up as offer greater than rise. While `VALID` is high and `READY` is low after the offer cycle, the monitor compares the payload with the value captured on the offer: `BID`/`BRESP`, or `RID`/`RDATA`/`RRESP`/`RLAST`. A mismatch increments the unstable count. `PAIR_OFFER_RULE` prints the four function results `rise=1 hold=0 gapless=1 idle=0` on every run; a wrong function fails the run.

Response codes come from the accepted beat. `b_hist` and `r_hist` count `BRESP` and `RRESP` only on a handshake. The bins are OKAY, EXOKAY, SLVERR, DECERR. The unexpected count is the sum of the three non-OKAY bins. `b_okay` is the OKAY bin, not a copy of the handshake count. In these runs the OKAY bin equals the handshake count because every accepted code was OKAY, and the unexpected bins are 0. A cycle with `VALID` 0 and `RESP` 0 is idle. It is not an OKAY. Zero handshakes are not a histogram.

The same write is correlated on the monitor, from accepted requests. Each accepted S-port AW pushes a slot with its AXI ID, address, and cycle. The S-port B handshake binds the oldest unmatched slot of that ID. The remote M-port WLAST, in source order, binds the oldest unmatched slot and records that cycle as the target-effect cycle, because `oca_pair_mem` writes the beat on the W handshake. No identity field was added to a DUT port. `same=1` means the B and the WLAST bound the same slot, the IDs match, and the effect cycle is set. The effect cycle is printed separately from the B cycle. The memory's own last-effect cycle is printed as `mem_effect`. On a one-write run it matches the slot. On a multi-write run it is only the last beat.

`max_ost` is the high water of outstanding requests summed across both dies: accepted S-port AW minus S-port B handshakes, plus accepted S-port AR minus S-port RLAST. It is an observed watermark. The `buf` value 16 is 8 outstanding writes on each die while BREADY was held low. It is not a measurement that the RTL's 32-deep limit was filled.

`AOU_FDI_CHECKER` is instantiated per die with `FDI_IF_BYTES=64`, `RP_COUNT=1`, `FDID=0`. Peer-activation inputs are tied 0, so its cross-die activation check stays off. The class-enable word read `7fff` and the violation count read 0 on every scenario. `INT_EARLY_RESP_ERR` and `INT_EARLY_WDT_ERR` stayed 0.

## One write, as the waves timed it

`early0` is one single-beat write and one single-beat read in each direction, early response left at its reset value. Die 0's first write, from `logs/early0.log`:

| Event | Cycle | What it is |
| --- | --- | --- |
| S-port AW accepted on die 0 | 282 | local request accepted, ID 0, address `0x1000`, LEN 0, SIZE 6 |
| M-port AW and WLAST on die 1 | 297 | the other bridge presented the write to `oca_pair_mem`, and the target wrote the beat |
| M-port B handshake on die 1 | 330 | target OKAY, 33 cycles after that WLAST (`RESP_LAT` is 32) |
| S-port B handshake on die 0 | 341 | local response, one offer and one handshake, BRESP OKAY |

The read ran after the target WLAST count reached 1. The target counted one AR and one RLAST. The S-port read was one offer and one handshake, and the returned beat matched the bytes written. Die 1's write to `0x8000` is the same shape at AW 285, remote WLAST 300, remote B 333, local B 344. `b_before_tgt` is 0: the local B is after the other die's WLAST.

`early1` writes `write_early_response_rp0` (`0x0028`) with `32'h0000_8001` before activation: `early_bresp_en` (bit 0) and `early_always_en` (bit 15). `wdt_en` (bit 16) stays 0. `AWCACHE` is driven 0, so eligibility in this run comes from `always_en`, not from a bufferable attribute. The register readback is checked for bits 0 and 15. Die 0's slot 0 is ID 0, address `0x1000`, AW at 422, local B at 424, `BID` 0, remote WLAST and target-effect at 437, `same=1`. The memory's last-effect cycle is also 437. The local B and the remote WLAST are that one write. The B cycle and the effect cycle are different events: the handshake at 424 is the local response, and the write at 437 is the target effect. Die 1's slot 0 is the same shape at AW 425, B 427, effect 440. `b_before_tgt` is 1 on both dies. The histogram for each of those handshakes is one OKAY and zero in the other bins. The later read matched the written bytes, and the early-error interrupt stayed 0. This is the observed timing with those two enables set. It is not a claim about the watchdog, and it is not a claim for the `AWCACHE`-only case.

`early0` slot 0 on die 0 is AW 282, local B 341, remote effect 297, `same=1`. The local B is after the target effect. The OKAY bin is 1 and the other bins are 0.

## Scenarios

Every row is `PAIR PASS`, `err=0`, checker violations 0. The OKAY bin equals the handshake count, and the other three bins are 0. Counts are per die; both dies match except `ids`.

| Scenario | What was issued | Result that matters |
| --- | --- | --- |
| `rw` | 2 writes and 2 reads each way, IDs 0 and 1, single beat | both targets executed 2 AW, 2 WLAST, 2 B, 2 AR, 2 RLAST; `max_ost` 8 |
| `multi` | one 4-beat burst each way, LEN 3, ID 1 | 4 W beats and 1 WLAST; 4 R beats, 4 R handshakes, 1 RLAST |
| `ids` | die 0: two ID-7 writes at `0x1000` and `0x1400`, then ID 1 and ID 3 with BREADY held low; die 1: one ID-2 write | die 0: 4 and 4; die 1: 1 and 1; read data matched each address; `max_ost` 10 |
| `bp_b` | die 0 BREADY low while BVALID is high | one B offer, 39 later stall cycles, payload unchanged, then one OKAY handshake |
| `bp_r` | die 0 RREADY low on a single-beat read | one R offer, 39 later stall cycles, payload unchanged, then one OKAY handshake |
| `gap` | one 4-beat write and read each way, target presents the next R beat on the handshake | S-port and target R: offer 4, rise 1, gapless 3, unstable 0; four OKAY beats |
| `bp_trdy` | `pl_trdy` forced low for 40 cycles during the writes | 39 cycles on each side where the LP was presenting and `pl_trdy` was low; both writes then completed |
| `bp_w` | target WREADY low for 40 cycles | remote WLAST moved from the unstalled cycle 297/300 to 338/341; both writes completed |
| `buf` | 8 writes per direction, BREADY low until all eight were issued, then the reads | 8 and 8 on each die; `max_ost` 16 |
| `early0` | one write and one read each way, early enables left 0 | local B after remote WLAST |
| `early1` | the same traffic after `32'h0000_8001` | local B before remote WLAST; interrupts 0 |

`bp_trdy` asked for 40 cycles of `pl_trdy` low. The counter of cycles in which `lp_valid` or `lp_irdy` was high while `pl_trdy` was low read 39 on each side. The writes completed after `pl_trdy` was released. The 39 is the measured blocked presentation, not a claim that all 40 force cycles overlapped an LP beat.

`bp_b` and `bp_r` each loop 40 posedges after the response is first seen, and those samples kept the payload stable. The offer monitor counts the rising cycle as the offer and the following stall cycles separately, so it reports 1 offer and 39 hold cycles, with unstable 0. The default target R path in `multi` drops `RVALID` between beats: offer 4, rise 4, gapless 0. `gap` does not: offer 4, rise 1, gapless 3, on both the target R channel and the DUT S port.

The reset campaign is in `04_reset_recovery.md`. Phase 3's scenarios have a single power-on epoch and no mid-test `AOU_SW_RESET`.

## Still unsupported

Phase 3 does not drive LinkError, LinkReset, Retrain, L1, or Disabled, and it does not reset one die on its own. Phase 4 drives LinkReset, LinkError, Retrain, and `I_RESETN` on this same transport. L1, Disabled, PM entry, and LinkDisable were not driven there either. Mainband retry, CRC, replay, `pl_stallreq`, and `pl_flit_cancel` are not in this transport. A checker violation count of 0 is not a conformance claim against UCIe or the AoU specification. The T1 passing list remains one bridge against L1–L4.
