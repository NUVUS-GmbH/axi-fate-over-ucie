UCIe-S AXI Fehlerspezifikation Entwurf V0.5 Requirements
========================================================

.. needtable::
   :columns: id, title, status, type
   :style: table

.. req:: Leave AXI5 Check_Type Inactive
   :id: CHK_001
   :status: draft
   :tags: constraint;V0.5;CHK-01

   Check_Type shall be inactive by default. AXI4 has no check signals.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 12.

   **Implementation:**
   - `src/common/config.hpp:165` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/common/config.hpp#L165>

   **Rationale:**
   Draft CHK-01. Memory-mapped check signals are absent. The AXI5-Stream profile also keeps Check_Type false.

.. req:: Count CRC Errors in a Saturating 16-bit Counter
   :id: CNT_001
   :status: draft
   :tags: functional;V0.5;CNT-01

   CRC_ERR_CNT shall be a 16-bit counter of flits whose CRC check fails, reset to zero, saturating at 0xFFFF.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 6.

   **Implementation:**
   - `src/ucie/ucie_adapter.cpp:345` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/ucie_adapter.cpp#L345>

   **Rationale:**
   Draft CNT-01. The adapter increments crc_failures. That counter is not a 16-bit CSR.

.. req:: Count Replay Sequences in a Saturating 16-bit Counter
   :id: CNT_002
   :status: draft
   :tags: functional;V0.5;CNT-02

   RETRY_CNT shall be a 16-bit counter of replay sequences, reset to zero, saturating at 0xFFFF.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 6.

   **Implementation:**
   - `src/ucie/ucie_adapter.cpp:370` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/ucie_adapter.cpp#L370>

   **Rationale:**
   Draft CNT-02. transparent_retries counts replay events. It is not a 16-bit CSR.

.. req:: Transmit Only While a TX Credit Is Held
   :id: CRD_001
   :status: draft
   :tags: functional;V0.5;CRD-01

   The transmitter shall send only when a TX credit is available.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 5.

   **Implementation:**
   - `src/ucie/credit_manager.cpp:40` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/credit_manager.cpp#L40>

   **Rationale:**
   Draft CRD-01. The credit manager models one credit per flit. UCIe Streaming mainband has no generic credit rule of this form.

.. req:: Count Credit Underflow and Overflow
   :id: CRD_004
   :status: draft
   :tags: functional;V0.5;CRD-04

   Sending without a credit, and returning more credits than were issued, shall be detected, counted, and reported as INT_CREDIT_ERR.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 5.

   **Implementation:**
   - `src/ucie/credit_manager.cpp:40` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/credit_manager.cpp#L40>

   **Rationale:**
   Draft CRD-04. CreditManager::audit reports the imbalance. There is no interrupt pin.

.. req:: Reset Credits and FIFOs After Retrain, Link Reset, or LinkError
   :id: CRD_006
   :status: draft
   :tags: functional;V0.5;CRD-06

   After Retrain, Link Reset, or LinkError, credits and FIFOs shall return to a defined initial state.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 5.

   **Implementation:**
   - `src/sim/world.cpp:731` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/sim/world.cpp#L731>
   - `src/ucie/v05_error.cpp:679` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_error.cpp#L679>

   **Rationale:**
   Draft CRD-06. LinkReset flushes retry and reassembly. LinkError drops in-flight state. Retrain keeps retry payload in the Phase 4 profile.

.. req:: Negotiate Flit Format 6 and Check It After Linkup
   :id: DD_001
   :status: draft
   :tags: functional;V0.5;D2D-01

   Both sides shall negotiate Flit Format 6, and the active format shall be read and checked in the status register after linkup.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 3.

   **Implementation:**
   - `src/common/config.hpp:84` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/common/config.hpp#L84>

   **Rationale:**
   Draft D2D-01. The model selects Format 6. It has no negotiation state machine and no status-register read.

.. req:: Generate and Check Adapter CRC
   :id: DD_003
   :status: draft
   :tags: functional;V0.5;D2D-03

   The adapter shall generate and check the flit CRC.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 4.

   **Implementation:**
   - `src/common/config.hpp:85` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/common/config.hpp#L85>
   - `src/ucie/ucie_adapter.cpp:345` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/ucie_adapter.cpp#L345>

   **Rationale:**
   Draft D2D-03. CRC flags are set on the adapter path. The CRC LFSR itself is not executed.

.. req:: Enable Replay Sized for 32 GT/s Latency
   :id: DD_004
   :status: draft
   :tags: functional;V0.5;D2D-04

   Replay shall be enabled, and the replay buffer depth and retry timeout shall be sized for the link latency at 32 GT/s.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 4.

   **Implementation:**
   - `src/common/config.hpp:86` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/common/config.hpp#L86>
   - `src/ucie/retry_buffer.hpp:36` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/retry_buffer.hpp#L36>

   **Rationale:**
   Draft D2D-04. Retry is enabled. Buffer depth and the 375-flit timeout come from the UCIe study, not from a databook value in this draft.

