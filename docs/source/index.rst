UCIe / AXI requirements and verification
========================================

This study examines whether an AXI initiator can determine the fate of a
transaction after UCIe link recovery. It combines datasheet requirements,
project policies, and executable models.

Requirements are imported from locally pinned spec2needs exports. A requirement's
review status is not proof that the simulator implements it.

.. toctree::
   :maxdepth: 2

   overview
   requirements/index
   aou_compliance
   _generated/implementation_coverage
   _generated/tests

Publication boundary
--------------------

Only the HTML built from ``docs/source`` is published. Specification PDFs and
the study notes under ``docs/study`` are not copied into the generated site. Keeping a file outside the site does not make
it private if it remains tracked in a public Git repository.

.. src-trace extracts ``@need-ids`` markers into each requirement's ``code_url`` and
   ``@test-ids`` markers into each test item's ``code_url``.
   One-line and multi-line needs are disabled, so the directive adds no page content.

.. src-trace::
   :project: simulator

.. src-trace::
   :project: tests_cpp

.. src-trace::
   :project: tests_py
