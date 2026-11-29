# Results and requirement changes

The campaign executed 60 runs. Every run passed the contract assertions in `02_experiment_design.md`: response identity, no dropped acceptance, channel order, the variant's own release rule, and the target-visible monitor replay. Seventeen runs are counterexamples. They are listed in `simulation/results/v08_exclusive_mapping/counterexamples.json`. A counterexample here means the completed exclusive write disagreed with the checker oracle. It does not mean the target broke its monitor rules.

The hypothesis is rejected as a sufficiency claim. A shared table whose bindings need only survive while `outstanding_count > 0` does not preserve exclusive sequences. V0.8 does not require an implementation to use that short lifetime. IDM-04 permits it, and IDM-05 then asserts that the shared table secures EXC-07. The runs show what that permitted allocator does.

## Smallest witness

Variant B, scenario `B_remap`, table size 2, lowest-free TID, per-ID monitor. Trace: `traces/B__B_remap__ts2__lowest_free__per_id.jsonl`, also embedded in `witness.json`.

Initial word at `0x1000` is `0x11111111`. Source `0x1001` exclusive-reads it.

| Event | Source ID | Target ID | Outstanding after the event | Target result | Memory at `0x1000` |
|---|---|---|---|---|---|
| Exclusive read accepted | `0x1001` | 0 | 1 | `EXOKAY` | `0x11111111` |
| Read response | `0x1001` restored | 0 | 0, binding released | `EXOKAY` | `0x11111111` |
| Ordinary read accepted and held | `0x1002` | 0 | 1 for `0x1002` | `OKAY` | unchanged; monitor still `{TID 0, address 0x1000, 4 bytes}` |
| Exclusive write of `0x22222222` accepted | `0x1001` | 1 | 1 for `0x1001` | `OKAY`, no store | `0x11111111` |
| Write response | `0x1001` restored | 1 | 0, binding released | `OKAY` | `0x11111111` |

The failure record on the write says the monitor has no reservation for target ID 1. The reservation for target ID 0 is still present after the `OKAY`. The hold is a read of `0x3000`, so it neither writes `0x1000` nor resets the exclusive reservation. Write effects of the whole run: 0. The oracle, keyed by source `0x1001`, would have returned `EXOKAY` and stored `0x22222222`.

The same classification, the same TID pair 0 then 1, the same `OKAY`, and the same unchanged word occur at table size 4 and at table size 256 (`traces/B__B_remap__ts256__lowest_free__per_id.jsonl`). At size 256 the write is accepted while occupancy is 2, so 254 TIDs are free. The 8-bit TABLE space was executed. It does not hide the reassignment.

Table size 1, the same scenario, does not produce this witness. The single TID is held by `0x1002`, the exclusive write is backpressured, nothing is dropped, and there is no target response. Exclusive result: `unresolved`. A one-entry table stalls. A two-entry table changes the ID.

## What each requested scenario showed

Primary rows below are lowest-free allocation and the per-ID monitor. Sizes 4 and 256 agree for variant B and for variant C unless a cell says otherwise. Variant A uses the 65536-entry control.

### A — clean pair

Variant B returns `EXOKAY`, stores `0x22222222`, and uses TID 0 for both halves. The read response still releases the binding at outstanding 0. The write is a new allocation, and the lowest free TID happens to be 0 again. This run is not a counterexample. It shows that a passing clean pair does not prove the lifetime rule. The sequential sensitivity below fails this same pair.

Variants A and C also return `EXOKAY` on TID 0, and they do so because the binding was never released.

### B — mapping changes between the pair

Variant B is the witness above. Exclusive result `not_held`, class `avoidable_failure`, subtype `endpoint_changed_and_tid_reused`.

Variants A and C keep TID 0 for both halves, return `EXOKAY`, and store `0x22222222`. One write effect.

`B_table_full` at 256 entries: variant B fills every TID with other outstanding reads and backpressures both the next new source and the exclusive write (`aw` is in the backpressured set). Write effects 0. Exclusive result `unresolved`. No wrong response is produced, and the pair is not shown to succeed. Variant C still has `0x1001` bound, accepts the exclusive write on the original TID, returns `EXOKAY`, and backpressures one new source. Final occupancy 256.

### C — same-address interference

On A, B, and C the ordinary write stores `0x33333333`. The following exclusive write returns `OKAY` and leaves that word in place. One write effect, belonging to the ordinary write. The oracle agrees, so this is `correct_failure`.

On variant B the exclusive write is allocated TID 0 again, the same endpoint ID as the read. The ordinary writer used TID 0 in between and the store cleared the reservation. The failure follows from the store. It is independent of the ID-change witness, where nobody wrote `0x1000`.

