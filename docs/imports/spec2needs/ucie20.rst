UCIe_Specification_rev2p0_ver1p0_final_2024Aug06_public_clean Requirements
==========================================================================

.. needtable::
   :columns: id, title, status, type
   :style: table

.. req:: CRC0 and CRC1 Cover the Two Flit Halves
   :id: CRC_001
   :status: draft
   :tags: functional;UCIe-2.0;D2D-03;CRC;section-3.3.4

   The adapter shall compute CRC0 over flit bytes 0 through 125 and CRC1 over flit bytes 128 through 253, including header and DLP bytes that the adapter inserts into those ranges.

   **Need:** `CRC_001 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?need=CRC_001>`__

   **Source:** `page 80 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?page=80>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5/documents/3e8e3c95-9500-4199-8869-86ea0ba7dd90/file#page=80>`__).
   **Source:** `page 80 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?page=80>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5/documents/3e8e3c95-9500-4199-8869-86ea0ba7dd90/file#page=80>`__).

   **Implementation:**
   - `src/ucie/flit_format.cpp:27` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/flit_format.cpp#L27>
   - `src/ucie/flit_format.cpp:486` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/flit_format.cpp#L486>
   - `src/ucie/flit.hpp:100` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/flit.hpp#L100>

   **Rationale:**
   V0.5 audit: UCIe 2.0 section 3.3.4 places latency-optimized protocol bytes, including Format 6 Optional Bytes, inside the CRC0 and CRC1 input ranges. Study id D2D-03.

   **Acceptance Criteria:**

   - A one-bit change in bytes 0-125 changes CRC0 and leaves CRC1 unchanged.
   - A one-bit change in bytes 128-253 changes CRC1 and leaves CRC0 unchanged.

.. req:: CRC Mismatch Invalidates the Flit and Requires Replay
   :id: CRC_002
   :status: draft
   :tags: functional;UCIe-2.0;D2D-03;CRC;replay;section-3.7

   When retry applies, the receiver shall declare a flit invalid and request replay if the received CRC does not match the CRC computed with the specified 16-bit polynomial, which guarantees detection of up to three random bit errors.

   **Need:** `CRC_002 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?need=CRC_002>`__

   **Source:** `page 91 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?page=91>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5/documents/3e8e3c95-9500-4199-8869-86ea0ba7dd90/file#page=91>`__).
   **Source:** `page 91 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?page=91>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5/documents/3e8e3c95-9500-4199-8869-86ea0ba7dd90/file#page=91>`__).

   **Implementation:**
   - `src/ucie/ucie_adapter.cpp:335` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/ucie_adapter.cpp#L335>
   - `src/ucie/ucie_adapter.cpp:342` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/ucie_adapter.cpp#L342>

   **Rationale:**
   V0.5 requirement D2D-03 is classified verified against UCIe 2.0 section 3.7 and Figure 3-29. The study model records a CRC pass or fail and does not execute the LFSR.

   **Acceptance Criteria:**

   - A received CRC that differs from the computed CRC invalidates that flit.
   - An invalid flit requests replay.

.. req:: CRC Bytes Are Still Driven When Retry Is Not Required
   :id: CRC_003
   :status: draft
   :tags: functional;UCIe-2.0;D2D-03;CRC;section-3.3.4

   When Retry is not required, the Adapter shall still compute and drive the CRC bytes.

   **Need:** `CRC_003 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?need=CRC_003>`__

   **Source:** `page 80 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?page=80>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5/documents/3e8e3c95-9500-4199-8869-86ea0ba7dd90/file#page=80>`__).
   **Source:** `page 80 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?page=80>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5/documents/3e8e3c95-9500-4199-8869-86ea0ba7dd90/file#page=80>`__).

   **Implementation:**
   - `src/ucie/flit_format.cpp:27` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/flit_format.cpp#L27>
   - `src/ucie/ucie_adapter.cpp:801` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/ucie_adapter.cpp#L801>

   **Rationale:**
   V0.5 D2D-03. The receiver is recommended to treat a CRC error as an uncorrectable internal error in this case. The model records CRC pass or fail with flags and does not execute the LFSR.

   **Acceptance Criteria:**

   - A flit transmitted without Retry still carries CRC0 and CRC1.

