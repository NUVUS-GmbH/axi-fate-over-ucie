..
   Spec2Needs requirements snapshot. Sphinx ignores this comment.
   version: 1
   filename: nuvus-model-objectives-requirements-v1.rst
   project: NUVUS model objectives
   published: 2026-12-01T14:10:18.792Z
   sha256: 30e3c2536084473fde544c53e3906ce7a34a7b01034eff457c4e0f4dc865102e
   label: Initial import into axi-fate-over-ucie
   ids: EMB_001 EMB_002 EMB_003 EMB_004 FAT_001 FAT_002 FAT_003 FAT_004 FAT_005 FLT_001 FLT_002 FLT_003 GT_001 POL_001 POL_002 POL_003 RUN_001 RUN_002 RUN_003
   Put these Sphinx-Needs ids in the source that implements them, for example: implements: REQ_001

NUVUS model objectives Requirements
===================================

.. needtable::
   :columns: id, title, status, type
   :style: table

.. req:: The Reusable Model Never Controls the Simulation Kernel
   :id: EMB_001
   :status: draft
   :tags: constraint;objective;derived;embedding

   The reusable library shall not call sc_start, sc_stop or sc_pause, set the time resolution, define sc_main or terminate the process. The host simulation owns the kernel.

   **Need:** `EMB_001 <https://spec2needs.nuvus.de/projects/2ab65a68-121b-4950-9c65-6624351831d5?need=EMB_001>`__

   **Rationale:**
   Source: README, section "Embedding the model in another SystemC simulation", and the integration documentation. A host such as COSIDE must be able to start, pause and stop its own simulation.

   **Acceptance Criteria:**

   - The library contains no reference to these functions.
   - A host can pause, continue and stop a simulation that contains the bridge.

.. req:: Bridge Instances Are Independent
   :id: EMB_002
   :status: draft
   :tags: constraint;objective;derived;embedding

   Several bridge instances shall run in one kernel without shared mutable state. A fault in one instance shall not affect another.

   **Need:** `EMB_002 <https://spec2needs.nuvus.de/projects/2ab65a68-121b-4950-9c65-6624351831d5?need=EMB_002>`__

   **Rationale:**
   Source: integration documentation (no global state, multiple instances). A chiplet system can contain several links.

   **Acceptance Criteria:**

   - Identical configurations give identical results in one kernel.
   - A fault injected in one instance leaves the others unchanged.

.. req:: Embedded and Standalone Runs Give the Same Results
   :id: EMB_003
   :status: draft
   :tags: functional;objective;derived;embedding;equivalence

   For the same workload, faults and configuration, a run through the embeddable bridge shall produce the same fates, responses, ground truth and completion times as the standalone simulator.

   **Need:** `EMB_003 <https://spec2needs.nuvus.de/projects/2ab65a68-121b-4950-9c65-6624351831d5?need=EMB_003>`__

   **Rationale:**
   Source: integration documentation (standalone vs. embedded comparison). Results obtained in a host simulation must mean the same as the standalone study results.

   **Acceptance Criteria:**

   - The AoU 0.8 experiments run both ways in one simulation show no per-transaction mismatch.

.. req:: Fault Injection and Diagnostics Are Available to the Host
   :id: EMB_004
   :status: draft
   :tags: interface;objective;derived;embedding;fault-injection

   The embeddable bridge shall let the host schedule faults, load fault scenarios, and observe events, per-transaction fate records and statistics at run time.

   **Need:** `EMB_004 <https://spec2needs.nuvus.de/projects/2ab65a68-121b-4950-9c65-6624351831d5?need=EMB_004>`__

   **Rationale:**
   Source: integration documentation (fault injection and diagnostics API). Fate studies inside a host simulation need the same control and visibility as standalone runs.

   **Acceptance Criteria:**

   - Faults can be scheduled from code and from scenario files.
   - Event and completion callbacks deliver fate records.

