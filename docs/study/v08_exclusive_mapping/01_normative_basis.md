# Normative basis for the V0.8 exclusive-ID experiment

Stand: 9 November 2026. This note records what was read in the source documents before the model was written. The earlier review in `docs/study/v08_review/` was used only as a map. The sentences below were checked against the PDFs named here.

## Documents

| Role | File | Identity inside the file | SHA-256 |
|---|---|---|---|
| Draft under test | `UCIe-S_AXI_Fehlerspezifikation_V8.pdf` | UCIe-S AXI zu AXI Fehlerspezifikation, Entwurf V0.8, 30.10.2026, 24 PDF pages. Scope line on PDF page 1: AXI4 to AXI4 over UCIe-S. | `c813793e2e6f288e325e66c4c5f22a4e549cc88e56a8047fb3c2e47de276b320` |
| AXI4 source used here | `docs/specs/amba5/IHI0022H_amba_axi_ace_protocol_spec.pdf` | The title page says **ARM IHI 0022F.b (ID122117)**. The change history on PDF page 2 dates Issue F.b to 21 December 2017 and says it has no content change from the F EAC-0 release. 440 PDF pages. | `7ceed43623b3bc9baf8ea3717bbcf68494dec1f6efd065b38a77c7241e7dc19d` |
| Not the AXI4 source | `docs/specs/amba5/IHI0022L_amba_axi_protocol_spec.pdf` | Cover: ARM IHI 0022, Issue L, 27 August 2025. PDF page 2 records that Issue J, 1 March 2023, removed the AXI3, AXI4, AXI4-Lite, ACE, and ACE5 content. | `20aa5f946df5fa97053689d705959b1ef6a90a88f845fa3b686a53311f680ac1` |

The filename `IHI0022H_...` is not the document's revision. Issue H is a later entry in the Issue L history (31 March 2020). That revision is not the file that was opened. This experiment cites the file as **ARM IHI 0022F.b, ID122117**.

Issue L still contains an exclusive-access chapter at A6.3. That chapter sits in a specification from which AXI4 was removed in Issue J. V0.8 Anhang A.5, row 7, cites IHI 0022 L A6.3.3 and A6.3.4 for the exclusive limits, and row 11 cites IHI 0022 E A7.2.4. Issue E was not opened: the local file whose name looks like Issue H is F.b, and no separate Issue E file was used. AXI4 exclusive behavior in this experiment is taken from F.b Part A, A7.2 and A7.4.

PDF page numbers below are counted from 1. For V0.8 they match the printed "Seite". For F.b the printed page is also given.

## What V0.8 actually requires

Section 5.5, PDF page 12, describes an exclusive read (`AxLOCK = 1`) as making the target monitor remember the address and the ID. The matching exclusive write succeeds, with `EXOKAY` and a store, when nobody has written that address in between. Otherwise the target returns `OKAY` and leaves the data unchanged. The same paragraph says `AxLOCK`, the ID, and the attributes must pass through unchanged.

That success paragraph does not mention a target with no exclusive monitor. F.b A7.2.5 does, and is applied separately below. The paragraph also does not say how long a compressed ID binding lives.

The operative ID rules are:

**EXC-07, PDF page 12.** The AXI ID of the exclusive read and of the associated write must be preserved through the bridge, because the exclusive monitor works per ID. The mapping onto TID in section 5.7 is unique, reversible, and shared by reads and writes (IDM-05).

**IDM-04, PDF page 14.** In TABLE mode, used when the AXI ID is wider than 8 bits, the source bridge allocates TIDs from a table of up to 256 entries. An entry holds the full AXI ID, an outstanding-transaction counter, and a zombie flag. A TID is allocated on the first outstanding access of an AXI ID and remains occupied while the counter is greater than 0. The same AXI ID receives the same TID while it is outstanding.

**IDM-05, PDF page 14.** The table is shared by reads and writes, so equal `AWID` and `ARID` values receive the same TID. The sentence then says that this secures the exclusive accesses of EXC-07.

**IDM-08, PDF page 14.** The destination bridge uses the TID as `AWID` and `ARID` toward the subordinate. The subordinate reflects it in `BID` and `RID`. In TABLE mode the subordinate sees only the 8-bit TID.

**IDM-06, PDF page 14.** A new AXI ID that does not fit in a full table is stalled, and is not discarded. An AXI ID that already has an entry continues.

**Section 8, PDF page 19.** The ID-mapping test says that an exclusive pair with `ARID` equal to `AWID` receives the same TID, and that a full table stalls work and drops nothing.

### Required, permitted, and merely assured

Required by the words that were read:

- While `outstanding_count > 0`, the binding stays and the same source AXI ID keeps the same TID.
- Reads and writes share one table.
- The destination presents that TID as the AXI ID.
- EXC-07 requires the exclusive read and its write to keep a corresponding ID through the bridge.
- The section 8 test expects the pair to be given the same TID.
- A full table applies backpressure and does not drop the new request.

