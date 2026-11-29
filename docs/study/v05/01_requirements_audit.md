# V0.5 requirements audit

**Status:** Phase 1 evidence audit. This is not a specification-compliance claim.
**Draft:** `UCIe-S_AXI_Fehlerspezifikation (6).pdf`, printed header **Entwurf V0.5**, 30 October 2026, 18 pages. The filename suffix is not the version.
**Inventory:** 99 explicit IDs. The row-level classification is `requirements_matrix.csv`.

The draft describes the system under investigation. It does not override this audit, and earlier reports, citations, or passing tests are not treated as proof that a requirement matches an original specification.

## Classification

| Status | Rows | Meaning |
| --- | ---: | --- |
| `verified` | 5 | The stated behavior follows the cited original under its own conditions. |
| `conditional` | 25 | The original supports only part of the wording, or only under a stated configuration. |
| `project_policy` | 54 | A legal project or bridge choice, not a requirement of UCIe or Arm. |
| `unresolved` | 8 | A required source fact is absent, so no normative answer is given. |
| `contradictory` | 5 | The wording conflicts with the original or overstates it. |
| `unsupported` | 2 | No applicable original rule was found, and the missing source does not establish it either. |

Model assumptions are not given a requirement ID. They are identified in the code and uncertainty columns and collected below. Passing tests show that the model implements its own assertions.

## Boundaries

| Layer | What it is | What V0.5 proposes | What the current tree implements |
| --- | --- | --- | --- |
| AXI4 memory-mapped | IHI 0022 behavior retained by later issues for the cited response, burst, ordering, and exclusive rules | Default master and target interfaces | Fault-handling AXI4 path |
| AXI5-only | Poison, interface parity, and other properties in IHI 0022L; TWAKEUP and stream parity in IHI 0051B | Explicitly outside the default | Separate AXI5-MM-P1 and AXI5-Stream experiments |
| AMBA AXI-Stream | IHI 0051B transfer, packet, qualifier, and ordering rules | Optional internal bridge encoding, `Continuous_Packets=False`, 512-bit data | AXIS-P1-Continuous: 128-bit data and `Continuous_Packets=True` |
| UCIe Streaming over FDI | Adapter flit format and FDI/RDI, not AXI-Stream | 256-byte Format 6, project 512-bit FDI | Executable Format 5/6 geometry and an abstract wire time |
| Bridge encoding | Project packet, poison, response, and retry choices | STR, POI, ERR, MST | Named study policies, not the V0.5 STR/POI map |

## Priority findings

### Format 6 and Optional Bytes

UCIe 2.0 §3.3.4 and Table 3-6 define Format 5 as the latency-optimized 256-byte format without Optional Bytes and Format 6 as the format with them. Streaming support is optional and negotiated. Figure 3-21 gives Streaming Format 5 a 236-byte protocol region, with 120 bytes in the first half. Figure 3-25 gives Streaming Format 6 a 250-byte protocol region, with 124 bytes in the first half. The other six bytes are the two-byte header and four CRC bytes.

D2D-06 and POI-09 choose to send the extra protocol bytes as zero. That is permissible identical bridge behavior, but it removes the extra capacity. The executable model does the opposite when a message uses more than 236 protocol bytes. The measured Format 6 timing advantage therefore does not apply to the V0.5 zero-fill profile.

### CRC coverage

The draft still says Optional Byte CRC coverage is unconfirmed, on printed pages 10, 15, and 16. UCIe 2.0 §3.3.4 states that CRC0 is calculated over flit bytes 0–125 and CRC1 over bytes 128–253. Figure 3-25 places the Streaming protocol bytes, including the Optional Bytes, inside those ranges. Section 3.7 defines the 16-bit polynomial and its three-bit random detection guarantee. POI-03’s reason is contradictory. Carrying poison in the ordinary payload may remain a project choice, but it is not required by uncertainty about CRC. The model does not execute the LFSR; it uses a CRC pass/fail flag. UCIe 3.0 was not used for this classification.

### Half-flit delivery

Section 10.2.5 and Table 10-3 define `pl_flit_cancel` for latency-optimized formats. The Protocol Layer may consume a 128-byte half whose CRC succeeded. If the other half fails, replay must not let the first half be consumed again: the adapter cancels it or withholds `pl_valid`.

The model’s `half` delivery can forward a completed first-half slice before CRC1 is known, but it has no cancel signal and no suppression of a replayed first half. A later full-flit acceptance check is not the same rule. Half-delivery results are timing and packing evidence, not evidence that an architectural effect is safe. The `full` policy avoids this path.

### FDI

