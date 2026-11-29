# Experiment design

Source, binary and script names follow the current tree. When this was recorded, the AXI bridge sources were `src/ucie/v05_*` and `src/sim/v05_runtime.*`, the campaigns were `simulation/experiments/v05_*.py` and `v08_exclusive_mapping.py`, and the bridge experiment was `v05_integrated` with `configs/v05_systemc_integrated.yaml`.

The program is a requirements model of one AXI4 initiator, one shared ID table, an error-free abstract transport, and one target. It is not a UCIe flit model and it contains no CRC, replay, credit, or timing machinery. A request acceptance and a later response acceptance are labeled events. They are not cycle-level `VALID`/`READY` handshakes.

Code:

- `simulation/model/exclusive_id_mapping.py` — monitor, table, and system
- `simulation/experiments/exclusive_mapping_campaign.py` — scenarios, classification, and output
- `simulation/tests/test_exclusive_mapping.py` — contract checks and locked outcomes

## Claim under test

The claim is the sufficiency claim in `01_normative_basis.md`: bindings that live only while `outstanding_count > 0`, in one shared read/write table, are enough to preserve an exclusive sequence.

The model separates three layers on every run:

- **Contract result.** Did the target follow the monitor rules below, did every accepted operation get one response, and did response IDs restore the source operation?
- **Exclusive result.** `held`, `not_held`, `unresolved`, or `not_applicable`.
- **Counterexample.** True only when a completed exclusive write at a supporting target disagreed with the checker oracle. An expected counterexample is recorded and does not fail the contract checks.

`unresolved` means the exclusive write was stalled before the target saw it. That run has no response to classify. A full table can produce it. It is not treated as proof that the exclusive guarantee held.

## What the target is allowed to see

`ExclusiveMonitor.observe` takes `target_id` and the transaction fields. It has no source-ID parameter. The system calls it with the TID only. The checker then runs the same monitor function with the original source ID as the key. That second run is the oracle. Disagreement between them is a mapping result. Agreement is the monitor contract applied to two different identities.

Source IDs in the scenarios are 16-bit values above `0xFF` (`0x1001` and above, and the `0x8000`/`0x9001` series). Mapped TIDs are small integers inside the configured table. The checker records both. The target's trace fields for a decision are the TID, address, exclusive bit, attributes, response, and memory.

## Exclusive profile that was executed

Every exclusive operation, and every ordinary operation in this harness, uses:

| Attribute | Value |
|---|---|
| `AxLOCK` | AXI4 1-bit exclusive when the operation is exclusive |
| `AxLEN` | 0 (one beat) |
| `AxSIZE` | 4 bytes |
| `AxBURST` | `INCR` |
| `AxCACHE` | `0b0000`, Device Non-bufferable, so the monitoring subordinate sees the transaction |
| Address | aligned to 4 bytes |
| Byte count | 4, a power of two, within the 128-byte AXI maximum and the 16-beat AXI4 maximum |

The harness rejects a source ID that fits in 8 bits, a misaligned exclusive address, and any other shape. Multi-beat exclusive bursts and transactions of 8 to 128 bytes were not executed. F.b A7.2.4 makes those legal when the other restrictions hold. They were not needed to move a TID.

## Monitor contract

Primary mode `per_id`, which is the behavior described in F.b A7.2.3:

- An exclusive read on a supporting target records one reservation for that target ID: address, size, beat count, burst, and cache. It returns `EXOKAY`. A new exclusive read with the same target ID replaces that ID's reservation, including when the address changes. Other IDs are left in place.
- A write that updates memory clears every reservation whose 4 bytes overlap the written bytes. The primary granule is the transaction itself, which is the minimum in A7.2.4. Addresses that appear together in one scenario are at least `0x1000` apart, so a legal larger granule of 128 bytes would not make those addresses overlap. A neighbor write inside 128 bytes was not executed.
- An exclusive write on a supporting target returns `EXOKAY` and stores the data only when that target ID still has a reservation with the same address and the same recorded attributes. Otherwise it returns `OKAY` and does not store. A failed exclusive write does not clear reservations. A7.2.3 ties clearing to a write that occurs to the location; this model treats a write that must not update as not having occurred. The demonstrated ID-change failure does not depend on this choice: the failing write is itself the observation, and the old reservation is still present under the old TID afterward.
- A target with support disabled ignores `AxLOCK`. An exclusive read returns `OKAY` and records nothing. An exclusive write returns `OKAY` and stores the data. This target is constructed only for scenario G.

