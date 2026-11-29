"""A campaign must not report PASS from a result file it did not just produce."""

import os
import tempfile
import time
import unittest
from pathlib import Path

from simulation.experiments.format56_campaign import result_is_stale


class Format56Freshness(unittest.TestCase):
    def test_old_pass_file_is_stale(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "result.json"
            path.write_text('{"pass": true}\n')
            old = time.time() - 60
            os.utime(path, (old, old))
            self.assertTrue(result_is_stale(path, time.time()))

    def test_file_written_after_start_is_fresh(self):
        with tempfile.TemporaryDirectory() as tmp:
            started = time.time()
            path = Path(tmp) / "result.json"
            path.write_text('{"pass": true}\n')
            self.assertFalse(result_is_stale(path, started))


if __name__ == "__main__":
    unittest.main()
