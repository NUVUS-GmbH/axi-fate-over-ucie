# AoU integration scope and environment

2026-11-08. This note records what is required to execute the open Tenstorrent
AXI-over-UCIe bridge with its own modeled UCIe transport and its documented
reset/recovery sequence. It is a scope and pin record. It is not a simulation
result.

No UVM test was built or run in this phase. No protocol behavior was added.
The website, historical result trees, and unrelated working-tree changes were
left as they were. No commit, push, or upstream issue was made.

## Question this phase can answer

The open bridge that can be instantiated is `AOU_TOP` in
`tenstorrent/tt-oca-harness-aou`. Its official verification environment is the
VIP-free SystemVerilog UVM bench at `hw/ip/aou/dv`. That bench places one
`AOU_TOP` against layered models of the remote die: an FDI presentation, a
link-state model, a remote AoU protocol model, and remote AXI. The local AXI
ports and the APB port are also bench agents.

The component study remains
`tt-oca-harness-aou@701208f6d66b265f5bfae185c542e22a4d449ed7`. That commit is
still the AoU repository HEAD. The 27 scenario evaluations, on 26 stimulus
sequences, exercised the early-response controller and its write watchdog.
They did not instantiate `AOU_TOP`, the FDI bring-up controller, the UVM
transport models, or the reset/recovery sequence. Those results stay
component evidence.

`tt-oca-harness` is a separate repository. At the commit inspected here it
vendors an older AoU snapshot and describes its own runner as not yet
accepted against the standalone bench. Harness SoC results and AoU HEAD
results are not combined.

## Pins

| Repository | Role | Commit | Date | Relation to the component study |
| --- | --- | --- | --- | --- |
| `tenstorrent/tt-oca-harness-aou` | AoU RTL, documents, and the UVM bench | `701208f6d66b265f5bfae185c542e22a4d449ed7` | 2026-11-06 | Same commit as the component study. HEAD has not moved. |
| `tenstorrent/tt-oca-harness` | OCA harness. Supplies `ocah_lib` and vendors AoU | `bcdd4ddd116910fac585d2174371cc0f18acc5fd` | 2026-11-08 | Inspected as the harness HEAD. Its vendored AoU is older. |
| `ucie-simulation` | Local component evidence | `cefb3ba5749d198a7f7b2586fba2261a8e8f834d` | recorded in this tree | Contains the component comparison. Later uncommitted work in the tree is outside this note. |

The AoU DV bench does not compile the harness HEAD. `make setup` fetches two
library paths from harness commit `1391eb24074976e694660372281e4d84c5483a7f`
(2026-10-15, `hw/common/dv/vip/ocah_lib/uvm` and
`hw/common/dv/vip/ocah_checker/uvm`). That commit is an ancestor of harness
HEAD, 350 commits behind it. The committed pin is the one CI uses.

The harness `Bender.yml` at `bcdd4ddd` vendors both the AoU RTL and
`hw/ip/aou/dv` at `080724cadbed25fccf24a61ed893d40d7d6ab97c` (2026-10-27).
That commit is 22 commits behind `701208f`. The standalone bench's own
`OPEN_ITEMS.md` says consumption through the harness `run_dv.py` has not been
accepted: one earlier sweep changed about a tenth of the seed-dependent
verdicts, and the follow-up sweep was not completed.

### Changes between the harness vendor pin and `701208f`

These are the commits on `080724c..701208f`. They are listed so the two
snapshots are not treated as one artifact. The component probes apply only
to `701208f`.

RTL and integration behavior:

- `#123` DFT scan mode holds the software reset inactive.
- `#122` removes `CREDIT_MANAGE`. Deactivation follows the project's reading of AoU v0.8.
- `#126` holds activation off after a LinkReset request until `AOU_SW_RESET`.
- `#135` keeps a started TX flit contiguous when low-power mode engages.
- `#147` adds RX half-flit decode and granule stores, carries FLEX as AXI USER in both directions, and adds the 256-byte FDI.
- `#144` updates the SDC for a CDC path and a reset path.

Documents and the bench, at the same range, also change the early-response
table and merged BRESP description (`#153`), FDI bring-up timing (`#150`),
the SRAM-macro contract (`#151`), the always-on splitter (`#130`), coverage,
asymmetric RP mapping (`#124`), and the Verilator pin (`5.052` to `5.054`,
`#140`). A harness checkout at `080724c` does not contain those changes.

