# Phase 2 baseline

The upstream T1 bench ran on this host. The recorded configuration is `TB=t1`, `CONFIG=1x512-sp64`, seed 1, on `tenstorrent/tt-oca-harness-aou` at `701208f6d66b265f5bfae185c542e22a4d449ed7`. Every run elaborates one `AOU_TOP` (`tb_top.u_dut`) against bench AXI agents and the L1–L4 remote-die models. `aou_sanity_test` and the 15-item list below passed. The software-reset SLVERR disagreement is still open: the scoreboard's exemption counted zero on every run, and the waved in-flight reset showed no DUT response offer.

Phase 1's scope, pins, and "not run" matrix stay in `01_scope_and_environment.md`, `01_dependency_manifest.json`, and `01_requirements_matrix.csv`. This phase's verdicts are in `02_evidence_matrix.csv`. Logs, the results CSV, pin samples, and tool versions are in `simulation/results/oca_integration_phase2/`. The runner is `simulation/experiments/oca_phase2_baseline.py`.

No RTL file was edited. No assertion was disabled, no wait was shortened, and no checker was removed. The extra runs below use plusargs the bench already accepts.

## Selected configuration

The Makefile rejects an unknown `CONFIG`. `scripts/sim_cfg.py --tb t1` reports the default target `1x512-sp64` and the top `tb_top`. The build stamp and `sim_cfg.py --target 1x512-sp64` both carry:

```
AOU_AXI_DATA_BYTES=64
AOU_FDI_DATA_W=512
AOU_T1_AXI_AGENTS
AOU_RP_COUNT=1
AOU_RP_DATA_W=512
AOU_RP0_DATA_W=512
AOU_RP1_DATA_W=512
AOU_RP2_DATA_W=512
AOU_RP3_DATA_W=512
AOU_FDI_CONFIG=1
```

`AOU_FDI_CONFIG=1` is the 64-byte streaming profile. The build also defines `AOU_WAVES_TOP=tb_top` and `UVM` because `WAVES_BUILD` defaults to 1. `early_bresp_en` and `wdt_en` are not build defines.

The sanity log prints the effective runtime line at time 0:

`n_rp=1 remote_rp_count=0 rp_bytes={'h40} remote_bytes=64 phy=0/1 fdi_beat_bytes=64 spec=AOU_SPEC_V08 timing=AOU_AXI_TIMING_SLOW_MGR remote_lat<=13 resp_fork=1 l1 cancel/bubble=10/10 fill_hold b/r=0000/0000 rp_map=ffffffff`

`remote_rp_count=0` means "use `n_rp`" (`aou_t1_env_cfg`). The run has one remote RP. `rp_bytes` `0x40` is 64 bytes, matching the 512-bit datapath. The log has one `s_mgr0` and one `m_sub0`.

Planned and executed counts stay separate. The sanity test class plans `num_txns = 8`. The log announces that plan at 325000 ps: "8 transactions per RP and direction". The base-sequence default of 100 belongs to a different class, was not this plan, and was not executed. The scoreboard at 924500 ps executed 8 local→remote (5 writes, 3 reads) and 8 remote→local (5 writes, 3 reads). The S-port monitor executed 5 writes and 3 reads. The M-port monitor executed 6 writes and 3 reads. The scoreboard's "9 at M ports" is that M-port total. `attr_chk` matched L2R/R2L 8/9 is a separate attribute-match count. Those four numbers are not one traffic count.

`+aou_config=1x512-sp64` is added by the Makefile for `TB=t1`. The simulator seed is `+verilator+seed+1`.

## Clocks

These periods come from the elaborated model and from the run, not from an SDC constraint.

The Verilator model sets `timeunit(-9)` and `timeprecision(-12)` in `Vtb_top__Syms__ctor__0__Slow.cpp` lines 2585–2586. The `clk` coroutine delays `0x1f4` precision units, 500 ps, and then toggles `clk` (`Vtb_top_tb_top__0.cpp` lines 153–157, generated from `tb_top.sv:92`). The `pclk` coroutine delays `round(1000 * pclk_ps / 2000)` and prints `PCLK period` only when `pclk_ps` is not `0x2710` (`Vtb_top_tb_top__0.cpp` lines 21–35). The sanity log has no such info line, so the executed `pclk_ps` stayed 10000 and the half-period is 5000 ps.

