UCIe-S AXI Fehlerspezifikation Entwurf V0.8 Requirements
========================================================

.. needtable::
   :columns: id, title, status, type
   :style: table

.. req:: Attach AXI-Stream Directly to FDI
   :id: ATT_001
   :status: draft
   :tags: interface;V0.8;delta;section-5.6;section-5.9

   The bridge shall map AXI4 onto AXI-Stream and shall attach that stream directly to FDI, with no stream interconnect between the bridge and the adapter.

   **Source:** document 4f67a998-029b-4a02-8b3c-64983f57fde6, page 13.
   **Source:** document 4f67a998-029b-4a02-8b3c-64983f57fde6, page 16.

   **Implementation:**
   - `src/ucie/v05_stream.cpp:307` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L307>

   **Rationale:**
   V0.8 sections 5.6 and 5.9. V0.5 left the choice between direct FDI and an internal AXI-Stream segment open. The model still keeps both labels, and the experimental path is the internal segment.

.. req:: Drive the 512-bit FDI Handshake from TVALID and TREADY
   :id: DIR_001
   :status: draft
   :tags: interface;V0.8;delta;DIR-01;section-5.9

   TDATA shall be lp_data on transmit and pl_data on receive, 512 bits wide. The bridge shall drive lp_valid and lp_irdy from TVALID, and TREADY shall be pl_trdy. A transfer occurs only when all three are asserted.

   **Source:** document 4f67a998-029b-4a02-8b3c-64983f57fde6, page 16.

   **Implementation:**
   - `src/ucie/v05_stream.hpp:22` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.hpp#L22>
   - `src/ucie/v05_stream.cpp:307` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L307>

   **Rationale:**
   V0.8 DIR-01. The experimental stream is 512 bits. The FDI signals lp_valid, lp_irdy, and pl_trdy are not driven from TVALID and TREADY.

.. req:: Keep TVALID Asserted for All Four Transfers of a Flit
   :id: DIR_002
   :status: draft
   :tags: interface;V0.8;delta;DIR-02;section-5.9

   lp_valid and lp_irdy shall stay asserted until the 256-byte flit transfer ends. At 512 bits that is four transfers, and the bridge shall not drop TVALID inside a flit.

   **Source:** document 4f67a998-029b-4a02-8b3c-64983f57fde6, page 17.

   **Implementation:**
   - `src/ucie/flit_format.cpp:476` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/flit_format.cpp#L476>

   **Rationale:**
   V0.8 DIR-02. A 256-byte flit is accounted as four 64-byte units. The model does not hold TVALID across those FDI transfers or fill a 256-byte TX buffer before starting one.

.. req:: Receive FDI Data with TREADY Held High
   :id: DIR_003
   :status: draft
   :tags: interface;V0.8;delta;DIR-03;section-5.9

   The adapter shall present receive data when pl_valid is asserted, without back-pressure. The receiver shall hold TREADY high, or omit it, and shall prevent overflow by credits and FIFO depth alone.

   **Source:** document 4f67a998-029b-4a02-8b3c-64983f57fde6, page 17.

   **Implementation:**
   - `src/ucie/v05_stream.hpp:287` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.hpp#L287>

   **Rationale:**
   V0.8 DIR-03. The stream pipe can lower TREADY and then accept nothing. Receive is not tied to pl_valid, and overflow is not prevented by the V0.8 credit depth.

.. req:: Hold Received Data Until the Flit-Cancel Window Expires
   :id: DIR_004
   :status: draft
   :tags: functional;V0.8;delta;DIR-04;section-5.9

   If the CRC of one half fails, the adapter shall discard the flit with pl_flit_cancel and then retry. Received data shall stay provisional until that cancel window expires, and write data shall not reach the slave before then. Credits of a discarded flit shall not be returned.

   **Source:** document 4f67a998-029b-4a02-8b3c-64983f57fde6, page 17.

   **Implementation:**
   - `src/ucie/flit_format.cpp:656` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/flit_format.cpp#L656>

   **Rationale:**
   V0.8 DIR-04. The cancel window length is still TBD in the draft. The model records a half-flit schedule and states that it is not pl_flit_cancel. Data is not held as provisional.

