#!/usr/bin/env python3
"""Regression tests for the implementation coverage denominator and associations."""
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "docs/source/_ext"))
from implementation_coverage import analyse


class CoverageTests(unittest.TestCase):
    def inspect(self, cpp, hpp=""):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            (root / "src").mkdir()
            (root / "src/sample.cpp").write_text(cpp)
            if hpp:
                (root / "src/sample.hpp").write_text(hpp)
            # Out-of-scope implementation must not enter the denominator.
            (root / "tests").mkdir()
            (root / "tests/example.cpp").write_text("void excluded() {}")
            return analyse(root, {"REQ_A", "REQ_B"}, "abc123")

    def test_preceding_and_contained_markers_and_untraced_denominator(self):
        report = self.inspect("""
// @need-ids: REQ_A
// Description of the function.
int first() { return 1; }
int second() {
    // @need-ids: REQ_A, REQ_B
    return 2;
}
int third() { return 3; }
""")
        self.assertEqual((report["total_functions"], report["traced_functions"], report["untraced_functions"]), (3, 2, 1))
        self.assertEqual(report["percent"], 66.67)
        self.assertEqual(report["functions"][1]["requirements"], ["REQ_A", "REQ_B"])

    def test_field_file_and_string_markers_do_not_cover_functions(self):
        report = self.inspect('''
// @need-ids: REQ_A
int setting = 1;
int untraced() { const char* s = "// @need-ids: REQ_B"; return setting; }
// @need-ids: REQ_B
namespace N { int other() { return 2; } }
''')
        self.assertEqual(report["total_functions"], 2)
        self.assertEqual(report["traced_functions"], 0)
        self.assertEqual(len(report["unassigned_markers"]), 2)

    def test_template_header_overloads_declarations_and_lambdas(self):
        report = self.inspect("int declared(int);", """
// @need-ids: REQ_A
template<class T> T identity(T value) { return value; }
struct A {
    int method() { auto lambda = [] { return 1; }; return lambda(); }
    // @need-ids: REQ_B
    int method(int value) { return value; }
};
struct B { int method() { return 2; } };
""")
        self.assertEqual(report["total_functions"], 4)
        self.assertEqual(report["traced_functions"], 2)
        self.assertEqual(len({f["id"] for f in report["functions"]}), 4)

    def test_ids_survive_line_movements_and_links_update(self):
        before = self.inspect("// @need-ids: REQ_A\nint f() { return 1; }")
        after = self.inspect("\n\n// @need-ids: REQ_A\nint f() { return 1; }")
        self.assertEqual(before["functions"][0]["id"], after["functions"][0]["id"])
        self.assertEqual(after["functions"][0]["line_start"], 4)
        self.assertTrue(after["functions"][0]["url"].endswith("#L4"))

    def test_unknown_id_is_not_coverage(self):
        with self.assertRaisesRegex(ValueError, "Unknown requirement"):
            self.inspect("// @need-ids: REQ_UNKNOWN\nvoid f() {}")

    def test_nested_definition_does_not_cover_outer_function(self):
        report = self.inspect("""
void outer() {
    struct Local {
        void inner() {
            // @need-ids: REQ_A
        }
    };
}
""")
        self.assertEqual(report["total_functions"], 2)
        self.assertEqual(report["traced_functions"], 1)
        self.assertFalse(report["functions"][0]["requirements"])

    def test_objective_only_functions_are_counted_apart_from_standards(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            (root / "src").mkdir()
            (root / "src/sample.cpp").write_text("""
// @need-ids: REQ_A, NUVUS_MODEL_X
int both() { return 1; }
// @need-ids: NUVUS_MODEL_X
int objective_only() { return 2; }
int untraced() { return 3; }
""")
            report = analyse(root, {"REQ_A", "NUVUS_MODEL_X"}, "abc123")
        self.assertEqual(report["traced_functions"], 2)
        self.assertEqual(report["standards_traced_functions"], 1)
        self.assertEqual(report["objective_only_functions"], 1)
        self.assertEqual(report["percent_standards"], 33.33)

    def test_empty_scope_has_no_percentage(self):
        report = self.inspect("int only_a_declaration();")
        self.assertEqual(report["total_functions"], 0)
        self.assertIsNone(report["percent"])


if __name__ == "__main__":
    unittest.main()
