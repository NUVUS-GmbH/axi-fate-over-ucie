Datasheet requirements
======================

The ten source snapshots contain 236 requirements. Their source review statuses,
acceptance criteria, rationale, and page references are preserved. These are
selected requirements in spec2needs, not exhaustive coverage of the datasheets.

One snapshot, *NUVUS model objectives* (``NUVUS_MODEL_*``), has no datasheet. Its
requirements are derived from this repository's own statements of purpose (README and
integration documentation). They state what the simulation is for and make no compliance
claim.

Each document has its own ID namespace because source codes can repeat across
datasheets (for example, CRD_001). The original code remains in ``source_id``.
Use the full namespaced ID when referring to a requirement in this documentation.

.. toctree::
   :maxdepth: 1

   ../_generated/project_v05
   ../_generated/project_v08
   ../_generated/ucie20
   ../_generated/ucie30
   ../_generated/axi_issue_l
   ../_generated/axis_issue_b
   ../_generated/pcie60
   ../_generated/aou08
   ../_generated/systemc
   ../_generated/nuvus_model