.. req:: Carry Stream Metadata in the Flit Payload
   :id: DIR_005
   :status: draft
   :tags: interface;V0.8;delta;DIR-05;section-5.9

   FDI shall carry TID, TDEST, TLAST, the byte mask, and poison in the flit payload. On the link, poison shall be one bit per 64-bit section. Per-byte replication applies only inside the bridge.

   **Source:** document 4f67a998-029b-4a02-8b3c-64983f57fde6, page 17.

   **Implementation:**
   - `src/ucie/v05_stream.hpp:26` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.hpp#L26>

   **Rationale:**
   V0.8 DIR-05. The payload format is still TBD in the draft. The transport record stores one poison byte per granule. It does not carry the V0.8 field set of an 8-bit TID, a 3-bit TDEST, TLAST, and a WSTRB mask as FDI sideband replacements.

.. req:: Restore Packet Boundaries from the Link Metadata
   :id: DIR_006
   :status: draft
   :tags: functional;V0.8;delta;DIR-06;section-5.9

   UCIe retry shall preserve transfer order. The TLAST count and the packet boundaries shall be carried in the link metadata and restored on the far side.

   **Source:** document 4f67a998-029b-4a02-8b3c-64983f57fde6, page 17.

   **Implementation:**
   - `src/ucie/v05_stream.cpp:402` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L402>
   - `src/ucie/v05_stream.cpp:1107` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L1107>

   **Rationale:**
   V0.8 DIR-06. The internal stream preserves one TLAST per W or R burst. That metadata is not restored from an FDI payload on the far side.

.. req:: Stop New Flits in Reset, Retrain, and LinkError
   :id: DIR_007
   :status: draft
   :tags: functional;V0.8;delta;DIR-07;section-5.9

   The bridge shall not assert lp_irdy while pl_state_sts is Reset, except for the transition from LinkError to Reset. In Retrain and LinkError it shall stop new flits and complete open AXI transactions with SLVERR.

   **Source:** document 4f67a998-029b-4a02-8b3c-64983f57fde6, page 17.

   **Implementation:**
   - `src/ucie/link_state_machine.cpp:128` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/link_state_machine.cpp#L128>
   - `src/ucie/v05_error.cpp:672` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_error.cpp#L672>

   **Rationale:**
   V0.8 DIR-07. lp_irdy and pl_state_sts are not modeled. LinkError can complete open transactions with SLVERR. The ID table named in IDM-13 does not exist.

.. req:: Return a Credit Only After the Cancel Window
   :id: DIR_008
   :status: draft
   :tags: functional;V0.8;delta;DIR-08;section-5.9

   A credit shall be returned only after the flit has been forwarded to AXI and the cancel window has expired.

   **Source:** document 4f67a998-029b-4a02-8b3c-64983f57fde6, page 17.

   **Implementation:**
   - `src/ucie/credit_manager.cpp:40` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/credit_manager.cpp#L40>

   **Rationale:**
   V0.8 DIR-08. Credits are not held for a cancel window.

.. req:: Give an Exclusive Read and Write the Same TID
   :id: EXC_007
   :status: draft
   :tags: functional;V0.8;delta;EXC-07;section-5.7

   The AXI ID of an exclusive read and its matching write shall survive the bridge, and the section 5.7 map shall give that read and write the same reversible TID.

   **Source:** document 4f67a998-029b-4a02-8b3c-64983f57fde6, page 12.

   **Implementation:**
   - `src/ucie/v05_master.hpp:245` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_master.hpp#L245>
   - `src/ucie/v05_stream.cpp:344` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L344>

   **Rationale:**
   V0.8 points EXC-07 at the shared ID table. V0.5 only required some reversible remap. Exclusives stay disabled, and the table does not exist.

