IHI0022L_amba_axi_protocol_spec Requirements
============================================

.. needtable::
   :columns: id, title, status, type
   :style: table

.. req:: BVALID Follows the Address Handshake and the Final Write Transfer
   :id: AXI_001
   :status: draft
   :tags: interface;IHI-0022L;ERR-08;A2.3.2.1

   The subordinate shall assert BVALID only after AWVALID, AWREADY, WVALID, and WREADY have been asserted, and only after the last write data transfer, which has WLAST asserted.

   **Need:** `AXI_001 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?need=AXI_001>`__

   **Source:** `page 31 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?page=31>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/cd090a86-2068-421f-a506-829a1cd71d9f/documents/3003056e-9833-457e-b9ab-31cddc95c7d8/file#page=31>`__).
   **Source:** `page 31 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?page=31>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/cd090a86-2068-421f-a506-829a1cd71d9f/documents/3003056e-9833-457e-b9ab-31cddc95c7d8/file#page=31>`__).

   **Implementation:**
   - `src/ucie/v05_error.cpp:962` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_error.cpp#L962>
   - `src/sim/v05_runtime.cpp:515` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/sim/v05_runtime.cpp#L515>

   **Rationale:**
   V0.5 ERR-08. Issue L A2.3.2.1. The bridge refuses a write response until the address is accepted and the final data beat, including WLAST, has been accepted.

   **Acceptance Criteria:**

   - BVALID is not asserted before the address handshake.
   - BVALID is not asserted before the WLAST data handshake.

.. req:: A Transaction Is Not Terminated Early
   :id: AXI_002
   :status: draft
   :tags: functional;IHI-0022L;ERR-08;A3.1.2

   No component shall terminate a transaction early. A manager that disables further writing by deasserting all write strobes shall still complete the remaining write transfers. On a read, the manager may discard data but shall complete every transfer.

   **Need:** `AXI_002 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?need=AXI_002>`__

   **Source:** `page 44 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?page=44>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/cd090a86-2068-421f-a506-829a1cd71d9f/documents/3003056e-9833-457e-b9ab-31cddc95c7d8/file#page=44>`__).
   **Source:** `page 44 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?page=44>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/cd090a86-2068-421f-a506-829a1cd71d9f/documents/3003056e-9833-457e-b9ab-31cddc95c7d8/file#page=44>`__).
   **Source:** `page 44 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?page=44>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/cd090a86-2068-421f-a506-829a1cd71d9f/documents/3003056e-9833-457e-b9ab-31cddc95c7d8/file#page=44>`__).

   **Implementation:**
   - `src/ucie/v05_error.cpp:934` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_error.cpp#L934>
   - `src/ucie/v05_error.cpp:1080` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_error.cpp#L1080>

   **Rationale:**
   V0.5 ERR-08. Issue L A3.1.2. The bridge keeps the burst open until the declared number of beats has been accepted.

   **Acceptance Criteria:**

   - A write with later WSTRB bits clear still transfers the remaining beats.
   - A read completes every beat even if the manager discards the data.

.. req:: Both Sides Transfer AxLEN Plus One Beats
   :id: AXI_003
   :status: draft
   :tags: interface;IHI-0022L;ERR-08;A3.1.2

   The manager shall issue AWLEN+1 write data transfers and the subordinate shall issue ARLEN+1 read data transfers.

   **Need:** `AXI_003 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?need=AXI_003>`__

   **Source:** `page 44 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?page=44>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/cd090a86-2068-421f-a506-829a1cd71d9f/documents/3003056e-9833-457e-b9ab-31cddc95c7d8/file#page=44>`__).
   **Source:** `page 44 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?page=44>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/cd090a86-2068-421f-a506-829a1cd71d9f/documents/3003056e-9833-457e-b9ab-31cddc95c7d8/file#page=44>`__).
   **Source:** `page 44 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?page=44>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/cd090a86-2068-421f-a506-829a1cd71d9f/documents/3003056e-9833-457e-b9ab-31cddc95c7d8/file#page=44>`__).

   **Implementation:**
   - `src/common/transaction.hpp:69` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/common/transaction.hpp#L69>
   - `src/ucie/v05_error.cpp:1080` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_error.cpp#L1080>

   **Rationale:**
   V0.5 ERR-08. Issue L A3.1.2. Burst length is stored as AxLEN+1 and the read cursor runs until that count.

   **Acceptance Criteria:**

   - A write burst contains AWLEN+1 data handshakes.
   - A read burst contains ARLEN+1 data handshakes, the last with RLAST.

