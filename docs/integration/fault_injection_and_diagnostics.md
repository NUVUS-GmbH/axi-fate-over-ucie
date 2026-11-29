# Fault injection, fate monitoring and diagnostics

Headers: [`diagnostics.hpp`](../../include/nuvus/aou/diagnostics.hpp),
[`types.hpp`](../../include/nuvus/aou/types.hpp).

The faults are the model's existing fault mechanisms (`World::on_phase`,
`World::apply_timed_fault`, the random CRC campaign). The bridge only exposes
them. As in the standalone study, **targeted faults test reachability of an
outcome under stated assumptions; they do not estimate fault probabilities**.
Faults triggered at `ArchitecturalCommit` use simulator knowledge of the
target's commit, which no real initiator has.

## Scheduling faults

```cpp
nuvus::aou::FaultRequest f;
f.kind = FaultKind::ForcedLinkError;
f.trigger = FaultTrigger::OnPhase;
f.transaction_index = 2;                         // -1: first matching transaction
f.phase = TransactionPhase::ArchitecturalCommit;
bridge.schedule_fault(f);                        // elaboration or runtime

nuvus::aou::FaultRequest t;
t.kind = FaultKind::ForcedRetrain;
t.trigger = FaultTrigger::AtTime;
t.at = sc_core::sc_time(25, sc_core::SC_US);     // absolute; past -> fires at once
bridge.schedule_fault(t);
```

`transaction_index` is the bridge's admission index (0, 1, ...), returned in
`AxiExtension::transaction_index`; `next_transaction_index()` gives the next one.

| Kind | Triggers | Effect (model) |
|---|---|---|
| `SingleBitError` | OnPhase | one CRC-failing flit of `role` -> NAK and replay |
| `RepeatedCorruption`, `CorruptedRequest`, `CorruptedResponse` | OnPhase | every flit of `role` fails CRC (with `fail_retrain`: retrain fails) |
| `BurstError` | OnPhase | `storm_naks` NAKs |
| `DroppedFlit`, `DuplicatedFlit`, `DelayedFlit` | OnPhase | one flit lost / duplicated / delayed by `extra_delay_ns` |
| `AckNakLoss`, `RetryTimeout` | OnPhase | ACK/NAK suppressed (`persistent` optional) |
| `RetryExhaustion`, `ForcedRetrain` | OnPhase (Retrain also AtTime) | retrain request |
| `ForcedLinkReset`, `ForcedLinkError`, `EndpointReset` | OnPhase (first two also AtTime) | destructive recovery |
| `RemoteUnresponsive` | OnPhase | remote never recovers |
| `EmergencyShutdown` | OnPhase, AtTime | emergency shutdown |
| `FastThrottle`, `RateReduction` | OnPhase, AtTime | link rate scaled |
| `CreditLoss`, `TargetSlowdown` | OnPhase | one credit lost / +20 commit cycles |
| `EnterL1`, `ExitL1` | OnPhase, AtTime | L1 (needs `l1_enabled` in the model YAML) |

Unsupported combinations throw `std::invalid_argument`. The model keeps **one
pending recovery command**: a recovery request that arrives while another
recovery is running replaces any request not yet started.

### Randomized faults

`faults.random_fault_probability` corrupts each flit with that probability
using the model RNG seeded by `faults.seed`. Same seed and workload give an
identical run; tested with two instances side by side.

### Fault scenario files

YAML subset of the standalone configs (nested maps, no lists). Entries are
applied in name order. Unknown keys are errors.

```yaml
faults:
  crc_on_first_request:
    kind: single_bit_error        # snake_case FaultKind
    trigger: on_phase             # or at_time
    transaction: 0                # on_phase; -1 = any
    phase: transmitting           # snake_case TransactionPhase
    role: request                 # request | write_data | response
  link_error_at_60us:
    kind: forced_link_error
    trigger: at_time
    at_ns: 60000
```

