# UCIe transport candidate review

2026-11-08. This note asks whether an executable die-to-die adapter can replace `oca_fdi_wire_v1` between two `AOU_TOP` instances at pin `701208f6d66b265f5bfae185c542e22a4d449ed7`. It records the FDI contract those instances actually present, the sources that were opened, and one recommendation.

No adapter was integrated. No protocol behavior was added. The pair study, the component study, the V0.5 record, and the unrelated working tree were left as they were. No commit, push, website edit, or upstream issue was made.

The AoU instructions that apply to this pin were read before the RTL: root `AGENTS.md` and `hw/ip/aou/dv/AGENTS.md`. They assign `RTL/`, `csr/`, and `DOC/` to the maintainers and make the UVM bench the only testbench. This phase did not edit that tree. The local checkout used for the reading is `/tmp/tt-oca-harness-aou` at that pin, clean, message “sdc update for cdc path and reset path (#144)”.

## Recommendation

**Path C.** Neither an existing implementation nor a new specification-based reference model is justified on the sources inspected here.

The blocker has two parts.

1. Every executable that was opened is the wrong layer, a stimulus peer, a raw forwarder, or a custom link whose flit, CRC, and state codes are different from the contract below. None of them both connects to the `AOU_TOP` FDI ports and implements UCIe half-flit CRC, a transmit retry buffer, Ack/Nak, duplicate suppression, and `pl_flit_cancel`.
2. The retry procedure those mechanisms need is not fully in the local texts. UCIe 2.0 §3.8 (printed pp. 92–93) and UCIe 3.0 §3.8 (printed p. 93) say the scheme is a simplified version of PCIe Flit Mode retry and then list the differences. The PCIe Base Specification section “Flit Sequence Number and Retry Mechanism” is not in this workspace. A search of Desktop, Documents, and Downloads found no copy of that text and no UCIe 1.1 PDF. The AoU bench cites UCIe r1.1 chapter 8 by section number. That revision is not local either.

A model built from the listed differences, from `oca_fdi_wire_v1`, or from this repository’s SystemC adapter would be supplying the missing procedure. Agreement between two `AOU_TOP` instances and that model would not establish the behavior of a commercial controller, and it would not independently prove the model.

What would move the recommendation:

- Path A becomes available when an executable adapter is obtained whose source, license, and tests show this FDI subset and these mechanisms, on the 256-byte latency-optimized flit rather than a 256-bit custom word.
- Path B becomes available for a bounded model once that incorporated PCIe text is in hand, and the model is scoped to the public UCIe revision being followed. Agreement with the resulting model would still be a comparison against the model.

## What the pair already showed

`docs/study/oca_integration/03_topology_and_transport.md` and `06_final_review.md` stay the record of the pair. Two `AOU_TOP` instances, `FDI_CONFIG=1`, one RP, shared 1 ns core clock and 10 ns APB clock, ran through `oca_fdi_wire_v1`. That module is an in-order beat pipe of depth 16 and a bring-up sequence copied from the L2 bench driver. `pl_flit_cancel` and `pl_stallreq` are tied 0. The module header states that it has no replay buffer, no CRC, and no mainband retry, and that its discard rules are profile assumptions. Phase 6 closed that configuration as evidence of the pipe. It listed CRC, replay, mainband retry, flit cancel, and `pl_stallreq` as absent.

`simulation/oca_integration/phase3/rtl/oca_fdi_wire.sv` is the current stand-in. `simulation/oca_integration/phase3/tb/tb_aou_pair.sv` instantiates both dies with `FDI_CONFIG=1` and `RP0_AXI_DATA_WD=512`, and it toggles `clk` every 0.5 ns. This review does not rerun those tests and does not change their meaning.

## Adapter-facing contract of this AOU_TOP

The name FDI is not the contract. The contract is the port list and the logic behind it at this pin, read against UCIe 2.0 where that text is local. The pair uses one PHY and the 64-byte datapath. The same wrapper also elaborates other widths. A replacement for the pair has to satisfy the 64-byte instance. A claim about the other widths needs those widths.

### Revision the RTL names, and the text that is local

`RTL/AOU_TOP.sv` lines 21–22 call `AOU_FDI_BRINGUP_CTRL` a “UCIe 3.0 FDI state machine”. `RTL/AOU_FDI_BRINGUP_CTRL.sv` lines 89–90 say the `pl_state_sts` encodings are “r1.1 Table 8-1; same in r2.0 and r3.0”. The UVM FDI package and the L2 driver cite UCIe r1.1 §§8.2–8.3 and Table 8-2. UCIe r1.1 is not in the workspace, so those section numbers were not checked against r1.1.

The local public texts put the die-to-die adapter in chapter 3 and FDI in chapter 10. UCIe 2.0 is Revision 2.0, Version 1.0, 6 August 2024, 516 pages. UCIe 3.0 is Revision 3.0, Version 1.0, 5 August 2025, 587 pages. On the RDI signal list, UCIe 2.0 printed p. 454 gives `pl_state_sts` as Reset `0000b`, Active `0001b`, Active.PMNAK `0011b`, L1 `0100b`, L2 `1000b`, LinkReset `1001b`, LinkError `1010b`, Retrain `1011b`, Disabled `1100b`. The same page gives `lp_state_req` as NOP `0000b`, Active `0001b`, L1 `0100b`, L2 `1000b`, LinkReset `1001b`, Retrain `1011b`, Disabled `1100b`. Those are the codes in `AOU_FDI_BRINGUP_CTRL.sv` lines 92–109. FDI’s own state machine is Figure 10-19 (printed p. 484). The extracted text of that figure names the same states and does not reprint the bit codes. The integration guide at this pin, `DOC/integration_guide/integrator.adoc` lines 1098–1173, states the same codes for `O_LP_STATE_REQ` and `O_FDI_FSM_STATE`.

The guide’s older public rendering that mapped LinkError to 2 and Retrain to 3 is not the text at this pin.

### Widths, clocks, and the signals that exist

`packet_def_pkg.sv` lines 88–93 and `AOU_TOP.sv` lines 58–69:

| `FDI_CONFIG` | Value | PHY0 bits | PHY1 bits | Pair |
| --- | --- | --- | --- | --- |
| `FDI_CFG_SP_32B` | 0 | 256 | 512, unused unless `TWO_PHY` | no |
| `FDI_CFG_SP_64B` | 1 | 512 | 512, unused unless `TWO_PHY` | yes |
| `FDI_CFG_SP_128B` | 2 | 1024 | 1024 | no |
| `FDI_CFG_TP_32B_64B` | 3 | 256 | 512 | no |
| `FDI_CFG_TP_64B_128B` | 4 | 512 | 1024 | no |
| `FDI_CFG_SP_256B` | 5 | 2048 | 2048 | no |

`TWO_PHY` is a compile define. The pair does not set it, so only the PHY0 ports exist. `AOU_TOP.sv` lines 360–376 mux `pl_state_sts` and `pl_stallreq` from PHY1 only under that define. Bring-up sideband (`I_PL_INBAND_PRES`, `I_PL_CLK_REQ`, `I_PL_WAKE_ACK`, `I_PL_RX_ACTIVE_REQ`, and the `O_LP_*` outputs) is one set for the module, not one set per PHY.

There is no `lclk` port. Mainband and bring-up are clocked by `I_CLK`. The pair’s `I_CLK` is 1 ns and `I_PCLK` is 10 ns, shared by both dies. UCIe 2.0 §10.2.2 is the FDI clocking section. This profile has no second clock and no CDC.

`I_RESETN` resets the bring-up controller and the FDI data path. `I_PRESETN` resets the APB domain. `AOU_SW_RESET` is an output of the core (`AOU_TOP.sv` line 629, `w_sw_reset`) fed back into the bring-up controller. It is not a reset of the adapter. The wire’s header says `AOU_SW_RESET` and a die `I_RESETN` do not reset the wire.

Ports the adapter must drive or sample on this single-PHY top, from `AOU_TOP.sv` lines 274–317:

| Direction from the adapter | Signal | Width at `FDI_CONFIG=1` |
| --- | --- | --- |
| to LP | `I_FDI_PL_0_VALID`, `I_FDI_PL_0_DATA`, `I_FDI_PL_0_FLIT_CANCEL` | 1, 512, 1 |
| to LP | `I_FDI_PL_0_TRDY`, `I_FDI_PL_0_STALLREQ`, `I_FDI_PL_0_STATE_STS` | 1, 1, 4 |
| from LP | `O_FDI_LP_0_DATA`, `O_FDI_LP_0_VALID`, `O_FDI_LP_0_IRDY`, `O_FDI_LP_0_STALLACK` | 512, 1, 1, 1 |
| to LP | `I_PL_INBAND_PRES`, `I_PL_CLK_REQ`, `I_PL_WAKE_ACK`, `I_PL_RX_ACTIVE_REQ` | 1 each |
| from LP | `O_LP_STATE_REQ`, `O_LP_WAKE_REQ`, `O_LP_CLK_ACK`, `O_LP_RX_ACTIVE_STS`, `O_LP_LINKERROR` | 4, 1, 1, 1, 1 |

The top does not carry `lp_nop_flit`, DLLP, stream ID, `pl_protocol`, `pl_protocol_flitfmt`, `pl_protocol_vld`, the sideband `lp_cfg`/`pl_cfg` credit pair, retimer credit, `pl_error`, `pl_cerror`, `pl_nferror`, `pl_trainerror`, `pl_speedmode`, or `pl_lnk_cfg`. An adapter whose FDI bundle requires the protocol layer to drive those pins does not match this top. `I_SW_ACTIVATE_START` and `I_SW_LINKERROR_INJECT` are software pins, not FDI.

### Flit the 64-byte datapath actually emits

A flit is 256 bytes. At 512 bits the transmit interface steps four times. `AOU_TX_FDI_IF.sv` lines 54–58 set `PHASE_CNT = 256*8/FDI_DATA_WD`, so 4 at this width, and it treats `pl_state_sts == 4'b0001` as Active and `4'b0000` as Reset.

`AOU_TX_CORE.sv` lines 1164–1167 select `g_pack_4step` when the datapath is below 1024 bits. Each step is one 64-byte chunk and 12 granules. The chunk is built as follows (`AOU_TX_CORE.sv` lines 1214–1277):

- State `2'b00`, the first chunk: bits `[15:0]` are `16'b0000_0000_1100_0000`. On a byte lane with byte 0 in bits `[7:0]`, that is byte 0 = `8'hC0` and byte 1 = `8'h00`.
- State `2'b01`: the last 16 bits of the chunk are `16'b0`. Those are flit bytes 126–127.
- State `2'b10`: bits `[15:0]` are the message-credit header when a credit is valid, otherwise 0. That is the start of the second 128-byte half.
- State `2'b11`: the last 16 bits are `16'b0`. Those are flit bytes 254–255.

`AOU_RX_CORE.sv` lines 200–216 describe the half it decodes: bytes 0–1 header, 2–61 granules 0–11, 62–65 message-start, 66–125 granules 12–23, 126–127 CRC. The assigns that follow read granules at byte offsets 2 and 66 and message-start at bytes 62 and 64. They do not read bytes 0–1 of the first half, and they do not read bytes 126–127. Message credit is taken from the first 16 bits of the second half. CRC bytes are stored as zero by the transmitter and ignored by the receiver.

UCIe 2.0 §3.3.4 and Table 3-5 (printed pp. 79–80) are the latency-optimized 256-byte formats. Format 6 is the one in which the protocol layer fills the optional bytes. For those formats the same section says the protocol layer populates bits `[7:6]` of the flit header. In the streaming column of Table 3-5, `00b` in those bits is the adapter NOP and the other encodings are vendor-defined; the protocol layer must not send `00b`. The DUT’s constant `8'hC0` is `[7:6]=11b` and `[5:0]=0`, with byte 1 equal to 0. Table 3-5 with retry puts the upper sequence nibble in byte 0 `[3:0]` and the Ack/Nak field in byte 1 `[5:4]`. This transmitter drives those fields to zero along with the two protocol-identifier bits. The L1 bench agrees with the byte ownership and disagrees with a literal reading of the DUT constant: `aou_flit_item.svh` `clear_adapter_bytes` keeps only byte 0 `[7:6]` and zeros byte 0 `[5:0]`, byte 1, and the four CRC bytes, and its comment says the adapter fills the rest. The DUT is what a replacement has to accept. The receiver’s decision does not depend on those header or CRC bytes.

UCIe 2.0 §3.3.4 also says two CRCs are computed: CRC0 over flit bytes 0–125, CRC1 over bytes 128–253. §3.7 (printed p. 91) gives the polynomial `(x+1)(x^15+x+1) = x^16+x^15+x^2+1`, a 128-byte message with zero extension in the MSB, initial value `0000h`, and bit 0 of byte 0 first. A CRC mismatch makes the flit invalid and a replay must be requested. The same page says the golden generator is `crc_gen.vs` attached to the PDF. The local 2.0 file has no embedded file. The local 3.0 file embeds `crc_gen.vs`, 4871 bytes, 24 lines, SHA-256 `046c635ed251018bf842979f0b377bd4f49ea433e97c336ebc8d47f0a18e01c4`. It is a combinational function from 1024 data bits to 16 CRC bits. It is not an adapter, a replay buffer, or a handshake.

Figure 10-26 (printed p. 492) is the 64-byte datapath mapping of a 256-byte flit: four ordered 64-byte chunks. That is the pair’s beat.

### Handshake the transmit interface implements

`AOU_TX_FDI_IF.sv` lines 67–109, for a multi-beat flit:

- The phase counter advances when the core beat is accepted. Phase 0 is the first beat of the 256-byte flit.
- At phase 0, `pl_stallreq` or a held stall acknowledge forces LP valid and the core ready to 0, and the acknowledge follows `pl_stallreq`. Otherwise LP valid tracks the core valid only while `pl_state_sts` is Active, and the core ready is `pl_trdy` while Active.
- After phase 0, LP valid tracks the core valid while the stall acknowledge is low. The core ready is still `pl_trdy` and Active. The acknowledge stays set only while `pl_stallreq` stays set.
- `lp_irdy` is 0 while `pl_state_sts` is Reset, and otherwise it is the complement of the stall acknowledge.
- `lp_valid` is the valid above only while `lp_irdy` is 1.
- `lp_data` is the core chunk, with no CRC insertion in this module.

UCIe 2.0 §10.3.2 (printed p. 495) describes two legal orders for `pl_stallreq`, `lp_stallack`, and the fall of `pl_trdy` around a state change. The DUT samples a new stall at a 256-byte boundary. A replacement that asserts `pl_stallreq` in the middle of a flit does not get a new acknowledge until the next phase 0, and a stall that is already acknowledged is held only while the request stays high.

`pl_trdy` low is the data backpressure. The wire’s `force_trdy_low` path is a test of that pin. It is not `pl_stallreq`.

### Receive, cancel, and early delivery

`AOU_RX_FDI_IF.sv` lines 25–33 and 80–118. At 512 bits a presented unit is one 128-byte half, two beats. `pl_flit_cancel` is sampled in the cycle after the last beat of that half. It may be alone, or it may coincide with the first beat of the replacement half. The completed half is held for that cycle, and the output valid is gated off when cancel is high, so the half is not delivered. A beat in the same cycle as cancel is stored as beat 0 of the next half. A cancel with valid low clears the beat count.

At 2048 bits the same module presents the whole 256-byte flit as one beat and still gates the output valid with cancel. The pair does not use that width.

UCIe 2.0 §10.2.5 (printed pp. 483–484) describes the same 64-byte datapath. For a latency-optimized flit, `pl_flit_cancel` is asserted one clock after the last chunk of a half that failed CRC. A failure of the first half cancels both halves in the example. A failure of the second half must not make the protocol layer consume the first half twice: one example cancels the replayed first half, and another example avoids presenting it again. The figures are timing drawings. The prose matches the cycle the RX module implements. This review did not redraw the figures.

The receiver delivers a half only after its last beat, and only if that cycle is not a cancel. There is no ready on the RX data pins. The LP cannot refuse a presented beat. Early delivery of a partial half is not what this module does: `O_AOU_RX_HF_VALID` rises on the registering edge after the last beat, and cancel suppresses it.

The L1 driver (`aou_fdi_pl_driver.svh`) can produce that cancel cycle, including a poisoned payload on a cancelled half and a repeat of one to three cancels. It writes the header and CRC bytes from the flit item. It does not compute the §3.7 CRC, and a search of `hw/ip/aou/dv` found no CRC generator. A cancelled half in that driver is a stimulus plan, not a reaction to a computed CRC or a received Nak.

### Link state, activation, and what the LP will request

`AOU_FDI_BRINGUP_CTRL.sv` lines 19–37: the controller brings the link up and then follows the adapter. It requests a link-down only through `lp_linkerror`. It does not restart training. After LinkError, LinkReset, or Disabled it drives NOP, follows `pl_state_sts` to Reset, and waits for `pl_inband_pres`. The comment assigns the restart to software on the UCIe controller, or to the remote die.

The FSM (`lines 218–404`) and the outputs (`lines 431–567`):

- From reset it waits for `pl_state_sts==Reset` and `pl_inband_pres`.
- Wake starts on `I_SW_ACTIVATE_START`, the core’s activate interrupt, or `pl_clk_req`. `lp_wake_req` is then held through Active and Retrain. `pl_wake_ack` advances it to the Active request.
- It drives `lp_state_req=Active` and waits for `pl_state_sts==Active` together with `pl_rx_active_req`.
- `lp_clk_ack` is `pl_clk_req` delayed by one `I_CLK`, in every state (`lines 485–498`).
- `lp_rx_active_sts` can rise only in the states listed at lines 520–531, and only while `pl_rx_active_req` is 1. Once set, it falls only when the request falls (`lines 512–515`). UCIe 2.0 §10.2.7 rule 2 (printed p. 485) requires at least one clock between the request rising and the status rising. The registered status provides that delay when the request and the capable-state condition are true.
- `O_FDI_LINK_UP` is 1 only in the Active FSM state. `O_INT_FSM_IN_ACTIVE`, which the core uses as “link established”, stays 1 through Retrain and L1 and falls on LinkError, LinkReset, Disabled, or Reset (`lines 570–600`).
- Active.PMNAK (`0011b`) is not decoded. The comment says it is ignored.
- The LP requests NOP, Active, or L1. It does not request Retrain, L2, LinkReset, or Disabled (`lines 103–105`). L1 is entered when the adapter reports L1. Leaving L1 uses `pl_clk_req` or a new activation.
- Retrain is followed. Exit drives NOP for one cycle and then Active (`lines 408–422`, `440–441`). UCIe 2.0 §10.3.3.4 is the retraining section. The RTL comment cites r1.1 8.3.3.4 for the NOP-to-Active exit. The r1.1 sentence was not compared. The 2.0 section is present.
- An LP `lp_linkerror` is asserted on entry to LinkError from the LP’s own request, and it is cleared when the adapter reports LinkError (`lines 546–563`). The adapter is expected to remain in LinkError while `lp_linkerror` is 1.
- LinkError does not return to Reset until `pl_state_sts` is Reset and `AOU_SW_RESET` has been seen in that state (`lines 179–200`, `333–336`). The comment cites r1.1 8.3.3.7 for a LinkError that can abandon a flit mid-transfer. The local 2.0 text for LinkError is §10.3.3.7 (printed p. 500). The data-path phase counter is cleared by `I_RESETN`, not by the LinkError state alone. The bring-up hold is how this controller keeps a partial flit from being resumed against a new adapter boundary.

AoU activation is not an FDI handshake. The pair ties `I_SW_ACTIVATE_START` to 0 and writes `AOU_INIT` over APB after both links are Active, as `03_topology_and_transport.md` records. A replacement has to reach Active, with `pl_rx_active_req` high, before that software sequence has a link to use. The adapter does not speak the activation messages.

UCIe 2.0 §10.3.3.1 (printed p. 497) says the lower layer leaves Reset for Active only after it has seen NOP for at least one clock and then Active, and only after the Active-entry sideband handshake. This LP drives NOP until `ST_REQ_ACTIVE`, then Active. It has no sideband port. The sideband exchange is on the adapter’s other side. The wire never performs it. A replacement that only toggles the FDI status pins can still satisfy this LP. It has not performed the sideband handshake the 2.0 rule names.

## Candidates that were opened

Clones used for this reading are under `/tmp/ucie-candidates`. They were not copied into the repository.

| Source | Commit | What it is |
| --- | --- | --- |
| `oca_fdi_wire.sv` | this tree | The pair’s pipe. LP partner and beat buffer. |
| AoU `aou_fdi_pkg` L1 | `701208f` | UVM stimulus and monitor for one DUT’s FDI. |
| AoU `aou_lsm_pkg` L2 | `701208f` | UVM player of the adapter link-state sequence. |
| AoU L3 remote protocol | `701208f` | Remote-die protocol model. Another protocol endpoint. |
| `AOU_TOP` | `701208f` | The protocol-layer bridge the adapter would serve. |
| `ucb-bar/ucie` `D2DAdapter` | `ed92e2098ad9780544258a7a46e6dc9b029e09e4` (2026-11-02) | Chisel die-to-die adapter in a UCIe 3.0 stack. |
| `ucb-bar/ucie` `ProtocolLayer` | same | A protocol layer. Same role as `AOU_TOP`, raw format. |
| `junwang-1115/ucie_chiplet_soc` `chiplet_extension/rtl/d2d_adapter` | `d4486adbba5cc74e7aa034c7a5fdc61e17fbde88` (2026-03-29) | Behavioral link between two custom dies. |
| `wenxiaoyong/UCIe-Controller` | `7ec47ce8ac5492675c56ac197af4c471ce61b2a2` (2025-08-30) | SystemVerilog controller with its own flit and CRC-32. |
| `wiowiztechnologies/ucie-d2d` | `a7d5b5423b52d1d19acbe86c63e9a37dd23c04e8` (2026-01-15) | SystemVerilog D2D block, CRC-32, proprietary. |
| This tree, `src/ucie` `UcieAdapter` | working tree | This repository’s SystemC model. |
| UCIe 3.0 embedded `crc_gen.vs` | attachment of the local 3.0 PDF | Combinational 16-bit CRC function. |

Pages that describe an architecture without source were not treated as implementations. That includes the VLSI Mentor UCIe articles and the WioWiz product page. The product page describes a replay buffer. The repository README and the RTL that was cloned do not contain one.

### `ucb-bar/ucie`

`README.md` describes a UCIe 3.0 stack: protocol layer, die-to-die adapter, logical PHY, analog models, and a TileLink top. RTL is Chisel under `scala/src`. Generation needs Scala and mill. Tests use mill; the analog benches need Xcelium and Rust. The README licenses contributions under BSD-3-Clause. The commit that was cloned has no `LICENSE` file.

`scala/src/uciedigital/d2dadapter/D2DMainbandModule.scala` is a one-beat buffer from FDI to RDI and back. Transmit ready is the free-slot condition, gated by a stall drain. Receive capture is enabled when the RDI state is Active and both `rxActiveReq` and `rxActiveSts` are 1. The file contains no CRC, no sequence number, no replay storage, and no `pl_flit_cancel`. `D2DMainbandModuleTest.scala` tests that buffer and the stall drain. Those tests do not mention CRC or replay.

`FDIInterfaceBundle.scala` has `lpIrdy`, `lpValid`, `lpData`, `plTrdy`, `plValid`, `plData`, the state and wake and clock pairs, `plRxActiveReq`, `lpRxActiveSts`, `plStallReq`, `lpStallAck`, error pins, `plProtocol`, `plProtocolFlitFmt`, `plProtocolVld`, speed and width, and the sideband config credit pair. It has no `plFlitCancel`. A search of `scala/src/uciedigital/interfaces` found no flit-cancel field.

`D2DAdapter.scala` lines 55–62 hard-code `plProtocol` to streaming without management transport and `plProtocolFlitFmt` to raw format. Raw format is the mode in which the adapter is not the CRC and retry engine. The adapter also requires `lpCfg`, `lpCfgVld`, and `plCfgCrd`, which `AOU_TOP` does not have. `plClkReq` is tied 1. `lclk` is `DontCare`.

`ProtocolLayer` is an LP client. Its test pokes `plProtocolFlitFmt` to raw format and checks `lpStateReq`. It is another protocol bridge, in the same role as `AOU_TOP`, and it is not a partner for `AOU_TOP`.

### `junwang-1115/ucie_chiplet_soc`

`flit_packetizer.sv` builds a 256-bit flit from 64-bit words and appends CRC-8, polynomial `8'h07` (`x^8+x^2+x+1`), over the payload. `retry_ctrl.sv` pulses `resend_request` on `crc_error_detected` or `nack_received`, counts to `MAX_RETRIES` (default 4), then raises `link_degraded`, and decays the count after `RETRY_HOLDOFF_CYC` (default 64). `ucie_tx.sv` keeps one `last_flit` and shifts it out again on that pulse. `crc_error` inside `ucie_tx` is tied 0. `link_fsm.sv` has Reset, Train, Active, Retrain, and Degraded, with timeouts 512, 256, and 1024 cycles. There is no FDI port, no `pl_flit_cancel`, no 4-bit `pl_state_sts`, and no Ack/Nak field.

`sim/checkers/retry_checker.sv` requires a resend within 16 cycles of a CRC error and checks that the next fired flit equals the last one. That is a check of this one-flit hold. The benches `tb_ucie_prbs.sv` and `tb_soc_chiplets.sv` instantiate it. This phase did not run them. No `LICENSE`, SPDX line, or copyright notice was found in the README or the adapter RTL that was read.

### `wenxiaoyong/UCIe-Controller`

`rtl/ucie_pkg.sv` sets `FLIT_WIDTH=256` (bits), `CRC_WIDTH=32`, polynomial `32'h04C11DB7`, `RETRY_BUFFER_DEPTH=64`, `MAX_RETRY_COUNT=7`. `ucie_crc_retry_engine.sv` calls `calc_crc32` on 32 bytes, stores flits in an array, and takes an acknowledgement from `rx_flit_in[15:8]` under the comment “implementation dependent”. The retry state machine uses a 10000-cycle timeout comment (“10us timeout at 1GHz”) and stops after `CUSTOM_MAX_RETRY`. Receive valid is the incoming valid while `crc_error` is low. There is no FDI pin, no half-flit boundary, and no `pl_flit_cancel`.

`rtl/d2d_adapter/ucie_d2d_adapter.sv` (module `ucie_d2d_adapter_enhanced`) exposes `protocol_tx_flit`/`protocol_rx_flit` at `FLIT_WIDTH` and a PHY flit of the same width, plus `link_trained` and a 3-bit `power_state`. The README says the project is proprietary, that the architecture phase is complete, and that RTL is in progress. The tree does contain the modules above. `rtl/tb/ucie_controller_tb_minimal.sv` describes itself as a bench “to isolate convergence issues”. This phase did not simulate it. The license line blocks integration even if the flit had matched.

### `wiowiztechnologies/ucie-d2d`

The README marks the license proprietary and lists “Retry/Recovery logic” under what is not included. The clone confirms that split.

`rtl/d2d/ucie_mainband_crc.sv` computes IEEE CRC-32 over bits `[479:0]` of a 512-bit word, appends it in `[511:480]`, and on receive publishes `crc_error` while still driving `fdi_pl_valid` from `rdi_pl_valid`. A failed check is counted. The beat is still presented. There is no replay buffer and no cancel.

`if/ucie_if.sv` uses the names `lp_valid`, `lp_irdy`, `lp_data`, `pl_trdy`, and `pl_valid`. `pl_state_sts` in that interface is one bit, not the 4-bit UCIe code. The interface has no `pl_flit_cancel`, no `pl_stallreq` on FDI, no wake or clock handshake, and no `pl_rx_active_req`. `rtl/ucie_pkg.sv` defines an LTSSM with Detect, Polling, and Config (`4'd1` through `4'd3`). Those codes are not the FDI codes in `AOU_FDI_BRINGUP_CTRL`. `fdi_packet_t` is a custom 512-bit struct (opcode, transaction id, address, 64-bit data), not the 256-byte Format 6 layout.

`rtl/adapters/axi_ucie_adapter.sv` is an AXI bridge onto that struct. It is another protocol adapter. It is not the missing partner between two `AOU_TOP` FDI ports. The CRC benches under `tb/ucie_crc_tb.sv` and `sim/Makefile_crc` belong to this CRC-32 word. This phase did not run them.

### This repository’s SystemC adapter

`src/ucie` `UcieAdapter` (`src/ucie/ucie_adapter.cpp` and the headers beside it) is the model behind the V0.5 record. `docs/study/v05/07_systemc_integration.md` is that record: local SLVERR, an attempt generation, a serial target, and a LinkError residency chosen for that model. The class has replay and credit queues in the SystemC world. It does not instantiate `AOU_TOP` and it has no `lp_valid`/`pl_flit_cancel` ports. `docs/study/v05/source_register.md` already records that the PCIe retry text was absent when that model was classified. This review does not use that model’s sequence rules as the UCIe rule.

### The AoU bench pieces, by layer

L1 (`hw/ip/aou/dv/uvm/env/fdi/aou_fdi_pkg.sv`) is the mainband stimulus peer. It can present a cancel and it can randomize the adapter-owned bytes. It does not check them with the §3.7 polynomial.

L2 (`aou_lsm_driver.svh`) plays the status sequence one LP waits for. The pair reimplemented that sequence inside the wire. Two L2 agents are both on the PL side of one LP. They are not a link between two LPs.

L3 is the remote AoU protocol. Replacing the wire with L3 would put a protocol model where the adapter goes. The pair already replaced L3 with the second `AOU_TOP`.

`AOU_FDI_CHECKER` remains a passive checker. A zero count from it is that checker’s result on the stimulus it saw. The pair ties its peer-activation inputs to 0.

## Evaluation against the open mechanisms

The matrix is `01_coverage_matrix.csv`. The short form:

| Mechanism on this contract | What the opened executables do |
| --- | --- |
| FDI ports and 4-bit state codes | The wire and the AoU L1/L2 peers use these pins. `ucb-bar` has a wider FDI bundle, raw format, and no cancel pin. The other three repositories use different port lists and different state enums. |
| 256-byte Format 6, four 64-byte beats, CRC bytes at 126–127 and 254–255 | Produced by `AOU_TX_CORE` with the CRC bytes left 0. None of the external adapters consume or fill that layout. Their flits are 256 or 512 bits. |
| CRC-16, polynomial of §3.7, 128-byte message | Present only as `crc_gen.vs` in the 3.0 PDF. The wire does not call it. L1 does not call it. The external adapters use CRC-8 or CRC-32, or no CRC. |
| Replay buffer and sequence | Absent in the wire, L1, L2, and `ucb-bar` mainband. Junwang keeps one flit. Wenxiaoyong keeps an array indexed by an 8-bit counter and an ad hoc header slice. WioWiz has none. |
| Ack/Nak | Table 3-5 defines the 2-bit field. No opened adapter drives it. The DUT transmits it as zero and does not read it back. |
| Duplicate delivery | The wire delivers each accepted beat once. `AOU_RX_FDI_IF` drops a cancelled half. Nothing that was opened tracks a sequence number and suppresses a duplicate good flit. The SystemC model has its own rule, and it is not this FDI. |
| Retry limit and escalation | §3.8 sets `REPLAY_TIMEOUT_FLIT_COUNT` to a 9-bit counter that saturates at `1FFh`, with a floor of 375 in the sentence on printed p. 92, and says a replay-timer timeout is a correctable internal error. For `FLIT_REPLAY_NUM` it recommends the PCIe rule for speeds at or below 32.0 GT/s and does not restate the integer. Junwang’s 4 and Wenxiaoyong’s 7 are parameters of those files. |
| Cancel and partial delivery | The RX module implements the cycle in §10.2.5. The wire ties cancel to 0. L1 can drive the cycle as stimulus. `ucb-bar` has no cancel pin. WioWiz presents a beat whose CRC failed. |
| Backpressure | `pl_trdy` and `pl_stallreq` are implemented in `AOU_TX_FDI_IF` as described above. The wire implements `pl_trdy` and ties `pl_stallreq` to 0. `ucb-bar` implements a stall drain on its own FDI bundle. |
| Reset and link state | The bring-up FSM is the LP behavior. The wire can force LinkReset, LinkError, Retrain, and a return to Reset as commands, and its discard rules are the profile’s. `ucb-bar` has an adapter state machine on RDI and FDI status, with raw format and `plClkReq` tied 1. The other controllers use their own LTSSM names. |

Simulator notes, for anything that might later be elaborated beside the pair: the pair’s open simulator of record is Verilator 5.054. `ucb-bar` emits SystemVerilog from Chisel and also lists VCS and Xcelium. Junwang’s README says the benches want a SystemVerilog simulator and names Icarus or a Verilator subset. Wenxiaoyong’s minimal bench is a debug bench and was not run. WioWiz’s makefiles target Verilator. None of those flows was executed in this phase. License blocks integration of Wenxiaoyong and WioWiz regardless of simulator.

## Missing specification material

Local and used:

- UCIe 2.0, for the adapter chapter, the FDI chapter, Table 3-5, §3.7, and §3.8’s list of differences.
- UCIe 3.0, to confirm §3.8 still incorporates PCIe Flit Mode retry in the same opening sentences, and to read the embedded `crc_gen.vs`. The 3.0 FDI chapter is numbered the same way (TOC: §10.2 at printed p. 539). This review did not diff every 3.0 rule against 2.0.
- The AoU RTL, integration guide, and DV sources at `701208f`, for the pin contract.
- The pair documents, for what `oca_fdi_wire_v1` already is.

Absent, and load-bearing:

| Missing text | What it blocks |
| --- | --- |
| PCIe Base Specification, “Flit Sequence Number and Retry Mechanism” | The procedure §3.8 modifies: duplicate detection, rollover, replay scheduling, and the numeric `FLIT_REPLAY_NUM` rule that §3.8 only recommends. |
| UCIe r1.1, including chapter 8 and Table 8-1 / Table 8-2 | The section numbers in `AOU_FDI_BRINGUP_CTRL` and in the UVM FDI sources. The 2.0 encodings on p. 454 match the RTL constants. That is a match to 2.0’s RDI table, not a reading of r1.1. |
| `crc_gen.vs` inside the local 2.0 PDF | The 2.0 page says the file is attached. The file has zero embedded files. The 3.0 attachment fills that one gap for the CRC function only. |
| AoU v0.7 / v0.8 specification text | Any statement that the header constant `8'hC0` or the granule map is the AoU rule, as opposed to the RTL that was read. The phase 6 review already recorded this absence. |
| A commercial controller databook | Any statement about that controller’s retry depth, timeout, or FDI tie-offs. |

§3.8 does state, and a later model could quote, the differences themselves: no selective Nak, no receive retry buffer, 8-bit sequence numbers with maximum 255, at most 127 outstanding unacknowledged flits or the transmit buffer depth if that is smaller, sequence-number handshake on every Active entry from Reset or Retrain with a 128-flit timeout, explicit sequence 0 as an uncorrectable internal error, and RDI Retrain where the PCIe text says Recovery. Those sentences still point at PCIe rules for the conditions they modify. They are not a standalone retry procedure. This review does not fill the gaps from `oca_fdi_wire_v1` or from `UcieAdapter`.

## Why path A is not justified

Integration needs an executable whose FDI side can be connected to the ports in `AOU_TOP.sv` lines 274–317, at 512 bits, and whose mainband fills and checks the §3.7 CRC, keeps a transmit retry buffer, carries Ack/Nak in the header bytes this LP does not interpret, suppresses a duplicate, and drives `pl_flit_cancel` on the cycle `AOU_RX_FDI_IF` implements.

`ucb-bar/ucie` is the closest real stack, and its mainband is a one-beat raw forwarder without cancel. Junwang, Wenxiaoyong, and WioWiz implement other flits and other CRCs. WioWiz and Wenxiaoyong are proprietary. The AoU L1 and L2 blocks are the bench’s own peers. The second `AOU_TOP` is the protocol bridge on the other die, which is why the wire exists. None of these is the missing adapter.

## Why path B is not justified yet

A bounded model would have to implement the retry behavior under test, not only the CRC function and the cancel pin. The CRC function and the cancel cycle can be cited from local 2.0/3.0 text. The sequence machine, the duplicate rule, and the replay-count limit cannot, because they are incorporated by reference and the incorporated text is not here. Writing them from this repository’s SystemC adapter, or from the wire’s “deliver once” rule, would make the model the authority for the rule it is supposed to follow.

If that text is obtained later and a bounded model is built from it, agreement with the model still would not establish a commercial controller and still would not prove the model. The model would be one implementation of the text. A second implementation, or the commercial controller, would remain a separate measurement. Path B is the path to take after the incorporated text is local. It is not justified on the shelf as it stands.

## What this phase did not do

- No RTL or testbench was added under `simulation/oca_integration`.
- The candidate repositories were cloned only for reading. They were not vendored.
- Their simulators were not run. Conclusions about CRC and retry come from the source that was read, not from a passing log.
- `crc_gen.vs` was extracted to `/tmp` to be identified. It was not copied into this tree.
- UCIe 3.0 was not given a line-by-line diff against 2.0. The retry incorporation and the presence of `crc_gen.vs` were checked. The FDI chapter number and the pair-relevant 2.0 sections above were read in 2.0.
