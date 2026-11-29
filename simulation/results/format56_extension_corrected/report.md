# Format 5 / Format 6 extension, corrected

Measured on HEAD `2d8e6f8` plus the uncommitted working tree in `code_state.json`. Seed 1. Link width 16 at 32 GT/s. The modeled bridge header inside the protocol region is 8 bytes. At this width and speed, 256 wire bytes take 4 ns and 128 wire bytes take 2 ns.

111 of 111 cells passed their assertions. A pass on a persistent-loss cell is a defined non-success terminal, not a successful transaction and not evidence that the retry was safe. The previous 95/96 tree is unchanged at `simulation/results/format56_extension`. The previous shared-campaign repro is unchanged at `simulation/results/repro_format56`. This run is `simulation/results/format56_extension_corrected`. The shared campaigns were repeated into `simulation/results/repro_format56_corrected`.

## What was specified

| Topic | Document | What this study uses | What it does not use |
| --- | --- | --- | --- |
| AXI4-Stream vs AXI5-Stream | ARM IHI 0051B, ID040921, 9 Apr 2021, §1.1, §2.3, §5.2–§5.4. Issue A (3 Mar 2010) is AXI4-Stream only | Wakeup_Signal and Odd_Parity_Byte_All | AtomicStore, Poison, Trace, BRESP |
| AXI5-MM profile | ARM IHI 0022, Issue L is the existing AXI5-MM-P1 source. The issue letter is not an AXI version | Unchanged AtomicStore(ADD), Poison, Trace-not-in-classify | Those signals on Stream |
| Format 5 | UCIe 2.0, Version 1.0, 6 Aug 2024, Table 3-6 and Figure 3-21. Name: Latency-Optimized 256B without Optional Bytes Flit | 256 B wire; protocol payload capacity 236 B; first half 120 B; 14 B reserved; 2 B header; 4 B CRC | A smaller flit |
| Format 6 | Same document, Table 3-6 and Figure 3-25. Name: Latency-Optimized 256B with Optional Bytes Flit | 256 B wire; protocol payload capacity 250 B; first half 124 B; no reserved protocol holes; 2 B header; 4 B CRC | A constant latency credit |
| Half consumption | §3.3.4 places a CRC with each 128 B half. §10.2.5 is the FDI rule used for early half delivery. The sentence about consuming at a 128 B boundary in §2.2.2 sits in the CXL section | Named policy `half`. Control policy `full` waits for both CRCs | A claim that Streaming must consume at 128 B |
| Replay time | §3.8. One flit-time is the time to move 256 B at the current width and speed. Count remains 375 | Used only when executable format mode is on | The legacy `serialization_cycles` path |
| CRC | §3.7. A CRC mismatch invalidates the flit and requests replay. The polynomial is not executed | A flagged CRC result, including a CRC0-good / CRC1-bad case | Bit-level LFSR, PHY, or AoU conformance |

“Protocol payload capacity” means the 236-byte and 250-byte protocol regions in those figures. Application bytes are what remains after the modeled 8-byte bridge header: 228 bytes on Format 5 and 242 bytes on Format 6. Thresholds such as 113–116 and 229–242 application bytes are properties of this bridge header, the `separate` mapping, the delivery policy, and this link. They are not universal UCIe payload thresholds.

UCIe 3.0 was not compared.

## Root cause of the historical `atomic_blind_f6` failure

The preserved run is `simulation/results/format56_extension/runs/atomic_blind_f6`. One AtomicStore(ADD) committed, 10+5 → 15. The response was corrupted three times, Retrain failed, and the link entered LinkError. BlindRetry armed one software retry. That retry was accepted on the transport and then produced no second target execution. The run hit the 200 ms watchdog with `deadlock=true`, fate `UNKNOWN`, knowledge `INDETERMINATE`.

The cause is a recovery/reissue defect, and that defect produced a progress deadlock:

- `delivered_slices` was keyed by logical id, role, beat, and protocol offset. It did not include the bridge generation, and the destructive flush did not clear it.
- The retry request and write data were acknowledged by the transport and then discarded before `partial` was set. The target never saw attempt 1.
- The response-loss arm does not block the request. The flush clears the arm. With `rearm_each_attempt` false, the second attempt was not under the fault. This is not a fault definition that intentionally prevents the retry from running.
- The deadlock assertion was the right failure for that run. Weakening it would have hidden a dropped retry.
- The legacy experiment `a5_atomic_blind_retry` still executes ADD twice, because its fault covers the replays of one attempt and the flush then clears the arm before the retry response. That schedule is not the schedule that dropped the retry payload. The legacy result is not a Format 5 or Format 6 measurement.

## Atomic scenarios on the corrected path

Logical operation 1. Initial memory 10, operand 5. Attempt index starts at 0. The software-retry bound is one. `rearm_each_attempt` false means the fault covers the replays of the attempt that armed it. `rearm_each_attempt` true arms again on the next `ResponseTransmitting`. Both formats use the same placement. Traces are under `runs/<cell>/trace.txt`.

| Cell | ADD executions | Memory | CRC failures | LinkError | Local result | Fate D / knowledge D | Software retries |
| --- | ---: | --- | ---: | ---: | --- | --- | ---: |
| `atomic_blind_oneshot_f5` and `_f6` | 2 | 10+5 → 15, then 15+5 → 20 | 3 | 1 | OKAY | COMPLETED / SURE_EFFECT | 1 |
| `atomic_blind_persistent_f5` and `_f6` | 2 | 10+5 → 15, then 15+5 → 20 | 6 | 2 | SLVERR | UNKNOWN / INDETERMINATE | 1, then the bound stops a third attempt |
| `atomic_noretry_oneshot_f5` and `_f6` | 1 | 10+5 → 15 | 3 | 1 | SLVERR | UNKNOWN / INDETERMINATE | 0 |
| `atomic_noretry_persistent_f5` and `_f6` | 1 | 10+5 → 15 | 3 | 1 | SLVERR | UNKNOWN / INDETERMINATE | 0 |

Format 5 and Format 6 produced the same counts and the same timestamps on each of these eight cells. Duplicate ADD execution was reproduced on both new format paths for the one-shot blind retry. The JSON field `axi5_value_before` keeps the latest attempt, so the two-add results show 15 there; the trace is the record of both executions.

One-shot sequence, identical on Format 5 and Format 6:

- 2025 ns: attempt 0 commits 10+5 → 15. Response created at 2027 ns, transmitted at 2029 ns, fault arm active with `rearm_each_attempt=0`.
- CRC failures at 2038, 2047, and 2056 ns. LinkError at 7056 ns. The 16 ms residency ends with a destructive flush at 16007056 ns, which deactivates the arm.
- 16007057 ns: local SLVERR. Observer A is UNKNOWN / INDETERMINATE. BlindRetry is armed.
- 16009057 ns: link Active, retry scheduled, `attempt_index=1`, `generation=3`, `commit_at_reissue=1`.
- 16009066 ns: the target receives the retry. 16009082 ns: 15+5 → 20. The response is not corrupted.
- 16009092 ns: local OKAY. Final fate D is COMPLETED and knowledge D is SURE_EFFECT.

`crc_failures == 3` and `linkerror_events == 1` are the check that the fault did not stick to the second attempt. `FALSE_SAFE_RETRY` and `AT_MOST_ONCE_VIOLATION` are recorded and required. They are expected counterexamples of a blind retry after a known commit. They are not unexpected invariant failures, and SURE_EFFECT here does not mean exactly-once.

Persistent sequence, identical on both formats:

- Attempt 0 is the same commit and the same first LinkError, with `rearm_each_attempt=1`.
- Attempt 1 commits 15+5 → 20. The response arm rearms, three further CRC failures follow, and a second LinkError is entered.
- 32014114 ns: local SLVERR, UNKNOWN / INDETERMINATE. The log says the software retry bound of 1 was reached and no further reissue is issued.
- The run then reaches quiescent. It does not sit in the watchdog.

