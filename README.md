# AXI over UCIe fault-injection simulation

## License

Original project materials are copyright (c) 2026 nuvus GmbH and provided under the custom
[Noncommercial Use — No Redistribution License](LICENSE). Private noncommercial
use and modification are permitted. Commercial use and redistribution require
separate written permission from nuvus GmbH. The materials
come without warranties or support, and liability is excluded to the maximum
extent permitted by law. Third-party materials retain their own license terms.

This is a restrictive source-available license, not an open-source license.

Model of an AXI manager talking to a device across one AoU endpoint pair and
one UCIe link. The question is whether, after LinkError or reset recovery, the
initiator can put every interrupted AXI transaction into exactly one of
`COMPLETED`, `NOT_COMPLETED`, or `UNKNOWN`, and whether repeating it is safe.

There are two models of that question:

- **`ucie_sim` (C++/SystemC, primary).** Timed model with the AoU 0.8 Basic
  Profile in its data path. New experiments and results belong here.
- **`simulation/` (Python, reference).** Event-sequence model that produced
  the original UCIe 2.0/3.0 fate reports. It is kept as a cross-check and uses
  the same AoU 0.8 link-down rule (ERROR, then DISABLED and a fresh activation),
  but not the AoU wire format or granule credits.

Neither is a PHY or a cycle-accurate UCIe model.

## Embedding the model in another SystemC simulation (COSIDE and others)

`nuvus::aou::AxiOverUcieBridge` packages the timed model as an externally
instantiable SystemC module with TLM-2.0 target and initiator sockets, typed
configuration, fault-injection API and fate monitoring. The host keeps full
control of the kernel. See [docs/integration/](docs/integration/README.md) and
the COSIDE package in [integrations/coside/](integrations/coside/README.md)
(COSIDE compatibility not yet verified in a real installation).

For a graphical symbol, [CosideAdapter](integrations/coside/import/module_interface.md)
exposes hierarchical TLM sockets and scalar parameters. Its
[standalone testbench](integrations/coside/testbench/README.md) also builds
against an installed package.

### Using individual SystemC modules

Link `nuvus_aou::components` and include `sim/components.hpp` to instantiate
individual modules in your own SystemC host. The component archive contains
no `World`, experiment runner or kernel entry point. The
[component guide](docs/integration/components.md) describes the ports,
channel lifetimes and profile services. The [small host](tests/test_components.cpp)
drives five modules with its own clock, observer and target device.

## Timed SystemC simulator (primary)

`ucie_sim` is the timed model of the fate question. It is not a
line-by-line port of the Python event loop. Time is `sc_time`. Handshake,
pack, serialization, buffer, arbitration, and target delays are an integer
number of `clock_period_ns`. Replay uses the UCIe flit count of 375 against
that modeled flit time. LinkError residency defaults to 16 ms and the sideband
timeout to 8 ms (UCIe 2.0 §10.3.3.7 and §10.3.3.8). Retrain length, reactivation,
and throttle ratios are configuration, not specification literals. The PHY is
not cycle-accurate.

Ground truth (`architectural_commit_count`, the target counter) is not an input
to classification. Observer A reads AXI only, B adds the fact of a destructive
FDI state, C adds standardized UCIe status with no AXI id and no commit bit,
and D may also read ACK/NAK history latched before a retry-buffer flush. That
last input is an assumption.

### Targeted fault injection and interpretation

The fate counterexamples use deterministic scenarios with targeted fault
injection. Faults are deliberately placed at selected execution points to test
whether an outcome is reachable under the stated model assumptions. These
runs do not estimate natural fault probabilities, hardware failure rates, or
the statistical frequency of the observed outcomes.

Trace A in `fate_label_collision` uses persistent response corruption together
with `fail_retrain = true`, explicitly forcing retraining failure. Some other
scenarios trigger faults on `Phase::ArchitecturalCommit`: the test harness
uses simulator knowledge of the target's commit event to place the fault.
This privileged injection trigger is not an observation available to the
initiator's classifier or retry policy. Reachability conclusions remain
conditional on the injected behavior and the modeled recovery rules.