.. req:: Retimer Credit Is One 256-Byte Unit and Applies Only to a Retimer
   :id: CRD_001
   :status: draft
   :tags: constraint;UCIe-2.0;CRD-02;retimer;Table-3-1

   Each advertised retimer credit shall represent 256 bytes of mainband storage, and the Retimer_Credits parameter shall apply only when a retimer is present.

   **Need:** `CRD_001 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?need=CRD_001>`__

   **Source:** `page 61 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?page=61>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5/documents/3e8e3c95-9500-4199-8869-86ea0ba7dd90/file#page=61>`__).

   **Implementation:**
   - `src/ucie/v05_error.cpp:679` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_error.cpp#L679>

   **Rationale:**
   V0.5 CRD-02. This is the retimer receiver credit, not a general adapter FIFO rule. The recovery view resets that credit only when a retimer is present.

   **Acceptance Criteria:**

   - Retimer_Credits is exchanged only when Retimer is advertised.
   - One credit accounts for 256 bytes.

.. req:: A Consumed First Half Must Not Be Consumed Again After Replay
   :id: FDI_001
   :status: draft
   :tags: interface;UCIe-2.0;FDI;pl_flit_cancel;section-10.2.5

   For a latency-optimized flit, the Protocol Layer may consume a first half whose CRC succeeded. If the second half fails and the flit is replayed, the adapter shall prevent the Protocol Layer from consuming that first half again, either by asserting pl_flit_cancel or by withholding pl_valid.

   **Need:** `FDI_001 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?need=FDI_001>`__

   **Source:** `page 483 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?page=483>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5/documents/3e8e3c95-9500-4199-8869-86ea0ba7dd90/file#page=483>`__).
   **Source:** `page 483 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?page=483>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5/documents/3e8e3c95-9500-4199-8869-86ea0ba7dd90/file#page=483>`__).

   **Implementation:**
   - `src/ucie/ucie_adapter.cpp:279` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/ucie_adapter.cpp#L279>
   - `src/ucie/v05_error.cpp:649` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_error.cpp#L649>
   - `src/ucie/flit_format.cpp:654` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/flit_format.cpp#L654>

   **Rationale:**
   V0.5 half-flit finding against UCIe 2.0 section 10.2.5. The study half-delivery path can forward a completed first half before CRC1 is known and has no pl_flit_cancel. The full-flit policy avoids that path.

   **Acceptance Criteria:**

   - A CRC-good first half may be consumed before the second half is known.
   - After replay of a flit whose second half failed, the already consumed first half is canceled or is not presented again with pl_valid.

.. req:: A 64-Byte Datapath Carries a 256-Byte Flit in Four Ordered Transfers
   :id: FDI_002
   :status: draft
   :tags: interface;UCIe-2.0;FDI-02;FDI;Figure-10-26

   On a 64-byte FDI or RDI datapath, each 256-byte flit shall be carried as four ordered transfers of flit bytes 0-63, 64-127, 128-191, and 192-255.

   **Need:** `FDI_002 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?need=FDI_002>`__

   **Source:** `page 492 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?page=492>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5/documents/3e8e3c95-9500-4199-8869-86ea0ba7dd90/file#page=492>`__).

   **Implementation:**
   - `src/ucie/flit_format.cpp:476` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/flit_format.cpp#L476>

   **Rationale:**
   V0.5 FDI-02. The byte map is four 64-byte rows. The executable timing is computed from lanes and GT/s rather than from FDI transfer cycles, and the transfers need not be consecutive.

   **Acceptance Criteria:**

   - Transfer 0 carries flit bytes 0 through 63.
   - Transfers 1, 2, and 3 carry the next three 64-byte groups in order.