## Official environment

Sources, all at `701208f`:

- `README.md`, root `AGENTS.md`, and `hw/ip/aou/dv/AGENTS.md`
- `hw/ip/aou/dv/README.md`
- `hw/ip/aou/dv/docs/AOU_TB_ARCH.adoc`
- `hw/ip/aou/dv/docs/AOU_VPLAN.adoc` and `docs/gen/vplan_matrix.adoc`
- `hw/ip/aou/dv/docs/DECISIONS.md`, decisions D1, D3, D5, D18, and D19
- `hw/ip/aou/dv/OPEN_ITEMS.md`
- `DOC/integration_guide/integrator.adoc` sections 2, 3.1.1, and 7
- `DOC/MAS/software-operation.adoc` for the early-response and watchdog registers
- `RTL/AOU_TOP.sv`, `RTL/AOU_FDI_BRINGUP_CTRL.sv`
- `INTEG/constraints/aou_core_top.sdc`
- `.github/tool-versions.env`, `.github/workflows/uvm-smoke.yml`
- `hw/ip/aou/dv/scripts/get_*.sh`, `requirements.txt`, `aou_sim_cfg.toml`, `testlists/all.toml`

The bench has four tops. Only `TB=t1` (`tb/tb_top.sv`) instantiates `AOU_TOP`
against the layered remote die. `TB=reg` is the register file. `TB=l3_unit`
and `TB=axi_selftest` contain no DUT. The flow of record is the standalone
Makefile. VCS is the development simulator when `vcs` is on `PATH`. Verilator
is the documented open simulator and the one the GitHub `ci` group uses.
Xcelium and Questa paths exist and are untested. There is no commercial VIP.

`tb_top` instantiates:

- `u_dut`: `AOU_TOP`, with `AOU_FDI_BRINGUP_CTRL` and `AOU_CORE_TOP`
- one AXI manager and one AXI subordinate pair per RP
- one FDI mainband interface per PHY, plus the link-state sideband
- an APB agent and the generated register model
- L1 FDI driver, responder, and monitor
- L2 link-state agent and bring-up reference model
- L3 remote AoU protocol agent
- L4 remote AXI model and remote managers
- a byte scoreboard with golden memories
- a software model for activation interrupts
- a reset agent for `I_RESETN` and `I_PRESETN`
- passive `AOU_FDI_CHECKER` instances and the T1 checkers

Checks are intended to live in those always-on checkers. Scenarios supply
stimulus. `scripts/check_run.py` grades a log as PASS, XFAIL, FAIL, or XPASS.
`expected_fail.yaml` ties known DUT failures to GitHub issues. Functional
coverage is counted by the bench's own service because Verilator scores
covergroups as zero. Code coverage comes from the simulator on `COV=1` runs.
This phase produced none of those artifacts.

Named build configurations are in `aou_sim_cfg.toml` and the DV README. They
span 1 to 4 RPs, AXI data widths 256, 512, and 1024, single-PHY FDI widths
32, 64, 128, and 256 bytes, two two-PHY pairs, non-default RX FIFO depths,
and `TX_NXT_PACKING_EN`. The default target is `1x512-sp64`.

## Where each function lives

### Implemented in the AoU RTL

At `701208f`, `AOU_TOP` contains the protocol engine and
`AOU_FDI_BRINGUP_CTRL`. The bring-up controller header describes the four FDI
handshake pairs and `lp_linkerror`. It brings the link up and then follows
the adapter. It requests a link-down only for an error. It does not restart
the link. After LinkError, LinkReset, or Disabled it drives NOP, follows
`pl_state_sts` to Reset, and waits for `pl_inband_pres`. Restarting training
is assigned to software on the UCIe controller, or to the remote die.

The integration guide gives `AOU_TOP` these parameter defaults: 1 RP, AXI
data width 512 bits per RP, `FDI_CFG_SP_32B`, slave outstanding limits 32,
manager outstanding limits 32, RX command/response FIFO depth 44, and RX
write/read granule depth 600 except 960 when `FDI_CFG_SP_256B` is selected.
`AXI_ADDR_WD` is the localparam 64 and `AXI_ID_WD` is the localparam 10.
`TX_NXT_PACKING_EN` defaults to 0. The generated RAL resets `early_bresp_en`
and `wdt_en` to 0. The MAS documents `WDT_THRESHOLD` reset `0xC3500`.