When presenting a run, state the injection trigger, persistence, and forced
recovery behavior before showing its trace and measured outcome. The
`evaluate()` assertions are regression checks against expected outcomes,
not independent proof of protocol correctness. Present the scenario setup,
execution trace, and measured values separately from the PASS verdict.

### SystemC

The build uses Accellera SystemC via pkg-config. On macOS:

```bash
brew install systemc cmake pkg-config
pkg-config --modversion systemc
```

The SystemC version used while writing this tree was 3.0.2. The modules use
`SC_THREAD` without `SC_HAS_PROCESS`, so SystemC 3.0 or later is required
(in SystemC 2.3.x `SC_THREAD` needs `SC_HAS_PROCESS`, so 2.3.x is not expected to compile them; not tested). No vendor simulator is required. SystemC is
found via pkg-config by default; see docs/integration/build_and_compatibility.md
for `NUVUS_AOU_SYSTEMC_ROOT` and other options.

```bash
cmake -S . -B build
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/ucie_sim --config configs/automotive.yaml --experiment baseline_unknown --seed 1 --output timed_results/run_1
```

Python orchestration shells out to that binary. Bindings are not required:

```bash
python -m simulation.timed_campaign --experiment baseline_unknown --seed 1
```

Cross-guest fault-interference campaign (Option B experimental deadline,
deadline sweep, and mitigation comparison):

```bash
python -m simulation.experiments.cross_guest_ffi
```

Writes `simulation/results/cross_guest_fault_interference.md` plus CSV/JSON.

Torsten / Swissbit-style reference-architecture validation (multi-outstanding
flits, TX=32 / RX=64 / retry=16, early credits, L1, diagnostics):

```bash
python -m simulation.experiments.reference_architecture_validation
```

Uses `configs/torsten_reference_ucie2x.yaml` and
`configs/torsten_reference_ucie3.yaml`. Writes
`simulation/results/reference_architecture_validation.{md,json,csv}`.

`baseline_unknown` must report commit count 1, counter 8, and observer A
`UNKNOWN`. `precommit` must report commit count 0 with the same observer-A fate label.
`fate_label_collision` must report `FATE_LABEL_COLLISION = true`
for observers A–C. This compares fate labels, not complete observer histories.
The current CLI experiment and JSON fields use `fate_label_collision` and
`fate_label_collision_abc` / `fate_label_collision_d`; archived results retain
their historical names and are not regenerated by this rename.

### Fault-handling draft V0.1 (ERR-05 / WDT-03 / WDT-04 / ERR-07)

Separate campaign for local AXI SLVERR on LinkError/timeout, late-response
discard, and master retry policy. Does not modify historical result trees or
the public website by itself:

```bash
python -m simulation.experiments.fault_handling_campaign
```

Writes `simulation/results/fault_handling_runs/`,
`simulation/results/fault_handling_summary.{md,json}`, and
`simulation/results/fault_handling_report.md`.

## Python reference model

The C++ build and CTest commands are under the SystemC section above. The
Python reference model runs from this directory:

Paths beginning with `./` in recorded logs, command lists, and source manifests
are relative to the repository root. Historical machine-specific checkout paths
have been normalized for sharing; recorded results and source hashes are unchanged.

Recorded scenario logs and CTest summaries are retained as verification evidence
alongside study reports and reproduction scripts. Routine successful compiler
logs (`build.log`, `build_*.log`, and `*_build.log` under `simulation/results/`)
are excluded from Git; runners may regenerate them locally. Keep source revisions,
configurations, seeds, tool versions, and reproduction commands with new evidence.
If a compiler failure is itself a study finding, preserve its relevant diagnostics
under a descriptive evidence filename and reference it from the report.

```bash
python -m unittest discover -s simulation/tests -v
python -m simulation.main --seed 1 --random 200
```

The second command writes three reports. Counts come from the run.

