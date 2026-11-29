Related to #127. This proposes strict AoU 0.8 activation-flit isolation for maintainer discussion. Issue #127 already documents this behavior and a proposed future relaxation allowing one CrdtGrant after ActivateReq/Ack and responses after DeactivateReq. This patch deliberately holds all six non-activation inputs, so it is broader than the narrowed request-only fix discussed there. It does not claim to close the specification decision or all follow-ups in #127.

An activation message can share its flit with a credit grant after the activation FIFO becomes empty but before the activation flit drains. On main at `c2e603848281d518c47b5e92f66a4ff6a5faf910`, a captured flit contains ActivateAck at G0 and CrdtGrant at G12 (`MsgStart = 0x1001`). AoU 0.8 section 4.4 requires activation to be alone in its flit at G0.

Gate AW/W/B/AR/R and CrdtGrant readiness with the existing `r_act_in_flight` state in addition to activation FIFO valid. This keeps other messages out until the activation flit's final chunk drains.

Validation:
- Unmodified main: all 11 external pair-bench scenarios pass their existing checks, but all 11 captured streams fail an independent AoU decoder with `activation is not isolated at G0`. Configuration: one resource plane, 512-bit AXI, 64-byte FDI; Verilator 5.054.
- Candidate commit `580f9b357b614ab14d2d0faefe4e6e3f92b6fcca` on current main: all 11 pair scenarios and all 11 independent captured-wire audits pass.
- Repository public-content check: clean.
- The repository-required full UVM regression has not run; its UVM/OCAH dependencies are not installed in this checkout. This PR is a draft pending that regression and maintainer review. External captured-wire checks do not replace the official regression or establish full conformance.

Scenarios: rw, multi, ids, bp_b, bp_r, bp_trdy, bp_w, buf, early0, early1, gap.