.. req:: Format 6 Uses Optional Protocol Bytes and Format 5 Reserves Them
   :id: FMT_001
   :status: draft
   :tags: functional;UCIe-2.0;D2D-01;D2D-06;Format-5;Format-6;Table-3-6

   When latency-optimized 256-byte flits are used, Format 5 shall leave the optional Protocol Layer bytes reserved and unused, and Format 6 shall make those optional bytes available to the Protocol Layer.

   **Need:** `FMT_001 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?need=FMT_001>`__

   **Source:** `page 83 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?page=83>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5/documents/3e8e3c95-9500-4199-8869-86ea0ba7dd90/file#page=83>`__).
   **Source:** `page 83 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?page=83>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5/documents/3e8e3c95-9500-4199-8869-86ea0ba7dd90/file#page=83>`__).

   **Implementation:**
   - `src/ucie/flit_format.cpp:28` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/flit_format.cpp#L28>
   - `src/ucie/flit_format.cpp:39` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/flit_format.cpp#L39>
   - `src/ucie/flit_format.cpp:515` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/flit_format.cpp#L515>

   **Rationale:**
   V0.5 requirements D2D-01 and D2D-06. Table 3-6 distinguishes Format 5 from Format 6 by whether the Protocol Layer uses the optional bytes. Streaming Format 6 support is optional and negotiated.

   **Acceptance Criteria:**

   - A Format 5 flit does not carry Protocol Layer data in the optional-byte positions.
   - A Format 6 flit allows the Protocol Layer to use the optional-byte positions.

.. req:: Streaming Latency-Optimized Formats Are Optional and Restrict the Header
   :id: FMT_002
   :status: draft
   :tags: functional;UCIe-2.0;D2D-01;Streaming;section-3.3.4

   Support for the latency-optimized 256-byte formats shall be optional for Streaming. A Streaming Protocol Layer shall populate only header bits [7:6] and shall never set those bits to 00b.

   **Need:** `FMT_002 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?need=FMT_002>`__

   **Source:** `page 79 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?page=79>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5/documents/3e8e3c95-9500-4199-8869-86ea0ba7dd90/file#page=79>`__).
   **Source:** `page 79 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?page=79>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5/documents/3e8e3c95-9500-4199-8869-86ea0ba7dd90/file#page=79>`__).

   **Implementation:**
   - `src/ucie/flit_format.cpp:482` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/flit_format.cpp#L482>

   **Rationale:**
   V0.5 D2D-01. Format 5 and Format 6 differ by whether the Protocol Layer fills the optional bytes. Header bits [7:6] are the Streaming protocol identifier.

   **Acceptance Criteria:**

   - A Streaming flit does not use header bits [7:6] equal to 00b.
   - A link may come up without advertising a latency-optimized format.

.. req:: LinkReset and Disabled Flush Without Waiting Forever for the Retry Buffer
   :id: LNK_001
   :status: draft
   :tags: functional;UCIe-2.0;CRD-06;LinkReset;section-10.3.3.5

   Entry to Disabled or LinkReset shall make a best effort to drain the retry buffers and shall not wait indefinitely for that drain. Once the state is entered, the Protocol Layer and Adapter shall flush their pipelines and retry buffers.

   **Need:** `LNK_001 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?need=LNK_001>`__

   **Source:** `page 500 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?page=500>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5/documents/3e8e3c95-9500-4199-8869-86ea0ba7dd90/file#page=500>`__).
   **Source:** `page 500 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?page=500>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5/documents/3e8e3c95-9500-4199-8869-86ea0ba7dd90/file#page=500>`__).

   **Implementation:**
   - `src/ucie/link_state_machine.cpp:173` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/link_state_machine.cpp#L173>
   - `src/sim/world.cpp:731` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/sim/world.cpp#L731>

   **Rationale:**
   V0.5 CRD-06. LinkReset enters without blocking on the drain and then flushes pipelines and retry buffers.

   **Acceptance Criteria:**

   - Disabled or LinkReset entry completes while the retry buffer still holds flits.
   - After entry, the retry buffer and pipelines for that stack are flushed.

.. req:: LinkError Has a Minimum Residency of 16 Milliseconds
   :id: LNK_002
   :status: draft
   :tags: performance;UCIe-2.0;LinkError;section-10.3.3.7

   The lower layer shall remain in LinkError for at least 16 ms before leaving that state, so a remote partner that missed the sideband notice is forced into LinkError by its own timeout.

   **Need:** `LNK_002 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?need=LNK_002>`__

   **Source:** `page 500 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?page=500>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5/documents/3e8e3c95-9500-4199-8869-86ea0ba7dd90/file#page=500>`__).

   **Implementation:**
   - `src/common/config.hpp:39` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/common/config.hpp#L39>
   - `src/ucie/link_state_machine.cpp:149` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/link_state_machine.cpp#L149>
   - `src/ucie/v05_error.hpp:24` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_error.hpp#L24>

   **Rationale:**
   V0.5 recovery finding. The timed model waits the configured residency, which defaults to 16 ms.

   **Acceptance Criteria:**

   - A LinkError exit occurs no sooner than 16 ms after entry unless the configuration explicitly overrides the spec value.