.. req:: Map Each AXI ID to a Unique Reversible TID
   :id: IDM_001
   :status: draft
   :tags: functional;V0.8;delta;IDM-01;section-5.7

   The mapping from AXI ID to TID shall be unique and reversible, and shall preserve order per AXI ID.

   **Source:** document 4f67a998-029b-4a02-8b3c-64983f57fde6, page 14.

   **Implementation:**
   - `src/ucie/v05_stream.cpp:344` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L344>

   **Rationale:**
   V0.8 IDM-01, section 5.7. The model rejects an AXI ID above 8 bits. It has no reversible map.

.. req:: Use an 8-bit TID and a 3-bit TDEST
   :id: IDM_002
   :status: draft
   :tags: interface;V0.8;delta;IDM-02;section-5.7

   TID shall be 8 bits wide and TDEST shall be 3 bits wide.

   **Source:** document 4f67a998-029b-4a02-8b3c-64983f57fde6, page 14.

   **Implementation:**
   - `src/ucie/v05_stream.hpp:25` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.hpp#L25>
   - `src/ucie/v05_stream.hpp:32` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.hpp#L32>

   **Rationale:**
   V0.8 IDM-02. The experimental stream uses a 4-bit TDEST equal to the Phase 2 channel opcode, not this 3-bit code.

.. req:: Use DIRECT Mode When the AXI ID Fits in 8 Bits
   :id: IDM_003
   :status: draft
   :tags: functional;V0.8;delta;IDM-03;section-5.7

   When the wider of the write and read ID widths is at most 8 bits, TID shall equal the AXI ID, zero-padded, and the reverse map shall truncate back to the AXI ID width.

   **Source:** document 4f67a998-029b-4a02-8b3c-64983f57fde6, page 14.

   **Implementation:**
   - `src/ucie/v05_stream.cpp:374` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L374>

   **Rationale:**
   V0.8 IDM-03. An ID that fits in 8 bits is copied into TID. There is no separate reverse truncation, and a wider ID is rejected instead of entering TABLE mode.

.. req:: Assign TIDs from a Table When the AXI ID Exceeds 8 Bits
   :id: IDM_004
   :status: draft
   :tags: functional;V0.8;delta;IDM-04;section-5.7

   When the AXI ID is wider than 8 bits, the source bridge shall assign a TID from a table of up to 256 entries. An entry shall hold the full AXI ID, an open-transaction count, and a zombie flag, and the same open AXI ID shall keep the same TID.

   **Source:** document 4f67a998-029b-4a02-8b3c-64983f57fde6, page 14.

   **Implementation:**
   - `src/ucie/v05_stream.cpp:344` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L344>

   **Rationale:**
   V0.8 IDM-04. No ID table exists. An AXI ID above 8 bits is rejected.

.. req:: Share One ID Table Between Reads and Writes
   :id: IDM_005
   :status: draft
   :tags: functional;V0.8;delta;IDM-05;section-5.7

   The ID table shall be shared by reads and writes, so an AWID and an ARID with the same value receive the same TID.

   **Source:** document 4f67a998-029b-4a02-8b3c-64983f57fde6, page 14.

   **Implementation:**
   - `src/ucie/v05_master.hpp:245` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_master.hpp#L245>

   **Rationale:**
   V0.8 IDM-05. There is no shared table. Exclusives stay disabled, so the EXC-07 use of this rule is not executed.

.. req:: Stall a New AXI ID When the TID Table Is Full
   :id: IDM_006
   :status: draft
   :tags: functional;V0.8;delta;IDM-06;section-5.7

   When the table is full, a request with an AXI ID that is not yet entered shall be stalled by back-pressure and shall not be discarded. Requests whose AXI ID is already entered shall continue.

   **Source:** document 4f67a998-029b-4a02-8b3c-64983f57fde6, page 14.

   **Implementation:**
   - `src/ucie/v05_stream.cpp:344` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L344>

   **Rationale:**
   V0.8 IDM-06. The model rejects an ID above 8 bits. It does not stall on a full table.

