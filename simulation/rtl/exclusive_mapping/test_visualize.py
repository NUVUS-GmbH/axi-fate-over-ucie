"""Checks that visualization slicing preserves boundary state and transitions."""
import tempfile
import unittest
from pathlib import Path
from visualize import crop_vcd, parse_vcd, windows


class VisualizationTests(unittest.TestCase):
    def test_cropped_initial_state_and_transitions_match_original(self):
        header = '$timescale 1ps $end\n$enddefinitions $end\n'
        events = [(0,'!','0!'),(0,'"','b001 "'),(5,'!','1!'),
                  (10,'"','b101 "'),(15,'!','0!'),(30,'!','1!')]
        with tempfile.TemporaryDirectory() as directory:
            path=Path(directory)/'crop.vcd'
            path.write_text(crop_vcd(header,events,10,20))
            _, actual=parse_vcd(path)
        self.assertEqual(actual,[(10,'!','1!'),(10,'"','b101 "'),(15,'!','0!')])
        self.assertNotIn((30,'!','1!'),actual)

    def test_reject_incomplete_or_mismatched_boundaries(self):
        for log in ['CASE_BEGIN name=a tick=1',
                    'CASE_BEGIN name=a tick=1\nCASE_END name=b tick=2']:
            with self.assertRaises(ValueError): windows(log)

    def test_boundaries_include_no_helper_task_scenarios(self):
        self.assertEqual(windows('CASE_BEGIN name=stall tick=10\nCASE_END name=stall tick=30'),
                         {'stall':(10,30)})

if __name__ == '__main__': unittest.main()
