import unittest

from order_counts import calls
from opaque_checks import settings
from paired_run import diagnostic_mode


class Counts(unittest.TestCase):
    def test_isolation(self):
        meta=dict(engine='native',options='RenderThread=1',profile=True,opaque='order-count')
        with self.assertRaises(ValueError):
            settings(b'',meta)
        with self.assertRaises(ValueError):
            diagnostic_mode('order-count',gpu_profile=True)
        for phase in (1,2):
            diagnostic_mode('order-count',shader_pairs=phase)
            ini=settings(b'[Display]\r\n',dict(meta,shader_pairs=phase))
            for key in ('bBenchOrderGrass','bBenchFragmentProbe'):
                self.assertIn(f'{key}=1'.encode(),ini)

    def test_alignment(self):
        w={1:(12,90,3)}
        draw=(1,10,1024,405,15,0,0)
        self.assertEqual(calls([draw]*3,w),{1:3072})
        for row in ((1,9,1024,405,15,0,0),(1,10,1024,405,15,0,1),(1,10,1024,405,14,0,0)):
            with self.assertRaises(ValueError):
                calls([row]*3,w)
        with self.assertRaises(ValueError):
            calls([draw]*2,w)