.. req:: Hold a TID After a Watchdog Timeout
   :id: IDM_007
   :status: draft
   :tags: functional;V0.8;delta;IDM-07;section-5.7

   When the watchdog completes a transaction on timeout, its TID shall stay reserved until the late response arrives or the link resets. In DIRECT mode, no new access with that AXI ID shall start during that time.

   **Source:** document 4f67a998-029b-4a02-8b3c-64983f57fde6, page 14.

   **Implementation:**
   - `src/axi/axi_master.cpp:353` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/axi/axi_master.cpp#L353>
   - `src/common/config.hpp:118` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/common/config.hpp#L118>

   **Rationale:**
   V0.8 IDM-07. A late response can be discarded. The TID is not held, and the same AXI ID can be used again.

.. req:: Reflect the TID as the Slave AXI ID
   :id: IDM_008
   :status: draft
   :tags: interface;V0.8;delta;IDM-08;section-5.7

   The target bridge shall use the TID as the AWID and ARID toward the slave. Response packets shall carry that TID, and the source bridge shall restore the full AXI ID.

   **Source:** document 4f67a998-029b-4a02-8b3c-64983f57fde6, page 14.

   **Implementation:**
   - `src/ucie/v05_stream.cpp:374` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L374>

   **Rationale:**
   V0.8 IDM-08. The experimental packets carry the low 8 bits of the original AXI ID. There is no table to restore a wider ID.

.. req:: A Write-Data Packet Carries the Address Packet TID
   :id: IDM_009
   :status: draft
   :tags: functional;V0.8;delta;IDM-09;section-5.7

   AXI4 has no WID. A write-data packet shall carry the TID of its address packet, and write data shall stay in address-packet order.

   **Source:** document 4f67a998-029b-4a02-8b3c-64983f57fde6, page 14.

   **Implementation:**
   - `src/ucie/v05_stream.cpp:400` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L400>

   **Rationale:**
   V0.8 IDM-09. A W beat copies the AXI ID of its burst spec into TID. That matches this rule only when the burst spec already holds the AW ID.

.. req:: Encode TDEST as AW, W, AR, B, R
   :id: IDM_010
   :status: draft
   :tags: interface;V0.8;delta;IDM-10;section-5.7

   TDEST shall be 0 for AW, 1 for W, 2 for AR, 3 for B, and 4 for R. Values 5 through 7 are reserved, shall not be sent, and shall be discarded and reported on receive.

   **Source:** document 4f67a998-029b-4a02-8b3c-64983f57fde6, page 14.

   **Implementation:**
   - `src/ucie/v05_stream.hpp:32` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.hpp#L32>

   **Rationale:**
   V0.8 IDM-10. The model uses the Phase 2 opcodes AW=1, W=2, B=3, AR=4, R=5. Reserved codes are not discarded.

.. req:: Discard a Response with an Unknown TID
   :id: IDM_011
   :status: draft
   :tags: functional;V0.8;delta;IDM-11;section-5.7

   A response with an unknown TID or a reserved TDEST shall be discarded, counted in the saturating ID_MAP_ERR_CNT, and reported with INT_AXI_ERR.

   **Source:** document 4f67a998-029b-4a02-8b3c-64983f57fde6, page 14.

   **Implementation:**
   - `src/ucie/v05_master.hpp:248` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_master.hpp#L248>

   **Rationale:**
   V0.8 IDM-11. There is no ID-map error counter and no interrupt pin.

.. req:: Protect the ID Table with ECC
   :id: IDM_012
   :status: draft
   :tags: safety;V0.8;delta;IDM-12;section-5.7

   The ID table shall be protected by the bridge ECC. An uncorrectable ECC error shall invalidate the table, reset the link, and complete every open transaction with SLVERR.

   **Source:** document 4f67a998-029b-4a02-8b3c-64983f57fde6, page 15.

   **Implementation:**
   - `src/ucie/v05_master.hpp:246` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_master.hpp#L246>

   **Rationale:**
   V0.8 IDM-12. ECC is not modeled, and there is no ID table to protect.

