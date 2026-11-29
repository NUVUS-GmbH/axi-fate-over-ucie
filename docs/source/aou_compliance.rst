AoU 0.8 implementation status
=============================

Assessment reviewed on **2026-11-29** against the current simulator and the
recorded RTL audits. The simulator-side Basic Profile features are implemented
in the main SystemC data path, within the model boundaries below. This is not
specification-wide or reference-RTL certification.

The AoU v0.8 PDF is the normative source for the selected packing, credit,
activation and profile requirements. Spec2Needs snapshot version 1 contains 28
drafts: 25 specification-derived requirements and three explicitly
project-derived OCA evidence constraints. Each requirement page lists its PDF
page, implementation allocation and acceptance criteria. PDF page numbers are
physical viewer pages; printed page numbers are three lower.

The pinned reference RTL fails the strict AoU 0.8 activation-isolation check
(section 4.4). A tested candidate correction passes eleven captured-wire
audits. The simulator's implementation status does not depend on that RTL.

Model assumptions corrected by AoU 0.8
----------------------------------------

The original transaction model predates the AoU 0.8 requirements import. These
of its assumptions did not hold and are now replaced in the Basic Profile path:

* Section 6.1 defines one credit per **granule**, with independent pools per
  message type and RP, and consumes the whole message cost at its start. The
  earlier one-credit-per-message model is an abstraction; the Python reference
  model still uses it.
* Section 8.3.3 requires **ERROR** on a non-orderly shutdown, suppression of
  transmitted messages and ignoring of received messages, followed by
  implementation-defined recovery through DISABLED and normal activation. Both
  the C++ simulator and the Python reference model now take that path; the
  earlier direct-DISABLED transition was not v0.8 behavior.
* Section 8.4 requires both sending and receiving ActivateAck before ENABLED.
  A configured reactivation delay does not establish the handshake.
* Profile selection is configured before activation, not discovered or
  negotiated by AoU. Additional Profiles need explicit field layouts and must
  preserve the baseline transport and credit rules.

Implemented boundary
----------------------

``src/aou08/protocol.hpp/.cpp`` implements Basic Profile message encodings,
Format 6 granule packing and continuation, protocol headers, per-type/per-RP
credits, and activation/deactivation/ERROR. ``src/sim/aou_runtime.hpp/.cpp``
connects it to AXI acceptance, both UCIe adapters, the link, target execution,
and AXI completion. ``aou.basic08: true`` selects this path.

The binding now supports:

* One to four resource planes, each with independent credit pools and write
  assembly. The common count and capacities are configured before activation.
* 256-, 512- and 1024-bit data vectors; 1--256-beat INCR bursts up to 4 KiB,
  including narrow and unaligned transfers. Invalid widths, byte strobes,
  burst lengths and 4 KiB boundary crossings are rejected.
* 64-bit addresses, including the last addressable bytes; 10-bit wire IDs and
  separate per-ID read/write queues. Reused IDs preserve response order. The auto-ID test crosses the 1,024-ID
  boundary with 1,280 transactions.
* Request USER, PROT, CACHE, QOS and LOCK; WUSER; RUSER/BUSER; RLAST; WSTRB and
  WriteDataFull. The example memory target echoes request USER in responses;
  that echo is a target policy, not an AoU requirement.
* Exclusive reads/writes in the memory target: successful exclusives return
  EXOKAY; an intervening overlapping write invalidates the reservation, and
  the failed exclusive write returns OKAY without modifying memory. This is
  target-model behavior supporting the Basic Profile LOCK fields.
* Every read response beat passes the AXI completion handshake. Completion is
  issued only after the final beat, and a prior error response is retained.
* One bounded, at-most-4-KiB write assembler per RP. Write granules are released
  as beats enter that storage, so a burst larger than a credit pool cannot
  deadlock waiting for all its data before returning any credits. Request
  capacity is retained until the bounded target queue accepts the transaction.
* Firmware-readable local/peer profiles, status, selected protocol/format,
  resource-plane count and credits. Profile writes require DISABLED and reject
  unsupported Additional Profiles rather than masking their values.
* Software-quiesced shutdown driven by ``aou.shutdown_after_run``. It verifies
  AXI completion and transport drain before sending bilateral DeactivateReq,
  waits for DeactivateAck, and reaches DISABLED with zero credit counters.

The target is a memory-model example; it is not a model of every possible AXI
peripheral. AXI5 atomic/poison features and AXIS are outside Basic Profile and
remain separate historical research profiles. AoU does not require inventing
an Additional Profile for them. An Additional Profile needs its own published
field definition before it can be treated as conforming transport.

Transport, buffering and recovery
-----------------------------------

All activation, credit and AXI-equivalent messages use encoded bytes through the
existing link queues. Transaction annotations are stripped before RX delivery;
receive-side effects use decoded fields and IDs. The UCIe adapter supplies
CRC detection, replay, ordering and duplicate suppression. Replayed images do
not consume AoU granules again. UCIe ACK is never an AoU credit return.