Sensitivity mode `single_latest` keeps one reservation in the whole monitor and drops it when any new exclusive read arrives. That mode does not implement "one address for each transaction ID" once two IDs are active. It is reported separately and is not the contract the primary claims use.

Capacity of the primary monitor is one address per target ID that has issued an exclusive read, bounded in practice by the TID space. There is no smaller global cap in the primary runs.

## Mapping variants

All three variants use one table for reads and writes.

**Variant A — stable identity control.** First use of a source ID allocates the lowest free TID from a 65536-entry space and never releases it. The target sees that stable TID, which is not the wide source ID. This is the control for exclusive behavior when the mapping does not change. It is not V0.8 DIRECT mode: DIRECT (IDM-03) applies when the AXI ID is already at most 8 bits, and these source IDs are wider. It is not TABLE mode either. None of the A scenarios approach 65536 entries. The largest A occupancy in the campaign is 5.

**Variant B — outstanding-only TABLE.** This is the allocator permitted by the IDM-04 lifetime sentence. The primary strategy allocates the lowest free TID. A binding is released on the transition of its outstanding count to 0, and that TID may then be given to another source. While the count is greater than 0 the same source keeps the same TID. The outstanding count is the number of accepted operations of that source that do not yet have a response, on both channels together, matching the single counter in IDM-04.

A second strategy, `sequential`, is a sensitivity. It allocates the next free TID and does not prefer a source's previous TID. It is also permitted by "occupied while the count is greater than 0", because between the read response and the write the count is 0 and the next allocation may choose any free TID.

**Variant C — retained TABLE.** Same lowest-free allocation. A binding is not released when the count reaches 0, and its TID is never given to another source. A new source is backpressured when every entry is occupied. A source that already has an entry continues, which is the IDM-06 continuation rule. Responses still restore the original source ID.

Variant C is a conservative bound, not a production reclamation design. It does not mean "hold the entry until the exclusive write". An abandoned exclusive read has no write to wait for. AXI defines no signal on which a master abandons a reservation; F.b A7.2.2 says the subordinate keeps monitoring until another exclusive read from that ID starts a new sequence. Releasing after a failed `OKAY` exclusive write would also be unsafe under this monitor, because that failure does not clear the reservation. Any reclaim-and-reuse policy needs a fact this bridge does not get from the AXI response alone: that the target monitor for that TID no longer matches a different source. That fact requires an explicit invalidation of the target reservation before reuse, or a fixed injective map (no compression). Variant C does not invent an abandon signal and does not implement invalidation. Its cost is occupancy that lasts for every source ID ever seen, and backpressure when the table is full.

IDM-07 zombie state is not modeled. A watchdog timeout is outside this experiment.

## Scenarios

Each scenario builds one fresh system. Source IDs and addresses are constants in the experiment module.

| Scenario | What it does | Why it is here |
|---|---|---|
| `A_clean` | Exclusive read of `0x1001` at `0x1000`, response, then the matching exclusive write. No other master. | Shows a pair with a gap at outstanding 0 and no competition. |
| `B_remap` | After that read completes, `0x1002` starts an ordinary read at `0x3000` and holds it. Then `0x1001` sends the exclusive write. | Puts another binding on the former TID while a second TID remains free. |
| `B_table_full` | After the read completes, ordinary reads occupy every free TID. Then the exclusive write is attempted. | Separates "no free TID" from "a different TID was issued". |
| `C_interfere` | After the read completes, `0x1003` performs an ordinary write of `0x33333333` to `0x1000`, and that write completes before the exclusive write. | Checks that a real store invalidates the reservation even when the exclusive write can receive the same TID again. |
| `D_reuse` | After `0x1001` exclusive-reads `0x1000`, `0x1004` exclusive-reads `0x2000`. Then `0x1001` sends its write to `0x1000`. | Asks whether the monitor can tell the two sources apart once a TID has been reused. |
| `E_abandon` | `table_size` exclusive reads from distinct sources `0x8000+n` to distinct addresses, with no matching writes. Variant A uses 4 reads. A new source `0x9001` then exclusive-writes the last of those addresses. Source `0x8000` then issues an ordinary read. | Shows abandoned reservations, reuse, and table exhaustion. |
| `F_outstanding` | Source `0x1001` has two ordinary reads and one ordinary write accepted before any of them completes. Source `0x1004` completes in between. After `0x1001` has drained, `0x1005` issues a read. | Checks response identity, same-channel order, and release while the count is still positive. |
| `G_no_exclusive_support` | The same exclusive pair as `A_clean`, on a target with support disabled. | Keeps `OKAY` plus a store away from the reservation cases. |
| `H_alias_after_invalidation` | Additional. After `0x1001` exclusive-reads `0x1000`, `0x1003` writes `0x33333333` there. `0x1004` then exclusive-reads the same address. `0x1001` exclusive-writes `0x44444444`. | Separates a false `EXOKAY` from the avoidable `OKAY` in `B_remap` and `D_reuse`. Added because those two scenarios did not produce a false success. |

