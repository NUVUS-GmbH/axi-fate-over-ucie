IHI0051B_amba_axi_stream_protocol_spec Requirements
===================================================

.. needtable::
   :columns: id, title, status, type
   :style: table

.. req:: The Data Bus Width Is an Integer Number of Bytes
   :id: STR_001
   :status: draft
   :tags: interface;IHI-0051B;STR-01;section-2.4

   TDATA_WIDTH shall be an integer number of bytes. A power-of-two width, including 512 bits, is recommended and is not required.

   **Source:** document 2f82c9d0-8a9f-4b3d-beff-13dcaf7f6f64, page 22.
   **Source:** document 2f82c9d0-8a9f-4b3d-beff-13dcaf7f6f64, page 16.

   **Implementation:**
   - `src/ucie/v05_stream.hpp:23` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.hpp#L23>

   **Rationale:**
   V0.5 STR-01. IHI 0051B Â§2.4. The experimental internal segment uses 64 bytes. That width is a profile choice. AXIS-P1 stays on its own width.

   **Acceptance Criteria:**

   - A legal TDATA width is a whole number of bytes.
   - A width other than 512 bits remains legal.

.. req:: Packet Boundaries and TLAST Assertions Are Preserved
   :id: STR_002
   :status: draft
   :tags: functional;IHI-0051B;STR-02;section-2.6

   The number of packets and the number of TLAST assertions shall be preserved between transmitter and receiver. Every byte in a packet shall carry the same TID and TDEST.

   **Source:** document 2f82c9d0-8a9f-4b3d-beff-13dcaf7f6f64, page 26.
   **Source:** document 2f82c9d0-8a9f-4b3d-beff-13dcaf7f6f64, page 26.

   **Implementation:**
   - `src/ucie/v05_stream.cpp:402` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L402>
   - `src/ucie/v05_stream.cpp:423` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L423>

   **Rationale:**
   V0.5 STR-02. IHI 0051B Â§2.6. W and R use one packet per burst, with TLAST on the last beat. AW, AR, and B are one-beat packets by bridge choice.

   **Acceptance Criteria:**

   - A burst that enters with one TLAST leaves with one TLAST.
   - TID and TDEST stay constant from the first beat of a packet through TLAST.

.. req:: TKEEP and TSTRB Encode Data, Position, and Null Bytes
   :id: STR_003
   :status: draft
   :tags: interface;IHI-0051B;STR-03;section-2.5

   TKEEP high and TSTRB high shall be a data byte. TKEEP high and TSTRB low shall be a position byte. TKEEP low and TSTRB low shall be a null byte. TKEEP low and TSTRB high shall not be used.

   **Source:** document 2f82c9d0-8a9f-4b3d-beff-13dcaf7f6f64, page 24.
   **Source:** document 2f82c9d0-8a9f-4b3d-beff-13dcaf7f6f64, page 25.

   **Implementation:**
   - `src/ucie/v05_stream.cpp:407` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L407>

   **Rationale:**
   V0.5 STR-03. IHI 0051B Â§2.5 Table 2-3. Inside a transfer window the map sets TKEEP and copies WSTRB into TSTRB. Continuous_Packets stays false in this profile, so position bytes remain legal here.

   **Acceptance Criteria:**

   - A byte with WSTRB 0 inside the transfer window is TKEEP 1 and TSTRB 0.
   - A byte outside the window is TKEEP 0 and TSTRB 0.

.. req:: TUSER Width Is an Integer Multiple of the Data Width in Bytes
   :id: STR_004
   :status: draft
   :tags: interface;IHI-0051B;STR-04;section-2.9

   The number of TUSER bits should be an integer multiple of the interface width in bytes, with the user bits of each byte packed in adjacent TUSER bits. The protocol does not require that multiple.

   **Source:** document 2f82c9d0-8a9f-4b3d-beff-13dcaf7f6f64, page 29.

   **Implementation:**
   - `src/ucie/v05_stream.hpp:24` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.hpp#L24>

   **Rationale:**
   V0.5 STR-04. IHI 0051B Â§2.9. The experimental stream uses one TUSER bit per byte, 64 bits on a 512-bit bus. The transport record stores one granule byte rather than 64 independent wire bits.

   **Acceptance Criteria:**

   - TUSER width divides evenly into the number of TDATA bytes.
   - User bits for byte x occupy a contiguous field of m bits.