``aou08::FdiReceiver`` is a clock-step, 32/64/128/256-byte FDI receive boundary.
Partial flits remain speculative until completion. Valid gaps preserve partial
state; cancellation and link-down discard it. The main path calls it on clock
edges, including final-beat cancellation when CRC fails. TX holds a beat while
modeled TRDY stalls elapse. ``aou.fdi_bytes`` and ``aou.fdi_stall_cycles`` configure
that boundary. Startup models Rx_active_req/Sts before enabling transfer and
checks that Streaming Format 6 is selected.

This remains a timed adapter model: it does not implement a physical UCIe PHY,
sideband capability packets or the CRC LFSR. The header/CRC positions in the
256-byte trace remain adapter placeholders. Clock-step FDI buffering/cancel
verification must not be presented as electrical or physical-link qualification.

Startup and destructive recovery wait for a real bilateral AoU message exchange.
An activation deadline reports failure; it cannot enable a silent peer. LinkError
immediately enters ERROR. Recovery flushes transport, correlation and receive
state, resets credits through DISABLED, and exchanges activation and initial
grants again. Retrain preserves protocol state and replay ownership. Legacy
retry-discard policy is rejected in this mode.

``take_received`` retains RX capacity until ``release``. Final settling checks
all configured RP/type pools and queues. No final accounting repair manufactures
AoU grants. ``aou08_wire.csv`` records actual AoU byte images, direction, sequence,
replay, CRC status and drop status. ``result.json`` identifies the granule credit
model and records available pools, FDI beats/cancels, activations and deactivations.

Firmware register model
-------------------------

These are implementation-defined model addresses, not standardized AoU registers.
The API is ``AouRuntime::read_register`` / ``write_register`` with a side index.

.. list-table::
   :header-rows: 1

   * - Offset
     - Meaning
   * - 0x000
     - Local activity-state enum (read only)
   * - 0x004
     - Configured RP count (read only)
   * - 0x008
     - Streaming at bit 8, selected format in low bits (read only)
   * - 0x100 + RP*8
     - Local ProfileID[25:21], ProfileRev[20:16], ProfileOpt[15:0]; Basic Profile is zero
   * - 0x104 + RP*8
     - Received peer profile (read only)
   * - 0x200 + (RP*5 + type)*4
     - Available granules; type order AW, AR, W, R, B (read only)

Writes to local profile registers require DISABLED. Only Basic Profile zero is
supported. Wrong sides, undefined/unaligned addresses, read-only writes and live
profile changes fail explicitly. Configuration of the RP count and capacities
uses the boot configuration rather than invented on-wire negotiation.

Scope of the OCA reference evidence
-------------------------------------

The OCA reference RTL is implementation evidence, not specification authority.
The historical component comparison (``oca_reference_components_v1``) examines
early responses and watchdog behavior; it does not establish AoU packing,
credit, activation or full-bridge conformance. Its four-entry outstanding
limit, 10 ns tick, early-response eligibility, watchdog and reset policy are
reference/model choices, and a local OKAY does not establish a remote
architectural effect. ``oca_reference_components_v1`` is a component-model
name, not an AoU Additional Profile; its association with :need:`AOU08_PRO_003`
records that boundary.

The three OCA requirements are **project-derived**. Their PDF citations are
contextual support, not statements that the PDF mandates the reference RTL's
particular behavior. Gaps found in the transaction model must not be asserted
as RTL defects without examining that implementation.

Pinned RTL and tested candidate correction
--------------------------------------------

The independent audit built and ran the existing two-AOU_TOP bench against
``tt-oca-harness-aou@701208f6d66b265f5bfae185c542e22a4d449ed7`` without changing
that checkout. The existing ``rw``, ``multi``, ``ids``, ``bp_b``, ``bp_r``,
``bp_trdy``, ``bp_w``, ``buf``, ``early0``, ``early1`` and ``gap`` scenarios report PASS.
**All eleven original captured streams fail
the independent AoU 0.8 decoder** with ``activation is not isolated at G0``.

In the ``rw`` capture, record 3 from side 1 has MsgStart ``0x1001``:

* G0 begins with ``04 20``: ActivateAck.
* G12 begins with ``09 c0``: CrdtGrant.

AoU 0.8 section 4.4, physical PDF page 14, requires activation to be the first
message at G0 with no additional messages in that flit. Thus this is observable
nonconforming output, not an inference from passing or failing device effects.
The source inspection shows non-activation input gates in ``AOU_TX_CORE.sv``
check the activation FIFO-valid signal; the module separately tracks an
activation already in the flit with ``r_act_in_flight``. The candidate patch gates AW/W/AR/R/B and CrdtGrant enqueue while
``r_act_in_flight`` is set, retaining the activation-only flit until its last
chunk drains. The declaration is moved before the new uses.

Evidence lives in ``docs/study/aou08/rtl_audit_summary.json`` and
``tests/fixtures/aou08/rtl_activation_copacked.*``. The fixture records the exact
pin, capture position, bytes and SHA-256. A second fixture,
``rtl_candidate_rw.wire``, preserves a passing candidate capture and verifies
both the patch hash and capture hash. A regression independently checks the
header bytes and requires rejection. Its PASS means the simulator correctly
rejects known-bad traffic; it does not mean the RTL passes conformance.