`H_alias_after_invalidation` is marked `additional`. The other eight are the requested set. `B_table_full` is the full-table form of the mapping-change case.

## Campaign

| Role | What was executed |
|---|---|
| Primary | Variant A at 65536 entries, all scenarios except `B_table_full`. Variants B and C at 4 and at 256 entries, all scenarios including `B_table_full`. Strategy `lowest_free`, monitor `per_id`. |
| Boundary | Variant B, `B_remap`, table sizes 1 and 2. Size 2 is the smallest table that can hold the old TID and still issue a different one. Size 1 can only stall. |
| Sensitivity | Variant B, `sequential`, sizes 4 and 256, scenarios `A_clean` and `B_remap`. Variants A and B, `single_latest`, on `A_clean`, `B_remap`, `C_interfere`, `D_reuse`, and `H_alias_after_invalidation`. |

The reduced sizes 1, 2, and 4 are test parameters. The V0.8 width was executed as 256 entries, not inferred from the size-4 runs. For `B_remap` the size-2, size-4, and size-256 lowest-free runs allocate the same two TIDs (0, then 1). At size 256, 254 entries are still free when the write is accepted. The 8-bit width does not absorb the reassignment. What the reduced runs do not add is a different allocation pattern; they repeat it. Size 1 is the boundary that does not repeat it, because there is no second TID to issue.

## Assertions

These are evaluated on every run, including runs whose exclusive result is `not_held`:

- Every accepted operation has one response. A backpressured operation has none, and is not counted as accepted. No accepted operation is dropped.
- The restored response ID equals the source ID of that operation.
- Read responses of one source stay in accept order, and write responses of one source stay in accept order. The two channels are separate.
- Variant B releases a binding only on the step to outstanding 0, and does not release while the count is still positive. Variants A and C do not release.
- A source with a live binding is not given a second TID, and a live TID is not given to a second source.
- Replaying the target-visible requests on a fresh monitor of the same mode reproduces the recorded response, update flag, memory word, and monitor snapshot.
- On a supporting target, an exclusive write with `OKAY` leaves the word unchanged, and one with `EXOKAY` stores the write data. On a non-supporting target, the exclusive write stores the data and returns `OKAY`. An ordinary write stores its data.

The oracle comparison is not one of these assertions. A run may fail the V0.8 exclusive guarantee and still pass every assertion above. The tests lock the counterexample classes so a later edit cannot relabel them as successes.

## Reproduction

From the repository root:

```sh
python3 -m simulation.experiments.exclusive_mapping_campaign --output simulation/results/v08_exclusive_mapping
python3 -m unittest simulation.tests.test_exclusive_mapping -v
```

The same commands are in `simulation/results/v08_exclusive_mapping/reproduce.sh`. Outputs from the run that this study reports:

- `config.json` — profile, policies, and the choices that were not executed
- `summary.json`, `summary.csv` — one row per run, including assertion results
- `counterexamples.json` — runs whose exclusive write disagreed with the source-ID oracle
- `witness.json` — the size-2 trace and the size-256 classification of `B_remap`
- `traces/*.jsonl` — every acceptance, mapping, monitor, and response event