Figure 10-26 confirms four ordered transfers for a 256-byte flit on a 64-byte datapath. Transfers need not be consecutive. A 512-bit FDI width is a legal configuration, not a UCIe default, and the presentation that fixes it for this project is absent. Section 10.2.4 uses ready/valid handshakes. The Protocol Layer cannot insert bubbles after a multi-cycle flit starts, while adapter backpressure may stall it. Receive traffic has no Protocol Layer backpressure. None of that handshake is implemented.

### Credits and replay

CRD-01 through CRD-07 describe a generic mainband credit account and a credit-return field in the Format 6 header. Table 3-5 contains protocol, stack, sequence, and Ack/Nak fields, not that generic field. Management-transport CRD bytes and retimer credits are separate mechanisms. Retimer credit is one 256-byte unit and applies only when a retimer is present. Presence is unknown.

The one-credit-per-transport-flit pool is a model assumption. Its conservation tests do not validate CRD-07.

Section 3.8 incorporates PCIe Flit Mode retry by reference and then states the UCIe differences used here: no selective NAK, 8-bit sequence numbers with a maximum of 255, replay timeout at 375 flit-times, at most 127 outstanding unacknowledged flits, sequence handshake on every Active entry, and invalid Ack/Nak or explicit sequence zero as an uncorrectable internal error. The PCIe base text is not in this repository, so exhaustive duplicate and rollover behavior remains unresolved. Replay-timer timeout is correctable. D2D-05’s mandatory second failure to LinkError is not a UCIe rule.

### Retrain, LinkError, and reset

Section 10.3.3.4 allows adapter Retrain after an implementation-specific CRC or parity threshold. It also says the Protocol Layer must not request Retrain on FDI except in Raw Format. D2D-05 therefore cannot be implemented as a Streaming bridge FDI request.

LinkReset and Disabled require a best-effort drain but must not wait indefinitely; pipelines and retry buffers are then flushed. Nonterminal LinkError has a minimum 16 ms residency. The upper layer must clean its datapath. UCIe does not define the resulting AXI response. Local SLVERR is project policy.

### AXI completion, ordering, stream, poison, and exclusive access

IHI 0022L A3.1.2 prohibits ending a transaction early. A2.3.2.1 places `BVALID` after the accepted address and the accepted final write transfer. A3.3.2 requires every read beat, with invalid data on SLVERR or DECERR. A5.3 orders responses within one channel and one ID; it does not order read responses against write responses merely because the IDs match. Table A3.32 makes `Consistent_DECERR` a cache-line rule.

IHI 0051B §2.5 defines a position byte as `TKEEP=1` and `TSTRB=0`. Section 2.9 does not guarantee TUSER when `TKEEP=0`. Section 3.3 says `Continuous_Packets=True` forbids position bytes and interleaving. `False` permits them; it does not require interleaving. Section 4.2 forbids stream reordering generally.

IHI 0022L A16.1 defines native poison width as `ceil(DATA_WIDTH/64)`, one bit per aligned 64-bit granule, independent of the error response. The draft appendix states the ceiling formula, but POI-06 and POI-07 still couple poison to SLVERR. That coupling is policy. A16.2 defines AXI5 `Check_Type`; IHI 0051B §2.3 and Chapter 5 define TWAKEUP and stream parity. All are outside the proposed AXI4 default.

A6.3.3 requires exclusive alignment and a power-of-two total size of 1–128 bytes, in addition to the 16-transfer limit. EXC-01 does not state the complete restriction. EXC-08’s uniform SLVERR is stricter than per-beat RRESP. EXC-06 leaves use of exclusives unresolved.

## Explicit model assumptions

- The 8-byte bridge header occupies the protocol region. It is not a UCIe header field.
- `separate`, `dense`, flush time, and one credit per 256-byte transport flit are study choices.
- `half` delivery has no `pl_flit_cancel` semantics.
- Replay limit 3 is a parameter. Section 3.8 recommends the PCIe rule for speeds at or below 32 GT/s but does not restate that integer.
- Instant shared-state cancellation is not a wire protocol.
- Late-response matching uses bridge token and generation because AXI ID reuse defeats WDT-04’s literal rule.
- AXI5 poison target policies and AXIS sink models are study choices.
- Campaign watchdog times are shortened simulation configuration, not the 1 ms draft start.
- Existing AXIS-P1 and AXI5-MM-P1 profiles are not the V0.5 STR or POI profiles.

## Preserved TBD parameters

`DATA_WIDTH`, `ADDR_WINDOW`, `MST_RETRY_DELAY`, `MST_RETRY_REGION`, `TDEST_WIDTH`, `WDT_MST_TIMEOUT`, replay depth, retry timeout, FIFO depth, Early Credit Return default, and the system-clock conversion of the 1 ms watchdog remain TBD. Draft starting values that are explicit—not TBD—include read-retry bound 2, write-retry bound 0, consecutive-error bound 3, watchdog escalation 3, CRC threshold `0x0010`, and retry threshold `0x0008`. The two thresholds are bring-up suggestions.