.. req:: The Upper Layer Cleans Its Datapath After LinkError
   :id: LNK_003
   :status: draft
   :tags: functional;UCIe-2.0;CRD-06;LinkError;section-10.3.3.7

   After the upper layer has sampled LinkError, it shall clean up its datapath, including when pl_trdy is not asserted.

   **Need:** `LNK_003 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?need=LNK_003>`__

   **Source:** `page 500 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?page=500>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5/documents/3e8e3c95-9500-4199-8869-86ea0ba7dd90/file#page=500>`__).

   **Implementation:**
   - `src/ucie/link_state_machine.cpp:128` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/link_state_machine.cpp#L128>
   - `src/ucie/link_state_machine.cpp:156` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/link_state_machine.cpp#L156>

   **Rationale:**
   V0.5 CRD-06. LinkError may drop in-flight packets. The link state machine flushes destructive state after the residency.

   **Acceptance Criteria:**

   - After LinkError is sampled, in-flight upper-layer data for that link is discarded or completed by the project's cleanup path.

.. req:: Advertise Format 6 When the Adapter and Protocol Layer Support It
   :id: NEG_001
   :status: draft
   :tags: functional;UCIe-2.0;D2D-01;Format-6;section-3.2.1.2

   When the Adapter and Protocol Layer support Format 6, that capability shall be advertised during parameter exchange.

   **Need:** `NEG_001 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?need=NEG_001>`__

   **Source:** `page 61 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?page=61>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5/documents/3e8e3c95-9500-4199-8869-86ea0ba7dd90/file#page=61>`__).

   **Implementation:**
   - `src/common/config.hpp:175` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/common/config.hpp#L175>

   **Rationale:**
   V0.5 D2D-01. Streaming Format 6 support is optional and is advertised by the Adapter and Protocol Layer. The model selects format 6 in configuration and does not run a negotiation state machine.

   **Acceptance Criteria:**

   - A link whose Adapter and Protocol Layer support Format 6 advertises that capability before the format is used.

.. req:: Do Not Advertise PCIe or CXL Together with Streaming
   :id: NEG_002
   :status: draft
   :tags: interface;UCIe-2.0;FDI-03;Streaming;section-3.2.1.2

   For a given Protocol Layer, PCIe or CXL shall not be advertised when Streaming is advertised.

   **Need:** `NEG_002 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?need=NEG_002>`__

   **Source:** `page 61 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?page=61>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5/documents/3e8e3c95-9500-4199-8869-86ea0ba7dd90/file#page=61>`__).

   **Implementation:**
   - `src/ucie/v05_stream.cpp:307` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L307>

   **Rationale:**
   V0.5 FDI-03. UCIe Streaming over FDI is a different interface from AMBA AXI-Stream. The direct-FDI path carries no TDATA, TKEEP, or TUSER.

   **Acceptance Criteria:**

   - A Protocol Layer that advertises Streaming does not also advertise PCIe or CXL.

.. req:: Retry Must Be Negotiated When the Adapter Requires It
   :id: NEG_003
   :status: draft
   :tags: functional;UCIe-2.0;D2D-04;retry;section-3.2.1.2

   Except in Raw Format, the link shall not become operational when the Adapter has determined that Retry is needed and Retry was not advertised or negotiated.

   **Need:** `NEG_003 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?need=NEG_003>`__

   **Source:** `page 61 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?page=61>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5/documents/3e8e3c95-9500-4199-8869-86ea0ba7dd90/file#page=61>`__).

   **Implementation:**
   - `src/common/config.hpp:86` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/common/config.hpp#L86>
   - `src/ucie/ucie_adapter.cpp:234` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/ucie_adapter.cpp#L234>

   **Rationale:**
   V0.5 D2D-04. Retry is mandatory only for the stated speed and BER conditions. The model keeps retry enabled by default.

   **Acceptance Criteria:**

   - With Retry required and Raw Format not selected, the link stays down until Retry is negotiated.