.. req:: Retry Exhaustion Requests Retrain, Then LinkError
   :id: DD_005
   :status: draft
   :tags: functional;V0.5;D2D-05

   When the retry limit or the replay timeout is exceeded, the adapter shall request Retrain. A further failure shall enter LinkError.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 4.

   **Implementation:**
   - `src/ucie/link_state_machine.cpp:201` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/link_state_machine.cpp#L201>
   - `src/ucie/ucie_adapter.cpp:546` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/ucie_adapter.cpp#L546>

   **Rationale:**
   Draft D2D-05. The model can move from the replay limit into Retrain and from Retrain failure into LinkError. UCIe does not state this two-step escalation as a single rule.

.. req:: Send Format 6 Optional Bytes as Zero
   :id: DD_006
   :status: draft
   :tags: interface;V0.5;D2D-06

   The bridge shall send Format 6 optional bytes as zero and shall ignore them on receive. Both bridges shall behave the same way.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 4.

   **Implementation:**
   - `src/ucie/flit_format.cpp:515` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/flit_format.cpp#L515>

   **Rationale:**
   Draft D2D-06. The zero policy exists. Once the payload exceeds 236 protocol bytes, the executable Format 6 path uses those bytes as capacity.

.. req:: Carry Poison in AXI4 WUSER and RUSER
   :id: ERR_001
   :status: draft
   :tags: interface;V0.5;ERR-01

   Poison shall be carried on the AXI4 USER signals WUSER and RUSER. AXI5 shall not be the default.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 8.

   **Implementation:**
   - `src/ucie/v05_stream.cpp:1060` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L1060>

   **Rationale:**
   Draft ERR-01. The V0.5 path packs poison into WUSER and RUSER. Native AXI5 WPOISON stays on a separate study path.

.. req:: Answer a Bad Read or Write with SLVERR
   :id: ERR_003
   :status: draft
   :tags: functional;V0.5;ERR-03

   A read with bad data shall return RRESP SLVERR. A write shall return BRESP SLVERR.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 8.

   **Implementation:**
   - `src/sim/world.cpp:362` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/sim/world.cpp#L362>

   **Rationale:**
   Draft ERR-03. Local completion uses SLVERR. Target ECC and poison SLVERR are separate paths.

.. req:: Answer a Decode Failure with DECERR
   :id: ERR_004
   :status: draft
   :tags: functional;V0.5;ERR-04

   An access outside the bridge address window shall return DECERR, and a read shall return DECERR on every beat of a cache line or on none.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 8.

   **Implementation:**
   - `src/ucie/v05_master.cpp:253` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_master.cpp#L253>

   **Rationale:**
   Draft ERR-04. An injected DECERR is classified and is not retried. There is no address window and no cache-line expansion.

.. req:: Complete Open Transactions with SLVERR at LinkError
   :id: ERR_005
   :status: draft
   :tags: functional;V0.5;ERR-05

   At Link-Down or LinkError, every open transaction shall complete with SLVERR, and no transaction shall remain unanswered.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 9.

   **Implementation:**
   - `src/sim/world.cpp:362` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/sim/world.cpp#L362>
   - `src/ucie/v05_error.cpp:672` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_error.cpp#L672>

   **Rationale:**
   Draft ERR-05. local_slverr completes open transactions at LinkError. UCIe requires cleanup and does not define this AXI response.

.. req:: Report Every Error Response with INT_AXI_ERR and Log It
   :id: ERR_006
   :status: draft
   :tags: functional;V0.5;ERR-06

   Every error response the bridge produces shall be reported with INT_AXI_ERR, and the address and AXI ID of the failed transaction shall be stored in a log register.

   **Need:** `ERR_006 <https://spec2needs.nuvus.de/projects/90e00fde-f949-4477-9a93-8ff30e2bb472?need=ERR_006>`__

   **Source:** `page 9 <https://spec2needs.nuvus.de/projects/90e00fde-f949-4477-9a93-8ff30e2bb472?page=9>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/90e00fde-f949-4477-9a93-8ff30e2bb472/documents/bceba40c-a181-4ad2-9b6c-213fa88095da/file#page=9>`__).
   **Source:** `page 9 <https://spec2needs.nuvus.de/projects/90e00fde-f949-4477-9a93-8ff30e2bb472?page=9>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/90e00fde-f949-4477-9a93-8ff30e2bb472/documents/bceba40c-a181-4ad2-9b6c-213fa88095da/file#page=9>`__).

   **Rationale:**
   Draft ERR-06, section 5.2. The log lets software find the cause, because SLVERR alone does not distinguish data error, link-down and watchdog timeout (ERR-10, MST-10).

   **Acceptance Criteria:**

   - Each SLVERR or DECERR produced by the bridge sets INT_AXI_ERR.
   - After an error response, the log holds that transaction's address and AXI ID.