.. req:: SLVERR Is a Contained Error and Read Data Is Not Valid
   :id: AXI_004
   :status: draft
   :tags: functional;IHI-0022L;ERR-03;A3.3.2

   SLVERR shall mean the request reached an endpoint and did not complete successfully. On a read, SLVERR shall mean the data for that transfer is not valid.

   **Need:** `AXI_004 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?need=AXI_004>`__

   **Source:** `page 63 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?page=63>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/cd090a86-2068-421f-a506-829a1cd71d9f/documents/3003056e-9833-457e-b9ab-31cddc95c7d8/file#page=63>`__).
   **Source:** `page 63 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?page=63>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/cd090a86-2068-421f-a506-829a1cd71d9f/documents/3003056e-9833-457e-b9ab-31cddc95c7d8/file#page=63>`__).

   **Implementation:**
   - `src/ucie/v05_error.cpp:1084` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_error.cpp#L1084>

   **Rationale:**
   V0.5 ERR-03. Issue L A3.3.2. Choosing SLVERR for link-down is project policy. The response label itself is the specification rule.

   **Acceptance Criteria:**

   - A read beat with RRESP SLVERR is not consumed as valid data.
   - A write with BRESP SLVERR is an unsuccessful completion.

.. req:: Consistent DECERR Applies per Cache Line
   :id: AXI_005
   :status: draft
   :tags: functional;IHI-0022L;ERR-04;A3.3.2

   When Consistent_DECERR is True, DECERR shall be signaled for every read data transfer of a cache line or for none of them. DECERR shall mean the address did not reach a point where data can be written or read, and the read data is not valid.

   **Need:** `AXI_005 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?need=AXI_005>`__

   **Source:** `page 62 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?page=62>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/cd090a86-2068-421f-a506-829a1cd71d9f/documents/3003056e-9833-457e-b9ab-31cddc95c7d8/file#page=62>`__).
   **Source:** `page 64 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?page=64>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/cd090a86-2068-421f-a506-829a1cd71d9f/documents/3003056e-9833-457e-b9ab-31cddc95c7d8/file#page=64>`__).

   **Implementation:**
   - `src/ucie/v05_master.cpp:253` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_master.cpp#L253>

   **Rationale:**
   V0.5 ERR-04. Issue L Table A3.32. The model can classify an injected DECERR. It does not expand a burst across cache lines.

   **Acceptance Criteria:**

   - With Consistent_DECERR True, a cache line is entirely DECERR or not DECERR.
   - Read data accompanying DECERR is not valid.

.. req:: Same-Channel Same-ID Transactions Stay in Issue Order
   :id: AXI_006
   :status: draft
   :tags: functional;IHI-0022L;ERR-09;A5.3

   Transaction requests on the same channel, with the same ID and destination, shall remain in order. Responses with the same ID shall be returned in the order the requests were issued.

   **Need:** `AXI_006 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?need=AXI_006>`__

   **Source:** `page 93 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?page=93>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/cd090a86-2068-421f-a506-829a1cd71d9f/documents/3003056e-9833-457e-b9ab-31cddc95c7d8/file#page=93>`__).
   **Source:** `page 93 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?page=93>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/cd090a86-2068-421f-a506-829a1cd71d9f/documents/3003056e-9833-457e-b9ab-31cddc95c7d8/file#page=93>`__).

   **Implementation:**
   - `src/ucie/v05_error.cpp:144` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_error.cpp#L144>
   - `src/ucie/v05_error.cpp:1090` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_error.cpp#L1090>

   **Rationale:**
   V0.5 ERR-09. Issue L A5.3. The bridge holds a younger same-ID response until the older handshake completes. Read and write responses are not ordered against each other by ID alone.

   **Acceptance Criteria:**

   - Two writes with the same ID complete in issue order.
   - A younger same-ID response is not accepted before the older one.