.. req:: Runtime Link-Test Parity Takes Effect Only After Retrain
   :id: PAR_001
   :status: draft
   :tags: functional;UCIe-2.0;PHY-05;parity;section-3.9

   When runtime link-test parity is enabled on both adapters, software shall trigger Retrain. The Adapter shall not request exit from Retrain until the parity-feature exchange has completed.

   **Need:** `PAR_001 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?need=PAR_001>`__

   **Source:** `page 94 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?page=94>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5/documents/3e8e3c95-9500-4199-8869-86ea0ba7dd90/file#page=94>`__).
   **Source:** `page 94 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?page=94>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5/documents/3e8e3c95-9500-4199-8869-86ea0ba7dd90/file#page=94>`__).

   **Implementation:**
   - `src/ucie/link_state_machine.cpp:201` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/link_state_machine.cpp#L201>

   **Rationale:**
   V0.5 PHY-05. Parity insertion, the sideband parity-feature exchange, and automatic retrain are not executed. Retrain entry is the related link transition.

   **Acceptance Criteria:**

   - Writing the parity enable bits is followed by a Retrain before parity bytes are inserted.
   - Retrain does not exit while the parity-feature exchange is incomplete.

.. req:: L1 Exit Passes Through Retrain to Active
   :id: PM_001
   :status: draft
   :tags: functional;UCIe-2.0;PM;L1;section-10.2.9

   Exit from L1 shall transition the state machine through Retrain to Active. Exit from L2 shall transition it through Reset.

   **Need:** `PM_001 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?need=PM_001>`__

   **Source:** `page 487 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?page=487>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5/documents/3e8e3c95-9500-4199-8869-86ea0ba7dd90/file#page=487>`__).

   **Rationale:**
   UCIe 2.0 section 10.2.9, FDI PM Flow, and section 10.1.7 for RDI. L1 exit is not a direct return to Active.

   **Acceptance Criteria:**

   - An L1 exit shows a Retrain state before Active.
   - An L2 exit shows a Reset state before Active.

.. req:: The Protocol Layer Requests FDI Retrain Only in Raw Format
   :id: RTN_001
   :status: draft
   :tags: interface;UCIe-2.0;D2D-05;retrain;section-10.3.3.4

   The Protocol Layer shall not request Retrain on FDI unless UCIe is operating in Raw Format.

   **Need:** `RTN_001 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?need=RTN_001>`__

   **Source:** `page 498 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?page=498>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5/documents/3e8e3c95-9500-4199-8869-86ea0ba7dd90/file#page=498>`__).

   **Implementation:**
   - `src/ucie/v05_error.cpp:676` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_error.cpp#L676>

   **Rationale:**
   V0.5 D2D-05. A Streaming bridge cannot implement retry exhaustion as an FDI Retrain request. The recovery view counts FDI protocol retrain requests as zero.

   **Acceptance Criteria:**

   - In a latency-optimized or standard flit format, the Protocol Layer issues no FDI Retrain request.

.. req:: The CRC or Parity Retrain Threshold Is Implementation Specific
   :id: RTN_002
   :status: draft
   :tags: functional;UCIe-2.0;D2D-05;PHY-06;section-10.3.3.4

   The Adapter may request Retrain when the number of detected CRC or parity errors crosses a threshold. The threshold algorithm shall be implementation specific.

   **Need:** `RTN_002 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?need=RTN_002>`__

   **Source:** `page 498 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?page=498>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5/documents/3e8e3c95-9500-4199-8869-86ea0ba7dd90/file#page=498>`__).

   **Implementation:**
   - `src/ucie/link_state_machine.cpp:201` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/link_state_machine.cpp#L201>
   - `src/ucie/ucie_adapter.cpp:546` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/ucie_adapter.cpp#L546>

   **Rationale:**
   V0.5 D2D-05 and PHY-06. The model uses a replay-limit parameter and then requests Retrain. That integer is not a UCIe constant.

   **Acceptance Criteria:**

   - CRC or parity errors can cause an adapter Retrain request.
   - The count and algorithm are a documented implementation choice.

.. req:: Retrain Resets Retimer Credits When a Retimer Is Present
   :id: RTN_003
   :status: draft
   :tags: functional;UCIe-2.0;CRD-06;retimer;section-10.3.3.4

   On entry to Retrain, the UCIe retimer credit counter shall be reset to the value advertised at initial link bring-up when a retimer is present.

   **Need:** `RTN_003 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?need=RTN_003>`__

   **Source:** `page 498 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?page=498>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5/documents/3e8e3c95-9500-4199-8869-86ea0ba7dd90/file#page=498>`__).

   **Implementation:**
   - `src/ucie/v05_error.cpp:679` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_error.cpp#L679>

   **Rationale:**
   V0.5 CRD-06. The recovery view resets retimer credit only if a retimer is present. Study-credit reinitialization is a separate pool.

   **Acceptance Criteria:**

   - With a retimer present, Retrain restores the advertised retimer credit.
   - With no retimer, Retrain does not invent a retimer credit reset.