``scripts/check_aou08_rtl.py`` reproduces the live audit and intentionally exits
nonzero for this pin. It does not normalize the capture or waive the error.
The unmodified pin fails at activation; no later traffic from that run is
credited as conforming. The candidate's complete streams pass the independent
packing/field, activation-order and granule-credit checks, alongside the original
RTL AXI data/response scoreboards. This is captured-wire interoperability
evidence, not a live RTL/C++ endpoint co-simulation or exhaustive qualification.
The earlier ``oca_reference_components_v1`` comparison remains implementation
comparison evidence, not a specification or a Basic Profile qualification.

The audit used a clean checkout and applied
``docs/study/aou08/activation_isolation.patch`` only to a generated build copy.
Its hash and eleven passing scenario results are in
``rtl_candidate_summary.json``. The reference pin is unchanged. The candidate's
verified scope is the existing one-RP, 512-bit AXI / 64-byte FDI pair bench;
other RTL configurations require their own qualification.

Requirement disposition
--------------------------

The original 28 imported requirements remain drafts. This matrix records
implementation/test evidence; it does not approve requirements or certify the
entire specification. In this table, "simulator implementation closed" means
the selected behavior has an implementation and regression evidence within the
stated model scope. It does not mean every acceptance criterion has undergone
independent review, every requirement has been approved, or every function has
a requirement link. Source ``@need-ids`` markers express allocation, not proof
of satisfaction. Current function-level counts are generated on every Sphinx
build in :doc:`_generated/implementation_coverage`.

.. list-table::
   :header-rows: 1
   :widths: 24 46 30

   * - Requirements
     - Implemented and tested
     - Disposition
   * - AOU08_PKG_001--005
     - Literal codec vectors, all start positions, continuation, strict Misc limits; wide fragmented main-path traffic; FDI cancel
     - Simulator implementation covered; strict-0.8 RTL candidate tested, original pin still fails
   * - AOU08_CRD_001--004
     - Whole-message granule debit; independent pools across four RPs; boot validation; bounded downstream and burst storage
     - Simulator implementation closed
   * - AOU08_CRD_005--009
     - Encoded grants, saturation, replay ownership, delayed release, initial advertisement and restoration of every pool
     - Simulator implementation closed
   * - AOU08_ACT_001--006
     - Bilateral activation, readiness checks, ERROR suppression, flush/restart, deadline failure and preserved-state Retrain
     - Simulator implementation closed
   * - AOU08_ACT_007--008
     - Completion-based quiescence, bilateral deactivation, pending receive ownership and zero-credit DISABLED
     - Simulator implementation closed
   * - AOU08_PRO_001--002
     - Basic fields, burst widths, RLAST, USER/attributes, profile-register access and guarded configuration
     - Simulator implementation closed within the memory/FDI model
   * - AOU08_PRO_003
     - Unsupported Additional Profiles rejected; AXIS/AXI5 mappings remain explicitly separate
     - No Additional Profile claimed
   * - AOU08_OCA_001--002
     - Exact RTL pin and provenance, independent source-based wire checks, original reference verdict retained separately
     - Evidence boundary implemented
   * - AOU08_OCA_003
     - Clause matrix and captured counterexample
     - Original pin fails strict 0.8; candidate correction passes eleven audits

Verification and reproduction
--------------------------------

* Full CTest suite (rechecked 2026-11-29): **82/82 passed**, including the historical research tests.
* Component/FDI tests: **11,113 checks**, including literal vectors, all widths,
  3,200 bidirectional messages with delayed consumption over four RPs, and
  cancellation/reset at every FDI beat position. These are checks, not 11,113
  independent conformance scenarios.
* Main-path tests cover 4 KiB bursts, all data widths/RPs, narrow/unaligned and
  top-of-address-space accesses, partial strobes, repeated IDs, exclusives,
  sequence wrap, backpressure, replay, reset/recovery and orderly shutdown.
* Pinned RTL live audit: **eleven legacy PASS results, eleven normative rejects**.
* Candidate RTL patch on the pinned revision: **11/11 original bench checks and
  independent wire audits passed**.
* Recorded UndefinedBehaviorSanitizer run: all **21 AoU tests passed**, including the main
  SystemC binding. No new AddressSanitizer result is claimed.

.. code-block:: sh

   cmake -S . -B build
   cmake --build build -j4
   ctest --test-dir build --output-on-failure
   ./build/ucie_sim --experiment aou08_extended --config configs/aou08_basic.yaml --output /tmp/aou08
   python3 scripts/check_aou08_rtl.py --rtl /path/to/pinned/checkout --output /tmp/aou08-rtl-audit
   python3 scripts/check_aou08_rtl.py --rtl /path/to/pinned/checkout --output /tmp/aou08-rtl-candidate --candidate-patch docs/study/aou08/activation_isolation.patch

The unpatched audit is expected to fail; the candidate command is expected to pass. A physical UCIe
implementation, a reviewed specification-wide qualification matrix and a
conforming independent peer are still prerequisites for an unqualified
full-system compliance claim.