.. req:: Exclusive Accesses Are Aligned, Power-of-Two, and at Most 16 Transfers
   :id: AXI_007
   :status: draft
   :tags: constraint;IHI-0022L;EXC-01;A6.3.3

   An exclusive access shall be aligned to its total byte count, that count shall be a power of two from 1 to 128 bytes, and its length shall not exceed 16 transfers. Breaking these restrictions causes unpredictable behavior.

   **Need:** `AXI_007 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?need=AXI_007>`__

   **Source:** `page 111 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?page=111>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/cd090a86-2068-421f-a506-829a1cd71d9f/documents/3003056e-9833-457e-b9ab-31cddc95c7d8/file#page=111>`__).
   **Source:** `page 111 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?page=111>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/cd090a86-2068-421f-a506-829a1cd71d9f/documents/3003056e-9833-457e-b9ab-31cddc95c7d8/file#page=111>`__).

   **Implementation:**
   - `src/ucie/v05_master.hpp:245` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_master.hpp#L245>

   **Rationale:**
   V0.5 EXC-01. Issue L A6.3.3. The study leaves exclusives disabled, so the alignment and size checks are not executed.

   **Acceptance Criteria:**

   - An exclusive transaction whose size is not a power of two from 1 to 128 bytes is rejected or left unpredictable.
   - An exclusive length above 16 transfers is rejected or left unpredictable.

.. req:: An Exclusive Write Starts Only After the Exclusive Read Completes
   :id: AXI_008
   :status: draft
   :tags: functional;IHI-0022L;EXC-04;A6.3.2

   A manager shall not start the write part of an exclusive sequence until the read part is complete.

   **Need:** `AXI_008 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?need=AXI_008>`__

   **Source:** `page 111 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?page=111>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/cd090a86-2068-421f-a506-829a1cd71d9f/documents/3003056e-9833-457e-b9ab-31cddc95c7d8/file#page=111>`__).

   **Implementation:**
   - `src/ucie/v05_master.cpp:332` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_master.cpp#L332>

   **Rationale:**
   V0.5 EXC-04. Issue L A6.3.2. Exclusives remain unimplemented, so this ordering is not executed on an exclusive path.

   **Acceptance Criteria:**

   - The exclusive write is not issued before the exclusive read response is accepted.

.. req:: EXOKAY Is Uniform Across the Read Data Transfers
   :id: AXI_009
   :status: draft
   :tags: functional;IHI-0022L;EXC-08;A6.3.4

   A subordinate that successfully processes an exclusive read shall respond with EXOKAY for every read data transfer. It shall not mix OKAY and EXOKAY in one transaction.

   **Need:** `AXI_009 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?need=AXI_009>`__

   **Source:** `page 112 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?page=112>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/cd090a86-2068-421f-a506-829a1cd71d9f/documents/3003056e-9833-457e-b9ab-31cddc95c7d8/file#page=112>`__).
   **Source:** `page 112 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?page=112>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/cd090a86-2068-421f-a506-829a1cd71d9f/documents/3003056e-9833-457e-b9ab-31cddc95c7d8/file#page=112>`__).

   **Implementation:**
   - `src/common/enums.hpp:365` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/common/enums.hpp#L365>
   - `src/ucie/v05_master.hpp:245` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_master.hpp#L245>

   **Rationale:**
   V0.5 EXC-08. Issue L A6.3.4. The uniform-SLVERR choice in the draft is stricter than per-beat RRESP and is separate from this EXOKAY rule. Exclusives stay disabled.

   **Acceptance Criteria:**

   - An exclusive read is EXOKAY on every beat or EXOKAY on none.
   - OKAY and EXOKAY do not appear in the same read transaction.

