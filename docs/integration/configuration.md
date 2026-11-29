# Configuration

Header: [`include/nuvus/aou/bridge_config.hpp`](../../include/nuvus/aou/bridge_config.hpp).
`BridgeConfig` is a plain struct passed to the constructor. `validate()` returns
the list of problems; the constructor throws `std::invalid_argument` listing them.

Defaults equal the standalone model defaults (`ucie::Config{}` plus the AoU 0.8
Basic Profile binding settings of the `aou08_*` experiments), so a bridge and a
standalone run with the same workload give the same fates and timing (verified,
see verification.md). The one deliberate difference is `diagnostics.trace`
(`Summary` instead of `Transactions`) to limit trace memory in long embedded
runs; trace level does not change behaviour.

These are **study values, not normative UCIe numbers**, except the UCIe 2.0
durations noted in README.md (replay 375 flits, LinkError residency 16 ms,
sideband timeout 8 ms).

## Elaboration-time vs. runtime

All fields are elaboration-time unless listed here. Runtime-modifiable:

| Parameter | Method |
|---|---|
| `diagnostics.trace` | `set_trace_level()` |
| `recovery.duplicate_commit` | `set_duplicate_commit_policy()` |
| `timeout.timeout_ns` (if `timeout.enabled`) | `set_transaction_timeout()` |
| fault schedule | `schedule_fault()`, `load_fault_scenario()` |
| callbacks | `on_event()`, `on_transaction_complete()` |

## Parameters

| Group.field | Default | Meaning |
|---|---|---|
| `axi.data_bytes` | 32 | AXI data width in bytes (32/64/128) |
| `axi.resource_planes` | 1 | AoU resource planes (1..4) |
| `axi.max_outstanding` | 8 | admitted, unfinished transactions in the model |
| `axi.request_queue_entries` | 8 | AXI/AoU request queue depth |
| `axi.response_queue_entries` | 8 | completion queue depth |
| `axi.default_id` | 0 | AxID without extension |
| `axi.issue_mode` | `Pipelined` | `Serialized` = admit only after all earlier transactions are classified and the link is idle (standalone `wait_for_previous`) |
| `link.clock_period_ns` | 1.0 | model clock; all `*_cycles` are multiples |
| `link.serialization_cycles` | 4 | flit serialization time; **link bandwidth** = flit size / (serialization_cycles x clock_period) scaled by throttle/degradation |
| `link.propagation_cycles` | 2 | **link latency** one way |
| `link.buffer_cycles` | 1 | RX buffer delay |
| `link.fdi_bytes` | 64 | FDI width (32/64/128/256 B) |
| `link.fdi_stall_cycles` | 0 | FDI stall |
| `link.tx_buffer_entries` / `rx_buffer_entries` | 16 / 16 | adapter buffers |
| `link.retry_buffer_entries` | 32 | retry buffer (sets MAX_UNACKNOWLEDGED_FLITS with `replay.max_unacknowledged`) |
| `link.credit_granules` | 64 | AoU receive credits per message-type pool (8..65535; must hold one full-width data message) |
| `link.early_credit_return`, `credit_update_threshold` | true, 1 | credit return behaviour |
| `timing.axi_handshake_cycles` | 1 | AXI VALID/READY |
| `timing.arbitration_cycles` | 1 | AXI port arbitration |
| `timing.aou_pack_cycles` | 2 | AoU packing (both directions) |
| `timing.target_accept_cycles`, `target_commit_cycles` | 2, 4 | before the far-side TLM call |
| `timing.target_response_cycles` | 2 | after the far-side TLM call |
| `timing.completion_cycles` | 1 | response handshake |
| `timing.response_ready_delay_cycles` | 0 | manager BREADY/RREADY backpressure |
| `timing.activation_timeout_ns` | 100000 | AoU activation timeout |
| `replay.replay_timeout_flits` | 375 | replay timer |
| `replay.replay_limit` | 3 | replays before retrain |
| `replay.max_unacknowledged` | 127 | cap |
| `recovery.policy` | `Discard` | see bridge_config.hpp; `LocalSlverr` is recommended for an always-answering bridge |
| `recovery.master_retry` | `Abort` | ERR-07 manager retry policy |
| `recovery.retrain_preserves_retry` | true | |
| `recovery.retrain_ns`, `link_reset_ns`, `reactivation_ns` | 5000, 10000, 2000 | recovery dwell times |
| `recovery.link_error_residency_ns`, `sideband_timeout_ns` | 16e6, 8e6 | UCIe 2.0 values |
| `recovery.local_slverr_on_link_error` | false | ERR-05 independent of policy |
| `recovery.discard_late_responses` | true | WDT-04 |
| `recovery.cancel_remote_on_local_close`, `cancel_latency_ns` | false, 0 | model cancel assumption |
| `recovery.duplicate_commit` | `Suppress` | second delivery of one transaction to the target |
| `recovery.permit_unsafe_reissue` | false | must be set for `AutoRetry` or `BlindRetry` |
| `timeout.enabled`, `timeout_ns`, `escalate_after`, `during_recovery` | false, 1e6, 3, true | **transaction timeouts** (WDT-03) |
| `faults.seed` | 1 | **random seed** of the model RNG |
| `faults.random_fault_probability` | 0 | per-flit CRC corruption probability |
| `faults.scenario_file` | "" | fault scenario loaded at construction |
| `diagnostics.trace` | `Summary` | trace level of the model's trace buffer |
| `diagnostics.expose_bridge_diagnostics`, `use_diagnostics_in_classifier` | false, false | observer C/D diagnostics |
| `diagnostics.transaction_capacity` | 4096 | retained transaction records (1..1048576) |
| `diagnostics.report_directory` | "" | write report files at `end_of_simulation()` |
| `model_yaml` | "" | expert overlay in the standalone YAML format |

## Application order and the YAML overlay

1. model defaults, 2. typed fields, 3. `model_yaml` (standalone simulator
format, e.g. [configs/automotive.yaml](../../configs/automotive.yaml) or
[integrations/coside/configuration/bridge_model_overlay.yaml](../../integrations/coside/configuration/bridge_model_overlay.yaml)),
4. structural requirements of the bridge, 5. validation.

The structural requirements are: AoU 0.8 Basic Profile data path on, single
in-flight slot off, CRC and retry on, streaming FDI, no AoU shutdown after run,
no executable-flit-format / AXI-bridge V0.5 / AXIS / AXI5 profiles, Format 6. A
YAML value that contradicts them is overridden and reported in
`configuration_notes()`. A YAML file selecting `auto_retry`/`blind_retry` is
refused unless `permit_unsafe_reissue` is set.

## SystemC CCI evaluation

The Accellera SystemC Configuration, Control and Inspection standard
(SystemC CCI 1.0) lets a tool browse and set `cci_param`s by hierarchical name. Benefits for COSIDE: parameters
could be edited in a generic tool property view if COSIDE supports CCI
brokers. Costs: a mandatory extra library (cci-1.0), which is not part of every
SystemC distribution, and a second configuration path to keep consistent.

**Decision: no CCI dependency now.** The configuration is a typed C++ struct
plus optional YAML, which any environment can drive from its own property
system (for example by generating the `BridgeConfig` initialisation from symbol
parameters). An optional CCI adapter can be added later without touching the
bridge: a small module that owns `cci_param`s and builds the `BridgeConfig`
before the bridge is constructed. Whether COSIDE consumes CCI parameters is an
open question for COSEDA.