That terminal is the expected lack of completion while the fault still covers every response. It is not an internal deadlock with progress enabled, and it is not a completed transaction. The two memory updates are ground truth. The observer’s terminal knowledge stays INDETERMINATE. Missing completion is not proof that the second ADD did not happen.

The no-retry controls issue no software retry. Persistent and one-shot no-retry match, because a persistent arm rearms only on a later response transmission and no later attempt exists. They establish the single-add baseline next to the blind-retry cells. They do not independently show continuing corruption after the flush.

### Ambiguity window

The window opens at the first architectural commit. A later retry does not move that timestamp. It is measured as `t_completion_ns - commit_time_ns`, using the final local completion.

- One-shot: 2025 ns to 16009092 ns, width 16007067 ns. `ambiguity_open` stays true because the final response is OKAY and the commit count is 2. The final COMPLETED / SURE_EFFECT is the state after the second response. At 16007057 ns the local completion was still SLVERR with UNKNOWN / INDETERMINATE.
- Persistent: 2025 ns to 32014114 ns, width 32012089 ns. The final response is SLVERR, so `ambiguity_open` is false and the ending is unknown. SLVERR does not prove the effect.
- Clean single-commit writes in the pressure cells have a 10 ns window and `ambiguity_open` false.

Ground truth does not drive the observer or the retry decision. BlindRetry rearms from the local SLVERR. `commit_at_reissue=1` is recorded after the fact.

Retained classification rules, not new measurements in this matrix: a missing ACK does not prove non-execution; COMPLETED does not by itself imply SURE_EFFECT; Poison with OKAY can leave effect knowledge INDETERMINATE. The named CRC, drop, and ACK pairs below are the completed fault pairs this run actually compared.

## Latency in the tested mapping

Hypothesis under test: Format 6 is faster when its extra protocol payload capacity changes packing or the earliest legal delivery point. Mapping `separate`, one outstanding write, 8-byte bridge header. Delta is Format 6 minus Format 5.

Half delivery:

| Application bytes | Protocol bytes | Flits 5 / 6 | RTT delta | Effect delta | What changed |
| ---: | ---: | --- | ---: | ---: | --- |
| 16, 112 | 24, 120 | 3 / 3 | 0 | 0 | Fits both first halves (120 and 124) |
| 113, 116 | 121, 124 | 3 / 3 | −2 ns | −2 ns | Fits Format 6’s first half only, so Format 6 is eligible at CRC0 and Format 5 at CRC1 |
| 117, 228 | 125, 236 | 3 / 3 | 0 | 0 | One flit, past both first halves |
| 229, 242 | 237, 250 | 4 / 3 | −2 ns | −2 ns | Format 5 needs a second data flit; that tail completes in its first half |
| 243, 500 | 251, 508 | 4 / 4 and 5 / 5 | 0 | 0 | Same flit count and the same tail placement |

Full delivery removes the 2 ns half-flit term. The 229- and 242-byte rows are then −4 ns, one extra 256-byte flit. Every full-delivery cell in this sweep has RTT and effect time greater than or equal to the same payload under half delivery, on both formats. In this one-outstanding sweep Format 6 was not slower than Format 5. That is a property of these 20 pairs, not a claim that Format 6 cannot be slower under another schedule.

The 16-byte half-delivery delta is 0 (`constant_bonus_invariant`). No constant Format 6 bonus was inserted.

Credit depth 1, 64-byte write, both formats: RTT 37 ns against 29 ns with the depth-8 pool. The added 8 ns is one credit stall and is the same on both formats.

Dense packing of a 256-byte stream uses 2 flits instead of 16. The first effect moves later (about 2033–2036 ns versus 2015–2016 ns). A 1 ns flush emits 6 flits and brings the first effect to 2016 ns. A 0 ns or 50 ns flush stays at 2 flits and 2035 ns. AXI5-Stream on the same mappings is one cycle later than AXI4-Stream. That cycle is the configured TWAKEUP lead.

