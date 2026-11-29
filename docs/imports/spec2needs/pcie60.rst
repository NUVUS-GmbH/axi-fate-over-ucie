PCI-Express-Base-Specification-Revision-6.0 Requirements
========================================================

.. needtable::
   :columns: id, title, status, type
   :style: table

.. req:: Accept and Acknowledge the Next Expected Payload Flit
   :id: RTY_001
   :status: draft
   :tags: functional;PCIe-6.0;Flit-Mode;retry;section-4.2.3.4.2.1.5

   When a Payload Flit arrives whose sequence number equals NEXT_EXPECTED_RX_FLIT_SEQ_NUM, the receiver shall accept it, schedule an Ack with TX_ACKNAK_FLIT_SEQ_NUM set to NEXT_EXPECTED_RX_FLIT_SEQ_NUM, and increment NEXT_EXPECTED_RX_FLIT_SEQ_NUM (forward progress, Ack Schedule 0).

   **Need:** `RTY_001 <https://spec2needs.nuvus.de/projects/35e6cc2f-8614-4f20-ba24-8f6324d35305?need=RTY_001>`__

   **Source:** `page 374 <https://spec2needs.nuvus.de/projects/35e6cc2f-8614-4f20-ba24-8f6324d35305?page=374>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/35e6cc2f-8614-4f20-ba24-8f6324d35305/documents/e9432a75-5e08-4cdf-9510-62bd49877fa7/file#page=374>`__).
   **Source:** `page 377 <https://spec2needs.nuvus.de/projects/35e6cc2f-8614-4f20-ba24-8f6324d35305?page=377>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/35e6cc2f-8614-4f20-ba24-8f6324d35305/documents/e9432a75-5e08-4cdf-9510-62bd49877fa7/file#page=377>`__).

   **Rationale:**
   PCIe 6.0 section 4.2.3.4.2.1.5, Ack and Nak scheduling. UCIe 2.0 section 3.8 incorporates these Flit Mode rules with 8-bit sequence numbers.

   **Acceptance Criteria:**

   - An in-order Payload Flit is forwarded and acknowledged with its own sequence number.
   - After acceptance the next expected sequence number has advanced by one.

.. req:: Discard the TLP Bytes of a Duplicate Payload Flit
   :id: RTY_002
   :status: draft
   :tags: functional;PCIe-6.0;Flit-Mode;retry;section-4.2.3.4.2.1.5

   When a Payload Flit arrives with a duplicate sequence number, the receiver shall discard its TLP Bytes and shall leave NEXT_EXPECTED_RX_FLIT_SEQ_NUM unchanged.

   **Need:** `RTY_002 <https://spec2needs.nuvus.de/projects/35e6cc2f-8614-4f20-ba24-8f6324d35305?need=RTY_002>`__

   **Source:** `page 374 <https://spec2needs.nuvus.de/projects/35e6cc2f-8614-4f20-ba24-8f6324d35305?page=374>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/35e6cc2f-8614-4f20-ba24-8f6324d35305/documents/e9432a75-5e08-4cdf-9510-62bd49877fa7/file#page=374>`__).
   **Source:** `page 378 <https://spec2needs.nuvus.de/projects/35e6cc2f-8614-4f20-ba24-8f6324d35305?page=378>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/35e6cc2f-8614-4f20-ba24-8f6324d35305/documents/e9432a75-5e08-4cdf-9510-62bd49877fa7/file#page=378>`__).

   **Rationale:**
   PCIe 6.0 section 4.2.3.4.2.1.5, duplicate sequence number handling and Flit Discard 0. A replay must not deliver a Flit's contents twice.

   **Acceptance Criteria:**

   - A replayed Flit that was already accepted is not forwarded again.
   - Receiving a duplicate does not change the next expected sequence number.

.. req:: An Ack or Nak Purges Every Flit up to and Including Its Sequence Number
   :id: RTY_003
   :status: draft
   :tags: functional;PCIe-6.0;Flit-Mode;retry;section-4.2.3.4.2.1.4

   On receiving a valid Ack Flit or Nak Flit with Flit Sequence Number N, the transmitter shall purge from the TX Retry Buffer all Flits older than and including the Flit with sequence number N.

   **Need:** `RTY_003 <https://spec2needs.nuvus.de/projects/35e6cc2f-8614-4f20-ba24-8f6324d35305?need=RTY_003>`__

   **Source:** `page 372 <https://spec2needs.nuvus.de/projects/35e6cc2f-8614-4f20-ba24-8f6324d35305?page=372>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/35e6cc2f-8614-4f20-ba24-8f6324d35305/documents/e9432a75-5e08-4cdf-9510-62bd49877fa7/file#page=372>`__).

   **Rationale:**
   PCIe 6.0 section 4.2.3.4.2.1.4, Received Ack and Nak processing. Ack and Nak are cumulative, so a lost Ack is covered by a later one.

   **Acceptance Criteria:**

   - An Ack for N removes N and every older unacknowledged Flit from the TX Retry Buffer.
   - A Nak for N also removes N and every older Flit.

