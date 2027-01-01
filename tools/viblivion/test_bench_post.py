"""Failure paths for the private draw attribution probe."""
from io import BytesIO
import unittest

import post_adapter
import post_checks
import post_report as trace
from paired_run import diagnostic_mode


def header(n):
    return trace.ROW.pack(n,0,0,*([0]*18))


def span(t,cat=3,*,draw=True,frame=10):
    fields=(6,1,1280,800,44) if draw else (0,)*5
    return trace.ROW.pack(frame,t,123 if draw else 0,cat,*fields,*([0]*12))


class PostTrace(unittest.TestCase):
    def test_roundtrip(self):
        old='\n'.join(a for a,_ in post_adapter.HOOKS)
        enabled=post_adapter.profiler(old,True)
        self.assertNotEqual(old,enabled)
        self.assertEqual(enabled,post_adapter.profiler(enabled,True))
        self.assertEqual(old,post_adapter.profiler(enabled,False))
        with self.assertRaises(ValueError):
            post_adapter.profiler(old.replace('sceneTrace.mark','changed'),True)

    def test_standalone(self):
        self.assertIsNone(diagnostic_mode('post-trace'))
        for opts in ({'gpu_profile':True},{'fragment_probe':True},{'shader_pairs':1},{'shader_validation':'sync'}):
            with self.assertRaises(ValueError):
                diagnostic_mode('post-trace',**opts)
        meta=dict(engine='native',options='RenderThread=1',profile=True,post_trace=True)
        for k,v in (('profile',False),('gradient','fine-proof'),('post_trace',False),('options','RenderThread=0')):
            with self.assertRaises(ValueError):
                post_checks.settings(b'',{**meta,k:v})

    def test_corrupt(self):
        for buf in (b'',header(0),header(2)+span(.2),header(1)+span(-1),
                    header(1)+span(1,2),header(1)+span(float('nan'))):
            with self.assertRaises(ValueError):
                list(trace.intervals(BytesIO(buf)))

    def test_sum_and_inactive(self):
        buf=header(5)+span(.2)+span(.3)+span(1,draw=False)+span(.1,4)+span(.2,frame=11,draw=False)
        gpu={10:dict(gpu_post=1.5,gpu_other=.1),11:dict(gpu_post=.2,gpu_other=0)}
        raw=list(trace.intervals(BytesIO(buf)))
        out=list(trace.summarize(raw,[10,11],gpu))
        self.assertEqual(len(out),3)
        self.assertEqual(out[1][7:12],(2,1,2,'0.250000','0.500000'))
        for rows,ids in ((raw,[10,10]),(raw[1:],[10,11]),(raw,[11]),(raw,[10,12])):
            with self.assertRaises(ValueError):
                list(trace.summarize(rows,ids,gpu))
