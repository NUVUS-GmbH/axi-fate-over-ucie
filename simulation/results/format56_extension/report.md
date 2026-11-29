# Format 5 / Format 6 and AXI5-Stream extension

Measured on HEAD `2d8e6f8` plus the uncommitted working tree recorded in `code_state.json`. Seed 1. Link width 16 at 32 GT/s. Bridge header inside the protocol region is 8 bytes (model). x16 at 32 GT/s moves 256 bytes in 4 ns and 128 bytes in 2 ns.

95 of 96 format cells passed. The one failure is `atomic_blind_f6`, described below. Existing campaigns were rerun into `simulation/results/repro_format56/` and were not written over the historical trees: fault handling 19/19 and 12/12, AXIS-P1 24/24 and 7/7, AXI5-MM-P1 20/20 and 7/7.

## What was specified

| Topic | Document | What this study uses | What it does not use |
| --- | --- | --- | --- |
| AXI4-Stream vs AXI5-Stream | ARM IHI 0051B, ID040921, 9 Apr 2021, §1.1, §2.3, §5.2–§5.4. Issue A (3 Mar 2010) is AXI4-Stream only | Wakeup_Signal and Odd_Parity_Byte_All | AtomicStore, Poison, Trace, BRESP |
| AXI5-MM profile | ARM IHI 0022, Issue L is the existing AXI5-MM-P1 source. The issue letter is not an AXI version | Unchanged AtomicStore(ADD), Poison, Trace-not-in-classify | Those signals on Stream |
| Format 5 | UCIe 2.0, Version 1.0, 6 Aug 2024, Table 3-6 and Figure 3-21. Name: Latency-Optimized 256B without Optional Bytes Flit | 256 B wire; protocol 236 B; first half 120 B; 14 B reserved; 2 B header; 4 B CRC | A smaller flit |
| Format 6 | Same document, Table 3-6 and Figure 3-25. Name: Latency-Optimized 256B with Optional Bytes Flit | 256 B wire; protocol 250 B; first half 124 B; no reserved protocol holes; 2 B header; 4 B CRC | A constant latency credit |
| Half consumption | §3.3.4 places a CRC with each 128 B half. §10.2.5 is the FDI rule used for early half delivery. The sentence about consuming at a 128 B boundary in §2.2.2 sits in the CXL section | Named policy `half`. Control policy `full` waits for both CRCs | A claim that Streaming must consume at 128 B |
| Replay time | §3.8. One flit-time is the time to move 256 B at the current width and speed. Count remains 375 | Used only when executable format mode is on | The legacy `serialization_cycles` path |
| CRC | §3.7. A CRC mismatch invalidates the flit and requests replay. The polynomial is not executed | A flagged CRC result, including a CRC0-good / CRC1-bad case | Bit-level LFSR, PHY, or AoU conformance |

UCIe 3.0 was not compared. Nothing here claims that 3.0 leaves these layouts unchanged.

## AXI5-Stream profile

Selected profile, all optional and explicit:

- Wakeup_Signal enabled. The source asserts TWAKEUP one cycle before the first TVALID. The receiver waits if TWAKEUP is never asserted and then aborts with no handshake and no remote effect.
- Check_Type is Odd_Parity_Byte_All. Two named policies, because §5.4 does not prescribe one: `reject` withholds the handshake; `propagate` accepts the beat and the sink does not commit that beat.
- TSTRB, position bytes, upsize/downsize, and interleaving are not investigated. Continuous aligned packets remain the model profile.
- With wakeup and parity both off, the transfer rules are the AXI4-Stream rules. No extra Stream difference was invented.
- Application ACK and duplicate suppression stay additional mechanisms. A one-way stream has no round-trip completion. `latency_ns` on those cells is the local settle time. The effect time is `t_commit_ns`.

Focused results, legacy transport unless noted: wakeup accepts and commits both beats; a missing TWAKEUP accepts nothing; parity reject commits nothing; parity propagate commits only the clean beat (1 of 2) after remote acceptance; five cycles of TREADY delay still commits 3 of 3; a link reset after the first remote beat leaves the packet short of four remote beats and does not commit the packet.

## Format model

Normative geometry is in `src/ucie/flit_format.cpp`. Two bridge mappings, neither universal:

- `separate`: one logical message per flit group. A partial tail still occupies a full 256 B on the wire.
- `dense`: protocol bytes are filled across messages. A stream stays open until TLAST, a full flit, or `flush_ns`. It is not flushed just because the send queue is empty between beats.

