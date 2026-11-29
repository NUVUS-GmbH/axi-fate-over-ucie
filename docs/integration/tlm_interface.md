# TLM-2.0 interface

Header: [`include/nuvus/aou/axi_over_ucie_bridge.hpp`](../../include/nuvus/aou/axi_over_ucie_bridge.hpp),
extension: [`include/nuvus/aou/axi_extension.hpp`](../../include/nuvus/aou/axi_extension.hpp).

## Sockets

| Socket | Type | Interfaces |
|---|---|---|
| `target_socket` | `tlm::tlm_target_socket<NUVUS_AOU_TLM_BUSWIDTH>` | `b_transport`, `nb_transport_fw` (base protocol), `transport_dbg`, `get_direct_mem_ptr` (always refuses) |
| `initiator_socket` | `tlm::tlm_initiator_socket<NUVUS_AOU_TLM_BUSWIDTH>` | the bridge calls `b_transport` and `transport_dbg`; `nb_transport_bw` from the far side is ignored with a warning |

`NUVUS_AOU_TLM_BUSWIDTH` is the TLM socket `BUSWIDTH` template argument
(default 32, CMake option of the same name, exported as a compile
definition). It must match the sockets the bridge is bound to. It is unrelated
to the AXI data width, which is `BridgeConfig::axi.data_bytes`. Both sockets
must be bound (SystemC reports an elaboration error otherwise).

### Blocking transport (`b_transport`)

1. The annotated delay is waited (`wait(delay)`, then `delay = 0`): the model
   is timed, not loosely timed. The caller must be an `SC_THREAD`.
2. The payload is mapped and admitted, or rejected at once (see below).
3. The caller waits until the model has finished the transaction, i.e. it has
   been classified and no manager retry is pending for it.
4. Status, read data and (if attached) the `AxiExtension` outcome are written.

Any number of initiator threads may call `b_transport` concurrently; that is
how multiple outstanding transactions are produced with the blocking API.

### Non-blocking transport (`nb_transport_fw`, base protocol, AT)

* `BEGIN_REQ`: the bridge acquires the payload (if it has a memory manager),
  queues it for admission at `now + delay`, and returns `TLM_UPDATED` with
  `END_REQ`. Requests are never back-pressured at the TLM level; admission
  limits apply inside the model (`axi.max_outstanding`, queue depths).
* The response is sent with `nb_transport_bw(BEGIN_RESP)`. The bridge honours
  the response exclusion rule (no new `BEGIN_RESP` before `END_RESP` /
  `TLM_COMPLETED`). Responses go out in completion order, which can differ from
  request order for different AXI IDs, as allowed by TLM-2.0 and AXI.
* After the response phase the bridge releases the payload.
* A rejected request is answered the same way (`BEGIN_RESP` with an error status).

### Debug transport and DMI

`transport_dbg` is forwarded to the far side in zero time, bypassing the link,
faults and fate classification. `get_direct_mem_ptr` always returns `false` with
`DMI_ACCESS_NONE` for the whole address range: a direct pointer would bypass the
link model.

## Request mapping

Every TLM transaction is exactly one AXI transaction (one fate-classified
unit). The bridge never splits, merges or silently changes a transaction.

**Without `AxiExtension::explicit_burst`**, the bridge chooses an INCR burst
that covers exactly `[address, address + data_length)`: the largest
`AxSIZE <= log2(axi.data_bytes)` for which the burst end is aligned and the beat
count is at most 256. The first beat may be unaligned (narrow), as AXI allows.
Examples on a 32-byte bus: 4 B at 0x1000 -> 1 x 4 B; 256 B at 0x1000 -> 8 x 32 B;
12 B at 0x2004 -> 1 x 16 B beat starting unaligned; 255 B at 0x5001 -> 8 x 32 B.

**With `explicit_burst`**, `len`/`size`/`burst` are used as given and
`data_length` must equal the burst span (`aligned(address) + (len+1) << size - address`).

Byte enables become WSTRB bits per byte lane; the far side receives byte
enables built from the WSTRB bits it decoded (omitted when all bytes are
enabled). For reads, byte enables restrict which bytes of the initiator's
buffer are written; the AXI read itself still covers the whole burst.

AXI ID: `AxiExtension::id` if `id_valid`, else `axi.default_id` (default 0, so
an initiator without the extension gets in-order completion of everything it
issues). The ID is the AoU 0.8 Basic Profile 10-bit ID.

### Supported AXI subset (AoU 0.8 Basic Profile memory binding)

| Feature | Support |
|---|---|
| Read / write | yes |
| Burst type | INCR; FIXED only with one beat (identical on the wire); WRAP rejected |
| Burst length | 1..256 beats |
| Beat size | 1 byte .. `axi.data_bytes` (32/64/128 B, i.e. 256/512/1024-bit) |
| Unaligned start, narrow transfers | yes |
| Byte enables / WSTRB | yes (any pattern within the transfer lanes) |
| 4 KiB boundary | crossing transactions are rejected (AXI rule; not split) |
| AxID | 0..1023; per-ID ordering by the AoU binding |
| Multiple outstanding | yes, up to `axi.max_outstanding` in the model |
| AxLOCK (exclusive) | carried; the far-side target owns the exclusive monitor (see below) |
| AxPROT, AxCACHE, AxQOS, AxUSER, resource plane | carried end to end |
| WUSER / RUSER / BUSER | not exposed (sent as 0) |
| AXI5 atomics, poison, trace, AXI-Stream | not on this path (separate standalone profiles of the model) |
| Streaming width < data length | rejected |
| `TLM_IGNORE_COMMAND` | rejected with `TLM_COMMAND_ERROR_RESPONSE` |