.. req:: Retrain Entry Resets the Power Management State
   :id: RTN_004
   :status: draft
   :tags: functional;UCIe-2.0;Retrain;PM;section-10.3.3.4

   Entry into Retrain shall reset the power management state of the corresponding state machine. If power management entry is still required, it shall be re-initiated after the interface has returned to Active.

   **Need:** `RTN_004 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?need=RTN_004>`__

   **Source:** `page 498 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?page=498>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5/documents/3e8e3c95-9500-4199-8869-86ea0ba7dd90/file#page=498>`__).

   **Rationale:**
   UCIe 2.0 section 10.3.3.4, Retrain State Rules. A link that was in L1 or had a PM request pending does not keep that state across Retrain.

   **Acceptance Criteria:**

   - A link that enters Retrain while in L1 is no longer in L1 when Retrain completes.
   - A PM entry after Retrain is a new request made from Active.

.. req:: Replay Timer Expires at 375 Flit Times
   :id: RTY_001
   :status: draft
   :tags: performance;UCIe-2.0;D2D-04;retry;section-3.8

   The adapter shall treat REPLAY_TIMEOUT_FLIT_COUNT greater than or equal to 375 as a replay-timer timeout and shall log that timeout as a Correctable Internal Error.

   **Need:** `RTY_001 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?need=RTY_001>`__

   **Source:** `page 92 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?page=92>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5/documents/3e8e3c95-9500-4199-8869-86ea0ba7dd90/file#page=92>`__).

   **Implementation:**
   - `src/ucie/ucie_adapter.cpp:565` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/ucie_adapter.cpp#L565>
   - `src/ucie/v05_error.hpp:20` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_error.hpp#L20>

   **Rationale:**
   V0.5 requirement D2D-04 is conditional on UCIe 2.0 section 3.8. The 375 flit-time comparison is specified. A second failure escalating to LinkError is not a UCIe rule.

   **Acceptance Criteria:**

   - The replay schedule fires when REPLAY_TIMEOUT_FLIT_COUNT reaches 375.
   - The resulting Replay Timer Timeout is recorded as a Correctable Internal Error.

.. req:: Selective NAK and the Receive Retry Buffer Are Not Used
   :id: RTY_002
   :status: draft
   :tags: functional;UCIe-2.0;D2D-04;retry;section-3.8

   The adapter shall not implement selective NAK or a receive retry buffer.

   **Need:** `RTY_002 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?need=RTY_002>`__

   **Source:** `page 92 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?page=92>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5/documents/3e8e3c95-9500-4199-8869-86ea0ba7dd90/file#page=92>`__).

   **Implementation:**
   - `src/ucie/retry_buffer.hpp:3` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/retry_buffer.hpp#L3>
   - `src/ucie/retry_buffer.hpp:36` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/retry_buffer.hpp#L36>

   **Rationale:**
   V0.5 D2D-04. UCIe retry is go-back-N from the transmit retry buffer. The retry buffer acknowledges by sequence and replays from the NAK forward.

   **Acceptance Criteria:**

   - A NAK replays the indicated flit and every later unacknowledged flit.
   - No receive retry buffer retains a copy for selective replay.

.. req:: Flit Sequence Numbers Are 8 Bits with a Maximum of 255
   :id: RTY_003
   :status: draft
   :tags: constraint;UCIe-2.0;D2D-04;retry;section-3.8

   Retry sequence numbers shall use 8-bit counters, and the maximum permitted sequence number shall be 255.

   **Need:** `RTY_003 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?need=RTY_003>`__

   **Source:** `page 92 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?page=92>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5/documents/3e8e3c95-9500-4199-8869-86ea0ba7dd90/file#page=92>`__).

   **Implementation:**
   - `src/ucie/flit.hpp:55` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/flit.hpp#L55>

   **Rationale:**
   V0.5 D2D-04. The modeled flit sequence is an 8-bit field.

   **Acceptance Criteria:**

   - Sequence numbers wrap within 0 through 255.
   - No 10-bit retry counter is used.