Delivery:

- `full`: a slice is eligible only after the completing flit's CRC1.
- `half`: a slice that completes inside the first 128 B may be delivered after CRC0. CRC0 failure delivers nothing. CRC1 failure can leave an already delivered first half in place; replay must not apply it again.

Wire time is `bytes * 8 / (width * speed)`. Fixed bridge and handshake delays stay outside that term. There is no added Format 6 constant. Executable mode is off unless the experiment turns it on, so the older one-message timing path is unchanged.

## When Format 6 is faster, equal, or slower

User payload below is the write-data size. Protocol bytes are that size plus the 8-byte bridge header. Round-trip is `latency_ns` for memory-mapped writes. Effect time is the commit timestamp. Deltas are Format 6 minus Format 5.

Half delivery, one outstanding write:

| User bytes | Protocol bytes | Flits 5 / 6 | RTT delta | Effect delta | Mechanism |
| ---: | ---: | --- | ---: | ---: | --- |
| 16, 112 | 24, 120 | 3 / 3 | 0 | 0 | Fits both first halves (120 and 124) |
| 113, 116 | 121, 124 | 3 / 3 | −2 ns | −2 ns | Fits Format 6's first half only, so Format 6 is eligible at CRC0 and Format 5 at CRC1 |
| 117, 228 | 125, 236 | 3 / 3 | 0 | 0 | One flit, and the data is past both first halves |
| 229, 242 | 237, 250 | 4 / 3 | −2 ns | −2 ns | Format 5 needs a second data flit; that tail completes in its first half, so the extra wait is 2 ns, not 4 ns |
| 243, 500 | 251, 508 | 4 / 4 and 5 / 5 | 0 | 0 | Same flit count and the same tail placement |

Full delivery removes the 2 ns half-flit saving. The 229- and 242-byte cases then differ by a whole extra flit, −4 ns. Every full-delivery cell is equal to or slower than the same payload under half delivery, for both formats. Format 6 was never slower than Format 5 in this matrix.

The zero delta on a 16-byte write is the check that no constant Format 6 bonus was inserted. It passed (`constant_bonus_invariant`).

Eight outstanding 242-byte writes: Format 5 sends 32 transport flits and the first completion is 36 ns; Format 6 sends 24 and completes in 32 ns. Same gap under both buffer settings below, so the gap is the flit count, not the buffer account.

Equal flit capacity and equal byte capacity do not describe the same pool. Both formats are 256 B on the wire, so four flit slots are 1024 wire bytes either way, while the usable protocol bytes are 4×228 versus 4×242. A shared 700-byte usable budget instead yields four Format 5 slots and three Format 6 slots. At this load neither account stalled the pipeline, so the two settings produced the same latency inside each format. A deeper queueing load could separate them. That was not observed here.

Credit depth 1, 64-byte write: both formats, RTT 37 ns against 29 ns with the deeper pool. The added 8 ns is the credit stall. It is the same for both formats.

Dense packing of a 256-byte stream uses 2 flits instead of 16. The first IMM effect moves later (about 2033–2036 ns versus 2015–2016 ns) because beats wait for a full flit or for TLAST. A 1 ns flush emits 6 flits and brings the first effect forward to 2016 ns. A 0 ns or 50 ns flush stays at 2 flits and 2035 ns. The timer is a configuration, and it changes both latency and flit count.

AXI5-Stream on the same mappings is one cycle later than AXI4-Stream. That cycle is the configured TWAKEUP lead, not a format effect.

## Faults and what the observer can know

Across Format 5 and Format 6, at 64 and 243 user bytes, each of CRC0 failure, CRC1 failure, dropped data, dropped response, and one suppressed ACK produced one architectural commit and observer D `COMPLETED` / `SURE_EFFECT` after recovery. Format did not change the fate class.

Timing did change with the fault, and only some of that depends on the half:

- A 64-byte write fits both first halves. CRC1 failure commits at 2025 ns; CRC0 failure commits at 2034 ns, after replay. The first half can already have been delivered when CRC1 fails. Replay does not commit it again.
- A 243-byte write does not complete in the first half. CRC0 and CRC1 then commit at the same time, 2044 ns.
- Dropped data and a suppressed ACK commit once, at 4029 or 4039 ns, after the 375-flit replay timeout. The request can be at the far side before the ACK is lost. Missing ACK is not classified as non-execution: these cells end `COMPLETED`.
- A dropped response commits at 2025 or 2035 ns and the initiator completion follows the replay, at 2039 or 2049 ns. The effect is earlier than the evidence.

