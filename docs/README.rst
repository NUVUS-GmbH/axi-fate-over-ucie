Documentation layout
====================

The maintained documentation is the Sphinx-Needs project in ``source/``.
Build it from the repository root using Python 3.12:

.. code-block:: console

   python3.12 -m venv .venv-docs
   .venv-docs/bin/python -m pip install -r docs/requirements.txt
   .venv-docs/bin/python -m sphinx -W --keep-going -b html -d docs/_build/doctrees docs/source docs/_build/html
   .venv-docs/bin/python scripts/check_docs.py docs/_build/html

Only ``_build/html/`` is deployed to GitHub Pages. Set the Pages deployment
source to GitHub Actions.

``imports/spec2needs/`` contains six unmodified RST exports and their provenance
manifest. ``source/_ext/requirements_catalog.py`` validates those hashes and
generates the namespaced requirement pages. Generated pages and build output
are ignored by Git. Builds work offline after installing dependencies. Study
notes under ``study/`` stay in the repository and are not published as site pages.

Sphinx-CodeLinks also scans requirement-ID comments under ``src/`` and attaches
current GitHub source-line URLs to the requirements. Source changes must be
committed before the strict artifact check so the links match the Git revision.

``study/`` contains dated working notes and audit records. ``specs/``
contains notes on third-party reference documents. Neither directory is copied to
the published site. This does not hide tracked files from repository readers
or remove them from Git history.
