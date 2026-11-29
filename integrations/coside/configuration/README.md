# Configuration files

| File | Use |
|---|---|
| `bridge_model_overlay.yaml` | `BridgeConfig::model_yaml`: standalone-simulator YAML overlay (LocalSlverr, watchdog, buffers, timing) |
| `fault_scenario_link_error.yaml` | `BridgeConfig::faults.scenario_file` / `load_fault_scenario()`: CRC error on T0, LinkError at the commit of T2 |
| `fault_scenario_timed.yaml` | time-triggered retrain, throttle, LinkError |
| `fault_scenario_ack_loss.yaml` | ACK loss and dropped write data, recovered by UCIe retry |

Fault scenario format: a `faults:` map of named entries (applied in name
order) with keys `kind`, `trigger` (`on_phase` | `at_time`), `transaction`,
`phase`, `role`, `at_ns`, `corrupt_bits`, `persistent`, `fail_retrain`,
`rearm_each_attempt`, `storm_naks`, `extra_delay_ns`, `throttle_factor`,
`bandwidth_factor`. Kinds and phases are the snake_case names of
`nuvus::aou::FaultKind` / `TransactionPhase`; see
docs/integration/fault_injection_and_diagnostics.md. Unknown keys or values
are rejected with `std::invalid_argument`.