.. req:: The Master Evaluates SLVERR and DECERR per Section 5.4
   :id: ERR_007
   :status: draft
   :tags: functional;V0.5;ERR-07

   The master shall evaluate SLVERR and DECERR responses. Retry, abort and escalation shall follow section 5.4 (MST-01 to MST-11).

   **Need:** `ERR_007 <https://spec2needs.nuvus.de/projects/90e00fde-f949-4477-9a93-8ff30e2bb472?need=ERR_007>`__

   **Source:** `page 9 <https://spec2needs.nuvus.de/projects/90e00fde-f949-4477-9a93-8ff30e2bb472?page=9>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/90e00fde-f949-4477-9a93-8ff30e2bb472/documents/bceba40c-a181-4ad2-9b6c-213fa88095da/file#page=9>`__).

   **Rationale:**
   Draft ERR-07, section 5.2. It connects the bridge's error responses to the master policy of section 5.4.

   **Acceptance Criteria:**

   - Every SLVERR or DECERR completion is passed to the master's retry and escalation decision.
   - The decision follows the MST rules for the response type, direction and address.

.. req:: Complete Bursts Before the Error Response
   :id: ERR_008
   :status: draft
   :tags: interface;V0.5;ERR-08

   BVALID and BRESP shall be asserted only after the last write beat, including WLAST. A read shall return ARLEN+1 beats with RLAST.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 9.

   **Implementation:**
   - `src/ucie/v05_error.cpp:962` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_error.cpp#L962>
   - `src/sim/v05_runtime.cpp:515` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/sim/v05_runtime.cpp#L515>

   **Rationale:**
   Draft ERR-08. The bridge refuses BVALID until the address and the final write beat are accepted. The SystemC master still counts write beats at the address handshake.

.. req:: Keep Same-ID Responses in Order Across Errors and Watchdog
   :id: ERR_009
   :status: draft
   :tags: functional;V0.5;ERR-09

   Responses for one AXI ID shall stay in order across error responses, retry, and watchdog completion.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 9.

   **Implementation:**
   - `src/ucie/v05_error.cpp:144` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_error.cpp#L144>

   **Rationale:**
   Draft ERR-09. The bridge holds a younger same-channel same-ID response until the older handshake completes. Read and write responses are not ordered against each other by ID alone.

.. req:: Use SLVERR for Link-Down and Watchdog Timeout
   :id: ERR_010
   :status: draft
   :tags: functional;V0.5;ERR-10

   Link-Down and watchdog timeout shall complete with SLVERR so that a read retry remains possible.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 9.

   **Implementation:**
   - `src/sim/world.cpp:362` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/sim/world.cpp#L362>
   - `src/ucie/v05_master.cpp:333` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_master.cpp#L333>

   **Rationale:**
   Draft ERR-10. The bridge and watchdog sources use SLVERR. DECERR stays the decode response.

.. req:: Never Automatically Retry an Exclusive Access
   :id: EXC_005
   :status: draft
   :tags: functional;V0.5;EXC-05

   The master shall never automatically retry an exclusive access.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 12.

   **Implementation:**
   - `src/ucie/v05_master.cpp:332` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_master.cpp#L332>

   **Rationale:**
   Draft EXC-05. An exclusive-tagged read is not automatically retried. No exclusive sequence is implemented.

.. req:: Leave Exclusive Access Disabled
   :id: EXC_006
   :status: draft
   :tags: constraint;V0.5;EXC-06

   Whether exclusive access is required shall remain a project decision. The default shall be pass-through.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 12.

   **Implementation:**
   - `src/ucie/v05_master.hpp:245` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_master.hpp#L245>

   **Rationale:**
   Draft EXC-06. exclusive_implemented stays false. Pass-through of AxLOCK is not executed.

.. req:: Use a 512-bit FDI Datapath
   :id: FDI_001
   :status: draft
   :tags: interface;V0.5;FDI-01

   The FDI streaming datapath shall be 512 bits wide.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 5.

   **Implementation:**
   - `src/common/config.hpp:83` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/common/config.hpp#L83>

   **Rationale:**
   Draft FDI-01. The reference configuration stores 512 bits. It is not an FDI cycle model.

.. req:: Carry a 256-byte Flit as Four 64-byte Transfers
   :id: FDI_002
   :status: draft
   :tags: interface;V0.5;FDI-02

   At a 512-bit FDI width, one 256-byte flit shall take four 64-byte transfers.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 5.

   **Implementation:**
   - `src/ucie/flit_format.cpp:476` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/flit_format.cpp#L476>

   **Rationale:**
   Draft FDI-02. Flit time is computed from lanes and GT/s. The four FDI transfers are not scheduled as cycles.