The FST written by the software-reset wave uses timescale 1 ps. `tb_top.clk` rose at 500, 1500, 2500, 3500, and 4500 ps. `tb_top.pclk` rose at 5000, 15000, 25000, 35000, and 45000 ps. Sanity stepped from "Step 4: drain" at 774500 ps to "drained after 50 cycles" at 824500 ps, which is 1000 ps per cycle. Verilator reported `$finish at 925ns` while the UVM time was 924500. That UVM unit is 1 ps, and `I_CLK` in the run is 1.000 ns. `I_PCLK` is 10.000 ns.

## Pins and tools

| Item | Recorded value |
| --- | --- |
| AoU tree | `/tmp/tt-oca-harness-aou` at `701208f6d66b265f5bfae185c542e22a4d449ed7`, "sdc update for cdc path and reset path (#144)" |
| Left untouched | harness-vendored snapshot `080724cadbed25fccf24a61ed893d40d7d6ab97c`, 22 commits behind this pin in the same history |
| uvm-core | `78c06547a2a0a29b3dc9dcafae62b75b2ff61544` |
| ocah_lib | `1391eb24074976e694660372281e4d84c5483a7f` |
| Z3 | 4.15.3, baked into the binary as `VM_SOLVER_DEFAULT` |
| PeakRDL | 1.5.0 |
| pywellen | 0.25.6, used only to read FST |
| Verilator | 5.054 2026-11-01 |
| Python | 3.12.12. The setup rule selects `python3.12` ahead of `python3`. |
| Make | GNU Make 4.4.1 as `gmake`. Stock Make 3.81 ran `make setup` and cannot expand this Makefile's `$(file)`. |
| Compiler | Apple clang 17.0.0 |
| VCS, bsub, AXI4PC | Absent. `LSF` therefore defaults to 0, and the runner also exports `LSF=0`. AXI checks are the bench's own. |

The build command was `gmake build SIM=verilator TB=t1 CONFIG=1x512-sp64 LSF=0 JOBS=4`. It exited 0 at 2026-11-08T13:08:19Z. Verilator reported 324.550 MB of sources, 906 modules, 6867 C++ files, wall time 210.584 s. The binary is `build/verilator-t1-1x512-sp64/Vtb_top`. Upstream `-Wno-fatal` let the build finish with `TIMESCALEMOD` warnings, an Apple clang complaint about `-Wno-unnecessary-virtual-specifier`, and `ld: warning: ignoring duplicate libraries: '-lz'`. Those are tool warnings on this host. They were not suppressed by a local edit.

`make -n` still executes `$(shell)` and `$(file)`. An empty directory created by an earlier dry run was removed before the real sanity run and is not a result.

## Topology of every run

`TB=t1` instantiates one `AOU_TOP`. The local manager (`s_mgr0`) and local subordinate (`m_sub0`) are bench agents on the DUT's AXI ports. The remote die is the L1–L4 model, including the L2 link-state model that restarts the link after LinkError and LinkReset. APB is a bench agent. The register bench, the AXI self-test loopback, and the L3 unit bench were not built.

`remote_rp_count=0` in the env print is the "use `n_rp`" encoding, and `n_rp` is 1. The behavioral peer is not a second RTL bridge. L1 half-flit cancels in the FDI monitor are the model's cancel plan (`l1 cancel/bubble=10/10` on sanity), not UCIe mainband retry.

## Commands and outcomes

Sanity, standalone, before the list:

`gmake run SIM=verilator TB=t1 CONFIG=1x512-sp64 TEST=aou_sanity_test SEED=1 LSF=0 RID=phase2`

The list, with `--reseed 1` so each scenario ran seed 1 even where its testlist asks for more:

`python3.12 scripts/run_list.py --sim verilator --tb t1 --target 1x512-sp64 --reseed 1 --rid phase2 -j 3 --items` followed by the 15 names in the runner.

All of these exited with UVM_ERROR 0 and UVM_FATAL 0. The AXI traffic tests each report one `SEQPRTZMB` warning: the UVM library kills the FDI pump when the parent sequence ends. Demoted and caught counts were 0. `aou_fdi_t1_bringup_test` reported UVM_WARNING 0.

