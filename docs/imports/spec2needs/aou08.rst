..
   Spec2Needs requirements snapshot. Sphinx ignores this comment.
   version: 1
   filename: axi-over-ucie-aou-specification-revision-0-8-from-open-chiplet-atlas-requirements-v1.rst
   project: AXI over UCIe (AoU) Specification, Revision 0.8 from Open Chiplet Atlas
   published: 2026-11-29T18:03:19.552Z
   sha256: 55423e2ba7d1c64f9020c22efd5c50ca381e7693cbe8b787d847644ca117f1f1
   label: AoU 0.8 backlog: packing, credits, activation and OCA provenance
   ids: ACT_001 ACT_002 ACT_003 ACT_004 ACT_005 ACT_006 ACT_007 ACT_008 CRD_001 CRD_002 CRD_003 CRD_004 CRD_005 CRD_006 CRD_007 CRD_008 CRD_009 OCA_001 OCA_002 OCA_003 PKG_001 PKG_002 PKG_003 PKG_004 PKG_005 PRO_001 PRO_002 PRO_003
   Put these Sphinx-Needs ids in the source that implements them, for example: implements: REQ_001

AXI over UCIe (AoU) Specification, Revision 0.8 from Open Chiplet Atlas Requirements
====================================================================================

.. needtable::
   :columns: id, title, status, type
   :style: table

.. req:: Five-state activation lifecycle
   :id: ACT_001
   :status: draft
   :tags: functional;aou08;normative;implementation-gap;act

   The AoU interface shall represent DISABLED, ACTIVATE, ENABLED, DEACTIVATE, and ERROR and enforce the message permissions and transitions in section 8.4.

   **Need:** `ACT_001 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?need=ACT_001>`__

   **Source:** `page 43 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?page=43>`__ (`PDF <https://spec2needs.vercel.app/api/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5/documents/877d5013-fada-4098-9bdc-ee2c82e77c3d/file#page=43>`__).

   **Rationale:**
   AoU v0.8; PDF page 43 (printed page 40). Implementation allocation: LinkStateMachine; AouState; AouEndpoint::run. Current assessment: current simplified states are insufficient. Traceability is not implementation or verification evidence.

   **Acceptance Criteria:**

   - Exercise all five states with allowed and forbidden message traffic.
   - Keep UCIe transport state distinct from AoU protocol state.

.. req:: Disabled credit reset and activation entry
   :id: ACT_002
   :status: draft
   :tags: functional;aou08;normative;implementation-gap;act

   On entering DISABLED, the endpoint shall discard received transmit credits and restore receive credits to their initial capacities without advertising them. Only ActivateReq may be transmitted; sending or receiving ActivateReq shall enter ACTIVATE.

   **Need:** `ACT_002 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?need=ACT_002>`__

   **Source:** `page 46 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?page=46>`__ (`PDF <https://spec2needs.vercel.app/api/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5/documents/877d5013-fada-4098-9bdc-ee2c82e77c3d/file#page=46>`__).

   **Rationale:**
   AoU v0.8; PDF page 46 (printed page 43). Implementation allocation: CreditManager::reinitialize; LinkStateMachine; AouEndpoint::run. Current assessment: local refill incorrectly conflates transmit and receive credit state. Traceability is not implementation or verification evidence.

   **Acceptance Criteria:**

   - Enter DISABLED with nonzero transmit credits and verify they are discarded.
   - Block data and credit advertisements; verify both local and remote ActivateReq entry paths.