.. req:: User Signals Have No Protocol-Defined Function
   :id: AXI_010
   :status: draft
   :tags: interface;IHI-0022L;ERR-01;POI-02;A12.5

   User signals shall be available to carry information the AMBA specification does not already define. The protocol shall not assign a function to those signals.

   **Need:** `AXI_010 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?need=AXI_010>`__

   **Source:** `page 202 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?page=202>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/cd090a86-2068-421f-a506-829a1cd71d9f/documents/3003056e-9833-457e-b9ab-31cddc95c7d8/file#page=202>`__).

   **Implementation:**
   - `src/ucie/v05_stream.cpp:1060` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L1060>
   - `src/ucie/v05_stream.cpp:1062` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L1062>

   **Rationale:**
   V0.5 ERR-01 and POI-02. Issue L A12.5. The V0.5 profile places poison in WUSER and RUSER. Those indices are a bridge contract, not an Arm requirement.

   **Acceptance Criteria:**

   - A component can omit User signals.
   - No AXI rule requires a particular meaning for a WUSER or RUSER bit.

.. req:: Native Poison Is One Bit per 64 Bits and Defaults Off
   :id: AXI_011
   :status: draft
   :tags: interface;IHI-0022L;POI-01;A16.1

   When Poison is enabled, WPOISON and RPOISON shall be ceil(DATA_WIDTH/64) bits wide, one bit per 64 bits of data. Poison signaling shall default to unsupported.

   **Need:** `AXI_011 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?need=AXI_011>`__

   **Source:** `page 265 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?page=265>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/cd090a86-2068-421f-a506-829a1cd71d9f/documents/3003056e-9833-457e-b9ab-31cddc95c7d8/file#page=265>`__).
   **Source:** `page 265 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?page=265>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/cd090a86-2068-421f-a506-829a1cd71d9f/documents/3003056e-9833-457e-b9ab-31cddc95c7d8/file#page=265>`__).

   **Implementation:**
   - `src/ucie/v05_stream.hpp:26` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.hpp#L26>
   - `src/axi/axi5_types.hpp:102` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/axi/axi5_types.hpp#L102>

   **Rationale:**
   V0.5 POI-01. Issue L A16.1. The AXI5 study uses eight poison bits for a 512-bit datapath. The V0.5 default path does not enable native WPOISON.

   **Acceptance Criteria:**

   - A 512-bit interface with Poison True has 8 poison bits.
   - With Poison False, no WPOISON or RPOISON signals are required.

.. req:: Poison Is Independent of the Error Response
   :id: AXI_012
   :status: draft
   :tags: functional;IHI-0022L;POI-06;POI-07;A16.1

   Poison signaling shall be independent of the error response. An error may be signaled with no poison, and poison may be signaled with no error response.

   **Need:** `AXI_012 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?need=AXI_012>`__

   **Source:** `page 265 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?page=265>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/cd090a86-2068-421f-a506-829a1cd71d9f/documents/3003056e-9833-457e-b9ab-31cddc95c7d8/file#page=265>`__).
   **Source:** `page 265 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?page=265>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/cd090a86-2068-421f-a506-829a1cd71d9f/documents/3003056e-9833-457e-b9ab-31cddc95c7d8/file#page=265>`__).

   **Implementation:**
   - `src/axi/axi5_types.hpp:51` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/axi/axi5_types.hpp#L51>
   - `src/axi/target_model.cpp:73` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/axi/target_model.cpp#L73>

   **Rationale:**
   V0.5 POI-06 and POI-07. Issue L A16.1. Coupling poison to SLVERR is a named target policy. The AXI5 profiles also record OKAY with poison.

   **Acceptance Criteria:**

   - A poisoned write can complete with OKAY.
   - A SLVERR response can be returned with poison clear.

.. req:: Interface Parity Checking Defaults Off
   :id: AXI_013
   :status: draft
   :tags: constraint;IHI-0022L;CHK-01;A16.2.1

   Check_Type shall default to False, meaning the interface has no checking signals. The specification shall not prescribe what a component does when a parity error is detected.

   **Need:** `AXI_013 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?need=AXI_013>`__

   **Source:** `page 266 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?page=266>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/cd090a86-2068-421f-a506-829a1cd71d9f/documents/3003056e-9833-457e-b9ab-31cddc95c7d8/file#page=266>`__).
   **Source:** `page 266 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?page=266>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/cd090a86-2068-421f-a506-829a1cd71d9f/documents/3003056e-9833-457e-b9ab-31cddc95c7d8/file#page=266>`__).

   **Implementation:**
   - `src/common/config.hpp:165` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/common/config.hpp#L165>

   **Rationale:**
   V0.5 CHK-01. Issue L A16.2.1. Memory-mapped check signals are absent. The AXI5-Stream profile keeps Check_Type false unless that profile turns it on.

   **Acceptance Criteria:**

   - A default interface has no parity check signals.
   - A detected parity error has no single mandated response.