### D — another source reuses the TID for its own exclusive read

Variant B, sizes 4 and 256: `0x1001` reads `0x1000` on TID 0. After release, `0x1004` exclusive-reads `0x2000` on TID 0, which resets that TID's reservation to `0x2000`. `0x1001` then writes `0x1000` and is given TID 0 again. The endpoint IDs match. The write returns `OKAY`, stores nothing, and the word stays `0x11111111`. Class `avoidable_failure`, subtype `tid_reused_by_other_source`. The monitor followed A7.2.3 for the only ID it could see. It had no source identity with which to keep `0x1001`'s reservation beside `0x1004`'s.

Variants A and C give `0x1004` a different TID. `0x1001` writes on its original TID, receives `EXOKAY`, and stores `0x22222222`.

Section 8's check "the pair receives the same TID" would be satisfied by the variant B endpoints and would still miss this failure.

### E — abandoned exclusive reads

Variant B at 256 entries performs 256 exclusive reads, each completed and released. Lowest-free allocation gives every one of them TID 0. Each exclusive read resets that one reservation. After the last read, the monitor holds only `{TID 0, address 0x109000}` for source `0x80FF`. It does not hold 256 live reservations. Source `0x9001` then exclusive-writes `0x109000` with data `0xAB`, without an exclusive read of its own. The target returns `EXOKAY` and replaces `0x10F` with `0xAB`. One write effect. Class `false_success`, subtype `write_matched_another_sources_reservation`. The size-4 run is the same shape: the probe writes `0xD000` and replaces `0x13` with `0xAB` on TID 0.

Variant C at 256 entries retains all 256 bindings. The probe is backpressured and not dropped. Write effects 0. Source `0x8000` still has TID 0 and its ordinary read is accepted. Exclusive result `held`, progress limited. Variant A, with only four abandoned reads, gives the probe a fresh TID. The probe returns `OKAY` and does not store, because that source has no reservation. The four original reservations remain under their own TIDs.

### F — several ordinary operations outstanding

Variant B, 256 entries: `0x1001` accepts two reads and one write on TID 0 before any response. Outstanding counts on the three accepts are 1, 2, and 3. Source `0x1004` uses TID 1 and completes first, which is legal because the ID differs. The two reads of `0x1001` then complete in accept order, with outstanding 2 and then 1, and the binding is not released. The write response takes the count to 0 and releases TID 0. Every restored ID equals the source of that operation. The later read from `0x1005` is a new allocation of TID 0, after that release. That reuse is ordinary traffic with correct responses. It is not an exclusive result.

Variant C never releases. `0x1001` keeps TID 0, `0x1004` receives TID 1, and `0x1005` receives TID 2. One ordinary write effect. No order violation and no early release.

### G — target without exclusive support

Kept on its own target. The exclusive read returns `OKAY`, not `EXOKAY`. The exclusive write returns `OKAY` and stores `0x22222222`. One write effect. Exclusive result `not_applicable`. The same outcome appears on A, B, and C. This is the F.b A7.2.5 case. It is a different memory result from the `OKAY` in `B_remap` and `C_interfere`, where the supporting target did not store.

### H — additional, to separate a false success

`B_remap` and `D_reuse` produced unsuccessful writes. They did not show an incorrectly successful one. `H_alias_after_invalidation` was added for that question and was not hard-wired to a response.

Variant B, sizes 4 and 256: `0x1001` exclusive-reads `0x1000` on TID 0. `0x1003` writes `0x33333333`, which clears the reservation and is the first write effect. `0x1004` exclusive-reads the same address on TID 0 and establishes a new reservation. `0x1001` exclusive-writes `0x44444444` on TID 0. The target returns `EXOKAY` and stores `0x44444444`. The oracle for source `0x1001` returns `OKAY` and would have left `0x33333333`. Class `false_success`. Two write effects. The endpoint TIDs match, so a test that only compares the pair's TIDs and accepts `EXOKAY` would accept this store.

Variants A and C keep separate TIDs. The interfering write clears `0x1001`'s reservation. The exclusive write returns `OKAY` and leaves `0x33333333`. One write effect. Class `correct_failure`.

## Sensitivities

