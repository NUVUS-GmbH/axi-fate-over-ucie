Architecture and scope
======================

The Python event model and the timed SystemC simulator represent an AXI manager,
an AoU endpoint pair, a UCIe transport, and a target. They are research models,
not cycle-accurate PHY models or protocol-conformance implementations.

What gets simulated
-------------------

The timed SystemC simulator (``ChipletSystem`` in ``src/sim``) models one
initiator chiplet, one UCIe link and one target chiplet. Requests travel down
the path below and responses travel back up it. A scenario injects faults into
flits in flight or forces link recovery, and the link state machine then
replays or flushes the adapters. With the auto-retry policy, the hypervisor
reissues affected transactions once the link is up again. The AXI manager
classifies each transaction's fate. The target's commit count is recorded only
to check that classification; the classifier never reads it.

.. mermaid::
   :alt: Simulated system: guests issue AXI transactions through the AXI
         manager and AoU endpoint into UCIe adapter A, across the UCIe link to
         adapter B and the AXI target. A fault injector and the link state
         machine act on the link; the AXI manager classifies each fate.

   %%{init: {"flowchart": {"nodeSpacing": 30, "rankSpacing": 30}}}%%
   flowchart TB
     subgraph INIT["Initiator chiplet"]
       G["Guests 0–2<br/>hypervisor, interconnect"]
       M["AXI manager<br/>recovery policy, watchdog"]
       AOU["AoU endpoint<br/>packs AXI into flits"]
       A["UCIe adapter A<br/>CRC, retry buffer, credits"]
     end
     L(["UCIe link"])
     subgraph TGT["Target chiplet"]
       B["UCIe adapter B"]
       T["AXI target<br/>commits and responds"]
     end

     FI["Fault injector"]
     LSM["Link state machine<br/>Retrain · LinkReset · LinkError"]
     SM["Sideband →<br/>safety manager"]
     FATE{{"Fate: COMPLETED ·<br/>NOT_COMPLETED · UNKNOWN"}}
     GT[("Commit count<br/>ground truth")]

     G --> M <--> AOU <--> A <--> L <--> B <--> T
     M --> FATE
     T -.-> GT -. "checks only" .-> FATE
     FI -. "flit faults" .-> L
     FI -. "forced recovery" .-> LSM
     LSM -. "replay / flush" .-> A
     LSM --> SM

How the repository works
------------------------

Specifications and configurations feed two independent simulators and an
OCA RTL track. Run results stay in ``simulation/results`` and the study notes
in ``docs/study``. This site publishes the imported requirements and the
``@need-ids:`` markers in the C++ sources. The specification PDFs are kept in
Spec2Needs, not in this repository.

.. mermaid::
   :alt: Data flow from specifications and configurations through the Python
         model, the SystemC simulator and the OCA RTL track into the
         Sphinx-Needs documentation published on GitHub Pages.

   %%{init: {"flowchart": {"nodeSpacing": 20, "rankSpacing": 35}}}%%
   flowchart TB
     SPEC["Specification PDFs<br/>(kept in Spec2Needs)"]
     CFG["Run configurations<br/>configs/*.yaml"]

     PY["Python event model<br/>simulation/"]
     SC["SystemC simulator<br/>src/ · ucie_sim"]
     OCA["OCA track<br/>src/oca, SV testbenches"]

     S2N["spec2needs exports<br/>docs/imports"]
     RES[("simulation/results")]
     TEST["CTest"]

     STUDY["Study notes<br/>docs/study"]

     subgraph DOC["Sphinx-Needs build · docs/source"]
       CAT["requirements_catalog.py<br/>requirements"]
       COV["implementation_coverage.py<br/>sphinx-codelinks"]
       HTML["HTML site"]
     end

     PAGES(["check_docs.py<br/>GitHub Pages"])

     SPEC ~~~ PY
     SPEC -. extracted .-> S2N
     CFG --> PY & SC
     SC & OCA --> TEST
     PY & SC & OCA --> RES
     RES -. reviewed .-> STUDY
     S2N --> CAT
     SC -. "@need-ids" .-> COV
     CAT & COV --> HTML
     HTML --> PAGES

Transaction fate
----------------

The initiator classifies transactions as COMPLETED, NOT_COMPLETED, or UNKNOWN.
The target's architectural commit count is ground truth for checking scenarios;
it is not an input to the initiator's classifier. A lost response can leave a
committed transaction UNKNOWN. Blind software retry of a non-idempotent write
can then duplicate its effect.

Observer A uses AXI observations. B adds destructive FDI state, C adds modeled
standardized UCIe status, and D may also use retained ACK/NAK history. That
retention is an assumption, not a standardized AXI commit indication.

Model boundaries
----------------

* Discrete-event Python studies and timed SystemC runs are separate models.
* OCA component probes and integrated AOU_TOP experiments are distinct evidence.
* UCIe 2.0 and 3.0 requirements retain their separate source revisions.
* The V0.8 project export is a delta; unchanged V0.5 requirements still apply
  only within their documented scope.
* Project policy, normative source statements, and observed results must not
  be treated as interchangeable.