.. req:: FDI Carries UCIe Streaming, Not AMBA AXI-Stream
   :id: FDI_003
   :status: draft
   :tags: interface;V0.5;FDI-03

   The protocol over FDI shall be the UCIe Streaming Protocol, produced from AXI4 by the bridge.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 5.

   **Implementation:**
   - `src/ucie/v05_stream.cpp:307` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L307>

   **Rationale:**
   Draft FDI-03. The model labels direct FDI and the internal AMBA AXI-Stream segment as different paths. The product choice between them is still open.

.. req:: Log FDI and RDI Reset, Active, Retrain, and LinkError
   :id: FDI_004
   :status: draft
   :tags: functional;V0.5;FDI-04

   The adapter-to-PHY interface shall be RDI, and Reset, Active, Retrain, and LinkError shall be consistent on FDI and RDI and logged.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 5.

   **Implementation:**
   - `src/ucie/link_state_machine.cpp:128` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/link_state_machine.cpp#L128>

   **Rationale:**
   Draft FDI-04. The link state machine has those abstract states. Register-level FDI logging is absent.

.. req:: Interrupt Status Bits Stay Set Until Software Clears Them
   :id: INT_001
   :status: draft
   :tags: functional;V0.5;section-4.3;interrupt

   Every interrupt shall have a sticky Write-1-to-Clear status bit. Once set, the status bit shall stay set until software clears it.

   **Need:** `INT_001 <https://spec2needs.nuvus.de/projects/90e00fde-f949-4477-9a93-8ff30e2bb472?need=INT_001>`__

   **Source:** `page 7 <https://spec2needs.nuvus.de/projects/90e00fde-f949-4477-9a93-8ff30e2bb472?page=7>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/90e00fde-f949-4477-9a93-8ff30e2bb472/documents/bceba40c-a181-4ad2-9b6c-213fa88095da/file#page=7>`__).

   **Rationale:**
   Draft section 4.3, Interrupt behavior. The draft gives these bullets no requirement ID. Enable bits and the status-AND-enable output are part of the same section.

   **Acceptance Criteria:**

   - An interrupt status bit set by an event stays set after the event ends.
   - Only a software write-1 clears the status bit.

.. req:: Retry a Read SLVERR up to Two Times
   :id: MST_001
   :status: draft
   :tags: functional;V0.5;MST-01

   A read that returns SLVERR shall be retried up to MST_RD_RETRY_MAX times, starting at 2, and the failed read data shall be discarded.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 10.

   **Implementation:**
   - `src/ucie/v05_master.hpp:28` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_master.hpp#L28>

   **Rationale:**
   Draft MST-01. The discrete master starts at 2. The integrated configuration does not retry until a cell supplies a delay and a region.

.. req:: Do Not Automatically Retry a Write SLVERR
   :id: MST_002
   :status: draft
   :tags: functional;V0.5;MST-02

   A write that returns SLVERR shall not be retried automatically. MST_WR_RETRY_MAX shall start at 0.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 11.

   **Implementation:**
   - `src/ucie/v05_master.hpp:29` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_master.hpp#L29>

   **Rationale:**
   Draft MST-02. The discrete master issues one write. A committed lost response and a write that never lands both finish as SLVERR.

.. req:: Never Retry DECERR
   :id: MST_003
   :status: draft
   :tags: functional;V0.5;MST-03

   A DECERR shall not be retried.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 11.

   **Implementation:**
   - `src/ucie/v05_master.cpp:333` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_master.cpp#L333>

   **Rationale:**
   Draft MST-03. An injected DECERR is not retried. The Phase 4 bridge terminal has no DECERR value.

.. req:: Retry Only Inside Retryable Address Regions
   :id: MST_004
   :status: draft
   :tags: functional;V0.5;MST-04

   The master shall retry a transaction only if its address lies in a region marked retryable in MST_RETRY_REGION (no read side effects). Transactions to all other regions shall not be retried.

   **Need:** `MST_004 <https://spec2needs.nuvus.de/projects/90e00fde-f949-4477-9a93-8ff30e2bb472?need=MST_004>`__

   **Source:** `page 11 <https://spec2needs.nuvus.de/projects/90e00fde-f949-4477-9a93-8ff30e2bb472?page=11>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/90e00fde-f949-4477-9a93-8ff30e2bb472/documents/bceba40c-a181-4ad2-9b6c-213fa88095da/file#page=11>`__).

   **Rationale:**
   Draft MST-04, section 5.4. A read with side effects must not be repeated automatically.

   **Acceptance Criteria:**

   - A failed read inside a retryable region may be retried.
   - A failed read outside every retryable region is not retried.

