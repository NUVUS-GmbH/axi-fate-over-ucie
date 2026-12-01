#!/usr/bin/env python3
"""Check the compiled catalog, internal links, and publication boundary."""
from html.parser import HTMLParser
import json
import re
from pathlib import Path
import sys
import subprocess
from urllib.parse import unquote, urlsplit

ROOT = Path(__file__).resolve().parents[1]


class Links(HTMLParser):
    def __init__(self, text):
        super().__init__()
        self.ids = set()
        self.links = []
        self.feed(text)

    def handle_starttag(self, tag, attrs):
        attrs = dict(attrs)
        if "id" in attrs:
            self.ids.add(attrs["id"])
        if tag == "a" and "name" in attrs:
            self.ids.add(attrs["name"])
        for name in ("href", "src"):
            if name in attrs:
                self.links.append(attrs[name])


# Must match the include lists of the tests_cpp and tests_py codelinks projects.
TEST_SOURCE_GLOBS = ["tests/**/*.cpp", "src/experiments/**/*.cpp", "integrations/coside/examples/*.cpp",
                     "tests/*.py", "scripts/check_test_catalog.py",
                     "simulation/experiments/oca_rtl_probe/test_model.py"]
TEST_SOURCE_ROOTS = ["tests", "integrations/coside/examples", "scripts/check_test_catalog.py",
                     "simulation/experiments/oca_rtl_probe/test_model.py"]


def check_code_links(needs, allow_dirty=False):
    """Compare extracted links with actual marker lines and the committed snapshot."""
    revision = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
    if not allow_dirty:
        changed = subprocess.check_output(["git", "diff", "HEAD", "--name-only", "--", *TEST_SOURCE_ROOTS, "src"], cwd=ROOT)
        assert not changed, "Commit source changes before validating revision-pinned URLs (or use --allow-dirty-code for local preview)."
    expected = {}
    for path in (ROOT / "src").rglob("*"):
        if path.suffix not in {".cpp", ".hpp"}:
            continue
        for line, text in enumerate(path.read_text().splitlines(), 1):
            match = re.match(r"\s*// @need-ids:\s*(.+)$", text)
            if not match:
                continue
            for uid in match.group(1).split(","):
                uid = uid.strip()
                assert uid in needs and needs[uid]["type"] == "req", (path, line, uid)
                url = ("https://github.com/NUVUS-GmbH/axi-fate-over-ucie/blob/"
                       f"{revision}/{path.relative_to(ROOT).as_posix()}#L{line}")
                expected.setdefault(uid, set()).add(url)
    assert expected, "No source requirement markers discovered"
    tests_found = 0
    for path in sorted({p for pattern in TEST_SOURCE_GLOBS for p in ROOT.glob(pattern)}):
        comment = "#" if path.suffix == ".py" else "//"
        for line, text in enumerate(path.read_text().splitlines(), 1):
            match = re.match(rf"\s*{comment} @test-ids:\s*(.+)$", text)
            if not match:
                continue
            for uid in match.group(1).split(","):
                uid = uid.strip()
                assert uid in needs and needs[uid]["type"] == "test", (path, line, uid)
                url = ("https://github.com/NUVUS-GmbH/axi-fate-over-ucie/blob/"
                       f"{revision}/{path.relative_to(ROOT).as_posix()}#L{line}")
                expected.setdefault(uid, set()).add(url)
                tests_found += 1
    assert tests_found, "No test code markers discovered"
    for uid, need in needs.items():
        assert set(need.get("code_url") or []) == expected.get(uid, set()), uid
    return sum(len(urls) for urls in expected.values())