RTL comments and plan item 4.30 describe FLEX as AXI `USER[15:0]` in both
directions, with early write response carrying `BUSER` 0. Plan item 1.14
describes a Basic Profile announcement of 0/0/0 and storage of received
profile fields. The vplan deferred list in the same commit still says the
RTL lacks the ERROR state, the four-granule ActivateReq with profiles, and
FLEX carried as AXI USER. Those two texts are not reconciled here. The
four-granule ActivateReq is not inferred from the profile-field items.

The guide's reset contract, section 3.1.1: `I_RESETN` and `I_PRESETN` are
independent. `I_RESETN` returns the protocol engine, registers, and
activation state to their reset values, leaves the activation FSM
`DISABLED`, clears the RX FIFOs, and on `AOU_TOP` returns the bring-up
controller to Reset. In-flight AXI and an FDI flit already in progress are
abandoned. `AOU_SW_RESET` resets `AOU_CORE`, the AXI port logic, and every
RP's RX FIFO for one `I_CLK` cycle, without quiesce or drain, and
self-clears. The guide says either reset loses every AXI transaction in
flight or queued, including an early-acknowledged write whose data has not
reached the remote die, and that nothing is completed with an error
response. The ports do not keep the AXI protocol across that reset. The
integrator resets the attached AXI agents with `AOU_CORE`, or gives them a
recovery that abandons outstanding transactions, withdraws offers, and
ignores a late response. Only the LinkReset sequence resets with traffic
still pending. PM entry and LinkDisable drain first.

### Implemented in a testbench model

The remote die is entirely models (decision D3). L1 presents FDI beats and
256-byte Format 6 flits, including the UCIe r1.1 §8.2.5 half-flit cancel and
replay patterns in `aou_flit_item`. L2 plays the adapter side of bring-up
and PL-initiated link events, using UCIe r1.1 Table 8-2 encodings. L3 packs,
unpacks, counts credits, and runs activation. L4 is a remote AXI memory.
Local AXI managers and subordinates, the APB agent, the activation software
model, and the reset agent are also bench components.

The scoreboard checks bytes, one response per request, and order within an
ID. A reset-aborted write marks the addressed bytes unknown: they may hold
the old value or the write value until a later checked write. Decision D19
resets the local AXI agents with the DUT AXI-port reset. The AXI monitor's
`stale_window` defaults to 10 µs and absorbs a response on an ID that still
owes an aborted request. That window is a peer model. It is not a generation
bit on the DUT interface.

Decision D18 is the bench's system model for LinkReset, LinkError, and
Disabled. While the link is down, and unless both dies are already quiet,
the model applies `AOU_SW_RESET`, flushes the remote AoU state, restarts the
link through the adapter model, reprograms the last configuration, and
activates again from `DISABLED`. `+sysrst_on_linkdown=0` turns that hook
off. D18 leaves open who resets `AOU_CORE` after a link-down the IP did not
request, and whether a flit already in the TX path must be dropped.

`aou_base_test` calls `randomize_knobs()` unless a test replaces it. Per
seed that chooses AXI timing, write-before-address, read interleaving,
occasional response-ready fill, remote latency, occasional batched write
responses, `pl_trdy` policy, and stand-alone FDI stalls. Those choices are
reproducible from the simulator seed. They are bench stimulus, not DUT
parameters.

### Belonging to a UCIe adapter or controller, and only modeled here

The vplan states that the UCIe die-to-die adapter and PHY below the FDI are
out of the DUT scope. L1 and L2 stand in for the adapter at the FDI. The
bring-up controller is RTL and stops at that interface. Decision D5 says FDI
behavior follows UCIe r1.1 chapter 8, that r2.0 FDI changes are not modeled,
and that sideband and management transport are out of scope because the DUT
has none.

The L1 replay cited above is a half-flit cancel/replay on the FDI. It is not
the UCIe mainband retry buffer, the 375-flit replay timer, or a CRC LFSR.
Plan item 18.26 expects protocol-ID, other header bits, and CRC bytes in the
modeled flit to be zero. Plan item 18.16 says L2 is not implemented: the DUT
never requests L2.