- `simulation/results/findings.md` is the UCIe 2.0 study.
- `simulation/results/findings_ucie3.md` replays that study on the UCIe 3.0 model.
- `simulation/results/comparison_ucie2_vs_ucie3.md` is the paired comparison.

UCIe 3.0 is not assumed to inherit a UCIe 2.0 rule. Retained rules are the ones
Revision 3.0 still states. They are listed in `simulation/model/spec30.py`.
Mechanisms that Revision 3.0 adds (priority sideband, Fast Throttle, Emergency
Shutdown, runtime recalibration, runtime parity) are modeled only to the
extent the 3.0 text defines them. None of those sections defines an AXI
commit bit, so the classifier is not given one. Where the text is silent,
the behavior is a named policy rather than an invented completion.

## What is taken from the specifications

UCIe behavior is taken from UCIe Specification Revision 2.0, Version 1.0
(6 August 2024), the PDF in this directory. The rules that the model actually
uses are named in `simulation/model/ucie.py`: CRC's 3-bit detection guarantee
(§3.7), replay instead of delivery of an invalid flit, the replay timeout at
375 flit-times and the mapping of PCIe Recovery onto Retrain (§3.8), flush of
retry buffers and pipelines on LinkReset and on LinkError cleanup (§10.3.3.5,
§10.3.3.7), the 8 ms sideband timeout and the 16 ms LinkError residency
(§10.3.3.8, §10.3.3.7), and the statement that the adapter does not guarantee
quiescence of protocol transactions (§10.3.4).

The 375-flit, 128-flit, 8 ms, and 16 ms thresholds are single events. They are
not wall-clock delays. The CRC LFSR in the specification is not executed. One,
two, and three bit flips are detected because §3.7 guarantees that. The
replay-count limit defaults to 3 because §3.8 points at the PCIe rules for
speeds at or below 32 GT/s and does not restate the integer. It is a parameter.

AoU 0.8 is now sourced through Spec2Needs (immutable requirements snapshot v1).
The earlier direct-DISABLED interpretation of section 8.3.3 was incomplete:
non-orderly shutdown requires ERROR, suppression of protocol traffic, and explicit
recovery through DISABLED and normal activation. Both models now enter ERROR
on destructive link-down (LinkError, LinkReset, Emergency Shutdown) and recover
through DISABLED and a fresh activation (AOU08_ACT_005, AOU08_ACT_006). The C++
model also gates protocol transmission and reception in the adapter; the Python
reference model only flushes the datapath and carries no AoU wire traffic.

The C++ simulator now integrates `src/aou08/protocol.hpp/.cpp` through its main
SystemC AXI → AoU → UCIe → target → response path. Select `aou.basic08: true`
(see `configs/aou08_basic.yaml`). This binding supports 1–4 resource planes, 256/512/1024-bit data vectors,
1–256-beat INCR bursts up to 4 KiB, unaligned/narrow transfers, partial strobes,
USER/PROT/CACHE/QOS/LOCK, and exclusive accesses. Responses preserve per-ID and
channel ordering; each read beat is accepted through the AXI completion path. Unsupported workloads/configurations fail
explicitly. Existing AXIS/AXI5/OCA research profiles remain separate.

```sh
./build/ucie_sim --experiment aou08_clean --config configs/aou08_basic.yaml --output /tmp/aou08
ctest --test-dir build -R '^aou08_' --output-on-failure
```

Activation, requests, data, responses and credit grants travel as Format 6 byte
images. Granule credits are returned after downstream queue acceptance, separately
from UCIe ACK. Replay preserves the original image and does not consume new AoU
credits. LinkError recovery flushes old traffic and performs a fresh bilateral
activation exchange. Results include `aou08_wire.csv` (256-byte hex images),
activation/frame counts and the selected credit model. UCIe CRC detection remains
a timed-model abstraction; its LFSR, PHY negotiation and clocked FDI are not
implemented by this binding.