def check(output, allow_dirty_code=False):
    output = output.resolve()
    data = json.loads((output / "needs.json").read_text())
    needs = data["versions"][data["current_version"]]["needs"]
    code_links = check_code_links(needs, allow_dirty_code)
    manifest = json.loads((ROOT / "docs/imports/spec2needs/manifest.json").read_text())
    requirements = [n for n in needs.values() if n["type"] == "req"]
    sys.path.insert(0, str(ROOT / "docs/source/_ext"))
    from implementation_coverage import analyse
    coverage = json.loads((output / "_static/coverage/implementation.json").read_text())
    current_revision = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
    assert coverage == analyse(ROOT, {n["id"] for n in requirements}, current_revision), "Stale implementation coverage report"
    implementations = {uid: n for uid, n in needs.items() if n["type"] == "impl"}
    assert set(implementations) == {f["id"] for f in coverage["functions"]}
    for function in coverage["functions"]:
        need = implementations[function["id"]]
        assert need["title"] == " ".join(function["name"].split()), function["id"]
        assert need["status"] == function["status"], function["id"]
        assert set(need["requirements"]) == set(function["requirements"]), function["id"]
        assert need["source_file"] == function["source_file"], function["id"]
    assert len(requirements) == sum(s["requirement_count"] for s in manifest["specs"])
    for spec in manifest["specs"]:
        subset = [n for n in requirements if n["scope"] == spec["slug"]]
        assert len(subset) == spec["requirement_count"], spec["slug"]
        for n in subset:
            assert n["id"] == spec["slug"].upper() + "_" + n["source_id"]
        raw = (ROOT / "docs/imports/spec2needs" / spec["file"]).read_text()
        for block in re.split(r"(?=^\.\. req:: )", raw, flags=re.M)[1:]:
            source_id = re.search(r"^   :id: (\S+)", block, re.M).group(1)
            status = re.search(r"^   :status: (.*)$", block, re.M).group(1)
            assert needs[spec["slug"].upper() + "_" + source_id]["status"] == status
    for n in needs.values():
        for target in n.get("requirements", []):
            assert target in needs and needs[target]["type"] == "req", (n["id"], target)
    catalog = json.loads((ROOT / "docs/verification/tests.json").read_text())
    tests = {uid: n for uid, n in needs.items() if n["type"] == "test"}
    assert set(tests) == {"TEST_" + t["name"].upper() for t in catalog["tests"]}, "Stale test catalog"
    for entry in catalog["tests"]:
        need = tests["TEST_" + entry["name"].upper()]
        assert set(need["verifies"]) == set(entry["verifies"]), need["id"]
        assert bool(need.get("code_url")) != bool(entry.get("code_link_missing")), (need["id"], "code link")
        for target in entry["verifies"]:
            assert target in needs and needs[target]["type"] == "req", (need["id"], target)
    pages = {}
    for path in output.rglob("*"):
        if not path.is_file():
            continue
        relative = path.relative_to(output)
        assert not any(part in {".doctrees", "specs", "study", "imports"} for part in relative.parts), relative
        assert path.suffix.lower() not in {".pdf", ".docx", ".pickle", ".doctree", ".rst"}, relative
        assert "email_torsten" not in path.name, relative
        if path.suffix == ".html":
            text = path.read_text(encoding="utf-8")
            assert "Hallo Torsten" not in text, relative
            assert str(ROOT) not in text, relative
            pages[path] = Links(text)
        elif path.suffix in {".json", ".js", ".css"}:
            assert str(ROOT) not in path.read_text(encoding="utf-8"), relative
    for path, page in pages.items():
        for link in page.links:
            url = urlsplit(link)
            if url.scheme or url.netloc:
                continue
            target = (path.parent / unquote(url.path)).resolve() if url.path else path
            if target.is_dir():
                target /= "index.html"
            assert target.is_relative_to(output), (path, link)
            assert target.exists(), (path, link)
            if url.fragment and target in pages:
                assert unquote(url.fragment) in pages[target].ids, (path, link)
    print(f"PASS: {len(requirements)} requirements, {len(needs)} total records, "
          f"{len(pages)} HTML pages; {code_links} source-line links and the publication boundary checked.")
    print(f"Implementation traceability: {coverage['traced_functions']}/{coverage['total_functions']} "
          f"functions ({coverage['percent']}%); {coverage['standards_traced_functions']} to standards, "
          f"{coverage['objective_only_functions']} to model objectives only; "
          f"{coverage['untraced_functions']} untraced.")
    print(f"Verification: {len(tests)} test items, "
          f"{sum(1 for n in tests.values() if n['verifies'])} with requirement links.")


if __name__ == "__main__":
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", nargs="?", default="docs/_build/html")
    parser.add_argument("--allow-dirty-code", action="store_true",
                        help="Local preview only: accept working-tree line numbers against HEAD")
    args = parser.parse_args()
    check(Path(args.output), args.allow_dirty_code)
