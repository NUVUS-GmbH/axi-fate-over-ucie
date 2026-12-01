"""Build only the curated documentation, never the entire docs directory."""
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).parent / "_ext"))
from requirements_catalog import generate
from implementation_coverage import generate as generate_coverage
from test_catalog import generate as generate_tests

generate()
generate_coverage()
generate_tests()

project = "UCIe / AXI requirements and verification"
author = "nuvus GmbH"
copyright = "2026, nuvus GmbH"
version = release = "1.0"
extensions = ["sphinx_needs", "sphinx_codelinks", "sphinxcontrib.mermaid", "sphinx.ext.githubpages"]
root_doc = "index"
source_suffix = {".rst": "restructuredtext"}
exclude_patterns = ["_generated/provenance.rst"]
html_theme = "nuvus"
html_title = project
html_theme_options = {
    "project_label": "UCIe / AXI",
    "repository_url": "https://github.com/NUVUS-GmbH/axi-fate-over-ucie",
    "navigation_depth": 3,
    "default_mode": "system",
}
html_static_path = ["_static"]
html_css_files = ["requirements.css"]
html_js_files = ["mermaid-theme.js"]
# Scale diagrams to the column width instead of the extension's fixed 500px height.
mermaid_height = "auto"
html_copy_source = False
html_show_sourcelink = False
needs_id_required = True
needs_id_regex = r"^[A-Za-z][A-Za-z0-9_\-]*$"
needs_build_json = True
needs_types = [
    dict(directive="impl", title="Implementation", prefix="IMPL_", color="#D9E8FA", style="node"),
    dict(directive="req", title="Requirement", prefix="REQ_", color="#BFD8D2", style="node"),
    dict(directive="test", title="Test", prefix="TEST_", color="#F2E2C4", style="node"),
]
needs_links = {
    "requirements": dict(incoming="Associated implementation", outgoing="References requirements"),
    "verifies": dict(incoming="Verified by", outgoing="Verifies"),
}
needs_fields = {name: {"schema": {"type": "string"}, "default": ""}
                for name in ["source_id", "source_file", "scope", "kind"]}