Firmware profile/status access, clock-step FDI reception with cancellation, and
software-quiesced shutdown are implemented. See
[the AoU 0.8 status page](docs/source/aou_compliance.rst) for the requirement status.
The pinned RTL audit found an actual AoU 0.8 §4.4 violation: ActivateAck and
CrdtGrant share a flit. The captured counterexample is a regression fixture;
the original RTL test verdict is retained separately from normative acceptance.
A reviewable activation-isolation patch passes all 11 candidate RTL wire audits;
maintainer review and reference-pin replacement remain pending. These results do not establish full AoU compliance of the
simulator or Tenstorrent reference RTL.

## Policies

UCIe does not say what AXI completion an outstanding transaction receives
after LinkError. The model will not invent one silent answer. `Policy` in
`simulation/model/types.py` is the choice:

| Policy | Meaning |
| --- | --- |
| A | Discard outstanding AoU transactions. No AXI completion. |
| B | If a completion already sat in the initiating AoU, deliver it after cleanup. |
| C | Return an explicit UNKNOWN to the software model. Not OKAY, and not permission to retry. |
| D | Automatically retry the same logical transaction after the link is up. |
| E | Do not retry automatically. Same initiator-visible result as A in this model. |

A second switch, `Observation`, chooses what the classifier may read.

- `fdi_axi` uses only "AXI was accepted" and "OKAY was received", plus the fact of a destructive link event. That is the recovery interface UCIe defines for the protocol layer.
- `retry_disposition` also uses ACK/NAK history latched before the retry buffer is flushed. §3.8 and §10.3.3.5 do not require that history to survive, or to be tied to an AXI id. Using it is an assumption.

The device commits a write only after the write data has been delivered. That is a device-model assumption, not an AoU rule. Early write response is off unless a scenario turns it on. It is an implementation feature, not baseline AoU 0.8 behavior.

## Requirements documentation (Sphinx-Needs)

The documentation is built from `docs/source/` with Sphinx and Sphinx-Needs.
It imports ten spec2needs RST exports (236 requirements). A requirement's
review status is not a test result.
Sphinx-CodeLinks scans ``@need-ids:`` comments in C++ sources and headers and
attaches revision-pinned GitHub line links to the requirements. The artifact
check requires committed source changes; use `--allow-dirty-code` only when
checking a local preview.
The implementation coverage report inventories all parsed C++ function definitions,
shows the fraction associated with requirements, and lists untraced functions.
It also exports per-function JSON/CSV data. This is traceability coverage, not
behavioral or test coverage; counting rules and parser limitations are on the report.
Functions traced only to the derived model objectives (`NUVUS_MODEL_*`) are counted
separately from functions traced to standards. Every CTest test is a Sphinx-Needs
`test` item generated from `docs/verification/tests.json`, with `verifies` links to
the requirements it checks and revision-pinned links to its code (`@test-ids:`
markers, extracted by Sphinx-CodeLinks); the `test_catalog` CTest keeps that file in
step with the registered tests.

```bash
python3.12 -m venv .venv-docs
.venv-docs/bin/python -m pip install -r docs/requirements.txt
.venv-docs/bin/python -m sphinx -W --keep-going -b html -d docs/_build/doctrees docs/source docs/_build/html
.venv-docs/bin/python scripts/check_docs.py docs/_build/html
python3 -m http.server 8000 -d docs/_build/html
```

Open <http://127.0.0.1:8000/>. The build also exports `needs.json` for tooling.
[Source provenance](docs/imports/spec2needs/manifest.json) records spec IDs,
retrieval dates, content hashes, and snapshot limitations.

GitHub Pages must use **GitHub Actions** as its deployment source. The workflow
builds and checks pull requests, then deploys only `docs/_build/html` on main.
Study notes under `docs/study/` and reference notes under `docs/specs/` stay
in the repository for provenance and are excluded from the site artifact.
Files tracked in Git are still visible to repository readers.

## Layout

```
simulation/
    model/          AXI, AoU, UCIe, target, channel, system
    faults/         injector and scenarios
    verification/   invariants and the systematic explorer
    experiments/    deterministic and seeded random runners
    reporting/      traces and the generated report
    tests/
    main.py
```