**Sequential allocator, variant B, table size 256.** On `A_clean`, with no second master, the read receives TID 0 and the write receives TID 1. The write returns `OKAY`, stores nothing, and leaves `0x11111111`. Class `avoidable_failure`, subtype `endpoint_id_changed`. Nobody else used TID 0. The reservation is still under TID 0; the write was simply given another ID. The same allocator on `B_remap` gives the read TID 0, the holding read TID 1, and the exclusive write TID 2, with the same `OKAY` and unchanged memory. Both strategies are compatible with "occupied while the count is greater than 0". Lowest-free happens to preserve a clean pair. Sequential does not. The counterexample depends on an allocator that is willing to choose a different TID after the count returns to 0. It does not depend on one accidental tie-break: two documented deterministic policies both produce it, on different scenarios.

**Single latest reservation, not the primary contract.** On variant A, `D_reuse` now fails with `OKAY` and no store even though the two sources have different stable TIDs. A monitor that keeps only the newest exclusive read in the system drops the first reservation when the second source reads. That result is a monitor-capacity deviation. It does not remove the mapping counterexample: variant B `B_remap` under this monitor still moves TID 0 to TID 1 and returns `OKAY` with memory unchanged. Variant B `H_alias_after_invalidation` under this monitor still returns the false `EXOKAY`. A legal larger granule was not executed; the addresses used here are 4096 bytes apart, so a 128-byte granule would not change these overlaps.

## Reading the outcomes

| Observed result | Where | What it establishes |
|---|---|---|
| `OKAY`, memory unchanged, reservation still present under the old TID, write issued with a new TID | `B_remap`, variant B, sizes 2, 4, and 256 | The bridge presented a different ID. The target applied A7.2.3 to the ID it saw. The source's exclusive sequence failed although nobody wrote the address. This is an avoidable exclusive failure. |
| `OKAY`, memory unchanged, both halves issued with TID 0, another source's exclusive read reset that TID | `D_reuse`, variant B | Equal endpoint IDs do not preserve the reservation if the TID is used by someone else in the gap. |
| `EXOKAY` and a store, oracle expected `OKAY` and no store | `H_alias_after_invalidation` and `E_abandon`, variant B | The target completed an exclusive write for a source that did not hold the reservation the monitor matched. The store is real. |
| `OKAY` and a store | `G_no_exclusive_support` | The target has no monitor. F.b A7.2.5 permits the store. |
| `OKAY`, memory left at the interfering writer's value | `C_interfere`, all variants | A real write invalidates the reservation. The exclusive write correctly does not store again. |
| Backpressure, no response | `B_table_full` variant B; size-1 `B_remap`; variant C when a new source arrives at a full table | The operation was not dropped. A missing response here is a stall. On variant B's full table the exclusive pair did not complete, so the run is `unresolved` rather than a success. |

None of the `OKAY` results on the supporting target is an AXI violation by that target. The target never received the original source ID. The defect is at the mapping, in three forms: the endpoint ID changed; the endpoint ID matched but the TID was borrowed and the reservation was reset; the TID was reused and a later exclusive write matched someone else's reservation.

One unsuccessful write does not show that software can never make progress. EXC-05 already says the master does not retry the pair by itself; software starts a new read/write sequence. This campaign does not execute that later sequence. A new exclusive read from the same source can establish a new reservation. The failed attempt remains a failed attempt. The false `EXOKAY` is the case in which the attempt does not fail and the memory image is wrong relative to source identity.

Variant A and variant C produce the oracle's result on every primary exclusive write that reaches the target. Variant C's `E_abandon` and `B_table_full` runs also show the limit of that correction: at 256 retained bindings a new source stalls, while an already bound source continues. That is the safety benefit and the progress limit of "never reuse". It does not reclaim abandoned sequences. Holding an entry only until the matching write would leave the same abandoned entries pinned, and it would not define a safe release after an exclusive write that returned `OKAY`, because that response does not clear the monitor. Those policies were not implemented. Safe reuse still needs an explicit invalidation of the target reservation, or an injective mapping that does not compress IDs. AXI provides no abandon signal to hang that invalidation on.

The primary per-ID monitor is the one A7.2.3 describes. A one-slot monitor changes an additional stable-ID case to a failure and leaves the mapping counterexamples in place. No run used a hidden source ID to decide `EXOKAY` or `OKAY`.

## Proposed replacement text

The following text is written so it can be dropped into the German draft. It replaces the lifetime claim in IDM-04, the assurance in IDM-05, and the mapping sentence in EXC-07. IDM-06's backpressure rule stays, with the exhaustion case made explicit.

### IDM-04, replacement

Im Modus TABLE, wenn die AXI-ID breiter als 8 Bit ist, vergibt die Quell-Bridge eine TID aus einer Tabelle mit höchstens 256 Einträgen. Der Eintrag enthält die volle AXI-ID, den Zähler offener Transaktionen und die Angabe, ob für diese TID am Ziel noch eine Exclusive-Reservierung bestehen kann.