.. req:: AtomicStore Returns One Write Response and No Read Data
   :id: AXI_014
   :status: draft
   :tags: interface;IHI-0022L;A6.4.1;A6.4.7

   An AtomicStore shall complete with a single write response on the B channel and shall not return inbound read data. The subordinate shall give that response only after it has received every write data transfer and the atomic result is observable.

   **Need:** `AXI_014 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?need=AXI_014>`__

   **Source:** `page 113 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?page=113>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/cd090a86-2068-421f-a506-829a1cd71d9f/documents/3003056e-9833-457e-b9ab-31cddc95c7d8/file#page=113>`__).
   **Source:** `page 113 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?page=113>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/cd090a86-2068-421f-a506-829a1cd71d9f/documents/3003056e-9833-457e-b9ab-31cddc95c7d8/file#page=113>`__).
   **Source:** `page 119 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?page=119>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/cd090a86-2068-421f-a506-829a1cd71d9f/documents/3003056e-9833-457e-b9ab-31cddc95c7d8/file#page=119>`__).

   **Rationale:**
   Issue L A6.4.1 and A6.4.7. Figure A6.4 shows AW, W, and B for AtomicStore. AtomicLoad, AtomicSwap, and AtomicCompare also return the original value on R. The target emits one B flit and no R flit for AtomicStore. Ordinary reads still follow the ARLEN+1 beat count.

   **Acceptance Criteria:**

   - An AtomicStore produces one B-channel response.
   - An AtomicStore produces no R-channel data transfer.
   - That B response is not created before the write data has been accepted.

.. req:: VALID Stays Asserted and Information Stays Stable Until the Handshake
   :id: AXI_015
   :status: draft
   :tags: interface;IHI-0022L;handshake;A2.3

   A transmitter shall not wait for READY before asserting VALID. Once VALID is asserted it shall remain asserted, and the address, data, or control information shall remain stable, until the handshake at a rising clock edge where VALID and READY are both asserted.

   **Need:** `AXI_015 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?need=AXI_015>`__

   **Source:** `page 29 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?page=29>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/cd090a86-2068-421f-a506-829a1cd71d9f/documents/3003056e-9833-457e-b9ab-31cddc95c7d8/file#page=29>`__).
   **Source:** `page 29 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?page=29>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/cd090a86-2068-421f-a506-829a1cd71d9f/documents/3003056e-9833-457e-b9ab-31cddc95c7d8/file#page=29>`__).
   **Source:** `page 29 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?page=29>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/cd090a86-2068-421f-a506-829a1cd71d9f/documents/3003056e-9833-457e-b9ab-31cddc95c7d8/file#page=29>`__).

   **Rationale:**
   Issue L A2.3, Valid-Ready transport. Applies to every AXI channel the bridge drives, including while the receiver applies backpressure.

   **Acceptance Criteria:**

   - Under READY backpressure, VALID stays asserted until the handshake.
   - Address, data and control values do not change between VALID assertion and the handshake.

.. req:: RLAST Marks the Final Read Transfer
   :id: AXI_016
   :status: draft
   :tags: interface;IHI-0022L;read-data;RLAST;A3.2.2

   The subordinate shall assert RLAST when it drives the final read data transfer of a transaction.

   **Need:** `AXI_016 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?need=AXI_016>`__

   **Source:** `page 55 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?page=55>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/cd090a86-2068-421f-a506-829a1cd71d9f/documents/3003056e-9833-457e-b9ab-31cddc95c7d8/file#page=55>`__).

   **Rationale:**
   Issue L A3.2.2, Read data channel. RLAST also defines the read completion point in A5.3.3.

   **Acceptance Criteria:**

   - For ARLEN+1 read transfers, RLAST is asserted on transfer ARLEN+1.
   - RLAST is not asserted on an earlier transfer of the same transaction.