.. req:: Bilateral activation acknowledgement
   :id: ACT_003
   :status: draft
   :tags: functional;aou08;normative;implementation-gap;act

   In ACTIVATE, the endpoint shall send ActivateReq if not already sent, respond promptly to a received ActivateReq with ActivateAck, and enter ENABLED only after both sending and receiving ActivateAck. It may send credits after sending ActivateAck and receive credits after receiving ActivateAck.

   **Need:** `ACT_003 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?need=ACT_003>`__

   **Source:** `page 47 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?page=47>`__ (`PDF <https://spec2needs.vercel.app/api/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5/documents/877d5013-fada-4098-9bdc-ee2c82e77c3d/file#page=47>`__).

   **Rationale:**
   AoU v0.8; PDF page 47 (printed page 44). Implementation allocation: LinkStateMachine::run; LinkStateMachine::reactivate; AouEndpoint::run. Current assessment: configured delay directly enables both endpoints. Traceability is not implementation or verification evidence.

   **Acceptance Criteria:**

   - Delay each direction's ActivateAck independently and confirm ENABLED is withheld.
   - Verify early credit exchanges respect the separate send/receive acknowledgement gates.

.. req:: UCIe prerequisites and separate handshake flits
   :id: ACT_004
   :status: draft
   :tags: functional;aou08;normative;implementation-gap;act

   AoU initialization shall begin after UCIe negotiates Streaming Protocol and Format 6 and permits flit transfer. ActivateReq and ActivateAck sent by one endpoint shall occupy different flits.

   **Need:** `ACT_004 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?need=ACT_004>`__

   **Source:** `page 48 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?page=48>`__ (`PDF <https://spec2needs.vercel.app/api/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5/documents/877d5013-fada-4098-9bdc-ee2c82e77c3d/file#page=48>`__).

   **Rationale:**
   AoU v0.8; PDF page 48 (printed page 45). Implementation allocation: LinkStateMachine::run; AouEndpoint::run. Current assessment: negotiation and on-wire activation are abstracted. Traceability is not implementation or verification evidence.

   **Acceptance Criteria:**

   - Prevent AoU data transfer before transport initialization and protocol activation.
   - Verify the two activation opcodes cannot be co-packed.

.. req:: Non-orderly shutdown enters ERROR
   :id: ACT_005
   :status: draft
   :tags: functional;aou08;normative;implementation-gap;act

   When a detected event invalidates AoU interface synchronization, including an inconsistent state Req/Ack, the endpoint shall enter ERROR, transmit no messages, and ignore received messages.

   **Need:** `ACT_005 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?need=ACT_005>`__

   **Source:** `page 44 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?page=44>`__ (`PDF <https://spec2needs.vercel.app/api/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5/documents/877d5013-fada-4098-9bdc-ee2c82e77c3d/file#page=44>`__).

   **Rationale:**
   AoU v0.8; PDF page 44 (printed page 41). Implementation allocation: LinkStateMachine::enter_link_error; enter_link_reset; emergency; AouEndpoint::run. Current assessment: existing direct-DISABLED claim does not implement revision 0.8 ERROR. Traceability is not implementation or verification evidence.

   **Acceptance Criteria:**

   - Inject ActivateReq while ENABLED and check ERROR.
   - For the configured link-error detector, inject its trigger and verify both transmit blocking and receive suppression.

.. req:: Recovery through DISABLED and reinitialization
   :id: ACT_006
   :status: draft
   :tags: functional;aou08;normative;implementation-gap;act

   After ERROR, an implementation-defined recovery mechanism shall ultimately return the interface to DISABLED and reinitialize it through the normal activation sequence before data exchange resumes.

   **Need:** `ACT_006 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?need=ACT_006>`__

   **Source:** `page 47 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?page=47>`__ (`PDF <https://spec2needs.vercel.app/api/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5/documents/877d5013-fada-4098-9bdc-ee2c82e77c3d/file#page=47>`__).

   **Rationale:**
   AoU v0.8; PDF page 47 (printed page 44). Implementation allocation: LinkStateMachine::reactivate; enter_link_error; enter_link_reset; emergency. Current assessment: recovery delay and retry policy are model choices; normal activation exchange missing. Traceability is not implementation or verification evidence.

   **Acceptance Criteria:**

   - Verify ERROR -> DISABLED -> ACTIVATE -> ENABLED with credits re-established.
   - A delay expiry alone must not substitute for peer activation acknowledgements; recovery shall not manufacture a transaction completion.

