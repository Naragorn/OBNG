import unittest

from placement_report import corrected_delta
from paired_run import diagnostic_mode, native_run


class Placement(unittest.TestCase):
    def test_isolated_change(self):
        for slot in ((8,4),(2,0),(0,0)):
            corrected_delta((0,0),slot,((0,0),slot),(slot,slot))
        baseline=((0,0),(10,7))
        good=((10,7),(10,7))
        for bad in (((0,0),good),((9,7),good),((10,7),((10,7),(10,6))),((10,7),((10,6),(10,7)))):
            with self.assertRaises(ValueError):
                corrected_delta((0,0),bad[0],baseline,bad[1])
        with self.assertRaises(ValueError):
            corrected_delta((0,0),(10,7),good,good)

    def test_separate_proof(self):
        for args in (dict(gpu_profile=True),dict(fragment_probe=True),dict(shader_pairs=2),
                     dict(shader_validation='core')):
            with self.assertRaises(ValueError):
                diagnostic_mode('placement-control',**args)
        with self.assertRaises(ValueError):
            native_run('invalid',False,'placement-control')