| Run | Plusargs | Scoreboard, seed 1 | Verdict |
| --- | --- | --- | --- |
| `aou_sanity_test` | `+aou_config=1x512-sp64` | planned 8 per direction; executed scoreboard 5 writes + 3 reads each way (8 and 8); S monitor 5+3; M monitor 6+3, which is the "9 at M ports"; attr_chk 8/9; 0 mismatches | PASS, `$finish` at 925 ns |
| `aou_t1_slice_test` | none beyond the config | 519/541 and 527/533; 1077 at M ports; 0 mismatches | PASS |
| `aou_t1_deact_test` | none | 67/69 and 71/65; 0 aborted | PASS |
| `aou_fdi_t1_bringup_test` | none | no AXI transactions: both monitors 0 writes and 0 reads. FDI 62 TX, 28 RX, 11 RX cancels, 1 mid-flit stallreq. `FDI-M01` 631 checks, 0 fires. No scoreboard summary. | PASS, `$finish` at 876 ns |
| `aou_dp_size_test.dp_size-0_1_2_3_4_5_6` | `+dp_size=0,1,2,3,4,5,6` | 48/48 and 48/48; 96 at M ports | PASS |
| `aou_dp_random_test.dp_dir-both` | `+dp_dir=both` | 153/147 and 148/152; 372 at M ports | PASS, drain at 5934500 ps |
| `aou_dp_random_test.dp_dir-both.dp_profile-stall` | `+dp_dir=both +dp_profile=stall` | same 153/147 and 148/152 | PASS, drain at 5606500 ps |
| `aou_stress_test.st_bp-b` | `+st_bp=b` | 51/45 and 51/45; 112 at M ports | PASS |
| `aou_stress_test.st_bp-r` | `+st_bp=r` | 51/45 and 51/45 | PASS, `$finish` at 13 µs |
| `aou_stress_test.st_bp-fdi` | `+st_bp=fdi` | 51/45 and 51/45 | PASS |
| `aou_t1_sw_reset_test` | none | 48/54 and 54/48; 0 aborted; 1 `AOU_SW_RESET` release; 0 stale RX FIFO reports | PASS |
| `aou_t1_hard_reset_test` | none | 50/54 and 53/51; 0 aborted; 0 software-reset releases | PASS |
| `aou_reset_test.reset-sw` | `+reset=sw` | 41/23 and 29/31; 16 aborted; 0 on the bus at `AOU_SW_RESET` | PASS. Seed 1 drew idle, then queued |
| `aou_reset_test.reset-core.when-traffic` | `+reset=core +when=traffic` | 38/28 and 41/39; 14 aborted by `I_RESETN`; 0 software-reset releases | PASS |
| `aou_link_event_test.event-link_reset` | `+event=link_reset` | 31/33 and 38/30; 28 aborted; 3 software-reset releases; 0 stale RX FIFO reports | PASS |
| `aou_link_event_test.event-linkerror` | `+event=linkerror` | same 31/33 and 38/30; 28 aborted; 3 releases; 3 LinkErrors, 0 inside a TX flit and 0 inside an RX flit | PASS |

The upstream CSV is `results_rid.phase2.csv`, copied into the results directory. Per-run `sim.log` files are under `logs/`.

### Observation runs

These use the same binary and seed. They are not additional testlist rows. `WAVES=1` writes an FST in the run directory under the AoU checkout. The extracted pin tables are in the results directory.

| RID | Plusargs | What the log counted |
| --- | --- | --- |
| `phase2-sw-traffic` | `+reset=sw +when=traffic +loops=1` | PASS. 0 aborted, 0 on the bus at `AOU_SW_RESET`. S-port response channels were already idle at the pulse. |
| `phase2-sw-traffic-t80` | the same, plus `+T1_TXN=80` | PASS. 32 aborted, 0 on the bus, 0 error responses, 0 unchecked. This is the waved in-flight sample below. |
| `phase2-bp-b`, `phase2-bp-r`, `phase2-bp-fdi`, `phase2-dp-stall` | the same plusargs as the matching list rows | PASS, with the same scoreboard counts as the unwaved rows. Used to count ready-low intervals. |

## Checks that actually ran

Sanity is the small case, and its checkers were not idle. The S-port monitor counted 5 writes and 3 reads. The M-port monitor counted 6 writes and 3 reads. The scoreboard compared both directions and reported 0 mismatches and 0 error responses. The FDI monitor counted 131 TX flits, 97 RX flits, and 10 RX cancels. The APB monitor counted 1 transfer, which is the activation write (`AOU_T1_BY_APB`). `sw_reset_chk` counted 0 software-reset releases, matching a test that never requests one.