.. req:: Every Interrupted Transaction Gets Exactly One Fate per Observer
   :id: FAT_001
   :status: draft
   :tags: functional;objective;derived;fate

   After LinkError or reset recovery, the model shall assign each AXI transaction exactly one fate per observer profile: COMPLETED, NOT_COMPLETED or UNKNOWN.

   **Need:** `FAT_001 <https://spec2needs.nuvus.de/projects/2ab65a68-121b-4950-9c65-6624351831d5?need=FAT_001>`__

   **Rationale:**
   Source: README introduction. The repository's central question is whether the initiator can put every interrupted AXI transaction into exactly one of COMPLETED, NOT_COMPLETED or UNKNOWN.

   **Acceptance Criteria:**

   - Every transaction in every run result has a fate for observers A to D.
   - Each transaction is classified exactly once; no transaction ends unclassified.

.. req:: Classification Never Reads Ground Truth
   :id: FAT_002
   :status: draft
   :tags: constraint;objective;derived;fate;observer

   The classifier shall decide a fate only from what the selected observer can see at the initiator. Ground truth (the architectural commit count and the target counter) shall not be an input to classification.

   **Need:** `FAT_002 <https://spec2needs.nuvus.de/projects/2ab65a68-121b-4950-9c65-6624351831d5?need=FAT_002>`__

   **Rationale:**
   Source: README, section "Timed SystemC simulator": ground truth is not an input to classification. Otherwise the model would answer the fate question with information the initiator cannot have.

   **Acceptance Criteria:**

   - The observer view is built without ground-truth fields.
   - A standardized UCIe status treated as carrying an AXI ID or a commit bit is rejected.

.. req:: Observer Profiles A to D Widen Visibility in Order
   :id: FAT_003
   :status: draft
   :tags: functional;objective;derived;observer

   Observer A shall read AXI only. Observer B shall add the fact of a destructive FDI state. Observer C shall add standardized UCIe status without AXI ID or commit bit. Observer D may also read ACK/NAK history latched before the retry-buffer flush. Each profile shall see everything the previous profile sees.

   **Need:** `FAT_003 <https://spec2needs.nuvus.de/projects/2ab65a68-121b-4950-9c65-6624351831d5?need=FAT_003>`__

   **Rationale:**
   Source: README, section "Timed SystemC simulator" (observer definitions). Observer D's input is an explicit model assumption, not a UCIe guarantee.

   **Acceptance Criteria:**

   - The view of each profile contains exactly the inputs listed for it.
   - Optional bridge diagnostics are visible to observers C and D only when enabled.

.. req:: A Wrong Safe Verdict Is Detected and Reported
   :id: FAT_004
   :status: draft
   :tags: safety;objective;derived;fate;retry

   The model shall detect and report every transaction labelled NOT_COMPLETED whose ground truth shows a commit, and every software retry armed while a commit could still happen.

   **Need:** `FAT_004 <https://spec2needs.nuvus.de/projects/2ab65a68-121b-4950-9c65-6624351831d5?need=FAT_004>`__

   **Rationale:**
   Source: README introduction, which asks whether repeating an interrupted transaction is safe. A false NOT_COMPLETED verdict would make a retry duplicate a write.

   **Acceptance Criteria:**

   - The run result flags false safe retries and false sure-no-effect labels.
   - Scenarios built to reach these cases report the flag.

.. req:: Fate Label Collisions Are Measured, Not Hidden
   :id: FAT_005
   :status: draft
   :tags: functional;objective;derived;fate;observer

   When transactions with different ground truth receive the same fate label from an observer, the model shall report this as a fate label collision for that observer.

   **Need:** `FAT_005 <https://spec2needs.nuvus.de/projects/2ab65a68-121b-4950-9c65-6624351831d5?need=FAT_005>`__

   **Rationale:**
   Source: README, section "Timed SystemC simulator" (fate_label_collision). A collision shows that an observer cannot distinguish two outcomes.

   **Acceptance Criteria:**

   - The fate_label_collision experiment reports the collision for observers A to C and reports observer D separately.