## Buffer budgets

Both formats are 256 bytes on the wire, so an equal slot count is an equal wire-byte capacity whenever the wire budget is a multiple of 256. Three different requests are reported separately. The budgeted quantity for the usable modes is allocated application capacity: slots times (protocol payload capacity minus the 8-byte bridge header). It is not occupied protocol bytes, not occupied application bytes, and not wire bytes. Padding and the unused tail of a slot stay in the allocated capacity. Replay retention is set to the same slot count as the credit pool for these modes. Only whole slots exist. Rounding is recorded on the result. A strict budget that cannot hold one slot allocates zero slots and issues no traffic.

| Request | Format 5 effective | Format 6 effective | Rounding |
| --- | --- | --- | --- |
| `flit_slots` 2, or `wire_bytes` 512 | 2 slots, 512 wire B, 472 protocol B, 456 application B | 2 slots, 512 wire B, 500 protocol B, 484 application B | exact; same pool |
| `wire_bytes` 700 | same 2-slot / 512 B pool | same 2-slot / 512 B pool | floor; 700 is not the effective size |
| `usable_at_least` 700 application B | 4 × 228 = 912 application B (1024 wire B) | 3 × 242 = 726 application B (768 wire B) | ceil; requested 700, effective capacities differ |
| `usable_strict` 700 application B | 3 × 228 = 684 | 2 × 242 = 484 | floor; both are under 700 and are not equal |
| `usable_strict` 200 application B | 0 slots, no traffic | 0 slots, no traffic | refused; one slot is 228 or 242 |

The old “700-byte usable budget” comparison is only an at-least provisioning comparison. 912 and 726 are not equal effective capacity.

## Buffer pressure

Workload, same on both formats: four outstanding 229-byte or 228-byte writes, `separate`, half delivery, credit and ACK held 30 ns before return, retry slots equal to the credit depth. The 30 ns hold is what makes the pool stall. A depth-4 pool with immediate credit return did not.

The limit was exercised on every pressure cell: peak credits held and peak retry slots equal the provisioned depth, stall time is greater than zero, and credits consumed equal credits returned after the in-flight returns drain. Stall reasons are `credit` and `retry_cap` (the unacked cap). `tx_slot` did not fire. Occupied bytes are the bytes present in slices. Allocated bytes are the full slots behind the peak hold. For the Format 5 two-slot 229-byte cell the peak occupied protocol payload is 260 bytes and the peak occupied application payload is 244 bytes, while the allocated protocol capacity is 472 bytes and the allocated wire size is 512 bytes.

Completion timestamps of the four writes, in ns:

| Pool | Format 5, 229 B (16 flits) | Format 6, 229 B (12 flits) | Format 5, 228 B (12 flits) |
| --- | --- | --- | --- |
| 2 slots (`flit_slots`, `wire_bytes` 512, and `wire_bytes` 700 floored to 512) | 89, 184, 279, 374 | 88, 151, 214, 277 | 88, 151, 214, 277 |
| Format 5 strict 700 (3 slots, 684 application B) | 89, 184, 279, 374 |  |  |
| Format 6 strict 700 (2 slots, 484 application B) |  | 88, 151, 214, 277 |  |
| At-least 700 (Format 5: 4 slots / 912; Format 6: 3 slots / 726) | 89, 184, 279, 374 | 88, 151, 214, 277 |  |

On this schedule the extra Format 5 slots change the stall total (2 slots: 14 ns credit + 263 ns retry cap; 3 slots: 12 + 246; 4 slots: 12 + 203) and do not move the four completion times. Format 6 at two slots matches Format 5 at 228 bytes, which has the same flit count. The 229-byte gap between the formats shows up on the later writes: the fourth completion is 374 ns on Format 5 and 277 ns on Format 6. The first completion differs by 1 ns. The single-outstanding 2 ns packing gap is not the quantity this queue measures.