Optional keys: `corrupt_bits`, `persistent`, `fail_retrain`,
`rearm_each_attempt`, `storm_naks`, `extra_delay_ns`, `throttle_factor`,
`bandwidth_factor`. Examples in
[integrations/coside/configuration/](../../integrations/coside/configuration/).

## Transaction fate monitoring

Every finished transaction carries four fate labels (`COMPLETED`,
`NOT_COMPLETED`, `UNKNOWN`) from the model classifier, one per observer
profile: A AXI only, B + FDI link-down, C + standardized UCIe status, D +
hypervisor metadata. Ground truth (`target_commit_count`) is reported for
evaluation only and is never an input to classification. An OKAY with
`target_commit_count != 1`, or a SLVERR/no response with a commit, is exactly
the ambiguity the model studies.

* `transaction(i)` / `transactions()`: `TransactionRecord` with request,
  completion, response, phase, fates, ground truth, target accesses, duplicate
  suppressions, retries, watchdog, late discards and timestamps.
* `on_transaction_complete(cb)`: called when the initiator gets its response.
* `transaction_complete_event()`: SystemC event for the same moment.
* `statistics()`: counters (admitted, rejected, outstanding, responses by kind,
  fate histograms for A and D, target accesses, duplicates, late target
  accesses, faults scheduled, CRC failures, replays, retrain/link-reset/
  LinkError events, watchdog fires, late discards, internal errors, credit
  problems, link state).
* `write_report(dir)`: the standalone report files (`trace.csv`, `trace.txt`,
  `occupancy.csv`, `link_state.csv`, `aou08_wire.csv`, `result.json`).
  `pass` in that `result.json` means "no internal error and no credit problem".

## Events and callbacks

`on_event(cb, include_trace=false)` delivers `BridgeEvent{kind, time,
transaction_index, name, message}`:

`TransactionAccepted`, `TransactionRejected`, `TransactionCompleted`,
`TargetAccess`, `DuplicateCommitSuppressed`, `DuplicateCommitForwarded`,
`LateTargetAccess`, `LinkUp`, `LinkStateChanged`, `RecoveryCompleted`,
`FaultInjected`, `TransactionTimeout`, `TimeoutEscalation`,
`LocalErrorResponse`, `TransactionAbandoned`, `RetryScheduled`,
`LateResponseDiscarded`, `InternalError`, and with `include_trace` every other
model trace event as `Trace`.

Callbacks run synchronously inside model processes: they must not `wait()` and
must not issue transactions to the same bridge.

## Failures never terminate the host

Faults, timeouts, recovery and model invariant violations are reported as
responses, events, records and statistics; the bridge never stops the kernel.
Configuration errors throw `std::invalid_argument` during construction
(elaboration). A broken model invariant that the model itself throws for
(a bug, not a configured scenario) would propagate as an exception out of
`sc_start()` like any SystemC process exception.

## Duplicate writes and late executions

* `DuplicateCommitPolicy::Suppress` (default): if a reissuing policy delivers
  the same transaction to the target again, the target is not called; the
  first result is reused and `DuplicateCommitSuppressed` is emitted.
* `Forward`: every delivery is executed, reproducing the hazard the model studies.
* `LateTargetAccess`: the target executed a transaction after the initiator had
  already received a local SLVERR (watchdog) or no-response. This is real model
  behaviour (the request was already on its way), and is exactly why such
  transactions are classified `UNKNOWN`.

## Known model counter quirks (pre-existing, preserved)

* In the AoU 0.8 transport path a NAK-triggered replay increments
  `crc_failures` but not `transparent_retries`.
* `TxnWatchdog` records one timeout twice at the same time (it re-scans before
  the staged local SLVERR closes the transaction). `watchdog_fires` and the
  `TransactionTimeout` events therefore count 2 per timed-out transaction, as in
  the standalone `fh_*` experiments; `escalate_after` counts the same way.
