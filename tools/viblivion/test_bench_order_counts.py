import unittest
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import patch
import depth_counts

from order_counts import calls
from opaque_checks import settings
from paired_run import diagnostic_mode, prepare_renderer


class Counts(unittest.TestCase):
    @patch('paired_run.configure')
    def test_depth_binary_cannot_enter_timings(self, configure):
        with TemporaryDirectory() as folder:
            root=Path(folder)
            (root/'mv_base').mkdir()
            def setup(mode,digest):
                prepare_renderer(root,root,dict(binary=digest),mode,'RenderThread=1',False)
            with self.assertRaises(ValueError):
                setup('depth-near-count','normal')
            (root/'mv_base/depth-count.sha256').write_text('probe\n')
            for mode in ('depth-near',None):
                with self.assertRaises(ValueError):
                    setup(mode,'probe')
                setup(mode,'normal')
            setup('depth-near-count','probe')
            self.assertEqual(configure.call_count,3)

    def test_depth_probe_isolation(self):
        trial=dict(engine='native',options='RenderThread=1',profile=True,opaque='depth-near-count',vr=True)
        with self.assertRaises(ValueError):
            settings(b'',trial)
        with self.assertRaises(ValueError):
            diagnostic_mode('depth-near-count',gpu_profile=True)
        ini=settings(b'[Display]\r\n',dict(trial,shader_pairs=1))
        for flag in ('FragmentProbe','OpaqueGrass','NearGrass','EqualGrass','DepthGrass'):
            self.assertIn(f'bBench{flag}=1'.encode(),ini)

    def test_depth_receipts(self):
        work={i:(0,13680,2,0,6840,1) for i in (1,2)}
        first=(1,2280,110,405,0xa53f,0,5)
        seed=(2,2280,100,405,0xa537,0,3)
        shade=(2,2280,23,405,0xa52d,0,4)
        other=(2,2280,20,405,0xa53f,0,0)
        rows=[first,(1,*other[1:]),other,seed,shade]
        counts=depth_counts.calls(rows,work,1)
        self.assertEqual(counts['all'],{1:130,2:143})
        self.assertEqual(counts['selected_colour'],{1:110,2:23})
        self.assertEqual(counts['depth'],{2:100})
        for bad in (rows[:-1],rows[:-2]+[shade],rows+[other],rows[:-1]+[seed,shade],
                    rows[:-1]+[(2,4560,*shade[2:])],rows[:-1]+[(*shade[:4],0xa52f,0,4)],
                    rows[:-1]+[(2,2280,23,14,0xa52d,0,4)],rows[:-1]+[(1,*shade[1:])]):
            with self.assertRaises(ValueError):
                depth_counts.calls(bad,work,1)
        with self.assertRaises(ValueError):
            depth_counts.calls(rows,work,2)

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