Replay under the two-slot pool, one CRC0 failure on a write-data flit at 2048 ns, go-back-N of two flits, one architectural commit each, credits 16/16 and 12/12:

- Format 5 completions 67, 199, 294, 389 ns. Eighteen transport flits.
- Format 6 completions 103, 166, 229, 292 ns. Fourteen transport flits.

The first Format 6 completion is later and the fourth is earlier. That reversal is this CRC0 placement under this packing. It is one measured schedule, not a general ordering of the two formats.

## Named fault pairs that completed

For each of CRC0 data, CRC1 data, dropped data, dropped response, and one suppressed ACK, at 64 and 243 application bytes, Format 5 and Format 6 finished with one architectural commit and observer D `COMPLETED` / `SURE_EFFECT`. The measured timestamps also match across the two formats:

- 64-byte write: CRC1 commits at 2025 ns; CRC0 commits at 2034 ns. The first half can already have been delivered when CRC1 fails. Replay does not commit it again.
- 243-byte write: CRC0 and CRC1 both commit at 2044 ns.
- Dropped data and a suppressed ACK commit once, at 4029 or 4039 ns, after the replay timeout. These cells end `COMPLETED`. A missing ACK is not classified as non-execution.
- A dropped response commits at 2025 or 2035 ns. Local completion follows the replay, at 2039 or 2049 ns.

This statement is about those twenty pairs. It does not say that every fault class is independent of format. The one-shot and persistent atomic cells are a different fault and are reported above. One-way streams still settle as fate `UNKNOWN` and knowledge `INDETERMINATE` while the sink has committed, because there is no application ACK.

## Checks added

- Buffer provision: at-least 700 is 912 versus 726 and is not equal; strict 700 is 684 versus 484; strict 200 and a wire budget of 100 allocate no slot; strict 228 gives Format 5 one slot and refuses Format 6; 4 slots and 1024 wire bytes are the same pool; a 237-byte Format 5 pack is two flits whose protocol bytes sum to 237 and whose application bytes sum to 229.
- Credit pool: an extra `on_return` with nothing held fails the audit. Reinitialize restores depth, and a return after reinitialize fails the audit. Pressure cells require consumed equals returned. A classified format run drains in-flight credit returns for at most 2 µs before that snapshot, so early half delivery does not look like a leak. A credit acquired and then not retained is released unless a flush has already reinitialized the pool.
- The one-shot cells require two ADDs, value 20, three CRC failures, and one LinkError, so a retry blocked by a stale slice or a fault that sticks to the next attempt fails.
- `result_is_stale` rejects a `result.json` whose mtime is older than the invocation. The campaign deletes the output directory before each cell.

`reinit_credits` zeroes the consumed and returned counters. Cells that end on LinkError and send nothing afterwards therefore report 0/0. That number is the counter since the last reactivation, not a lifetime total. The one-shot 3/3 is the retry’s request, write data, and response after its reactivation. The pressure cells do not reinitialize and are the conservation evidence.

## Reproduce

```bash
cmake -S . -B build && cmake --build build -j
./build/ucie_core_tests
python3 -m unittest discover -s simulation/tests -v
python3 -m simulation.experiments.format56_campaign
UCIE_OUT_TAG=repro_format56_corrected python3 -m simulation.experiments.fault_handling_campaign
UCIE_OUT_TAG=repro_format56_corrected python3 -m simulation.experiments.axis_campaign
UCIE_OUT_TAG=repro_format56_corrected python3 -m simulation.experiments.axi5_mm_p1_campaign
```

Per-cell commands are in `commands.sh`. Effective configs are in `configs/`. Code state is `code_state.json`.

Results of this run:

- Format matrix: 111/111, `constant_bonus_invariant` true. No unexpected invariant failure. The eight atomic cells passed as specified above, including the four non-success terminals.
- Core tests passed. Python tests: 26 passed.
- Fault handling: automotive 19/19, reference 12/12.
- AXI4-Stream: automotive 24/24, reference 7/7.
- AXI5-MM: automotive 20/20, reference 7/7.