The rule ledger at the end of sanity has checks greater than zero and zero fires for the rules it lists, including `DP-R10` (104 checks), `FDI-R01` (524), `FDI-R42` (623), `FEAT-R27` (680), and the `AOU-R*` unpacker and checker rows. `FEAT-R27` ran with the watchdog enable left off: sanity does not call `program_cfg()`, the only APB transfer is activation, and `INT_EARLY_RESP_ERR` and `INT_EARLY_WDT_ERR` stayed 0. On the waved reset seed, `w_early_bresp_en` and `w_early_bresp_wdt_en` read 0 from time 0 through the software-reset pulse, including at 500 ns, after that test's `program_cfg()` had run.

Slice, size, random, and stress runs report hundreds of scoreboard transactions with 0 mismatches. That is exercised end-to-end checking. A zero exit code is not the evidence; the monitor and scoreboard counts are.

`aou_fdi_t1_bringup_test` is the exception on AXI. Both AXI monitors counted 0 writes and 0 reads, and the log has no scoreboard summary. Its exercised checks are the bring-up ledger: `FDI-M01` ran 631 times with 0 fires, the FDI monitor counted 62 TX and 28 RX flits, and `FDI-R57` ran once with 0 fires on the single mid-flit stallreq. The PASS line is bring-up evidence. It is not AXI read or write evidence.

## Reset discrepancy

Integration guide 3.1.1 and MAS 7.3.6 say `AOU_SW_RESET` and `I_RESETN` lose in-flight AXI and complete nothing with an error response, and that the ports need not keep the AXI handshake. The scoreboard comment at `aou_scoreboard.svh` lines 21–30 says a write that was on the bus when `AOU_SW_RESET` was requested is unchecked whatever its response, and a `reset_outstanding` read's SLVERR beats are not checked. The comment says that SLVERR "is taken from the RTL". `check_read` implements the skip at lines 237–239. `n_reset_err` counts those writes and those SLVERR reads. A passing scoreboard with `n_reset_err = 0` does not tell which document the RTL followed, because the exemption was never entered.

### What the pins did

The sample is `aou_reset_test`, seed 1, `+reset=sw +when=traffic +loops=1 +T1_TXN=80`, FST timescale 1 ps, sampled every 500 ps. Traffic of 80 transactions per direction was in progress. The env flushed 32 transactions at 1190500 ps. The full table is `sw_reset_pin_samples.csv`.

| time (ps) | I_RESETN | I_PRESETN | w_sw_reset | O_SW_RESET | s_axi[0].resetn | S BVALID / BRESP / BREADY | S RVALID / RRESP / RREADY | S AWVALID / AWREADY | S WVALID / WREADY | M RVALID / RRESP / RREADY |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 1189000 | 1 | 1 | 1 | 0 | 1 | 0 / 0 / 1 | 0 / 0 / 1 | 1 / 0 | 1 / 0 | 1 / 0 / 0 |
| 1189500 | 1 | 1 | 0 | 1 | 0 | 0 / 0 / 1 | 0 / 0 / 1 | 1 / 1 | 1 / 1 | 1 / 0 / 0 |
| 1190000 | 1 | 1 | 0 | 1 | 0 | 0 / 0 / 1 | 0 / 0 / 1 | 1 / 1 | 1 / 1 | 1 / 0 / 0 |
| 1190500 | 1 | 1 | 0 | 0 | 1 | 0 / 0 / 0 | 0 / 0 / 0 | 0 / 1 | 0 / 0 | 0 / 0 / 0 |
| 1191500 | 1 | 1 | 0 | 0 | 1 | 0 / 0 / 1 | 0 / 0 / 1 | 0 / 1 | 0 / 0 | 0 / 0 / 0 |

`O_SW_RESET` is high for one `I_CLK` and comes from `u_aou_core_top`. `I_RESETN` and `I_PRESETN` stay 1, so this pulse is the software reset and not the hard reset. `s_axi[0].resetn` follows `O_SW_RESET`: the bench agents share the DUT AXI-port reset.

Sources of the offers around that pulse:

- During the pulse, samples at 1189500 ps and 1190000 ps, DUT S-port `O_AOU_RX_AXI_S_BVALID` and `O_AOU_RX_AXI_S_RVALID` were 0. Offers were 0 and handshakes were 0. `BRESP` and `RRESP` read 0 while VALID was 0. That is the idle encoding of those fields. It is not an observed OKAY, and zero handshakes are not evidence that every response was OKAY. The release sample at 1190500 ps still has both VALIDs at 0.
- The local manager, a bench agent, was offering `I_AOU_TX_AXI_S_AWVALID` and `I_AOU_TX_AXI_S_WVALID` into the DUT. During the reset-low cycle the DUT's `AWREADY` and `WREADY` rose, so those handshakes completed while `resetn` was low. At release both VALIDs were 0.
- The local subordinate, a bench agent, was offering `I_AOU_TX_AXI_M_RVALID` into the DUT. The offered `RRESP` field was 0 and the DUT's `O_AOU_TX_AXI_M_RREADY` was 0, so that offer was not a handshake. At 1190500 ps that VALID fell while READY was still 0. The withdrawn beat belongs to the subordinate model. It is not a DUT S-port response, and it is not a completed response.

Those handshake counts are outside the pulse. In the surrounding window from 0.5 µs to 1.6 µs the wave has 22 S-port B handshakes with `BRESP` 0 and 83 S-port R handshakes with `RRESP` 0. They do not describe the pulse, where offers and handshakes were both 0. No S-port response VALID fell while its READY was 0 in that surrounding window. The earlier wave with the test's own `num_txns` of 20, same seed and `+when=traffic`, had an idle S-port response channel during its pulse as well: 23 B handshakes and 95 R handshakes, all RESP 0, sit in that wave's wider window, and 0 were aborted. The named `+reset=sw` list row drew idle and then queued, aborted 16, and also reported 0 on the bus at `AOU_SW_RESET`. `n_reset_err` stayed 0, so the scoreboard's SLVERR exemption was not entered.

The scoreboard line for the 80-transaction wave is: local→remote 79 writes and 65 reads; remote→local 68 writes and 76 reads; 172 at M ports; 0 error responses; 0 mismatches; 32 aborted by reset; 0 on the bus at `AOU_SW_RESET`; 0 unchecked. The 32 are `abort()` from `reset_flush`, which is the agents dropping transactions as they reset with the core. They are not completed responses, and they did not enter the SLVERR exemption.

The named `+reset=core +when=traffic` run is a different reset. It aborted 14 transactions on `I_RESETN`, reported 0 `AOU_SW_RESET` releases, and was not waved.

### Checks relaxed while recovery runs

`reset_flush(..., bus_reset=1)` is what the logs print as "reset: flushing the environment (AOU_T1_RST_BOTH, bus reset 1)". On that path the bench does the following. The runs in this baseline did take this path whenever the log printed it.

- The AXI monitor, while `resetn !== 1`, skips `check_stable()` and `sample_cycle()`. On a bus reset it forgets in-flight transactions without publishing them and arms `stale_window` (default 10 µs) so a later response on an ID that still owes an aborted request is treated as stale. The one-cycle `resetn` low on the waved run is inside that skip. No log line in this set records a response absorbed as stale.
- `sw_reset_window` marks transactions already on the local managers' monitors as `reset_outstanding` from the APB request until the core reset. The scoreboard then skips a write entirely, and skips SLVERR beats of a read. `n_reset_err` stayed 0 on every run here, so those two skips were not entered.
- `abort()` counts the transaction as aborted and does not compare it as a completed write. That path accounts for the 32, 28, 16, and 14 aborted counts above.
- The flush clears the outstanding, status, LP-config, force-deactivate, debug, credit, RP-map, credit-block, write-order, early-response-table, and RX-granule checkers, and it resets the RX-FIFO checker and the L1 pump.
- The "credit checks off" message did not appear in any log in this set.
- Early-response and watchdog enables were already 0. Nothing in this phase turned them off to obtain a pass.

`aou_t1_sw_reset_test` drained before its software reset: 1 release, 0 aborted, 0 on the bus. `aou_t1_hard_reset_test` likewise counted 0 aborted. Those two passes show recovery after a quiet bus. They do not sample an outstanding S-port response.

## Backpressure

The plusarg alone is not the evidence. The same seed was waved and sampled every 500 ps. Counts are in `backpressure_pin_counts.csv`.

| Run | Interval measured on the pins | Longest hold |
| --- | --- | --- |
| `+st_bp=b` | DUT `O_AOU_RX_AXI_S_BVALID` stayed 1 while the local manager held `I_AOU_RX_AXI_S_BREADY` at 0. 2276 samples. | 245 ns |
| `+st_bp=r` | DUT `O_AOU_RX_AXI_S_RVALID` stayed 1 while the local manager held `I_AOU_RX_AXI_S_RREADY` at 0. 18850 samples. | 295 ns |
| `+st_bp=fdi` | L1-model `fdi_mb0.pl_trdy` (`I_FDI_PL_0_TRDY`) stayed 0 while the DUT's `lp_valid` or `lp_irdy` was 1. 3053 samples. | 268.5 ns |
| `+dp_profile=stall` | S-port `AWVALID` stayed 1 while DUT `AWREADY` was 0. Also BVALID-with-BREADY-low for 25 ns and RVALID-with-RREADY-low for 59 ns. | 331 ns on AW |