.. req:: Quiesced deactivation request
   :id: ACT_007
   :status: draft
   :tags: functional;aou08;normative;implementation-gap;act

   DeactivateReq shall be sent only after the link has been quiesced and previously issued requests have fully completed; after sending it the endpoint shall send no further Request messages. Software-quiesced operation shall be supported; hardware-assisted quiescence is optional.

   **Need:** `ACT_007 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?need=ACT_007>`__

   **Source:** `page 44 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?page=44>`__ (`PDF <https://spec2needs.vercel.app/api/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5/documents/877d5013-fada-4098-9bdc-ee2c82e77c3d/file#page=44>`__).

   **Rationale:**
   AoU v0.8; PDF page 44 (printed page 41). Implementation allocation: LinkStateMachine; AouEndpoint::run. Current assessment: orderly deactivation sequence absent. Traceability is not implementation or verification evidence.

   **Acceptance Criteria:**

   - Hold a request incomplete and check DeactivateReq remains withheld.
   - After DeactivateReq, block new requests and distinguish normal deactivation from forced error shutdown.

.. req:: Deactivation drain and acknowledgements
   :id: ACT_008
   :status: draft
   :tags: functional;aou08;normative;implementation-gap;act

   During DEACTIVATE the endpoint shall transmit pending Data and WriteResp messages, including responses to requests received after its DeactivateReq; acknowledge received DeactivateReq promptly; and enter DISABLED only after sending and receiving DeactivateAck. Request credits shall continue after DeactivateReq and may continue after DeactivateAck.

   **Need:** `ACT_008 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?need=ACT_008>`__

   **Source:** `page 47 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?page=47>`__ (`PDF <https://spec2needs.vercel.app/api/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5/documents/877d5013-fada-4098-9bdc-ee2c82e77c3d/file#page=47>`__).

   **Rationale:**
   AoU v0.8; PDF page 47 (printed page 44). Implementation allocation: LinkStateMachine; AouEndpoint::run; CreditManager. Current assessment: orderly drain and credit permissions absent. Traceability is not implementation or verification evidence.

   **Acceptance Criteria:**

   - Deliver a late incoming request and verify its response is not suppressed by the local deactivation request.
   - Delay peer DeactivateAck and verify DISABLED is withheld.

.. req:: Granule credits consumed at message start
   :id: CRD_001
   :status: draft
   :tags: functional;aou08;normative;implementation-gap;crd

   The transmitter shall consume one credit per granule of the complete message, including active-profile extensions, from the corresponding message-type pool at message start, including when the message spans flits.

   **Need:** `CRD_001 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?need=CRD_001>`__

   **Source:** `page 33 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?page=33>`__ (`PDF <https://spec2needs.vercel.app/api/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5/documents/877d5013-fada-4098-9bdc-ee2c82e77c3d/file#page=33>`__).

   **Rationale:**
   AoU v0.8; PDF page 33 (printed page 30). Implementation allocation: CreditManager::try_acquire; AouEndpoint::run. Current assessment: try_acquire consumes one credit per abstract message. Traceability is not implementation or verification evidence.

   **Acceptance Criteria:**

   - With N-1 credits, a message of N granules cannot start; with N credits it can and consumes N.
   - A cross-flit continuation must not consume the same credits twice.

.. req:: Independent type and resource-plane pools
   :id: CRD_002
   :status: draft
   :tags: functional;aou08;normative;implementation-gap;crd

   AoU flow control shall maintain independent WriteReq, ReadReq, WriteData, ReadData, and WriteResp credit pools per implemented resource plane. WriteDataFull shall use WriteData credits.

   **Need:** `CRD_002 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?need=CRD_002>`__

   **Source:** `page 33 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?page=33>`__ (`PDF <https://spec2needs.vercel.app/api/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5/documents/877d5013-fada-4098-9bdc-ee2c82e77c3d/file#page=33>`__).

   **Rationale:**
   AoU v0.8; PDF page 33 (printed page 30). Implementation allocation: CreditManager; World credit arrays. Current assessment: generic pools lack complete per-type/per-RP semantics. Traceability is not implementation or verification evidence.

   **Acceptance Criteria:**

   - Exhaust each pool independently and confirm another type/RP remains eligible.
   - Verify WriteData and WriteDataFull debit the same type pool.