.. req:: Clear the ID Table Only After Open Transactions Complete
   :id: IDM_013
   :status: draft
   :tags: functional;V0.8;delta;IDM-13;section-5.7

   After Link Reset or LinkError, the ID table shall be cleared only once every open transaction has completed with SLVERR. Zombie entries shall be released at that point.

   **Source:** document 4f67a998-029b-4a02-8b3c-64983f57fde6, page 15.

   **Implementation:**
   - `src/sim/world.cpp:731` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/sim/world.cpp#L731>

   **Rationale:**
   V0.8 IDM-13. LinkReset flushes retry and reassembly. There is no ID table and no zombie entry to release.

.. req:: Allow Read Interleave and Merge Only Matching Streams
   :id: IDM_014
   :status: draft
   :tags: functional;V0.8;delta;IDM-14;section-5.7

   Read packets with different TIDs may be interleaved, and the master shall accept interleaved read data. Merging is allowed only for transfers with the same TID and the same TDEST.

   **Source:** document 4f67a998-029b-4a02-8b3c-64983f57fde6, page 15.

   **Implementation:**
   - `src/ucie/v05_stream.cpp:1189` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L1189>

   **Rationale:**
   V0.8 IDM-14. Width conversion refuses to merge beats whose TID or TDEST differ. Read interleave of two IDs is permitted by Continuous_Packets false and is not required.

.. req:: Limit Outstanding Transactions per AXI ID
   :id: IDM_015
   :status: draft
   :tags: constraint;V0.8;delta;IDM-15;section-5.7

   Each AXI ID shall have a maximum number of outstanding transactions, ID_OUTSTANDING_MAX, taken from the selected sizing profile.

   **Source:** document 4f67a998-029b-4a02-8b3c-64983f57fde6, page 15.

   **Implementation:**
   - `src/common/config.hpp:229` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/common/config.hpp#L229>

   **Rationale:**
   V0.8 IDM-15. format_outstanding defaults to 1. Profile B, 512 outstanding transactions, is not applied.

.. req:: Size Total Outstanding Transactions from Bandwidth and Round Trip
   :id: IDO_001
   :status: draft
   :tags: performance;V0.8;delta;IDO-01;section-5.8

   The total number of outstanding transactions shall be the bandwidth times the round-trip time divided by the transaction size, multiplied by a safety factor, and rounded up to the next power of two.

   **Source:** document 4f67a998-029b-4a02-8b3c-64983f57fde6, page 15.

   **Implementation:**
   - `src/common/config.hpp:82` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/common/config.hpp#L82>
   - `src/common/config.hpp:177` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/common/config.hpp#L177>

   **Rationale:**
   V0.8 IDO-01. The suggested factor is 1.25 and the raw rate is 64 GB/s at x16 and 32 GT/s. The formula is not executed. Link width and speed are configuration values only.

.. req:: Divide the Outstanding Limit Across Active AXI IDs
   :id: IDO_002
   :status: draft
   :tags: performance;V0.8;delta;IDO-02;section-5.8

   ID_OUTSTANDING_MAX shall be the total outstanding count divided by the number of active AXI IDs, rounded up to a power of two. A master that uses one ID shall be allowed the full total.

   **Source:** document 4f67a998-029b-4a02-8b3c-64983f57fde6, page 15.

   **Implementation:**
   - `src/common/config.hpp:229` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/common/config.hpp#L229>

   **Rationale:**
   V0.8 IDO-02. The number of active IDs is still TBD in the draft, and the model does not compute this limit.

.. req:: Size the Per-ID Counter from the Outstanding Limit
   :id: IDO_003
   :status: draft
   :tags: interface;V0.8;delta;IDO-03;section-5.8

   The per-ID counter shall be wide enough to hold ID_OUTSTANDING_MAX plus one.

   **Source:** document 4f67a998-029b-4a02-8b3c-64983f57fde6, page 15.

   **Implementation:**
   - `src/common/config.hpp:229` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/common/config.hpp#L229>

   **Rationale:**
   V0.8 IDO-03. No per-ID outstanding counter of that width is implemented.