.. req:: Outstanding Unacknowledged Flits Are Capped by the Retry Buffer and 127
   :id: RTY_004
   :status: draft
   :tags: performance;UCIe-2.0;D2D-04;retry;section-3.8

   The number of outstanding unacknowledged flits shall be the lesser of the transmit retry-buffer capacity and 127.

   **Need:** `RTY_004 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?need=RTY_004>`__

   **Source:** `page 93 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?page=93>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5/documents/3e8e3c95-9500-4199-8869-86ea0ba7dd90/file#page=93>`__).

   **Implementation:**
   - `src/sim/world.cpp:87` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/sim/world.cpp#L87>
   - `src/common/config.hpp:54` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/common/config.hpp#L54>

   **Rationale:**
   V0.5 D2D-04. Buffer depth remains a parameter. The cap of 127 is applied in the world model.

   **Acceptance Criteria:**

   - Outstanding unacknowledged flits never exceed 127.
   - Outstanding unacknowledged flits never exceed the configured retry-buffer capacity.

.. req:: Sequence Handshake Runs on Every Entry to Active
   :id: RTY_005
   :status: draft
   :tags: functional;UCIe-2.0;D2D-04;retry;section-3.8

   A sequence-number handshake shall run on every entry of RDI to Active from Reset or Retrain. If 128 flits are transmitted without leaving that handshake, the link shall exit to Retrain.

   **Need:** `RTY_005 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?need=RTY_005>`__

   **Source:** `page 93 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?page=93>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5/documents/3e8e3c95-9500-4199-8869-86ea0ba7dd90/file#page=93>`__).
   **Source:** `page 93 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?page=93>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5/documents/3e8e3c95-9500-4199-8869-86ea0ba7dd90/file#page=93>`__).

   **Implementation:**
   - `src/ucie/v05_error.cpp:686` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_error.cpp#L686>

   **Rationale:**
   V0.5 D2D-04. The PCIe handshake text incorporated by UCIe section 3.8 is not in this repository. The recovery view records the Active-entry handshake as unresolved.

   **Acceptance Criteria:**

   - Every Reset or Retrain exit into Active starts a sequence handshake.
   - 128 transmitted flits without leaving the handshake request Retrain.

.. req:: An Invalid Ack or Nak Sequence, or Explicit Sequence Zero, Is Uncorrectable
   :id: RTY_006
   :status: draft
   :tags: functional;UCIe-2.0;D2D-04;retry;section-3.8

   An invalid sequence number in a received Ack or Nak, or a payload flit with an explicit sequence number of 0, shall be reported as an Uncorrectable Internal Error.

   **Need:** `RTY_006 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?need=RTY_006>`__

   **Source:** `page 93 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?page=93>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5/documents/3e8e3c95-9500-4199-8869-86ea0ba7dd90/file#page=93>`__).

   **Implementation:**
   - `src/ucie/ucie_adapter.cpp:341` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/ucie_adapter.cpp#L341>

   **Rationale:**
   V0.5 D2D-04. The receiver NAKs the expected sequence so a later in-flight flit is not treated as an uncorrectable sequence error. Exhaustive rollover behavior depends on the PCIe text incorporated by reference.

   **Acceptance Criteria:**

   - An Ack or Nak whose sequence is not a legal outstanding value is an Uncorrectable Internal Error.
   - A payload flit that carries explicit sequence 0 is an Uncorrectable Internal Error.

.. req:: A PCIe Recovery Condition Initiates Retrain on RDI
   :id: RTY_007
   :status: draft
   :tags: functional;UCIe-2.0;D2D-05;retrain;section-3.8

   A retry condition that would send a PCIe port to Recovery shall make the Adapter initiate Retrain on RDI.

   **Need:** `RTY_007 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?need=RTY_007>`__

   **Source:** `page 93 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?page=93>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5/documents/3e8e3c95-9500-4199-8869-86ea0ba7dd90/file#page=93>`__).

   **Implementation:**
   - `src/ucie/ucie_adapter.cpp:549` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/ucie_adapter.cpp#L549>

   **Rationale:**
   V0.5 D2D-05. Replay-timer timeout itself is a Correctable Internal Error. The adapter requests Retrain when the retry streak reaches the configured limit.

   **Acceptance Criteria:**

   - A retry condition mapped from PCIe Recovery produces an RDI Retrain request.