.. req:: Resource-plane capability agreement
   :id: CRD_003
   :status: draft
   :tags: functional;aou08;normative;implementation-gap;crd

   Boot configuration shall restrict both partners to the resource-plane count supported by the less capable partner, with no more than four RPs.

   **Need:** `CRD_003 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?need=CRD_003>`__

   **Source:** `page 34 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?page=34>`__ (`PDF <https://spec2needs.vercel.app/api/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5/documents/877d5013-fada-4098-9bdc-ee2c82e77c3d/file#page=34>`__).

   **Rationale:**
   AoU v0.8; PDF page 34 (printed page 31). Implementation allocation: CreditManager::configure; OCA profile configuration. Current assessment: no normative partner capability configuration. Traceability is not implementation or verification evidence.

   **Acceptance Criteria:**

   - Configure partners supporting four and two RPs and allow only the two common RPs.
   - Check no grants or messages target a disabled RP.

.. req:: Zero credits for unimplemented channels
   :id: CRD_004
   :status: draft
   :tags: functional;aou08;normative;implementation-gap;crd

   For an asymmetric AoU instance, initialized credits for unimplemented receive channels shall be zero.

   **Need:** `CRD_004 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?need=CRD_004>`__

   **Source:** `page 34 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?page=34>`__ (`PDF <https://spec2needs.vercel.app/api/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5/documents/877d5013-fada-4098-9bdc-ee2c82e77c3d/file#page=34>`__).

   **Rationale:**
   AoU v0.8; PDF page 34 (printed page 31). Implementation allocation: CreditManager::configure; CreditManager::reinitialize. Current assessment: generic depth initializes every configured pool uniformly. Traceability is not implementation or verification evidence.

   **Acceptance Criteria:**

   - For an initiator-only endpoint, verify no receive credits for AW/AR/W message types.
   - Verify implemented response-channel capacities remain independently configured.

.. req:: Credit grant accumulation and destination
   :id: CRD_005
   :status: draft
   :tags: functional;aou08;normative;implementation-gap;crd

   Received MsgCredit and CrdtGrant advertisements shall update the appropriate FDId, RP, and type counter. If both methods grant the same pool in one flit, their decoded grants shall be added.

   **Need:** `CRD_005 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?need=CRD_005>`__

   **Source:** `page 34 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?page=34>`__ (`PDF <https://spec2needs.vercel.app/api/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5/documents/877d5013-fada-4098-9bdc-ee2c82e77c3d/file#page=34>`__).

   **Rationale:**
   AoU v0.8; PDF page 34 (printed page 31). Implementation allocation: CreditManager::on_return; UcieAdapter receive. Current assessment: on_return has no grant amount or addressing. Traceability is not implementation or verification evidence.

   **Acceptance Criteria:**

   - Advertise the same pool via both methods and verify their sum once.
   - Verify a grant for one FDId/RP/type does not alter another pool.

.. req:: Credit counter saturation
   :id: CRD_006
   :status: draft
   :tags: functional;aou08;normative;implementation-gap;crd

   When partner-advertised credits exceed a credit counter's representable maximum, the counter shall saturate at that maximum without wraparound or resetting to zero.

   **Need:** `CRD_006 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?need=CRD_006>`__

   **Source:** `page 34 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?page=34>`__ (`PDF <https://spec2needs.vercel.app/api/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5/documents/877d5013-fada-4098-9bdc-ee2c82e77c3d/file#page=34>`__).

   **Rationale:**
   AoU v0.8; PDF page 34 (printed page 31). Implementation allocation: CreditManager::on_return; CreditManager::audit. Current assessment: on_return increments without saturation; fault injection remains a separate model facility. Traceability is not implementation or verification evidence.

   **Acceptance Criteria:**

   - Apply an excessive grant just below maximum and verify saturation.
   - Verify subsequent consumption proceeds from the saturated value.