`atomic_blind_f6` did not pass. Persistent response corruption caused three CRC failures, Retrain failure, and LinkError. One AtomicStore(ADD) committed (10+5). Blind retry was armed and a second transport attempt was logged. That attempt did not complete before the watchdog. Fate stayed `UNKNOWN` / `INDETERMINATE`. The same binary's legacy experiment `a5_atomic_blind_retry` still commits twice. The double-add result is therefore not a Format 6 measurement. It remains a legacy-path result.

One-way streams, with or without the AXI5-Stream profile, settle as fate `UNKNOWN` and knowledge `INDETERMINATE` while the sink has already committed. That is the missing application ACK. It is not a Format 5 versus Format 6 difference.

## Answers

1. AXI5-Stream, in this profile, adds TWAKEUP and odd byte parity. It does not add AtomicStore, Poison, or Trace. With both additions left off, the byte transfer matches AXI4-Stream.
2. Format 6 is faster when the 14 extra protocol bytes change first-half eligibility or the flit count. It is equal when they do not. It was not slower in this matrix.
3. The differences are CRC0 versus CRC1 eligibility, and a saved 256 B flit. They are not a constant.
4. Format selection changed timing and, for a CRC1 failure, whether a first-half effect can exist before the rest of the flit is checked. It did not change the final fate class in the fault pairs that completed.
5. Anything that depends on which bridge packing is implemented, whether the controller delivers at 128 B, the flush timer, the credit quantum, and the replay scheduler needs the real bridge and controller. The 236-versus-250 and the CRC-per-half placement do not; those are the UCIe 2.0 streaming figures.
6. Before a product decision: the UCIe revision the product actually implements, the bridge's packing and header, whether FDI `pl_valid` / `pl_flit_cancel` delivers a half, the real retry and credit implementation, and a run of the failed blind-retry path on that IP. This model is not that evidence.

## Limits

- Streaming figures only. CXL.io and CXL.cachemem layouts were not used.
- CRC is a pass/fail flag, not the §3.7 LFSR.
- Propagation, handshake, pack, and target delays are configured. They are not a cycle-accurate PHY.
- The 8-byte bridge header and one credit per 256 B transport flit are model choices. The retimer credit quantum is 256 B; applying that quantum to the adapter pool is not shown by the adapter chapter.
- Transport duplicate suppression is by sequence number and is cleared on a destructive flush. More than 256 accepted transport flits without a flush can alias a sequence. These runs stay under that.
- AoU mapping text is still absent. No conformance claim.
- `atomic_blind_f6` is an open model gap, not a measured double-add.

## Kurz für Torsten

Format 6 ist kein kleineres Flit und hat keinen festen Latenzvorteil. Beide Formate sind 256 Byte auf der Leitung. Format 6 hat 250 statt 236 Byte Nutzlast und dieselbe CRC je 128-Byte-Hälfte. Gemessen bei x16 und 32 GT/s ist Format 6 nur dann schneller, wenn dadurch die Daten schon nach der ersten Hälfte fertig sind (113–116 Byte Nutzlast, 2 ns) oder ein ganzes Flit entfällt (229–242 Byte: 2 ns bei Halb-Auslieferung, 4 ns wenn immer auf beide CRCs gewartet wird). Sonst sind die Zeiten gleich. Format 6 war in dieser Matrix nicht langsamer.

AXI5-Stream ergänzt in dem gewählten Profil nur TWAKEUP und Byte-Parität. Atomic, Poison und Trace gehören nicht dazu. Ohne App-ACK bleibt ein Stream für den Beobachter UNKNOWN, auch wenn der Empfänger schon geschrieben hat.

Die Fehlerklasse (ein Commit, danach COMPLETED) war zwischen Format 5 und 6 gleich. Nur das Zeitfenster ändert sich, insbesondere wenn die erste Hälfte schon gilt und CRC1 danach fehlschlägt. Der blinde Retry von AtomicStore(ADD) nach verlorener Antwort läuft auf dem alten Pfad weiterhin doppelt. Auf dem neuen Formatpfad bleibt der zweite Versuch hängen. Das ist keine Format-6-Aussage.

Für eine Produktentscheidung fehlen das echte Bridge-Packing, die FDI-Halbflit-Regel und der Controller-Retry. UCIe 3.0 ist hier nicht verglichen.