.. req:: Faults Are Injected Deterministically at Chosen Points
   :id: FLT_001
   :status: draft
   :tags: functional;objective;derived;fault-injection

   The model shall inject faults at selected execution points (transaction phase, flit role or absolute time), so that a run tests whether an outcome is reachable under the stated assumptions.

   **Need:** `FLT_001 <https://spec2needs.nuvus.de/projects/2ab65a68-121b-4950-9c65-6624351831d5?need=FLT_001>`__

   **Rationale:**
   Source: README, section "Targeted fault injection and interpretation". The runs test reachability; they do not estimate natural fault rates.

   **Acceptance Criteria:**

   - A fault triggered by phase or time fires at that point in every run with the same configuration.

.. req:: Privileged Injection Triggers Are Not Visible to the Classifier
   :id: FLT_002
   :status: draft
   :tags: constraint;objective;derived;fault-injection;observer

   A fault trigger that uses simulator knowledge, such as the target's commit event, shall not be observable by the initiator's classifier or retry policy.

   **Need:** `FLT_002 <https://spec2needs.nuvus.de/projects/2ab65a68-121b-4950-9c65-6624351831d5?need=FLT_002>`__

   **Rationale:**
   Source: README, section "Targeted fault injection and interpretation": the privileged injection trigger is not an observation available to the initiator's classifier or retry policy.

   **Acceptance Criteria:**

   - No field of any observer view is derived from the fault trigger.

.. req:: Random Faults Are Reproducible from a Seed
   :id: FLT_003
   :status: draft
   :tags: functional;objective;derived;fault-injection;reproducibility

   Random fault injection shall be driven by a configured seed. The same seed and configuration shall give identical faults and results.

   **Need:** `FLT_003 <https://spec2needs.nuvus.de/projects/2ab65a68-121b-4950-9c65-6624351831d5?need=FLT_003>`__

   **Rationale:**
   Source: integration documentation (reproducible seeds) and the random_campaign experiment. A result that cannot be reproduced cannot be reviewed.

   **Acceptance Criteria:**

   - Two runs with the same seed give identical faults and completion times.

.. req:: Ground Truth Records Every Architectural Commit at the Target
   :id: GT_001
   :status: draft
   :tags: functional;objective;derived;ground-truth

   The model shall count, per transaction, each architectural commit at the target, including commits after the initiator stopped waiting and repeated commits of the same transaction.

   **Need:** `GT_001 <https://spec2needs.nuvus.de/projects/2ab65a68-121b-4950-9c65-6624351831d5?need=GT_001>`__

   **Rationale:**
   Source: README, section "Timed SystemC simulator", and the integration documentation (duplicate-write hazard). Fates can only be judged against a complete record of what the target actually did.

   **Acceptance Criteria:**

   - baseline_unknown reports commit count 1 and counter 8; precommit reports commit count 0.
   - With DuplicateCommitPolicy::Forward the target sees the write twice.

.. req:: No Silent Default Answer After LinkError
   :id: POL_001
   :status: draft
   :tags: functional;objective;derived;policy;recovery

   Because UCIe does not define the AXI completion of an outstanding transaction after LinkError, that completion shall follow an explicitly configured policy (discard, deliver a buffered completion, explicit UNKNOWN, automatic retry, or no retry) and never an implicit default response.

   **Need:** `POL_001 <https://spec2needs.nuvus.de/projects/2ab65a68-121b-4950-9c65-6624351831d5?need=POL_001>`__

   **Rationale:**
   Source: README, section "Policies": the model will not invent one silent answer.

   **Acceptance Criteria:**

   - Every outcome after LinkError is attributable to the configured policy.
   - An explicit UNKNOWN is neither OKAY nor permission to retry.

