"""Reference and trial must both survive an independent repeat."""
import unittest
from bench_plan import HERE
from replay_checks import install, receipts
from vegetation_overlay import proof, select_blended


class Replay(unittest.TestCase):
    def test_receipts(self):
        start = 'EarlySample tag=406 bytes=652 blend=1\n'
        check = 'ReplayCheck tag=406 blend=1 ref=0 refZ=0 test=0 testZ=0 cross=0\n'
        end = 'AlphaProof tag=406 func=5\n'
        self.assertEqual(receipts(start+check+end+start+end), [('406','1')])
        self.assertEqual(receipts(start+end), [])
        for log in (start, start+start+end, check+end, start+check.replace('blend=1','blend=0')+end):
            with self.assertRaises(ValueError):
                receipts(log)
        for key in ('ref','refZ','test','testZ','cross'):
            with self.assertRaises(ValueError):
                receipts(start+check.replace(key+'=0',key+'=1')+end)

    def test_overlay(self):
        text = proof((HERE/'AlphaProof.inc').read_text())
        for base in (text,select_blended(text)):
            patched = install(base)
            self.assertIn('repeatAlpha(d, tag, blend', patched)
            self.assertIn('::vegetation::proof() && repeatSample', patched)
            with self.assertRaises(ValueError):
                install(patched)