`+st_bp=b` stalls the local manager's `b_ready` and the subordinate's `b_lat` (`aou_stress_test`, `set_bursty` up to `stall_max` 300). `+st_bp=r` stalls `r_ready`, `r_beat`, and `r_lat`. `+st_bp=fdi` sets bursty `pl_trdy`, `l1_gap_pct=50`, and `l1_bubble_pct=30`. The FDI monitor's "stalls" counter increments on `pl_stallreq`. It stayed 0 on the FDI run, which matches a stimulus that drives `pl_trdy` and bubbles rather than `pl_stallreq`. The 0 is the stallreq count. The `pl_trdy` low interval is the backpressure that ran.

`+dp_profile=stall` selects `AOU_AXI_TIMING_STALL`, bursty delays on the AXI timing channels with a knob ceiling of 60 cycles. The 331 ns AWREADY-low interval is the DUT withholding `O_AOU_TX_AXI_S_AWREADY` while the manager held AWVALID. At seed 1 the stall and non-stall random tests finished with the same scoreboard counts. The stall profile drained at 5606500 ps and the other at 5934500 ps. The pin intervals are the evidence that ready was withheld.

## Failure classes

| Class | What happened |
| --- | --- |
| Environment and setup | `make setup` exited 0 and fetched the pinned uvm-core, ocah_lib, Z3, and PeakRDL revisions. GNU Make 3.81 cannot run the later Makefile. Build and run used Homebrew `gmake` 4.4.1. That is a host tool, not a bench edit. |
| Unsupported simulator features | VCS is absent, so the Verilator path was used. Verilator's timescale, width, and the Apple clang unknown-warning-option messages did not fail the build under upstream `-Wno-fatal`. Arm AXI4PC is absent; the bench's own AXI monitors ran. |
| Testbench failures | None. The single `SEQPRTZMB` warning per test is the UVM library ending the FDI pump. |
| Suspected DUT failures | None in this list. UVM_ERROR and UVM_FATAL were 0, and the scoreboards that compared memory reported 0 mismatches. |
| Documented expected failures | The `expected_fail.yaml` windows for the open upstream issues were not in this list. Their absence from a passing `1x512-sp64` seed is not a closure of those issues. |

## Scope that remains open

This baseline is one `AOU_TOP` against modeled peers, on one profile, at seed 1, for the scenarios in the table. Still open, and recorded as such in `02_evidence_matrix.csv`:

- The scoreboard SLVERR exemption versus integration guide 3.1.1. These seeds never presented a completing S-port read response at `AOU_SW_RESET`.
- Two real bridges, UCIe mainband retry, UCIe conformance, and AoU specification conformance. The AoU v0.7 and v0.8 texts and UCIe r1.1 chapter 8 are still absent. The 10 RX cancels on sanity are the L1 cancel stimulus. Phase 3 connects two `AOU_TOP` instances through the named profile `oca_fdi_wire_v1` (`03_topology_and_transport.md`). That profile does not close retry or conformance. The software-reset response question stays unexercised and is a mandatory Phase 4 test.
- The full `ci` group, `TB=reg`, `make check-config`, VCS coverage, and any scenario outside the recorded list. `--reseed 1` ran one seed where a testlist names more.
- Early response and the watchdog as enabled features. The runs that were sampled left both enables at 0.
- Outstanding-full, same-ID batch, ID-mismatch, and non-default RX-depth scenarios.
- Issues #131, #132, #136, #146, and #127. This profile was not one of their named windows, and those windows were not re-run.

## Re-running

`python3.12 simulation/experiments/oca_phase2_baseline.py --check` verifies the pin, refuses `080724c` as HEAD, refuses a dirty AoU tree, and checks uvm-core, ocah_lib, and Z3. The default command rebuilds only when `Vtb_top` is missing, runs sanity, then the 15-item list, and copies logs into a new `rerun-<utc>` directory so this recorded tree stays in place. `--observe` repeats the waved reset and backpressure runs. `AOU_ROOT` selects the checkout; the default is `/tmp/tt-oca-harness-aou`.