.. req:: Check the Link Before Each Delayed Retry
   :id: MST_005
   :status: draft
   :tags: functional;V0.5;MST-05

   The master shall wait MST_RETRY_DELAY before a retry, longer than one D2D Adapter retry. Before each retry it shall check that the link is active and INT_LINK_ERROR is not pending; otherwise it shall abort the retry and report the error.

   **Need:** `MST_005 <https://spec2needs.nuvus.de/projects/90e00fde-f949-4477-9a93-8ff30e2bb472?need=MST_005>`__

   **Source:** `page 11 <https://spec2needs.nuvus.de/projects/90e00fde-f949-4477-9a93-8ff30e2bb472?page=11>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/90e00fde-f949-4477-9a93-8ff30e2bb472/documents/bceba40c-a181-4ad2-9b6c-213fa88095da/file#page=11>`__).
   **Source:** `page 11 <https://spec2needs.nuvus.de/projects/90e00fde-f949-4477-9a93-8ff30e2bb472?page=11>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/90e00fde-f949-4477-9a93-8ff30e2bb472/documents/bceba40c-a181-4ad2-9b6c-213fa88095da/file#page=11>`__).

   **Rationale:**
   Draft MST-05, section 5.4. The delay value is TBD in the draft.

   **Acceptance Criteria:**

   - A retry is not launched before MST_RETRY_DELAY has elapsed.
   - A retry due while the link is not active or INT_LINK_ERROR is set is aborted and reported.

.. req:: Quiesce After Three Consecutive SLVERR Responses
   :id: MST_006
   :status: draft
   :tags: functional;V0.5;MST-06

   After MST_CONSEC_ERR_MAX consecutive SLVERR responses, starting at 3, the master shall stop issuing new transactions and shall raise an interrupt.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 11.

   **Implementation:**
   - `src/ucie/v05_master.hpp:30` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_master.hpp#L30>

   **Rationale:**
   Draft MST-06. The discrete master quiesces after three final logical SLVERR responses. Outstanding attempts still complete. The interrupt is a symbolic flag.

.. req:: Keep Fault State per AXI ID
   :id: MST_007
   :status: draft
   :tags: functional;V0.5;MST-07

   One error response shall not abort other open transactions. The master shall keep fault state per AXI ID.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 11.

   **Implementation:**
   - `src/ucie/v05_master.cpp:362` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_master.cpp#L362>

   **Rationale:**
   Draft MST-07. The discrete master keeps a fault record per AXI ID. Another ID completing does not clear it.

.. req:: Count SLVERR and DECERR in Saturating 16-bit Counters
   :id: MST_008
   :status: draft
   :tags: functional;V0.5;MST-08

   The master shall count SLVERR and DECERR responses in MST_SLVERR_CNT[15:0] and MST_DECERR_CNT[15:0], reset to 0x0000, saturating at 0xFFFF and clearable by a write. Each counter shall have a sticky Write-1-to-Clear saturation flag.

   **Need:** `MST_008 <https://spec2needs.nuvus.de/projects/90e00fde-f949-4477-9a93-8ff30e2bb472?need=MST_008>`__

   **Source:** `page 11 <https://spec2needs.nuvus.de/projects/90e00fde-f949-4477-9a93-8ff30e2bb472?page=11>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/90e00fde-f949-4477-9a93-8ff30e2bb472/documents/bceba40c-a181-4ad2-9b6c-213fa88095da/file#page=11>`__).
   **Source:** `page 11 <https://spec2needs.nuvus.de/projects/90e00fde-f949-4477-9a93-8ff30e2bb472?page=11>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/90e00fde-f949-4477-9a93-8ff30e2bb472/documents/bceba40c-a181-4ad2-9b6c-213fa88095da/file#page=11>`__).

   **Rationale:**
   Draft MST-08, section 5.4. The counters sit in the Global register block.

   **Acceptance Criteria:**

   - A counter at 0xFFFF stays at 0xFFFF on the next error and sets its saturation flag.
   - Clearing a counter does not clear its saturation flag; only a write-1 to the flag does.

.. req:: Log the Last Failed Transaction
   :id: MST_009
   :status: draft
   :tags: functional;V0.5;MST-09

   The master shall keep an error log MST_ERR_LOG with the address, AXI ID, direction and response type (SLVERR or DECERR) of the last failed transaction.

   **Need:** `MST_009 <https://spec2needs.nuvus.de/projects/90e00fde-f949-4477-9a93-8ff30e2bb472?need=MST_009>`__

   **Source:** `page 11 <https://spec2needs.nuvus.de/projects/90e00fde-f949-4477-9a93-8ff30e2bb472?page=11>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/90e00fde-f949-4477-9a93-8ff30e2bb472/documents/bceba40c-a181-4ad2-9b6c-213fa88095da/file#page=11>`__).

   **Rationale:**
   Draft MST-09, section 5.4.

   **Acceptance Criteria:**

   - After a failed transaction the log holds its address, AXI ID, direction and response type.
   - A later failure overwrites the log with the newer transaction.