.. req:: No Transaction Is Retried or Written Twice Unless Configured
   :id: POL_002
   :status: draft
   :tags: safety;objective;derived;policy;retry

   The model shall not retry a transaction, or deliver it to the target a second time, unless the configuration explicitly selects a retry policy. The embeddable bridge shall additionally refuse unsafe retry policies unless they are explicitly permitted.

   **Need:** `POL_002 <https://spec2needs.nuvus.de/projects/2ab65a68-121b-4950-9c65-6624351831d5?need=POL_002>`__

   **Rationale:**
   Source: integration documentation (no unintended retries or duplicate writes). A hidden retry would create the duplicate-write hazard the model studies.

   **Acceptance Criteria:**

   - The bridge refuses AutoRetry and BlindRetry without permit_unsafe_reissue.
   - The bridge suppresses a second target delivery by default.
   - Retry hazards are reproduced only when a retry policy is configured.

.. req:: Assumptions Beyond the Specifications Are Named
   :id: POL_003
   :status: draft
   :tags: constraint;objective;derived;policy;assumption

   Every model behavior that is not taken from a specification, such as the device commit point, early write response, observer D's history, and retrain and throttle durations, shall be a named configuration value or a documented assumption.

   **Need:** `POL_003 <https://spec2needs.nuvus.de/projects/2ab65a68-121b-4950-9c65-6624351831d5?need=POL_003>`__

   **Rationale:**
   Source: README, sections "Policies" and "What is taken from the specifications". Results are only as valid as their assumptions, so the assumptions must be visible.

   **Acceptance Criteria:**

   - Each such behavior has a configuration key or an assumption note in code and documentation.

.. req:: Each Run Writes a Complete, Machine-Readable Record
   :id: RUN_001
   :status: draft
   :tags: functional;objective;derived;results

   Each run shall write its configuration, per-transaction fates and ground truth, trace, queue occupancy and link state as files (result.json, trace.csv, trace.txt, occupancy.csv, link_state.csv, and aou08_wire.csv on the AoU 0.8 path).

   **Need:** `RUN_001 <https://spec2needs.nuvus.de/projects/2ab65a68-121b-4950-9c65-6624351831d5?need=RUN_001>`__

   **Rationale:**
   Source: README run instructions and the integration documentation. The results must be reviewable and comparable between runs.

   **Acceptance Criteria:**

   - Every CTest experiment run produces these files.

.. req:: Each Experiment Has a Regression Verdict Separate from Its Data
   :id: RUN_002
   :status: draft
   :tags: functional;objective;derived;results;verdict

   Each experiment shall state its setup, record the measured values, and report a PASS/FAIL verdict against expected outcomes. The verdict shall be kept separate from the measurements and shall not be presented as proof of protocol correctness.

   **Need:** `RUN_002 <https://spec2needs.nuvus.de/projects/2ab65a68-121b-4950-9c65-6624351831d5?need=RUN_002>`__

   **Rationale:**
   Source: README, section "Targeted fault injection and interpretation": the evaluate() assertions are regression checks, not independent proof of protocol correctness.

   **Acceptance Criteria:**

   - result.json holds measurements and verdict in separate fields.

.. req:: Unsupported Workloads and Configurations Fail Explicitly
   :id: RUN_003
   :status: draft
   :tags: constraint;objective;derived;results;validation

   A workload, AXI attribute or configuration the model cannot represent shall be rejected with a reason, not silently simplified or dropped.

   **Need:** `RUN_003 <https://spec2needs.nuvus.de/projects/2ab65a68-121b-4950-9c65-6624351831d5?need=RUN_003>`__

   **Rationale:**
   Source: README, section "What is taken from the specifications" (unsupported workloads and configurations fail explicitly), and the integration documentation (AXI information is never silently discarded).

   **Acceptance Criteria:**

   - Unsupported AoU 0.8 issues, AXI attributes and bridge configurations are rejected with a message.
