# Source register

No licensed specification text is copied here. Hashes identify the local files that were read. UCIe page references below are printed page numbers, which match the PDF page numbers for the checked pages.

## Sources used

| Document | Revision | Local file | SHA-256 | Use |
| --- | --- | --- | --- | --- |
| Project draft | Entwurf V0.5, 30 Oct 2026, 18 pages | `UCIe-S_AXI_Fehlerspezifikation (6).pdf` | `870876d1fd477f1fffb5f0a45688f8052d1da83d21f31591b79aff287188bbf8` | Requirement inventory only |
| UCIe | Revision 2.0, Version 1.0, 6 Aug 2024, 516 pages | `UCIe_Specification_rev2p0_ver1p0_final_2024Aug06_public_clean.pdf` | `164e67913d0e206d97e3dc93aa3cc0a4f451ca219865d748a8f91934106361fa` | Normative UCIe baseline |
| UCIe | Revision 3.0, Version 1.0, 5 Aug 2025 | `UCIe_Specification_rev3p0_ver1p0_final_2025Aug05_public_clean [website requests].pdf` | `bdd661db28d99d1f7c0446b086558b5c6d24af68c9f247333e03dc3b8b905d85` | Present, but not used for the classifications; 2.0 is the baseline |
| AMBA AXI | ARM IHI 0022, Issue L, 27 Aug 2025, 320 pages | `docs/specs/amba5/IHI0022L_amba_axi_protocol_spec.pdf` | `20aa5f946df5fa97053689d705959b1ef6a90a88f845fa3b686a53311f680ac1` | AXI5 and cited AXI rules |
| AMBA AXI-Stream | ARM IHI 0051B, ID040921, 9 Apr 2021, 56 pages | `docs/specs/amba5/IHI0051B_amba_axi_stream_protocol_spec.pdf` | `477e232cd3dfb7b5e38370f8e6fb692361cb2321727e936a137c671a45acd2d0` | Stream rules and AXI5-Stream additions |
| Repository instructions | current README | `README.md` | working tree | Model boundaries and named policies |

Issue J and Issue H of IHI 0022, and Issue A of IHI 0051, are present but were not needed: Issue L and Issue B contain the clauses cited for this audit. The draft also cites IHI 0022E. That older issue was not required where Issue L states the same response and completion rule.

## UCIe passages checked

| Topic | Location | Result used |
| --- | --- | --- |
| Format 6 header and optional-byte definition | §3.3.4, Table 3-5, printed pp.79–80 | Formats differ by whether the Protocol Layer fills optional bytes. Streaming header use is restricted. |
| Streaming layouts | Figures 3-21 and 3-25, printed pp.81–82; Table 3-6, p.83 | 236 and 250 protocol bytes; first halves 120 and 124. |
| CRC input and polynomial | §3.3.4 p.80; §3.7 and Figure 3-29 p.91 | Optional Bytes are inside CRC0/CRC1 input. Mismatch invalidates the flit and requests replay. |
| Retry differences | §3.8 pp.92–93 | 375 flit-times, sequence limits, handshake, and PCIe incorporation. |
| Runtime parity | §3.9 p.94 | Software enable plus required Retrain negotiation. |
| Half-flit cancellation | Table 10-3 p.474; §10.2.5 pp.483–484 | First half may be consumed; replay must not consume it twice. |
| FDI mapping | Figure 10-26 p.492 | Four ordered 64-byte transfers. |
| Retrain | §10.3.3.4 p.498 | Protocol Layer must not request FDI Retrain outside Raw Format. Threshold is implementation-specific. Retimer credits reset only if a retimer exists. |
| LinkReset and LinkError | §10.3.3.5 and §10.3.3.7 pp.499–501 | Flush or cleanup rules and 16 ms minimum residency. No AXI completion. |
| Sideband silence | §10.3.3.8 p.501 | 8 ms without response moves RDI to LinkError. |

## Arm passages checked

| Topic | Location | Result used |
| --- | --- | --- |
| Write completion | IHI 0022L A2.3.2.1 | Address and final write transfer precede `BVALID`. |
| Burst and error data | A3.1.2, A3.3.2 | No early termination; all read beats return. |
| Consistent DECERR | Table A3.32, printed pp.63–64 | Per cache line. |
| Ordering | A5.3.4–A5.3.7 | Same channel and same ID. |
| Exclusive access | A6.3 | Alignment, size, attributes, monitor, and ID match. |
| USER placement | A12.5 and A12.5.3 | User-defined, with a placement recommendation. |
| Poison | A16.1 Tables A16.1–A16.2, printed p.265 | `ceil(DATA_WIDTH/64)`, independent of error response. |
| Interface parity | A16.2.1 Table A16.3 | AXI5-only and default off. |
| Stream position and user bits | IHI 0051B §§2.5 and 2.9 | Position-byte encoding; no TUSER guarantee when `TKEEP=0`. |
| Continuous packets | §3.3, printed p.38 | True forbids `TSTRB` and interleaving. |
| Stream order, parity, wakeup | §§2.3, 4.2, and 5 | No reordering; AXI5-Stream additions are optional and default off. |

## Draft limitation and independent correction

Printed page 16 says the original UCIe specification was not available to the draft review and that public tutorials, articles, and vendor documents were used instead. Page 5 also says the bring-up order must still be confirmed against UCIe 2.0. Both original public revisions are present locally. The checks above supersede the draft’s statement that Optional Byte CRC coverage remains open. They do not supply the missing IP or presentation facts.

## Sources not available

| Missing fact | Where it blocks a conclusion |
| --- | --- |
| Synopsys controller and PHY version and databook | Register names, native counters, Format 6 capability, retry depth and timeout, runtime-link-test automation |
| Architecture presentation | Numeric credits, FIFO depths, clock rates, and confirmation of the 512-bit FDI choice |
| PCIe Base Specification Flit Mode retry chapter | Exhaustive sequence, duplicate, rollover, and explicit-sequence rules incorporated by UCIe §3.8 |
| AoU 0.8 text | Any claim that the bridge mapping or FDI behavior is AoU-conformant |
| Retimer presence | Whether retimer credit initialization and reset apply |
| `DATA_WIDTH`, address window, retry regions, delays, TDEST width, and master-WLAST timeout | Parameters the draft itself leaves TBD |

UCIe 1.0, 1.1, and 1.1 errata were not used. No rule was inferred from a tutorial or from an earlier project report.