### Absent from the available environment

- A second `AOU_TOP` as the remote die. Decision D3 rejected back-to-back DUTs.
- `AOU_CORE_TOP` integrated without the bring-up controller. Plan item 22.5 is dropped for that reason.
- FIXED and WRAP bursts. The S-port agents are INCR-only. Plan items 4.16 and 4.17 are dropped.
- A side-effecting target. `aou_mem` is a sparse byte memory with error regions and an exclusive monitor. An aborted write becomes an unknown byte, which does not count how many times a non-idempotent operation executed.
- A UCIe mainband retry engine, sideband timeout, and PHY.
- The harness runner as an accepted executor of this bench.
- Any pass, fail, coverage, or waveform from this phase.

Two documents inside `701208f` disagree about a read response during
software reset. Integration guide 3.1.1 says nothing is completed with an
error response. The scoreboard comment says a read outstanding at the
`AOU_SW_RESET` request may return SLVERR, that MAS 7.3.6 defines no response
for it, and that those SLVERR beats are not checked. This phase did not
simulate the pins, so neither sentence is promoted to observed DUT behavior.
The isolated early-response controller still does not emit a replacement B
response on its own reset pin. That probe does not see these pins.

## Bounded profile `oca_aou_t1_1x512_sp64`

Every architectural choice below is a documented `AOU_TOP` parameter or the
documented default DV target `1x512-sp64`. Nothing in the profile is an
experimental override. Seed-dependent bench knobs are named separately and
are not profile parameters.

| Item | Choice | Source |
| --- | --- | --- |
| Top | `AOU_TOP` through `TB=t1` | DV README. `AOU_CORE_TOP` without bring-up is outside the bench. |
| Build | `CONFIG=1x512-sp64` | `aou_sim_cfg.toml` default target |
| Defines | `AOU_RP_COUNT=1`, every `AOU_RPn_DATA_W=512`, `AOU_FDI_CONFIG=1` | same target |
| Endpoints | 1 RP: one S-port manager, one M-port subordinate, one remote model | `RP_COUNT` 1 |
| AXI data / address / ID | 512 bits, localparam 64, localparam 10 | target defines and `AOU_TOP` |
| Bursts | INCR on the S ports | `aou_t1_env_cfg` sets `incr_only` |
| Outstanding | S read 32, S write 32, M read 32, M write 32 | `AOU_TOP` parameter defaults and `AOU_T1_S_MO_CNT` / `AOU_T1_M_MO_CNT` when the build does not override them |
| Early-response table | depth `RP0_S_WR_MO_CNT` = 32 | integration guide section 2 and MAS 3.7.5 |
| FDI | `FDI_CFG_SP_64B` (`FDI_CONFIG` value 1), one PHY, 512-bit PHY0 | `packet_def_pkg.sv`, target define |
| RX storage | AW/AR/B depth 44, W/R depth 600 granules, output register slices on | integration guide defaults for a non-256-byte FDI |
| TX packing register | `TX_NXT_PACKING_EN` 0 | parameter default. `1x512-sp64-nxt` is a different named configuration. |
| Early response | `early_bresp_en` left at reset 0 | RAL reset. Sanity does not call `program_cfg()`. |
| Write watchdog enable | `wdt_en` left at reset 0 | RAL reset. Threshold register reset remains `0xC3500` in the MAS. |
| Core clock | `I_CLK` period 1.000 ns, named 1 GHz | `aou_core_top.sdc` and the bench nominal |
| APB clock | `I_PCLK` period 10.000 ns, named 100 MHz | same SDC. The bench can move the ratio with `pclk_ps`. This profile does not. |
| Reset domains | `I_RESETN` for the core, `I_PRESETN` for the APB side of the async bridge, `AOU_SW_RESET` for `AOU_CORE` and the RX FIFOs | integration guide 3.1.1 and decision D18 |

The RTL parameter default for `FDI_CONFIG` is `FDI_CFG_SP_32B`, while this
profile and the bench's own `` `ifndef AOU_FDI_CONFIG `` use value 1
(`FDI_CFG_SP_64B`). Both values are documented. The profile follows the
named verification default, not the bare RTL parameter default. A 512-bit
RP with a 32-byte FDI is not one of the named `CONFIG` rows.