.. req:: Flit Sequence Number 0 Is Reserved and Counters Roll Over to 1
   :id: RTY_004
   :status: draft
   :tags: constraint;PCIe-6.0;Flit-Mode;retry;sequence-number;section-4.2.3.4.2.1

   Flit Sequence Number 0 shall be used only for IDLE Flits. NEXT_TX_FLIT_SEQ_NUM shall start at 001h, all Flit Sequence Number counters shall roll over from their maximum to 1, and a received Ack or Nak with Flit Sequence Number 0 shall be ignored.

   **Need:** `RTY_004 <https://spec2needs.nuvus.de/projects/35e6cc2f-8614-4f20-ba24-8f6324d35305?need=RTY_004>`__

   **Source:** `page 366 <https://spec2needs.nuvus.de/projects/35e6cc2f-8614-4f20-ba24-8f6324d35305?page=366>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/35e6cc2f-8614-4f20-ba24-8f6324d35305/documents/e9432a75-5e08-4cdf-9510-62bd49877fa7/file#page=366>`__).
   **Source:** `page 366 <https://spec2needs.nuvus.de/projects/35e6cc2f-8614-4f20-ba24-8f6324d35305?page=366>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/35e6cc2f-8614-4f20-ba24-8f6324d35305/documents/e9432a75-5e08-4cdf-9510-62bd49877fa7/file#page=366>`__).
   **Source:** `page 372 <https://spec2needs.nuvus.de/projects/35e6cc2f-8614-4f20-ba24-8f6324d35305?page=372>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/35e6cc2f-8614-4f20-ba24-8f6324d35305/documents/e9432a75-5e08-4cdf-9510-62bd49877fa7/file#page=372>`__).

   **Rationale:**
   PCIe 6.0 section 4.2.3.4.2.1. UCIe 2.0 section 3.8 replaces the 10-bit maximum 1023 with 255 and treats a Payload Flit with explicit sequence number 0 as an Uncorrectable Internal Error (UCIE20_RTY_006).

   **Acceptance Criteria:**

   - The first transmitted Payload Flit after reset carries sequence number 1.
   - The sequence counter rolls over from the maximum to 1, never to 0.
   - An Ack or Nak carrying sequence number 0 has no effect.

.. req:: A Nak Names the Last Good Flit and Replay Starts After It
   :id: RTY_005
   :status: draft
   :tags: functional;PCIe-6.0;Flit-Mode;retry;replay;section-4.2.3.4.2.1.6

   A Nak shall carry the sequence number of the last correctly received Flit (NEXT_EXPECTED_RX_FLIT_SEQ_NUM - 1). On a valid Nak with Flit Sequence Number N, the transmitter shall schedule a replay starting at Flit N + 1.

   **Need:** `RTY_005 <https://spec2needs.nuvus.de/projects/35e6cc2f-8614-4f20-ba24-8f6324d35305?need=RTY_005>`__

   **Source:** `page 377 <https://spec2needs.nuvus.de/projects/35e6cc2f-8614-4f20-ba24-8f6324d35305?page=377>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/35e6cc2f-8614-4f20-ba24-8f6324d35305/documents/e9432a75-5e08-4cdf-9510-62bd49877fa7/file#page=377>`__).
   **Source:** `page 379 <https://spec2needs.nuvus.de/projects/35e6cc2f-8614-4f20-ba24-8f6324d35305?page=379>`__ (`PDF <https://spec2needs.nuvus.de/api/projects/35e6cc2f-8614-4f20-ba24-8f6324d35305/documents/e9432a75-5e08-4cdf-9510-62bd49877fa7/file#page=379>`__).

   **Rationale:**
   PCIe 6.0 sections 4.2.3.4.2.1.5 and 4.2.3.4.2.1.6, Nak scheduling and Replay Schedule Rule 1. A Standard Nak replays every Flit from N + 1 onward.

   **Acceptance Criteria:**

   - After a CRC error the Nak carries the sequence number of the last good Flit.
   - A Nak for N replays Flit N + 1 and every later unacknowledged Flit.