.. req:: MsgCredit encoding
   :id: CRD_007
   :status: draft
   :tags: functional;aou08;normative;implementation-gap;crd

   MsgCredit shall encode WREQCRED, RREQCRED, WDATACRED, RDATACRED, WRESPCRED and RP according to Table 16; three-bit grant values shall decode to 0, 1, 4, 8, 16, 32, 64, 128 credits, while two-bit WRESPCRED shall use only 0, 1, 4, 8.

   **Need:** `CRD_007 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?need=CRD_007>`__

   **Source:** `page 35 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?page=35>`__ (`PDF <https://spec2needs.vercel.app/api/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5/documents/877d5013-fada-4098-9bdc-ee2c82e77c3d/file#page=35>`__).

   **Rationale:**
   AoU v0.8; PDF page 35 (printed page 32). Implementation allocation: CreditManager; OCA header codec. Current assessment: encoded grant processing absent. Traceability is not implementation or verification evidence.

   **Acceptance Criteria:**

   - Exhaustively check all grant encodings and bit positions.
   - Reject a configured RP selection beyond the implementation's supported range.

.. req:: Uncredited Misc and unsupported RP grants
   :id: CRD_008
   :status: draft
   :tags: functional;aou08;normative;implementation-gap;crd

   The endpoint shall accept and act on Misc messages without requiring message credits. CrdtGrant fields for unsupported resource planes shall be zero.

   **Need:** `CRD_008 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?need=CRD_008>`__

   **Source:** `page 35 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?page=35>`__ (`PDF <https://spec2needs.vercel.app/api/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5/documents/877d5013-fada-4098-9bdc-ee2c82e77c3d/file#page=35>`__).

   **Rationale:**
   AoU v0.8; PDF page 35 (printed page 32). Implementation allocation: CreditManager; AouEndpoint::run. Current assessment: generic message pool must not gate Misc traffic. Traceability is not implementation or verification evidence.

   **Acceptance Criteria:**

   - With all data pools empty, process activation and CrdtGrant messages.
   - Decode generated CrdtGrant messages and check all unsupported-RP fields are zero.

.. req:: Initial credit advertisement
   :id: CRD_009
   :status: draft
   :tags: functional;aou08;normative;implementation-gap;crd

   At boot after reset, each endpoint shall advertise its per-type, per-RP receive capacity during ACTIVATE using Misc CrdtGrant messages, respecting the activation acknowledgement ordering.

   **Need:** `CRD_009 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?need=CRD_009>`__

   **Source:** `page 36 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?page=36>`__ (`PDF <https://spec2needs.vercel.app/api/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5/documents/877d5013-fada-4098-9bdc-ee2c82e77c3d/file#page=36>`__).

   **Rationale:**
   AoU v0.8; PDF page 36 (printed page 33). Implementation allocation: CreditManager::reinitialize; LinkStateMachine::run; LinkStateMachine::reactivate. Current assessment: local pool refill substitutes for the exchange. Traceability is not implementation or verification evidence.

   **Acceptance Criteria:**

   - Verify initial grants originate from the peer's advertised capacity rather than local transmit depth.
   - Verify grants follow the acknowledgement permissions in section 8.4.

.. req:: Separate OCA implementation evidence from specification authority
   :id: OCA_001
   :status: draft
   :tags: constraint;aou08;oca;project-derived;verification-backlog

   Project-derived traceability constraint: the OCA reference profile shall identify the exact tt-oca-harness-aou revision used and label RTL comparison results as implementation evidence. AoU conformance claims shall instead trace to AoU v0.8 clauses and, where applicable, an independently specified Additional Profile.

   **Need:** `OCA_001 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?need=OCA_001>`__

   **Source:** `page 52 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?page=52>`__ (`PDF <https://spec2needs.vercel.app/api/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5/documents/877d5013-fada-4098-9bdc-ee2c82e77c3d/file#page=52>`__).

   **Rationale:**
   PROJECT-DERIVED, not a normative AoU rule. The PDF citation is contextual support only; it does not prescribe the cited RTL's early-response, watchdog, limits, or timing. Allocation: src/oca/reference_profile.hpp/.cpp; docs/study/oca_reference/02_systemc_comparison.md. The reference implementation is not specification authority.

   **Acceptance Criteria:**

   - Retain the current reference pin 701208f6d66b265f5bfae185c542e22a4d449ed7 with the comparison evidence.
   - List uncovered AoU packing, credits, activation, and transport behavior explicitly; passing component comparisons must not close those gaps.