### Rejections (never silent)

| Cause | TLM status |
|---|---|
| WRAP burst, FIXED with >1 beat, size > bus, span mismatch, 4 KiB crossing, >256 beats needed, streaming width | `TLM_BURST_ERROR_RESPONSE` |
| `TLM_IGNORE_COMMAND` | `TLM_COMMAND_ERROR_RESPONSE` |
| Address range wraps | `TLM_ADDRESS_ERROR_RESPONSE` |
| AxID > 1023, PROT/CACHE/QOS out of range, resource plane not configured, AoU encoding refuses an attribute, transaction capacity exhausted | `TLM_GENERIC_ERROR_RESPONSE` |

A rejected transaction never reaches the model or the far side, does not
consume a transaction index, sets `AxiExtension::completion = Rejected` with a
`reject_reason`, and emits `EventKind::TransactionRejected`.

## Response mapping (towards the initiator)

| Model outcome | TLM status | `resp` | `resp_source` | `completion` |
|---|---|---|---|---|
| Target OKAY | `TLM_OK_RESPONSE` | `Okay` | `Target` | `TargetResponse` |
| Target EXOKAY | `TLM_OK_RESPONSE` | `ExOkay` | `Target` | `TargetResponse` |
| Target SLVERR | `TLM_GENERIC_ERROR_RESPONSE` | `SlvErr` | `Target` | `TargetResponse` |
| Target DECERR | `TLM_ADDRESS_ERROR_RESPONSE` | `DecErr` | `Target` | `TargetResponse` |
| Local SLVERR on LinkError (ERR-05) | `TLM_GENERIC_ERROR_RESPONSE` | `SlvErr` | `Bridge` | `LocalError` |
| Local SLVERR after watchdog (WDT-03) | `TLM_GENERIC_ERROR_RESPONSE` | `SlvErr` | `Watchdog` | `LocalError` |
| No AXI response (policy Discard/ExplicitUnknown/NoAutoRetry) | `TLM_GENERIC_ERROR_RESPONSE` | `None` | `None` | `NoResponse` |

Read data is copied into the initiator's buffer only for an OKAY/EXOKAY target
response. A real AXI manager would stay blocked forever on a discarded
transaction; a TLM initiator cannot, so the bridge returns `NoResponse` as an
error. That return is an artefact of the TLM boundary, not an AXI response.

The extension also reports the four fate labels (`fate[A..D]`), the
`transaction_index`, `effective_id`, `software_retries`, `watchdog_fired`,
`link_down_observed` and `explicit_unknown`.

## Far-side calls (initiator socket)

At the model's architectural commit point (after `target_accept_cycles` and
`target_commit_cycles`) the bridge calls `b_transport` once with:

* command, address, data, byte enables as decoded from the wire;
  `data_length = streaming_width = burst span`; `dmi_allowed = false`;
* an `AxiExtension` with `explicit_burst = true`, `len`, `size`, `burst = Incr`,
  `id`, `lock`, `prot`, `cache`, `qos`, `user`, `resource_plane`,
  `transaction_index`, and `resp = None`.

The target may `wait()`; a returned delay is waited too. Then
`target_response_cycles` and the return path follow. Target status mapping:
`TLM_OK_RESPONSE` -> OKAY (EXOKAY if the target set `ext.resp = ExOkay`);
`TLM_ADDRESS_ERROR_RESPONSE` -> DECERR; any other status -> SLVERR
(`TLM_INCOMPLETE_RESPONSE` also issues a warning). For an exclusive write, a
target that sets `ext.resp = Okay` explicitly reports a failed exclusive (no
update; ground-truth commit count not advanced). An AXI-unaware target that
ignores the extension behaves as a normal memory.

The model serves the far side in order (one `AxiTarget` process), as in the
standalone model: a slow target delays later transactions.

## Memory management and lifetime

* `b_transport`: the payload is used only during the call.
* `nb_transport`: `acquire()` at `BEGIN_REQ`, `release()` after the response
  phase. Payloads without a memory manager must stay valid until then.
* The bridge never takes ownership of an initiator extension and never adds
  one to an initiator payload. The far-side payload and its extension are the
  bridge's own and are removed before destruction.
* Write data is copied into the model at admission; the initiator buffer is
  not read afterwards. Any later re-execution (e.g. a duplicate delivery after
  a reissue) uses the data decoded from the modeled wire.

## Ordering

Same AxID: the target sees transactions in admission order (tested). Different
AxIDs: no ordering guarantee, as in AXI. Reads and writes are independent AXI
channels, so a read may overtake a write even with the same ID.