The one-RP profile does not reach the reported multi-RP failures that need
a narrower merged lane (`#146`) or the throughput windows named for
`1x256-sp32`, `2xmix-tp64_128`, and `4xmix4211-sp128` (`#131`). Those issues
remain open in the RTL. This profile does not retire them.

`aou_sanity_test` still calls `randomize_knobs()`. Its architectural build
is this profile. Its ready delays, remote latency, packer batching, and FDI
stalls are seed 1's draw. A log of that run is the record of those draws.
They are not additional profile settings.

## Smallest executable integration test

The smallest upstream test that instantiates the complete `AOU_TOP` and the
layered transport is `aou_sanity_test`, seed 1, on `TB=t1` and
`CONFIG=1x512-sp64`. `make test` is that pair: `TB` defaults to `t1`,
`TEST` defaults to `aou_sanity_test`, `SEED` defaults to 1, and `CONFIG`
defaults to the sim-config default target.

`aou_sanity_test_seq` does four steps: `link_up()`, `activate()` from a
random side and order, `traffic()` of `num_txns` transactions in both
directions, and `drain()`. `num_txns` defaults to 100. The sequence does not
call `program_cfg()`, `sw_reset()`, `hard_reset()`, or `link_event()`. It
does not execute the reset/recovery sequence. Drain waits up to
`drain_timeout` cycles, which defaults to 200000, and then reports `T1-V08`.
That timeout is a test bound.

The documented bring-up group `smoke` adds `aou_t1_slice_test`,
`aou_t1_deact_test`, and `aou_fdi_t1_bringup_test`. The reset and link-down
scenarios are elsewhere, principally `aou_reset_test` and
`aou_link_event_test` variants in `testlists/lifecycle.toml` and
`testlists/fdi.toml`. They are the tests that correspond to the documented
recovery sequence. They are not the smallest integration test, and they were
not run.

### Dependencies required before that test can run

From `hw/ip/aou/dv`, with the AoU checkout at `701208f`:

```sh
make setup
make test SIM=verilator LSF=0
```

`SIM=verilator` is required on a machine without `vcs`, because the Makefile
selects VCS when `vcs` is on `PATH`. `LSF=0` is required when the run must
stay on the current host. If `bsub` is on `PATH` and `LSF` is left unset,
the Makefile submits the build and the run.

`make setup` fetches, into the git-ignored `.deps/` tree:

| Dependency | Pin |
| --- | --- |
| Accellera `uvm-core` | `78c06547a2a0a29b3dc9dcafae62b75b2ff61544` (2024-09-03, subject `official_release_3_1`). The bench text calls this uvm-core 2020.3.1. |
| `ocah_lib` sparse checkout | `tenstorrent/tt-oca-harness@1391eb24074976e694660372281e4d84c5483a7f` |
| `z3-solver` | Python package `4.15.3.0`, Z3 version `4.15.3`. Verilator `randomize()` needs it at run time. |
| PeakRDL | versions in `requirements.txt`: `peakrdl==1.5.0`, `peakrdl-cli==1.5.0`, `peakrdl-uvm==2.4.0`, plus the other PeakRDL lines in that file. `PyYAML` is also listed. |
| `pywellen` | `0.25.6`, used by the wave tools |

Also required: Python 3.9 or later, GNU Make, Git, a C++ compiler, and
Verilator 5.052 or later with `--timing`. CI pins Verilator `5.054` and
runs the `ci` group, not only sanity, on Ubuntu 24.04 with Python 3.12.
Verible `v0.0-4298-g085eef05` is the lint pin. It is not required to run
`aou_sanity_test`. Arm AXI4 protocol checker BP063 is optional, separately
licensed, and absent unless the user supplies a tarball. Without it the
bench uses its own AXI checks.

This host has Verilator 5.054 and Python 3.14.7. It does not have `vcs`,
`bsub`, or `verible-verilog-lint`. Python 3.14 meets the stated 3.9 minimum
and is not the CI interpreter. None of that was used to elaborate or run
the bench. `make setup` was not executed, so the fetched checkouts and the
pip packages were not materialized in this phase.

A Verilator T1 build is documented as several minutes. The full regression
is about 27 builds and about 5300 runs on VCS. That regression is not the
smallest test.

## Evidence already in this tree, and what it is