.. req:: Keep component-profile assumptions explicit
   :id: OCA_002
   :status: draft
   :tags: constraint;aou08;oca;project-derived;verification-backlog

   Project-derived model requirement: the OCA component profile shall document its early-response eligibility, response ordering, outstanding limit, reset behavior, watchdog behavior, and experimental timing as reference-implementation/model choices, with separate evidence for applicable AXI requirements. A local early OKAY or watchdog event shall not be presented as proof of remote architectural commit.

   **Need:** `OCA_002 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?need=OCA_002>`__

   **Source:** `page 44 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?page=44>`__ (`PDF <https://spec2needs.vercel.app/api/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5/documents/877d5013-fada-4098-9bdc-ee2c82e77c3d/file#page=44>`__).

   **Rationale:**
   PROJECT-DERIVED, not a normative AoU rule. The PDF citation is contextual support only; it does not prescribe the cited RTL's early-response, watchdog, limits, or timing. Allocation: oca::ReferenceProfile::tick; run; event. The reference implementation is not specification authority.

   **Acceptance Criteria:**

   - Preserve component tests for local early OKAY followed by remote error without a duplicate local response.
   - Identify the four-outstanding limit and 10 ns tick as experimental settings, and watchdog as implementation-defined rather than an AoU timeout mandate.
   - Keep FDI, packing, credits, replay, target effects, and full-bridge conformance outside the component test's claimed coverage.

.. req:: Assess reference RTL against revision 0.8 before claiming compliance
   :id: OCA_003
   :status: draft
   :tags: constraint;aou08;oca;project-derived;verification-backlog

   Project-derived verification requirement: integration of the pinned OCA reference RTL shall be assessed against the AoU v0.8 packing, credit, activation/ERROR, and profile requirements, recording each item as verified, partial, absent, or not assessed with evidence. An older RTL revision or successful RTL/SystemC equivalence shall not automatically establish v0.8 compliance.

   **Need:** `OCA_003 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?need=OCA_003>`__

   **Source:** `page 53 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?page=53>`__ (`PDF <https://spec2needs.vercel.app/api/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5/documents/877d5013-fada-4098-9bdc-ee2c82e77c3d/file#page=53>`__).

   **Rationale:**
   PROJECT-DERIVED, not a normative AoU rule. The PDF citation is contextual support only; it does not prescribe the cited RTL's early-response, watchdog, limits, or timing. Allocation: OCA reference/integration reports and future AoU conformance tests. The reference implementation is not specification authority.

   **Acceptance Criteria:**

   - Record a clause-to-implementation gap matrix including AOU08_PKG_001 through PKG_005, CRD_001 through CRD_009, ACT_001 through ACT_008, and PRO_001 through PRO_003.
   - Retain missing ERROR-state and granule-credit behavior as open gaps until implementation-specific tests demonstrate them.

.. req:: Format 6 and granule payload
   :id: PKG_001
   :status: draft
   :tags: functional;aou08;normative;implementation-gap;pkg

   An AoU protocol endpoint shall use UCIe latency-optimized 256-byte Format 6 with optional bytes, carrying a 250-byte PLP comprising a 10-byte protocol header and 240-byte payload organized as 48 five-byte granules.

   **Need:** `PKG_001 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?need=PKG_001>`__

   **Source:** `page 12 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?page=12>`__ (`PDF <https://spec2needs.vercel.app/api/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5/documents/877d5013-fada-4098-9bdc-ee2c82e77c3d/file#page=12>`__).

   **Rationale:**
   AoU v0.8; PDF page 12 (printed page 9). Implementation allocation: AouEndpoint::run; UcieAdapter; OCA transport comparison. Current assessment: one-message/flit abstraction does not encode this layout. Traceability is not implementation or verification evidence.

   **Acceptance Criteria:**

   - Decode a transmitted PLP and check header/payload sizes and all 48 granule locations.
   - Reject use of another flit format for an AoU v0.8 conformance configuration.