.. req:: Negotiated Retry Stays Enabled If Link Speed Degrades
   :id: RTY_008
   :status: draft
   :tags: constraint;UCIe-2.0;D2D-04;retry;section-3.8

   Once Retry has been negotiated, it shall remain enabled even if the link speed degrades during runtime. Retry shall be renegotiated only at the next link initialization.

   **Need:** `RTY_008 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?need=RTY_008>`__

   **Source:** `page 92 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?page=92>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5/documents/3e8e3c95-9500-4199-8869-86ea0ba7dd90/file#page=92>`__).

   **Implementation:**
   - `src/common/config.hpp:86` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/common/config.hpp#L86>

   **Rationale:**
   V0.5 D2D-04. The model keeps the retry enable for the life of the run.

   **Acceptance Criteria:**

   - After Retry is negotiated, a runtime speed change does not clear Retry.
   - Retry is renegotiated only when RDI returns to Reset.

.. req:: The Replay Timeout Also Counts Idle Flit Times
   :id: RTY_009
   :status: draft
   :tags: functional;UCIe-2.0;retry;replay;section-3.8

   In Active state, REPLAY_TIMEOUT_FLIT_COUNT shall also be incremented for every Flit Time in which neither a Payload Flit nor a NOP Flit was sent, where a Flit Time is the time required to transfer 256B at the current Link speed and width.

   **Need:** `RTY_009 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?need=RTY_009>`__

   **Source:** `page 92 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?page=92>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5/documents/3e8e3c95-9500-4199-8869-86ea0ba7dd90/file#page=92>`__).
   **Source:** `page 92 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?page=92>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5/documents/3e8e3c95-9500-4199-8869-86ea0ba7dd90/file#page=92>`__).

   **Rationale:**
   UCIe 2.0 section 3.8. UCIe does not transmit NOP flits continuously, so the replay timer must keep advancing while the link is idle.

   **Acceptance Criteria:**

   - An unacknowledged flit reaches the replay timeout even if no further flit is sent.
   - The timeout interval scales with the current Link speed and width.

.. req:: Sequence and Retry Variables Are Initialized in Reset
   :id: RTY_010
   :status: draft
   :tags: functional;UCIe-2.0;retry;sequence-number;section-3.8

   Flit sequence number and retry variables that PCIe initializes during DL_Inactive shall be initialized to their corresponding initial values whenever RDI is in Reset state.

   **Need:** `RTY_010 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?need=RTY_010>`__

   **Source:** `page 93 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?page=93>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5/documents/3e8e3c95-9500-4199-8869-86ea0ba7dd90/file#page=93>`__).
   **Source:** `page 93 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?page=93>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5/documents/3e8e3c95-9500-4199-8869-86ea0ba7dd90/file#page=93>`__).

   **Rationale:**
   UCIe 2.0 section 3.8. UCIe replaces the PCIe DL_Inactive initialization point with the RDI Reset state.

   **Acceptance Criteria:**

   - After Reset the next transmit and expected receive sequence numbers are at their initial values.
   - The Tx retry buffer holds no flits from before the Reset.

.. req:: Eight Milliseconds Without a Sideband Response Forces LinkError
   :id: SB_001
   :status: draft
   :tags: performance;UCIe-2.0;PHY-07;sideband;section-10.3.3.8

   If the remote link partner does not answer a sideband handshake within 8 ms, RDI shall transition to LinkError.

   **Need:** `SB_001 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?need=SB_001>`__

   **Source:** `page 501 <https://spec2needs.nuvus.de/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5?page=501>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/38ca4f64-47a6-4243-b1d7-d330b28248f5/documents/3e8e3c95-9500-4199-8869-86ea0ba7dd90/file#page=501>`__).

   **Implementation:**
   - `src/common/config.hpp:40` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/common/config.hpp#L40>
   - `src/ucie/link_state_machine.cpp:301` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/link_state_machine.cpp#L301>

   **Rationale:**
   V0.5 PHY-07. The sideband timeout defaults to 8 ms. The remote-unresponsive command enters LinkError. Sideband parity codes are not checked.

   **Acceptance Criteria:**

   - A sideband request with no response for 8 ms moves RDI to LinkError.