## Limits

- Streaming figures only. CXL.io and CXL.cachemem layouts were not used.
- CRC is a pass/fail flag, not the §3.7 LFSR.
- Propagation, handshake, pack, and target delays are configured. This is not a cycle-accurate PHY.
- The 8-byte bridge header and one credit per 256-byte transport flit are model choices. The retimer credit quantum of 256 bytes is not, by itself, the adapter credit rule.
- `early_credit_return` is reported and does not gate the return. Credits return when the receiver accepts the full flit. The pressure hold delays that return.
- Transport duplicate suppression includes the bridge generation and is cleared on a destructive flush.
- The finite sweep does not support “Format 6 is never slower” or “Format 6 has no latency advantage.” The measured advantage is the packing and CRC0-eligibility rows above. The replay-under-pressure cell is a schedule in which the first Format 6 completion is later.
- Anything that depends on the real bridge header, the real packing, whether FDI delivers a half, the real credit quantum, and whether software is allowed to retry an ADD that may already have committed, is outside this model.

## Kurz für Torsten

Gemessen bei x16 und 32 GT/s, Abbildung `separate`, 8 Byte Brückenkopf im Protokollbereich. Format 6 hat dort weniger Latenz, wenn die zusätzlichen Protokollbytes die Packung oder den frühesten erlaubten Auslieferungspunkt ändern: bei Halb-Auslieferung 2 ns für 113 und 116 Byte Anwendungsnutzlast (Protokollbytes 121 und 124 passen nur in die erste Hälfte von Format 6) und für 229 und 242 Byte (Format 5 braucht ein zweites Datenflit; der Schwanz liegt in dessen erster Hälfte). Bei Voll-Auslieferung sind 229 und 242 Byte 4 ns. Für 16, 112, 117, 228, 243 und 500 Byte war die Differenz in beiden Auslieferungsarten 0. Diese Schwellen hängen am modellierten Brückenkopf, an der Abbildung und an der Auslieferung. Sie sind keine allgemeinen UCIe-Grenzen. In der Einzelschreib-Matrix war Format 6 nicht langsamer. Unter Zwei-Slot-Druck mit einem CRC0-Fehler war die erste Fertigstellung auf Format 6 später (103 ns gegen 67 ns) und die vierte früher (292 ns gegen 389 ns). Daraus folgt keine allgemeine Richtung.

Doppeltes ADD ist auf dem neuen Pfad für Format 5 und Format 6 reproduziert: einmaliger Antwortverlust, Blind-Retry, Speicher 10+5→15 und danach 15+5→20, drei CRC-Fehler, eine LinkError, am Ende OKAY mit COMPLETED und SURE_EFFECT. Das ist nicht exactly-once. `FALSE_SAFE_RETRY` und `AT_MOST_ONCE_VIOLATION` sind die erwarteten Gegenbeispiele. Während der 16-ms-LinkError war der lokale Abschluss SLVERR mit UNKNOWN und INDETERMINATE. SURE_EFFECT gilt erst nach der zweiten Antwort.

Anhaltender Antwortverlust führt auf beiden Formaten beide ADDs aus (Wert 20), verliert beide Antworten (sechs CRC, zwei LinkError) und stoppt nach genau einem Software-Retry mit SLVERR, Fate UNKNOWN und Wissen INDETERMINATE. Das ist ein definiertes Nicht-Ergebnis. Es ist kein erfolgreicher Abschluss und kein Nachweis, dass der Retry sicher war. Die Kontrollen ohne Software-Retry bleiben bei einem ADD (Wert 15) und SLVERR.

Vom echten Bridge- und Controller-Stand hängen ab: die Größe des Brückenkopfs, ob bei 128 Byte wirklich ausgeliefert wird, das Credit-Quantum und ob ein Software-Retry nach einem möglicherweise schon ausgeführten ADD zulässig ist.
