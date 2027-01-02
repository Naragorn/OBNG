"""A request for one pass must fail if Classic delivered two, and vice versa."""
from pathlib import Path
import unittest
from unittest.mock import patch

import paired_plan
import paired_report


class Modes(unittest.TestCase):
    def test_schedule(self):
        old = paired_plan.hand_script(True)
        new = paired_plan.hand_script(True, True)
        self.assertIn('SinglePassStereo=1\n', new)
        self.assertEqual(old, new.replace('SinglePassStereo=1', 'SinglePassStereo=0'))
        with self.assertRaises(ValueError):
            paired_plan.hand_script(False, True)

    def test_measured_not_requested(self):
        with patch.object(paired_report.stereo, 'headset', return_value=('4036x3376 an eye IPD 63 mm',90)), \
             patch.object(paired_report.stereo, 'read_capture', return_value=({'qpc_frequency':10**7}, [], [], None)), \
             patch.object(paired_report.stereo, 'bounds', return_value=(0, 100)), \
             patch.object(paired_report.stereo, 'analyze') as analyze, \
             patch.object(paired_report, 'deliveries', return_value={'n':3}), \
             patch.object(Path, 'read_text', return_value=''):
            for single in (True, False):
                for actual in (0, 1, 2):
                    analyze.return_value = (actual, {'interval':[10,11,12]})
                    if actual == (1 if single else 2):
                        _, scenes = paired_report.classic_vr(Path('.'), '', single)
                        self.assertEqual(set(scenes), set(paired_plan.WINDOWS))
                    else:
                        with self.assertRaisesRegex(ValueError, 'world passes'):
                            paired_report.classic_vr(Path('.'), '', single)