Der Eintrag bleibt belegt, solange der Zähler größer als 0 ist. Gleiche AXI-ID erhält in dieser Zeit dieselbe TID. Das Erreichen des Zählerwerts 0 hebt diese Pflicht nicht auf und gibt die TID nicht für eine andere AXI-ID frei. Eine Freigabe ist nur zulässig, wenn die TID anschließend keiner Exclusive-Reservierung einer anderen Quell-ID mehr zugeordnet werden kann.

### IDM-05, clarification

Die Tabelle ist für Lesen und Schreiben gemeinsam. Dadurch erhalten eine offene ARID und eine offene AWID mit demselben Wert dieselbe TID. Die gemeinsame Tabelle ist dafür notwendig. Sie stellt allein nicht sicher, dass ein abgeschlossenes exklusives Lesen und das spätere exklusive Schreiben dieselbe Ziel-ID behalten.

### EXC-07, replacement

Für ein exklusives Lesen und das zugehörige exklusive Schreiben derselben Quell-AXI-ID muss die Ziel-Bridge denselben AXI-ID-Wert sehen. Der Exclusive Monitor des Ziels unterscheidet die Quelle nur über diese ID. Die TID darf zwischen der abgeschlossenen Leseantwort und dem zugehörigen Schreiben keiner anderen Quell-AXI-ID zugeteilt werden. Dass die beiden Endpunkte zufällig denselben TID-Wert tragen, genügt nicht, wenn die TID dazwischen anders verwendet wurde.

Ein `OKAY` ohne Schreibwirkung an einem Ziel mit Exclusive-Monitor, ein `EXOKAY` mit Schreibwirkung und ein `OKAY` mit Schreibwirkung an einem Ziel ohne Exclusive-Monitor sind getrennte Ergebnisse. Die Bridge darf das zweite Ergebnis nicht erzeugen, indem sie zwei Quell-IDs nacheinander auf dieselbe TID legt.

### Binding lifetime

The minimum lifetime is the whole interval in which the target may still match that TID to a reservation, not the interval in which `outstanding_count > 0`. Outstanding count remains a lower bound: the binding cannot be released while a response is still owed.

### Conflicting reuse

A TID that can still name a reservation for source A is not allocated to source B. Endpoint equality of A's later write is not a substitute for this rule. Scenario D has equal endpoints and loses the reservation. Scenario H has equal endpoints and stores the wrong exclusive success.

### Abandoned exclusive sequences

AXI has no signal that means the master has given up the reservation. F.b A7.2.2 keeps the monitor armed until another exclusive read from that ID starts a new sequence. "Keep the entry until the exclusive write" does not say what happens when the write never arrives, and it does not make a later `OKAY` a proof that the monitor is idle. This experiment's conservative behavior is to retain the binding. At 256 abandoned reads the next new source is stalled. A production release rule has to name who invalidates the target reservation before the TID is reused: the bridge under table pressure, software, or link reset (IDM-13 already clears the table on reset after local completion). That choice was not made here.

### Table full

IDM-06 remains: stall the new AXI ID, do not drop it, and let an already bound AXI ID continue. Variant C demonstrates the continue path while the table is full. Variant B demonstrates that a source whose binding was released is a new allocation and stalls with everyone else. Stall is a progress limit. It is not a silent loss and it is not an `EXOKAY`.

### Remaining architectural decisions

- EXC-06: whether this project needs exclusive access. If it does not, the gap stays dormant. The default in V0.8 is still to pass exclusive accesses through, and that default needs a lifetime rule if it stays.
- Reclamation versus no compression. DIRECT mode already avoids the gap when every AXI ID fits in 8 bits. TABLE mode needs either retention with backpressure, or reuse only after the target reservation for that TID has been invalidated.
- Who is allowed to invalidate a reservation, and how the bridge learns that a target-local master outside this table wrote the location. This model sees only transactions that pass the table.
- Interaction with IDM-07 zombie entries and with a watchdog completion. Not executed.
- The subordinate's monitor granule, from the transaction size up to 128 bytes. A larger granule can create extra failures. It was not the mechanism of these counterexamples.
- Whether a failed exclusive write is allowed to clear reservations. This model does not clear on that write. The ID-change and false-success results do not rely on the opposite choice.

## What this does not transfer

The runs exercise this requirements model only. They do not exercise Synopsys UCIe IP, Tenstorrent RTL, a UCIe retry path, or a cycle-level AXI handshake. A bridge that retains bindings, or that never compresses IDs, is compatible with the V0.8 lifetime sentence and does not show these failures. The draft's gap is that it also allows a bridge that does.