.. req:: Treat a Poisoned Read as SLVERR
   :id: MST_011
   :status: draft
   :tags: functional;V0.5;MST-11

   Poisoned read data shall be treated as SLVERR and shall follow the MST-01 retry rules.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 11.

   **Implementation:**
   - `src/ucie/v05_master.cpp:251` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_master.cpp#L251>

   **Rationale:**
   Draft MST-11. A poisoned read is stored as SLVERR and uses the SLVERR retry gates. That attempt data is discarded.

.. req:: Permit 32 GT/s on Both Sides
   :id: PHY_001
   :status: draft
   :tags: constraint;V0.5;PHY-01

   Both sides shall be allowed to run at up to 32 GT/s.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 4.

   **Implementation:**
   - `src/common/config.hpp:177` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/common/config.hpp#L177>

   **Rationale:**
   Draft PHY-01. The format study serializes at 32 GT/s. Training and speed advertisement are not modeled.

.. req:: Enable Sideband Handshake Timeouts
   :id: PHY_007
   :status: draft
   :tags: functional;V0.5;PHY-07

   Sideband parity and handshake timeouts shall be enabled.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 4.

   **Implementation:**
   - `src/common/config.hpp:44` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/common/config.hpp#L44>
   - `src/ucie/link_state_machine.cpp:301` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/link_state_machine.cpp#L301>

   **Rationale:**
   Draft PHY-07. An 8 ms sideband silence moves RDI to LinkError. Sideband parity is not checked.

.. req:: Carry One USER Poison Bit per Byte
   :id: POI_001
   :status: draft
   :tags: interface;V0.5;POI-01

   Poison shall be one USER bit per data byte, and the eight bits of each 64-bit section shall be identical.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 9.

   **Implementation:**
   - `src/ucie/v05_stream.hpp:24` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.hpp#L24>
   - `src/ucie/v05_stream.cpp:410` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L410>

   **Rationale:**
   Draft POI-01. The stream uses one TUSER bit per byte. The transport record stores one 0 or 1 byte per granule. Disagreeing bits in a granule are rejected.

.. req:: Place Write Poison in WUSER and Read Poison Above the Response
   :id: POI_002
   :status: draft
   :tags: interface;V0.5;POI-02

   Write poison shall occupy the low WUSER bits, one bit per byte lane. Read poison shall occupy the RUSER bits above the response field.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 9.

   **Implementation:**
   - `src/ucie/v05_stream.cpp:1060` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L1060>
   - `src/ucie/v05_stream.cpp:1062` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L1062>

   **Rationale:**
   Draft POI-02. pack_wuser copies the per-byte bits. pack_ruser puts RRESP in bits 1:0 and poison above them. Those indices are a bridge contract.

.. req:: Carry Poison with Its Data in the CRC-Protected Payload
   :id: POI_003
   :status: draft
   :tags: interface;V0.5;POI-03

   The bridge shall pack the poison bits together with their data beats into the regular Streaming payload, so they are protected by the flit CRC and the D2D Adapter retry. The Optional Bytes shall not be used for poison.

   **Need:** `POI_003 <https://spec2needs.nuvus.de/projects/90e00fde-f949-4477-9a93-8ff30e2bb472?need=POI_003>`__

   **Source:** `page 10 <https://spec2needs.nuvus.de/projects/90e00fde-f949-4477-9a93-8ff30e2bb472?page=10>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/90e00fde-f949-4477-9a93-8ff30e2bb472/documents/bceba40c-a181-4ad2-9b6c-213fa88095da/file#page=10>`__).
   **Source:** `page 10 <https://spec2needs.nuvus.de/projects/90e00fde-f949-4477-9a93-8ff30e2bb472?page=10>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/90e00fde-f949-4477-9a93-8ff30e2bb472/documents/bceba40c-a181-4ad2-9b6c-213fa88095da/file#page=10>`__).

   **Rationale:**
   Draft POI-03, section 5.3. CRC coverage of the Optional Bytes is not confirmed, and their use would have to be identical on both bridges.

   **Acceptance Criteria:**

   - Poison bits of a data beat travel in the same payload record as that beat.
   - No poison bit is placed in an Optional Byte.

.. req:: Suppress a Poisoned 64-bit Section by Clearing WSTRB
   :id: POI_005
   :status: draft
   :tags: functional;V0.5;POI-05

   The target bridge shall not write poisoned data. For each poisoned 64-bit section it shall clear WSTRB, including when a later beat poisons that section.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 10.

   **Implementation:**
   - `src/ucie/v05_stream.cpp:258` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L258>

   **Rationale:**
   Draft POI-05. BufferGranule then MaskAndSlverr clears the write. Eager and cut-through leave an earlier write in place.

