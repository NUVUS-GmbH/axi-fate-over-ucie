"""Compile pinned spec2needs exports into Sphinx RST.

Raw imports remain authoritative. Generated pages must not be edited.
"""
import hashlib
import json
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[2]
IMPORTS = ROOT / "imports/spec2needs"
OUTPUT = ROOT / "source/_generated"


def plain(value):
    """Render CSV prose as text, not executable RST markup."""
    return re.sub(r"([\\`*_<>|])", r"\\\1", " ".join(value.split()))


def heading(title):
    return title + "\n" + "=" * len(title) + "\n\n"


def write(name, content):
    path = OUTPUT / (name + ".rst")
    if not path.exists() or path.read_text(encoding="utf-8") != content:
        path.write_text(content, encoding="utf-8")


def generate():
    OUTPUT.mkdir(parents=True, exist_ok=True)
    manifest = json.loads((IMPORTS / "manifest.json").read_text())
    for stale in ("v05_audit", "v05_review", "systemc_integration", "oca_evidence"):
        (OUTPUT / f"{stale}.rst").unlink(missing_ok=True)
    all_ids = set()
    source_rows = []
    for spec in manifest["specs"]:
        path = IMPORTS / spec["file"]
        raw = path.read_bytes()
        if hashlib.sha256(raw).hexdigest() != spec["sha256"]:
            raise ValueError(f"Import hash mismatch: {path.name}")
        text = raw.decode("utf-8")
        blocks = re.split(r"(?=^\.\. req:: )", text, flags=re.M)[1:]
        if len(blocks) != spec["requirement_count"]:
            raise ValueError(f"Requirement count mismatch: {path.name}")
        prefix = spec["slug"].upper() + "_"
        page = heading(spec["title"])
        page += ("Imported from spec2needs. Status describes the source review state, "
                 "not implementation coverage or conformance.\n\n")
        if spec.get("description"):
            page += plain(spec["description"]) + "\n\n"
        page += (".. needtable::\n   :columns: id; title; status\n"
                 f"   :filter: type == 'req' and scope == '{spec['slug']}'\n"
                 "   :style: table\n\n")
        for block in blocks:
            original = re.search(r"^   :id: (\S+)\s*$", block, re.M).group(1)
            uid = prefix + original
            if uid in all_ids:
                raise ValueError(f"Duplicate need: {uid}")
            all_ids.add(uid)
            block = re.sub(r"^   :id: .*?$", f"   :id: {uid}\n"
                           f"   :source_id: {original}\n"
                           f"   :source_file: docs/imports/spec2needs/{path.name}\n"
                           f"   :scope: {spec['slug']}", block, count=1, flags=re.M)
            # Fix only presentation errors emitted by the service. Keep raw bytes above intact.
            block = block.replace("Â§", "§")
            block = re.sub(r"^   - `([^`]+)` <([^>]+)>$", r"   - `\1 <\2>`_", block, flags=re.M)
            block = block.replace("/blob/main/", f"/blob/{manifest['implementation_revision']}/")
            block = block.replace("   **Implementation:**\n   -", "   **Implementation:**\n\n   -")
            # Historical line pointers stay in the immutable export. Current code_url
            # fields are discovered from source annotations by sphinx-codelinks.
            block = re.sub(r"   \*\*Implementation:\*\*\n.*?(?=   \*\*|\Z)",
                           "", block, flags=re.S)
            page += block.rstrip() + "\n\n"
        write(spec["slug"], page)
        source_rows.append(f"* **{spec['title']}**: {spec['requirement_count']} requirements; "
                           f"spec ID ``{spec['project_id']}``; SHA-256 ``{spec['sha256']}``.\n")

    write("provenance", heading("Import provenance") +
          f"Retrieved on {manifest['retrieved_on']} via spec2needs ``export_requirements``.\n\n"
          + plain(manifest["snapshot_note"]) + "\n\n"
          + "Historical implementation pointers in the raw exports refer to repository revision "
          + f"``{manifest['implementation_revision']}``. Current source links are extracted from "
          + "annotations by Sphinx-CodeLinks; neither kind proves implementation.\n\n"
          + "\n".join(source_rows))


if __name__ == "__main__":
    generate()