.. req:: Message encoding and padding
   :id: PKG_002
   :status: draft
   :tags: functional;aou08;normative;implementation-gap;pkg

   Before transmission, the endpoint shall encode each AXI message using the selected AoU profile's message layout and zero-pad RsvdZero fields so its length is an integer number of five-byte granules.

   **Need:** `PKG_002 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?need=PKG_002>`__

   **Source:** `page 14 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?page=14>`__ (`PDF <https://spec2needs.vercel.app/api/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5/documents/877d5013-fada-4098-9bdc-ee2c82e77c3d/file#page=14>`__).

   **Rationale:**
   AoU v0.8; PDF page 14 (printed page 11). Implementation allocation: AouEndpoint::run. Current assessment: Flit objects carry model fields rather than normative bit encodings. Traceability is not implementation or verification evidence.

   **Acceptance Criteria:**

   - For each supported message type, compare decoded fields and length against Chapter 5 and the active profile.
   - Check every reserved-zero bit and size for each supported data width.

.. req:: Contiguous message packing and continuation
   :id: PKG_003
   :status: draft
   :tags: functional;aou08;normative;implementation-gap;pkg

   The packer shall place each message in consecutive granules before packing another message; a message may start at the next available granule and may cross consecutive flits only by continuing at G0 of the next flit. Empty granules and entirely empty flits shall be supported as permitted encodings.

   **Need:** `PKG_003 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?need=PKG_003>`__

   **Source:** `page 14 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?page=14>`__ (`PDF <https://spec2needs.vercel.app/api/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5/documents/877d5013-fada-4098-9bdc-ee2c82e77c3d/file#page=14>`__).

   **Rationale:**
   AoU v0.8; PDF page 14 (printed page 11). Implementation allocation: AouEndpoint::run. Current assessment: granule packing is not modeled. Traceability is not implementation or verification evidence.

   **Acceptance Criteria:**

   - Exercise multiple messages in one flit and a message crossing G47/G0.
   - Check that the continuation is not interleaved with a new message and that empty granules are not decoded as messages.

.. req:: MsgStart and destination separation
   :id: PKG_004
   :status: draft
   :tags: functional;aou08;normative;implementation-gap;pkg

   The protocol header shall identify each message start with MsgStart and shall assign one FDId to all messages in a flit; messages from different resource planes may share that flit without changing its FDId.

   **Need:** `PKG_004 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?need=PKG_004>`__

   **Source:** `page 13 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?page=13>`__ (`PDF <https://spec2needs.vercel.app/api/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5/documents/877d5013-fada-4098-9bdc-ee2c82e77c3d/file#page=13>`__).

   **Rationale:**
   AoU v0.8; PDF page 13 (printed page 10). Implementation allocation: AouEndpoint::run; OCA flit encoder. Current assessment: no normative protocol-header encoder in the transaction abstraction. Traceability is not implementation or verification evidence.

   **Acceptance Criteria:**

   - Check MsgStart for every first granule, continuation, and empty granule.
   - Exercise two RPs sharing an FDId and prohibit mixed FDIds in one flit.