.. req:: A Poisoned Write Returns BRESP SLVERR
   :id: POI_006
   :status: draft
   :tags: functional;V0.5;POI-06

   A write with at least one poisoned beat shall complete with BRESP SLVERR.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 10.

   **Implementation:**
   - `src/ucie/v05_stream.cpp:1044` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L1044>

   **Rationale:**
   Draft POI-06. MaskAndSlverr returns SLVERR. AcceptMarkedOkay returns OKAY and is a named variant.

.. req:: A Poisoned Read Returns SLVERR and Forwards RUSER
   :id: POI_007
   :status: draft
   :tags: functional;V0.5;POI-07

   A read beat with poison set shall return RRESP SLVERR and shall forward the poison bits in RUSER.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 10.

   **Implementation:**
   - `src/ucie/v05_stream.cpp:1090` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L1090>

   **Rationale:**
   Draft POI-07. The read path returns SLVERR and the RUSER poison bits. OKAY with RUSER is recorded only as a non-draft variant.

.. req:: Leave Optional Bytes Unused Until a Later Revision
   :id: POI_009
   :status: draft
   :tags: interface;V0.5;POI-09

   The bridge shall send optional bytes as zero and shall ignore them on receive until a later revision of this specification.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 10.

   **Implementation:**
   - `src/ucie/flit_format.cpp:515` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/flit_format.cpp#L515>

   **Rationale:**
   Draft POI-09. The zero-fill profile does this. The draft reason, unconfirmed CRC coverage, is false: optional bytes are inside CRC0 and CRC1.

.. req:: OR Eight USER Bits into One Native Poison Bit
   :id: POI_010
   :status: draft
   :tags: functional;V0.5;POI-10

   An AXI5 migration shall OR the eight USER bits of a 64-bit section into one WPOISON or RPOISON bit.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 10.

   **Implementation:**
   - `src/ucie/v05_stream.cpp:280` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L280>

   **Rationale:**
   Draft POI-10. or_user_bits exists and is not called by encode_packet. Disagreeing USER bits are rejected instead.

.. req:: Set the Internal Stream Width to 512 Bits
   :id: STR_001
   :status: draft
   :tags: interface;V0.5;STR-01

   When the bridge uses an internal AXI-Stream segment, TDATA shall be 512 bits, matching the FDI width.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 12.

   **Implementation:**
   - `src/ucie/v05_stream.hpp:22` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.hpp#L22>

   **Rationale:**
   Draft STR-01. v05_str_experimental uses 64 bytes. AXIS-P1 stays on its own width. Direct FDI is a separate path.

.. req:: Map One AXI Burst to One Stream Packet
   :id: STR_002
   :status: draft
   :tags: functional;V0.5;STR-02

   One AXI burst shall be one stream packet, with TLAST set from WLAST or RLAST, and the number of TLAST assertions shall be preserved.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 12.

   **Implementation:**
   - `src/ucie/v05_stream.cpp:402` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L402>

   **Rationale:**
   Draft STR-02. W and R use one TLAST on the last beat. AW, AR, and B are one-beat packets by bridge choice.

.. req:: Map WSTRB onto TKEEP and TSTRB
   :id: STR_003
   :status: draft
   :tags: interface;V0.5;STR-03

   WSTRB 1 shall be a data byte, TKEEP 1 and TSTRB 1. WSTRB 0 inside the transfer shall be a position byte, TKEEP 1 and TSTRB 0.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 12.

   **Implementation:**
   - `src/ucie/v05_stream.cpp:407` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L407>

   **Rationale:**
   Draft STR-03. The map copies WSTRB into TSTRB inside the window. Continuous_Packets stays false, so position bytes remain legal.

.. req:: Carry One TUSER Poison Bit per Byte
   :id: STR_004
   :status: draft
   :tags: interface;V0.5;STR-04

   TUSER shall carry poison as one bit per byte, so a 512-bit stream has 64 TUSER bits.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 12.

   **Implementation:**
   - `src/ucie/v05_stream.hpp:24` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.hpp#L24>

   **Rationale:**
   Draft STR-04. The stream port is 64 bits. The transport record stores one granule byte, not 64 independent wire bits.

.. req:: Attach Poison Only Where TKEEP Is 1
   :id: STR_005
   :status: draft
   :tags: functional;V0.5;STR-05

   Poison bits shall be attached only to bytes with TKEEP 1.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 12.

   **Implementation:**
   - `src/ucie/v05_stream.cpp:429` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L429>

   **Rationale:**
   Draft STR-05. TUSER on a TKEEP 0 lane is rejected. Width conversion drops those lanes and keeps poison that was on TKEEP 1.

.. req:: Carry the AXI ID in TID and the Channel in TDEST
   :id: STR_006
   :status: draft
   :tags: interface;V0.5;STR-06

   TID shall carry the AXI ID, preferably at most 8 bits, and TDEST shall identify the channel. Packets with the same TID and TDEST shall stay in order.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 13.

   **Implementation:**
   - `src/ucie/v05_stream.cpp:344` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L344>
   - `src/ucie/v05_stream.cpp:375` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L375>

   **Rationale:**
   Draft STR-06. TID is the low 8 bits and IDs above 8 bits are rejected. There is no reversible truncation table. TDEST is the channel opcode and is 4 bits wide.