.. req:: Size the TID Table from the Number of Active IDs
   :id: IDO_004
   :status: draft
   :tags: constraint;V0.8;delta;IDO-04;section-5.8

   The TID table shall have at least the minimum of the active AXI-ID count and 256 entries.

   **Source:** document 4f67a998-029b-4a02-8b3c-64983f57fde6, page 15.

   **Implementation:**
   - `src/ucie/v05_stream.cpp:344` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L344>

   **Rationale:**
   V0.8 IDO-04. There is no TID table.

.. req:: Size RX Flit Credits for the Credit Loop and a Replay
   :id: IDO_005
   :status: draft
   :tags: performance;V0.8;delta;IDO-05;section-5.8

   The RX FIFO depth in flit credits shall cover the credit-loop latency plus one replay latency at the raw bandwidth, for 256-byte flits.

   **Source:** document 4f67a998-029b-4a02-8b3c-64983f57fde6, page 15.

   **Implementation:**
   - `src/ucie/credit_manager.cpp:40` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/credit_manager.cpp#L40>

   **Rationale:**
   V0.8 IDO-05. Profile B suggests 64 flit credits. The credit manager uses one credit per modeled flit and does not size a FIFO from those latencies.

.. req:: Set the Watchdog Above Four Degraded Drain Times
   :id: IDO_006
   :status: draft
   :tags: performance;V0.8;delta;IDO-06;section-5.8

   The watchdog timeout shall be at least four times the time to drain every outstanding transaction at the minimum degraded bandwidth, plus the round-trip time.

   **Source:** document 4f67a998-029b-4a02-8b3c-64983f57fde6, page 15.

   **Implementation:**
   - `src/common/config.hpp:112` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/common/config.hpp#L112>

   **Rationale:**
   V0.8 IDO-06. The suggested minimum bandwidth is 8 GB/s. The reference timeout remains 1 ms and is not checked against this formula.

.. req:: Treat the Raw Rate as a Conservative Sizing Input
   :id: IDO_007
   :status: draft
   :tags: constraint;V0.8;delta;IDO-07;section-5.8

   The sizing calculation shall use the raw link rate, and shall be revised after the usable rate is measured.

   **Source:** document 4f67a998-029b-4a02-8b3c-64983f57fde6, page 15.

   **Implementation:**
   - `src/common/config.hpp:177` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/common/config.hpp#L177>

   **Rationale:**
   V0.8 IDO-07. No measurement updates the outstanding limit or the credit depth.

.. req:: Reset ID_OUTSTANDING_MAX to Profile B
   :id: IDO_008
   :status: draft
   :tags: constraint;V0.8;delta;IDO-08;section-5.8

   ID_OUTSTANDING_MAX shall be programmable up to the synthesis maximum of profile C, and its reset value shall be profile B.

   **Source:** document 4f67a998-029b-4a02-8b3c-64983f57fde6, page 16.
   **Source:** document 4f67a998-029b-4a02-8b3c-64983f57fde6, page 16.

   **Implementation:**
   - `src/common/config.hpp:229` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/common/config.hpp#L229>

   **Rationale:**
   V0.8 IDO-08. Profile B is 512 outstanding transactions, 32 per ID when 16 IDs are active, and 64 RX flit credits. The model does not store those values.

.. req:: Discard a Late Response and Keep Its TID Reserved
   :id: WDT_004
   :status: draft
   :tags: functional;V0.8;delta;WDT-04;IDM-07

   A response that arrives after the watchdog has completed the transaction shall be discarded. Its TID shall stay reserved until that late response arrives or the link resets.

   **Source:** document 4f67a998-029b-4a02-8b3c-64983f57fde6, page 18.

   **Implementation:**
   - `src/axi/axi_master.cpp:353` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/axi/axi_master.cpp#L353>

   **Rationale:**
   V0.8 adds the TID reservation to WDT-04. The V0.5 text only required the late response to be discarded. The model can discard it. It does not reserve the TID.