.. req:: TUSER Is Not Guaranteed on a Null Byte
   :id: STR_005
   :status: draft
   :tags: functional;IHI-0051B;STR-05;section-2.9

   TUSER shall not be required or guaranteed when the associated TKEEP is low. If a null byte is removed, its user bits shall be removed with it. Inserted null bytes shall carry user bits fixed low.

   **Source:** document 2f82c9d0-8a9f-4b3d-beff-13dcaf7f6f64, page 29.
   **Source:** document 2f82c9d0-8a9f-4b3d-beff-13dcaf7f6f64, page 29.

   **Implementation:**
   - `src/ucie/v05_stream.cpp:429` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L429>
   - `src/ucie/v05_stream.cpp:1151` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L1151>

   **Rationale:**
   V0.5 STR-05. IHI 0051B Â§2.9. The map rejects TUSER on a TKEEP 0 lane. Width conversion drops those lanes and keeps TUSER that was on TKEEP 1, including position bytes.

   **Acceptance Criteria:**

   - A beat with TKEEP 0 and TUSER 1 is rejected.
   - Width conversion preserves the TUSER of each kept byte and drops the null lanes.

.. req:: One Packet Keeps One TID and One TDEST
   :id: STR_006
   :status: draft
   :tags: interface;IHI-0051B;STR-06;section-2.6;section-2.7

   Transfers with the same TID and TDEST shall belong to the same stream. Transfers with different TID or TDEST values shall not be merged. TID_WIDTH and TDEST_WIDTH should be no more than 8 bits, which is a recommendation and not a maximum. TID, TDEST, and TUSER may be omitted.

   **Source:** document 2f82c9d0-8a9f-4b3d-beff-13dcaf7f6f64, page 16.
   **Source:** document 2f82c9d0-8a9f-4b3d-beff-13dcaf7f6f64, page 17.
   **Source:** document 2f82c9d0-8a9f-4b3d-beff-13dcaf7f6f64, page 26.

   **Implementation:**
   - `src/ucie/v05_stream.cpp:344` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L344>
   - `src/ucie/v05_stream.cpp:1189` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L1189>

   **Rationale:**
   V0.5 STR-06. IHI 0051B Â§Â§2.1, 2.6, and 3.1.4. This profile rejects an AXI ID above 8 bits and uses a 4-bit TDEST equal to the channel opcode. Both widths are bridge choices.

   **Acceptance Criteria:**

   - Two beats of one packet carry the same TID and TDEST.
   - A width conversion does not merge beats that differ in TID or TDEST.

.. req:: Continuous Packets Forbid Position Bytes and Interleaving
   :id: STR_007
   :status: draft
   :tags: constraint;IHI-0051B;STR-07;section-3.3

   Continuous_Packets shall default to False when it is not declared. When it is True, TID and TDEST shall not change while TLAST is low, TSTRB and position bytes shall be absent, and a packet shall contain no null bytes except above the data bytes of a TLAST transfer. False permits position bytes and interleaving and does not require interleaving.

   **Source:** document 2f82c9d0-8a9f-4b3d-beff-13dcaf7f6f64, page 38.
   **Source:** document 2f82c9d0-8a9f-4b3d-beff-13dcaf7f6f64, page 38.
   **Source:** document 2f82c9d0-8a9f-4b3d-beff-13dcaf7f6f64, page 38.

   **Implementation:**
   - `src/ucie/v05_stream.hpp:27` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.hpp#L27>
   - `src/ucie/v05_stream.cpp:411` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L411>

   **Rationale:**
   V0.5 STR-07. IHI 0051B Â§3.3. v05_str_experimental keeps Continuous_Packets false. Forcing it true rejects a position byte. AXIS-P1-Continuous is a separate profile.

   **Acceptance Criteria:**

   - With Continuous_Packets false, a position byte is accepted.
   - With Continuous_Packets true, a position byte is rejected and TID or TDEST does not change before TLAST.