.. req:: Set Continuous Packets False
   :id: STR_007
   :status: draft
   :tags: constraint;V0.5;STR-07

   Continuous_Packets shall be false so that position bytes and interleaved packets of different IDs are allowed.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 13.

   **Implementation:**
   - `src/ucie/v05_stream.hpp:27` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.hpp#L27>

   **Rationale:**
   Draft STR-07. The experimental profile is false. False permits a read interleave and does not require it. Forcing true rejects a position byte.

.. req:: Carry at Least One TUSER Bit per Byte
   :id: STR_009
   :status: draft
   :tags: interface;V0.5;STR-09

   Every path between the bridge and the adapter shall carry at least one TUSER bit per byte.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 13.

   **Implementation:**
   - `src/ucie/v05_stream.cpp:352` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L352>

   **Rationale:**
   Draft STR-09. A missing or short TUSER port fails the map. The record still stores one granule byte.

.. req:: Do Not Reorder Stream Transfers
   :id: STR_010
   :status: draft
   :tags: functional;V0.5;STR-10

   AXI-Stream transfers shall not be reordered, and a UCIe replay shall restore that order.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 13.

   **Implementation:**
   - `src/ucie/v05_stream.cpp:1107` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L1107>

   **Rationale:**
   Draft STR-10. same_stream_reordered checks one TID and TDEST. A direct sink write can happen again. UCIe replay of the same generation is a separate transport rule.

.. req:: Hold TVALID Low During Reset
   :id: STR_011
   :status: draft
   :tags: interface;V0.5;STR-11

   TVALID shall be low during reset, and a transfer shall start only after ARESETn is high.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 13.

   **Implementation:**
   - `src/ucie/v05_stream.cpp:336` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L336>

   **Rationale:**
   Draft STR-11. Reset clears a partial packet and refuses a beat while reset is asserted. It does not roll back a target write. The timing is not cycle-accurate.

.. req:: Leave TWAKEUP Absent
   :id: STR_012
   :status: draft
   :tags: constraint;V0.5;STR-12

   TWAKEUP shall be absent by default.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 13.

   **Implementation:**
   - `src/ucie/v05_stream.hpp:28` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.hpp#L28>

   **Rationale:**
   Draft STR-12. The experimental profile generates no wakeup beat.

.. req:: Time Each Transaction from Address Acceptance to Completion
   :id: WDT_001
   :status: draft
   :tags: functional;V0.5;WDT-01

   A watchdog shall time each open write and read from address acceptance until the response completes.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 13.

   **Implementation:**
   - `src/common/config.hpp:112` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/common/config.hpp#L112>
   - `src/axi/axi_master.cpp:58` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/axi/axi_master.cpp#L58>

   **Rationale:**
   Draft WDT-01. The timer starts at the address handshake and stops when the response is available, so backpressure does not create a second response.

.. req:: A Timeout Completes with SLVERR After the Burst Rules
   :id: WDT_003
   :status: draft
   :tags: functional;V0.5;WDT-03

   On timeout the watchdog shall complete the transaction with SLVERR, after WLAST for a write and with ARLEN+1 beats for a read.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 13.

   **Implementation:**
   - `src/ucie/v05_error.cpp:941` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_error.cpp#L941>

   **Rationale:**
   Draft WDT-03. A latched timeout does not assert BVALID until the final write beat has been accepted. A missing WLAST is not completed by this timer.

.. req:: Three Timeouts Declare the Link Failed
   :id: WDT_006
   :status: draft
   :tags: functional;V0.5;WDT-06

   After WDT_MAX_TO timeouts, starting at 3, the link shall be treated as failed and INT_LINK_ERROR shall be set.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 13.

   **Implementation:**
   - `src/common/config.hpp:113` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/common/config.hpp#L113>
   - `src/axi/txn_watchdog.cpp:41` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/axi/txn_watchdog.cpp#L41>

   **Rationale:**
   Draft WDT-06. txn_watchdog_escalate_after starts at 3 and sets the escalated flag. The interrupt pin is not implemented. Campaigns shorten the timeout.

.. req:: The Watchdog Defaults On
   :id: WDT_007
   :status: draft
   :tags: constraint;V0.5;WDT-07

   The watchdog shall be active by default. A timeout value of zero shall disable it only in a debug mode.

   **Source:** document bceba40c-a181-4ad2-9b6c-213fa88095da, page 13.

   **Implementation:**
   - `src/common/config.hpp:111` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/common/config.hpp#L111>

   **Rationale:**
   Draft WDT-07. The reference timeout is 1 ms. The simulator enable flag defaults off and tests turn it on. There is no debug-authorization model.