Permitted by IDM-04, and not required by it: releasing the binding when the counter reaches 0. The sentence says the entry remains occupied while the counter is greater than 0. It does not say that the entry is freed at 0, and it does not forbid keeping it longer. An allocator that frees at 0 and one that retains the entry are both compatible with that sentence.

An additional assurance, not a lifetime rule: IDM-05 says the shared table secures EXC-07. Sharing the table makes a simultaneous read and write of one source ID use one TID. It does not say what happens after the read response, when the counter is 0 and the write has not yet been issued. The section 5.5 monitor description says the target keeps the address and the ID across that gap.

Zombie handling (IDM-07) and link reset (IDM-13) were read and were not exercised. EXC-06 still leaves open whether the project needs exclusive access at all. The default there is to pass exclusive accesses through.

## AXI4 exclusive rules used by the model

Source: ARM IHI 0022F.b, ID122117, chapter A7. PDF pages 98–102, printed pages A7-98 through A7-102.

**A7.2.1.** The master performs an exclusive read. Later it performs an exclusive write to the same address with an `AWID` equal to the `ARID` of that read. The write is successful when no other master has written the location since the read, and then it updates memory. It fails when another master has written the location, and then memory is not updated. The monitor hardware monitors one address per transaction ID. A later exclusive read from the same ID moves the monitored address. A master may never send the write half.

**A7.2.2.** A successful exclusive read returns `EXOKAY`, meaning the subordinate recorded the address. A subordinate without exclusive support returns `OKAY` on that read. The master is recommended not to send the write half in that case. The master must not start the write half until the read half is complete. If the write half never comes, the subordinate continues to monitor until another exclusive read starts a new sequence.

**A7.2.3.** A subordinate without exclusive support may ignore `AxLOCK` and returns `OKAY` for both normal and exclusive accesses. A supporting subordinate has monitor hardware. The text recommends one monitor unit per exclusive-capable master ID. The monitor records the address and `ARID` of an exclusive read and watches that location until a write occurs there, or until another exclusive read with the same `ARID` resets the monitor. An exclusive write succeeds only when that address is still monitored for that `AWID`. Success returns `EXOKAY` and updates memory. Otherwise the write returns `OKAY` and does not update memory. The text gives two reasons for that miss: the location was updated, or the monitor was reset to another location.

**A7.2.4.** For a defined exclusive pair the write must repeat the read's burst size, burst length, address, and control signals, and `ARID` must equal `AWID`. The address is aligned to the transaction's byte count. That count is a power of two, at most 128. In AXI4 the burst length is at most 16 transfers. `AxCACHE` must be such that the monitoring subordinate sees the transaction; a cacheable exclusive access is the example of a value that fails this. Breaking these restrictions is UNPREDICTABLE. The minimum monitored region is the transaction itself. A subordinate may monitor a larger region, up to 128 bytes, and may then fail an exclusive access because a neighboring byte was written.

**A7.2.5.** `OKAY` is the response for a successful ordinary access. `EXOKAY` is the response for a successful exclusive access. A subordinate without exclusive support can therefore use `OKAY` to report exclusive failure. The notes distinguish the memory effect: an exclusive write to a subordinate without support always updates memory; an exclusive write to a subordinate with support updates memory only when the exclusive write succeeds.

**A7.4, PDF page 102.** AXI4 removes locked transactions and uses a 1-bit `AxLOCK`. Value `0b1` is an exclusive access. This experiment uses that AXI4 encoding. It does not use an AXI5 `AtomicLoad`, `AtomicSwap`, or `AtomicCompare` operation.

Same-ID response order, used only for the ordinary outstanding path, is the rule in A6.4 (PDF page 91, printed A6-91): responses for one ID on a channel leave in arrival order. Different IDs may complete in any order.

## Hypothesis this basis supports

The hypothesis under test is:

> A shared read/write mapping table, whose bindings need only survive while `outstanding_count > 0`, is sufficient to preserve exclusive sequences.

IDM-04's lifetime sentence makes that lifetime legal. It does not make it mandatory. EXC-07, IDM-08, and the section 5.5 monitor description require the ID seen by the target monitor to keep the read and the write together. IDM-05 asserts that sharing the table provides that property. The experiment asks whether an allocator that does only what the lifetime sentence demands can make EXC-07 fail, and which observable result that failure has.

Three results are kept apart, because V0.8 section 5.5 and F.b A7.2 give them different memory effects:

- An exclusive write at a supporting target that returns `OKAY` and does not update memory. The attempt failed. The data are unchanged by that write.
- An exclusive write at a supporting target that returns `EXOKAY` and does update memory, while the source that issued the write had no surviving reservation of its own. That is a false success relative to source identity.
- An exclusive write at a target with no exclusive support. F.b A7.2.5 permits `OKAY` together with a real store. That case is not evidence about a reservation.

A single failed exclusive write is not, by itself, an AXI violation by the target and is not evidence that software can never complete a later exclusive sequence. F.b allows the target to fail the write when the ID and address it sees are not the monitored pair. V0.8 EXC-05 says software, not the bridge, starts the sequence again.