.. req:: Stream Parity Defaults Off and Its Error Reaction Is Not Prescribed
   :id: STR_008
   :status: draft
   :tags: constraint;IHI-0051B;STR-08;section-5.2;section-5.4

   Check_Type shall default to False, so the interface has no checking signals. The specification shall not prescribe whether a receiver terminates or propagates a detected parity error.

   **Source:** document 2f82c9d0-8a9f-4b3d-beff-13dcaf7f6f64, page 45.
   **Source:** document 2f82c9d0-8a9f-4b3d-beff-13dcaf7f6f64, page 47.

   **Implementation:**
   - `src/common/config.hpp:165` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/common/config.hpp#L165>
   - `src/ucie/v05_stream.hpp:29` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.hpp#L29>

   **Rationale:**
   V0.5 STR-08. IHI 0051B Â§Â§5.2 and 5.4. The experimental profile leaves parity disabled. Reject and propagate remain separate study policies. The draft forward-and-poison reaction is not enabled.

   **Acceptance Criteria:**

   - A default AXI-Stream interface has no parity check signals.
   - A detected parity error may be terminated or propagated.

.. req:: TID, TDEST, and TUSER Are Optional
   :id: STR_009
   :status: draft
   :tags: interface;IHI-0051B;STR-09;section-3.1.4

   A transmitter shall not be required to drive TID, TDEST, or TUSER. A receiver that has those inputs and leaves bits undriven shall hold the undriven bits low.

   **Source:** document 2f82c9d0-8a9f-4b3d-beff-13dcaf7f6f64, page 35.
   **Source:** document 2f82c9d0-8a9f-4b3d-beff-13dcaf7f6f64, page 35.

   **Implementation:**
   - `src/ucie/v05_stream.cpp:352` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L352>

   **Rationale:**
   V0.5 STR-09. IHI 0051B Â§3.1.4. The experimental map rejects a missing or short TUSER port because the poison contract needs one bit per byte. That rejection is a project constraint.

   **Acceptance Criteria:**

   - An interface with TUSER omitted is legal.
   - Undriven TID, TDEST, and TUSER inputs are low.

.. req:: Stream Transfers Are Not Reordered
   :id: STR_010
   :status: draft
   :tags: functional;IHI-0051B;STR-10;section-4.2

   All AXI-Stream transfers shall remain ordered. Reordering of transfers shall not be permitted.

   **Source:** document 2f82c9d0-8a9f-4b3d-beff-13dcaf7f6f64, page 41.
   **Source:** document 2f82c9d0-8a9f-4b3d-beff-13dcaf7f6f64, page 41.

   **Implementation:**
   - `src/ucie/v05_stream.cpp:1107` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L1107>

   **Rationale:**
   V0.5 STR-10. IHI 0051B Â§4.2. same_stream_reordered checks beat order for one TID and TDEST. UCIe flit replay is a separate transport rule. A direct sink write is not that replay.

   **Acceptance Criteria:**

   - Beats of one TID and TDEST stay in the order they were issued.
   - A later beat of that stream is not accepted ahead of an earlier beat.

.. req:: TVALID Stays Low Through Reset
   :id: STR_011
   :status: draft
   :tags: interface;IHI-0051B;STR-11;section-2.8

   During reset, TVALID shall be driven low. A transmitter shall begin driving TVALID only on a rising ACLK edge after a rising edge on which ARESETn is high.

   **Source:** document 2f82c9d0-8a9f-4b3d-beff-13dcaf7f6f64, page 28.
   **Source:** document 2f82c9d0-8a9f-4b3d-beff-13dcaf7f6f64, page 28.

   **Implementation:**
   - `src/ucie/v05_stream.cpp:336` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L336>
   - `src/ucie/v05_stream.cpp:323` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L323>

   **Rationale:**
   V0.5 STR-11. IHI 0051B Â§2.8.2. Reset clears a partial packet and refuses a beat while ARESETn is low. It does not roll back a target write that already completed. The timing is not cycle-accurate.

   **Acceptance Criteria:**

   - A beat offered while reset is asserted is not accepted.
   - TVALID is low for the whole time ARESETn is low.

