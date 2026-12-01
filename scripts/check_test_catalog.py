#!/usr/bin/env python3
"""Check that docs/verification/tests.json lists exactly the registered CTest tests."""
from pathlib import Path
import json
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]


# @test-ids: TEST_TEST_CATALOG
def main(build_dir):
    listing = subprocess.run(["ctest", "--test-dir", build_dir, "-N"], check=True,
                             capture_output=True, text=True).stdout
    registered = set(re.findall(r"Test\s+#\d+:\s+(\S+)", listing))
    catalog = json.loads((ROOT / "docs/verification/tests.json").read_text())
    listed = {t["name"] for t in catalog["tests"]}
    missing = sorted(registered - listed)
    stale = sorted(listed - registered)
    if missing or stale:
        print("tests.json out of date. Missing:", missing, "Not registered:", stale)
        return 1
    print(f"PASS: {len(listed)} CTest tests listed in docs/verification/tests.json")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1] if len(sys.argv) > 1 else "build"))