| Evidence | What it covers | What it leaves open |
| --- | --- | --- |
| `docs/study/oca_reference/` and `simulation/results/oca_boundary_review/` | 27/27 scenario evaluations of the early-response controller and write watchdog at `701208f`, including backpressure, four outstanding slots, a full address FIFO, a four-beat write, and reset at that component's reset pin | No `AOU_TOP`, FDI, activation, RX FIFO, software-reset sequence, or target memory |
| `src/oca/` profile `oca_reference_components_v2` | The same component contract in SystemC, on an experimental 10 ns clock | Same boundary. The 10 ns clock is not the 1 GHz / 100 MHz profile above. |
| `docs/study/v05/07_systemc_integration.md` | This repository's own master, bridge, and flit schedule | A different model. Its local SLVERR, attempt generation, and serial target are not observations of `AOU_TOP`. |

The component reset pair remains the relevant boundary for stale responses.
With early response off, the isolated controller accepted an injected old
response and a new response of the same ID as the same observation. The
study already states that the old response was injected at that interface
and was not shown to survive transport, activation, or the RX FIFOs.
`AOU_CORE_RP` contains additional ID-check logic that the probe did not
simulate.

## Claims blocked by missing sources

| Missing source | Claim it blocks |
| --- | --- |
| AoU specification v0.7 and v0.8 text. The README points to Open Chiplet Atlas. The text is not in either public repository or this workspace. | Any statement that a bench rule, or a future passing run, is AoU conformance. The bench's `AOU-R*` citations cannot be checked against the specification here. |
| UCIe r1.1, the revision named for FDI chapter 8 and Table 8-2. This workspace has UCIe 2.0 and 3.0 PDFs. | Treating the L2 model, the README's "UCIe 3.0 FDI" wording, and the local UCIe 2.0/3.0 transport model as one contract. The bring-up header says "the UCIe specification" without a revision. |
| A run of `aou_sanity_test`, and of the reset and link-event scenarios | Any pass, fail, coverage, cycle count, or waveform claim for the integrated bridge. Existence of a test is not execution. |
| The open D18 item: who resets `AOU_CORE` after a link-down it did not request, and whether a TX-path flit must be dropped | A closed recovery contract for link-downs other than the LinkReset the IP requests itself. |
| The scoreboard comment versus integration guide 3.1.1 on SLVERR during `AOU_SW_RESET` | A single statement that the full bridge does, or does not, drive an error response on that reset. |
| Arm BP063 | Use of Arm's AXI4 protocol checker. The bench's own AXI checks remain the available checker. |
| VCS, and the uncompleted harness sweep | The documented full-regression and VCS coverage numbers, and any claim that the harness runner reproduces the standalone bench. |
| A non-idempotent target and a mainband retry engine | Exactly-once remote execution after replay or after software reissue. The byte memory and the FDI half-flit replay do not supply that measurement. |

Upstream issues already filed against the RTL, and not re-tested here,
include `#131` (TX throughput on three named configurations), `#127`
(requests in an ActivateAck flit under `+v0p9draft`), `#132` (a WLAST
assertion on assertion builds), `#136` (outstanding counters wrap at 1024),
and `#146` (ReadData credit when a wider port is mapped onto a narrower
lane). The bounded profile does not include the configurations and plusargs
those reports name. It also does not show that the RTL on `1x512-sp64` is
free of them.

## What has to be true before forward progress is claimed

The bench does not prove that every legal stimulus completes. A later run
can support a bounded progress statement only under assumptions that the
run actually established:

- the build is the profile above, or another named `CONFIG` written down
- `early_bresp_en` and `wdt_en` are at the values the test programmed
- the link reaches the state `link_up()` requires, within `link_timeout` (default 20000 cycles)
- the remote model returns credits and eventually accepts or presents responses
- `pl_trdy` and AXI ready are not held low for the whole run
- after LinkError, LinkReset, or Disabled, the system model performs the D18 sequence, and the AXI peers follow integration guide 3.1.1
- drain either finishes with nothing outstanding or hits `T1-V08`

The write watchdog, when enabled, counts cycles without an AW or remote B
handshake while writes are outstanding. Expiry sets a status bit and an
interrupt. It does not complete the AXI transaction. The component probes
already showed that, at the isolated controller. They did not show it at
`AOU_TOP`.