.. req:: TWAKEUP Defaults Absent
   :id: STR_012
   :status: draft
   :tags: constraint;IHI-0051B;STR-12;section-2.3

   Wakeup_Signal shall be False when it is not declared, and TWAKEUP shall then be absent. Wakeup_Signal may be True only on an AXI5-Stream interface.

   **Source:** document 2f82c9d0-8a9f-4b3d-beff-13dcaf7f6f64, page 20.
   **Source:** document 2f82c9d0-8a9f-4b3d-beff-13dcaf7f6f64, page 20.

   **Implementation:**
   - `src/ucie/v05_stream.hpp:28` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.hpp#L28>
   - `src/common/config.hpp:161` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/common/config.hpp#L161>

   **Rationale:**
   V0.5 STR-12. IHI 0051B Â§2.3. The experimental profile and the AXI5-Stream default both leave wakeup off. This profile generates no wakeup beat.

   **Acceptance Criteria:**

   - An interface that does not declare Wakeup_Signal has no TWAKEUP.
   - No wakeup beat is generated by v05_str_experimental.

.. req:: A Transfer Requires TVALID and TREADY
   :id: STR_013
   :status: draft
   :tags: interface;IHI-0051B;section-2.2

   A transfer shall occur only when TVALID and TREADY are both asserted. A transmitter shall not wait for TREADY before asserting TVALID, and TVALID shall stay asserted until the handshake occurs.

   **Source:** document 2f82c9d0-8a9f-4b3d-beff-13dcaf7f6f64, page 18.
   **Source:** document 2f82c9d0-8a9f-4b3d-beff-13dcaf7f6f64, page 18.
   **Source:** document 2f82c9d0-8a9f-4b3d-beff-13dcaf7f6f64, page 18.

   **Implementation:**
   - `src/ucie/v05_stream.cpp:327` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L327>

   **Rationale:**
   IHI 0051B Â§2.2. The stream pipe asserts TVALID and withholds the beat while TREADY is low. The model is not a cycle-accurate ACLK handshake.

   **Acceptance Criteria:**

   - TREADY low accepts no beat.
   - TVALID remains asserted across the cycles where TREADY is low.

.. req:: Data Bytes and Position Bytes Keep Their Order
   :id: STR_014
   :status: draft
   :tags: functional;IHI-0051B;section-2.4

   An interconnect shall not change the number or relative order of data bytes and position bytes. Null bytes may be inserted or removed.

   **Source:** document 2f82c9d0-8a9f-4b3d-beff-13dcaf7f6f64, page 21.
   **Source:** document 2f82c9d0-8a9f-4b3d-beff-13dcaf7f6f64, page 21.

   **Implementation:**
   - `src/ucie/v05_stream.cpp:1151` <https://github.com/NUVUS-GmbH/ucie-simulation/blob/main/src/ucie/v05_stream.cpp#L1151>

   **Rationale:**
   IHI 0051B Â§2.4.2. Width conversion drops TKEEP 0 lanes and keeps the TKEEP 1 sequence, including position bytes, in order.

   **Acceptance Criteria:**

   - Downsizing preserves the order of data and position bytes.
   - A null lane does not appear in the packed output.

.. req:: Byte Parity Is Odd and Each Check Bit Covers at Most 8 Bits
   :id: STR_015
   :status: draft
   :tags: interface;IHI-0051B;parity;section-5.3

   When parity checking is used, the check signals shall use odd parity, so the interface signal bits and the check bit together always have an odd number of bits asserted. Each parity check bit shall cover no more than 8 bits of payload, with check bit [n] covering bits [(8n+7):8n] of the associated signal.

   **Need:** `STR_015 <https://spec2needs.nuvus.de/projects/3a249ba5-da23-4bd2-aa76-d412ad2f282a?need=STR_015>`__

   **Source:** `page 46 <https://spec2needs.nuvus.de/projects/3a249ba5-da23-4bd2-aa76-d412ad2f282a?page=46>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/3a249ba5-da23-4bd2-aa76-d412ad2f282a/documents/2f82c9d0-8a9f-4b3d-beff-13dcaf7f6f64/file#page=46>`__).
   **Source:** `page 46 <https://spec2needs.nuvus.de/projects/3a249ba5-da23-4bd2-aa76-d412ad2f282a?page=46>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/3a249ba5-da23-4bd2-aa76-d412ad2f282a/documents/2f82c9d0-8a9f-4b3d-beff-13dcaf7f6f64/file#page=46>`__).

   **Rationale:**
   Issue B section 5.3, Parity check. Applies when Check_Type is Odd_Parity_Byte_All; the default remains no check signals (STR_008).

   **Acceptance Criteria:**

   - For every byte, the byte and its check bit together have an odd number of ones.
   - Check bit n is computed from byte n only.
