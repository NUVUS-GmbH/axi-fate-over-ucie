"""Compile docs/verification/tests.json into Sphinx-Needs test items.

Each CTest test becomes one ``test`` need. Its ``verifies`` links name the
requirements whose acceptance criteria the test checks. Generated pages must
not be edited.
"""
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CATALOG = ROOT / "verification/tests.json"
OUTPUT = ROOT / "source/_generated"


def test_id(name):
    return "TEST_" + name.upper()


def load():
    return json.loads(CATALOG.read_text())


def generate():
    OUTPUT.mkdir(parents=True, exist_ok=True)
    catalog = load()
    tests = catalog["tests"]
    names = [t["name"] for t in tests]
    if len(names) != len(set(names)):
        raise ValueError("Duplicate test name in docs/verification/tests.json")
    linked = sum(1 for t in tests if t["verifies"])
    lines = ["Verification tests", "==================", "",
             f"The {len(tests)} CTest tests of this repository, generated from "
             "``docs/verification/tests.json``. A test's *verifies* links name the requirements "
             "whose acceptance criteria it checks, and its *code_url* links point to the code that defines "
             "it (``@test-ids`` markers extracted by Sphinx-CodeLinks). A passing test is evidence for those criteria "
             "under the model's assumptions; it is not proof of protocol compliance.", "",
             f"{linked} of {len(tests)} tests carry requirement links. A test without links has "
             "not been assigned any yet; that does not mean it checks nothing.", "",
             "Requirement-to-test view", "------------------------", "",
             ".. needtable::", "   :filter: type == 'req' and len(verifies_back) > 0",
             "   :columns: id; title; verifies_back", "   :style: datatables", "",
             "Requirements of the model objectives without a test", "---------------------------------------------------", "",
             ".. needtable::", "   :filter: type == 'req' and scope == 'nuvus_model' and len(verifies_back) == 0",
             "   :columns: id; title", "   :style: table", "",
             "Tests", "-----", "",
             ".. needtable::", "   :filter: type == 'test'",
             "   :columns: id; title; kind; verifies; code_url", "   :style: datatables", ""]
    for t in tests:
        lines += [f".. test:: {t['name']}", f"   :id: {test_id(t['name'])}", "   :status: defined",
                  f"   :kind: {t['kind']}", "   :scope: ctest"]
        if t["verifies"]:
            lines.append("   :verifies: " + "; ".join(t["verifies"]))
        lines += ["", f"   {t['kind'].capitalize()}, registered in CTest as ``{t['name']}``. "
                  f"Run with ``ctest --test-dir build -R '^{t['name']}$'``.", ""]
        if t.get("code_link_missing"):
            lines += [f"   No source link: {t['code_link_missing']}", ""]
    content = "\n".join(lines)
    path = OUTPUT / "tests.rst"
    if not path.exists() or path.read_text(encoding="utf-8") != content:
        path.write_text(content, encoding="utf-8")


if __name__ == "__main__":
    generate()