.. req:: Activation-only flit and Misc limits
   :id: PKG_005
   :status: draft
   :tags: functional;aou08;normative;implementation-gap;pkg

   An activation Misc message shall be the only message in its flit and start at G0; at most one activation Misc message is permitted per flit and at most two other Misc messages per half-flit.

   **Need:** `PKG_005 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?need=PKG_005>`__

   **Source:** `page 14 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?page=14>`__ (`PDF <https://spec2needs.vercel.app/api/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5/documents/877d5013-fada-4098-9bdc-ee2c82e77c3d/file#page=14>`__).

   **Rationale:**
   AoU v0.8; PDF page 14 (printed page 11). Implementation allocation: AouEndpoint::run; LinkStateMachine. Current assessment: activation messages and Misc packing are absent. Traceability is not implementation or verification evidence.

   **Acceptance Criteria:**

   - Check activation flits for G0 placement and absence of any additional message.
   - Exercise the per-half-flit limit with CrdtGrant messages.

.. req:: Profile compatibility before activation
   :id: PRO_001
   :status: draft
   :tags: functional;aou08;normative;implementation-gap;pro

   Each RP shall have one active profile, configured on both partners before leaving DISABLED; the system integrator shall select supported identical or compatible profiles without assuming an AoU discovery or negotiation protocol.

   **Need:** `PRO_001 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?need=PRO_001>`__

   **Source:** `page 52 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?page=52>`__ (`PDF <https://spec2needs.vercel.app/api/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5/documents/877d5013-fada-4098-9bdc-ee2c82e77c3d/file#page=52>`__).

   **Rationale:**
   AoU v0.8; PDF page 52 (printed page 49). Implementation allocation: OCA reference profile; Bridge-AXIS-P1; AXI5-MM-P1. Current assessment: experimental model names are not negotiated AoU profiles. Traceability is not implementation or verification evidence.

   **Acceptance Criteria:**

   - Record profile identity/revision/options per RP before activation.
   - Treat an unsupported or incompatible configuration as a configuration failure in the test setup; do not invent a mandated protocol fallback.

.. req:: Profile identity exchange and observability
   :id: PRO_002
   :status: draft
   :tags: functional;aou08;normative;implementation-gap;pro

   ActivateReq shall carry the effective ProfileID, ProfileRev, and ProfileOpt of each RP, and received and local configuration values shall be accessible to local firmware.

   **Need:** `PRO_002 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?need=PRO_002>`__

   **Source:** `page 52 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?page=52>`__ (`PDF <https://spec2needs.vercel.app/api/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5/documents/877d5013-fada-4098-9bdc-ee2c82e77c3d/file#page=52>`__).

   **Rationale:**
   AoU v0.8; PDF page 52 (printed page 49). Implementation allocation: LinkStateMachine; OCA profile integration. Current assessment: no profile-bearing activation message. Traceability is not implementation or verification evidence.

   **Acceptance Criteria:**

   - Decode every implemented RP's fields in ActivateReq.
   - Read back both local and received profile configuration through the implementation's firmware-visible mechanism.

.. req:: Additional profile definition and invariant transport
   :id: PRO_003
   :status: draft
   :tags: functional;aou08;normative;implementation-gap;pro

   An Additional Profile shall specify its identity, revision, options, complete modified-message field layouts, bit offsets, granule padding, and optional-field mismatch behavior. It shall preserve the baseline protocol header, MSGTYPE, RP, credit mechanism, and Misc/activation formats except explicitly profile-reserved encodings.

   **Need:** `PRO_003 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?need=PRO_003>`__

   **Source:** `page 53 <https://spec2needs.vercel.app/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5?page=53>`__ (`PDF <https://spec2needs.vercel.app/api/projects/ddeb4363-7f3d-43e0-9f1f-c405bef914f5/documents/877d5013-fada-4098-9bdc-ee2c82e77c3d/file#page=53>`__).

   **Rationale:**
   AoU v0.8; PDF page 53 (printed page 50). Implementation allocation: OCA reference profile; AXIS/AXI5 model-profile mappings. Current assessment: reference RTL comparison is implementation evidence, not an Additional Profile specification. Traceability is not implementation or verification evidence.

   **Acceptance Criteria:**

   - Review a complete profile document against section 11.2.2, including ProfileID allocation and all modified fields.
   - Verify profile-added granules increase message credit consumption; RTL behavior alone is insufficient to define the normative profile.