.. req:: Only Strobed Bytes Are Written
   :id: AXI_017
   :status: draft
   :tags: functional;IHI-0022L;write-data;WSTRB;A3.2.1.1

   Only data bytes whose write strobe is HIGH shall be written. A write data transfer with all write strobes LOW shall write no data.

   **Need:** `AXI_017 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?need=AXI_017>`__

   **Source:** `page 54 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?page=54>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/cd090a86-2068-421f-a506-829a1cd71d9f/documents/3003056e-9833-457e-b9ab-31cddc95c7d8/file#page=54>`__).
   **Source:** `page 54 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?page=54>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/cd090a86-2068-421f-a506-829a1cd71d9f/documents/3003056e-9833-457e-b9ab-31cddc95c7d8/file#page=54>`__).

   **Rationale:**
   Issue L A3.2.1.1, Write strobes. The bridge must carry strobes far enough for the target to apply only the enabled bytes.

   **Acceptance Criteria:**

   - A byte with its strobe LOW is not written at the target.
   - A transfer with every strobe LOW changes no target location.

.. req:: Every Read Data Transfer Carries Its Own Response
   :id: AXI_018
   :status: draft
   :tags: interface;IHI-0022L;read-response;RRESP;A3.3.2

   Every read data transfer shall carry a read response on RRESP. The response value may differ between transfers of the same transaction.

   **Need:** `AXI_018 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?need=AXI_018>`__

   **Source:** `page 62 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?page=62>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/cd090a86-2068-421f-a506-829a1cd71d9f/documents/3003056e-9833-457e-b9ab-31cddc95c7d8/file#page=62>`__).

   **Rationale:**
   Issue L A3.3.2, Read response. A bridge that completes a read locally must still give each remaining transfer a response.

   **Acceptance Criteria:**

   - Each read data transfer has a recorded RRESP value.
   - A transaction may complete with OKAY on some transfers and an error response on others.

.. req:: Completion Is the BRESP Handshake or the Last RDATA Handshake
   :id: AXI_019
   :status: draft
   :tags: functional;IHI-0022L;completion;ordering;A5.3.3

   A write shall be complete at the cycle of its BRESP handshake, when BVALID, BREADY and BCOMP (if present) are asserted. A read shall be complete at the cycle of its last RDATA handshake, when RVALID, RLAST and RREADY are asserted.

   **Need:** `AXI_019 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?need=AXI_019>`__

   **Source:** `page 94 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?page=94>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/cd090a86-2068-421f-a506-829a1cd71d9f/documents/3003056e-9833-457e-b9ab-31cddc95c7d8/file#page=94>`__).
   **Source:** `page 94 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?page=94>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/cd090a86-2068-421f-a506-829a1cd71d9f/documents/3003056e-9833-457e-b9ab-31cddc95c7d8/file#page=94>`__).

   **Rationale:**
   Issue L A5.3.3, Observation and completion definitions. Completion time is the reference for ordering guarantees and for any watchdog or late-response decision.

   **Acceptance Criteria:**

   - A write is not reported complete before its BRESP handshake.
   - A read is not reported complete before the handshake of the transfer that carries RLAST.

.. req:: One Write Strobe per Byte Lane
   :id: AXI_020
   :status: draft
   :tags: interface;IHI-0022L;write-data;WSTRB;A3.2.1.1

   WSTRB shall be DATA_WIDTH/8 bits wide, one write strobe for each 8 bits of the write data channel, with WSTRB[n] corresponding to WDATA[(8n)+7:(8n)].

   **Need:** `AXI_020 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?need=AXI_020>`__

   **Source:** `page 54 <https://spec2needs.nuvus.de/projects/cd090a86-2068-421f-a506-829a1cd71d9f?page=54>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/cd090a86-2068-421f-a506-829a1cd71d9f/documents/3003056e-9833-457e-b9ab-31cddc95c7d8/file#page=54>`__).

   **Rationale:**
   Issue L A3.2.1.1, Write strobes. A bridge that carries write data must carry one strobe bit per data byte so the target can apply AXI_017.

   **Acceptance Criteria:**

   - A write carrying N data bytes carries N strobe bits.
   - Strobe bit n refers to data byte n.
