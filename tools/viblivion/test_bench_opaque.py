import unittest

from bench_plan import HERE
from opaque_adapter import SITES,toggle
from coverage_adapter import replay_gate
from opaque_checks import compare,settings,stats
from opaque_report import decode
from paired_run import diagnostic_mode
from shader_pair_report import WORK


class Opaque(unittest.TestCase):
    def test_near_grass_requires_both_views(self):
        trial=dict(engine='native',options='RenderThread=1',profile=False,vr=True,opaque='depth-near-proof')
        ini=settings(b'[Display]\r\n',trial)
        for key in ('NearGrass','EqualGrass','DepthGrass','OpaqueGrass','OpaqueProof'):
            self.assertIn(('bBench'+key+'=1').encode(),ini)
        with self.assertRaises(ValueError):
            settings(b'[Display]\r\n',dict(trial,vr=False))
        summary=('OpaqueInput\nOpaqueRepeat ref=0 refZ=0 test=0 testZ=0\n'
                 'OpaqueStats seen=3 eligible=2 drawn=3 fallback=0 triangles=6840\n'
                 'DepthSeed drawn=3 rejected=0\nDepthEqual drawn=3\n')
        draw='OpaqueProof size=4036x3376 vertices=6840 triangles=2280 touched=32 colour=0 depth=0\n'
        log=summary+draw+'DepthView eye=0 visible=1\n'+draw+'DepthView eye=1 visible=1\n'
        def replay(text):
            return compare(text,(4036,3376),seed=True,equal=True,near=True)
        self.assertEqual(replay(log)[1:],(2,2))
        for bad in (log.replace('eye=0','eye=1'),log.replace('visible=1','visible=0'),
                    log.replace('eye=1','eye=2'),log+'DepthView eye=0 visible=1\n',
                    log.replace('DepthView eye=1 visible=1\n','')):
            with self.assertRaises(ValueError):
                replay(bad)

    def test_depth_receipts(self):
        meta=dict(engine='native',options='RenderThread=1',profile=False,opaque='depth-grass')
        ini=settings(b'[Display]\r\n',meta)
        self.assertIn(b'bBenchDepthGrass=1',ini)
        self.assertIn(b'bBenchOpaqueGrass=1',ini)
        text='OpaqueStats seen=17 eligible=7 drawn=7 fallback=0 triangles=250\n'
        extra='DepthSeed drawn=7 rejected=0\n'
        stats(text+extra,seed=True)
        stats(text+extra+'DepthEqual drawn=7\n',seed=True,equal=True)
        for bad in ('', 'DepthEqual drawn=6\n'):
            with self.assertRaises(ValueError):
                stats(text+extra+bad,seed=True,equal=True)
        for bad in ('',extra*2,extra.replace('7','6'),extra.replace('0','1')):
            with self.assertRaises(ValueError):
                stats(text+bad,seed=True)
        with self.assertRaises(ValueError):
            stats(text+extra)
        with self.assertRaises(ValueError):
            diagnostic_mode('depth-grass-proof',gpu_profile=True)

    def test_isolation(self):
        ini=b'[Display]\r\n'
        meta=dict(engine='native',options='RenderThread=1',profile=False,opaque='opaque')
        self.assertIn(b'bBenchOpaqueGrass=1',settings(ini,meta))
        proof=dict(meta,opaque='opaque-proof')
        self.assertIn(b'bBenchOpaqueProof=1',settings(ini,proof))
        for key in ('wave','quad','dual','mask','grass_survey','placement','early','alpha','geometry',
                    'fragment_probe','tile','release','presurvey','reference','previous'):
            with self.assertRaises(ValueError):
                settings(ini,dict(meta,**{key:True}))
        for invalid in (dict(profile=True),dict(shader_pairs=1),dict(validation='core')):
            with self.assertRaises(ValueError):
                settings(ini,dict(proof,**invalid))
        for key in ('fragment_probe','shader_pairs','gpu_profile','shader_validation'):
            with self.assertRaises(ValueError):
                diagnostic_mode('opaque-proof',**{key:1})
        self.assertIn(b'iBenchVegetationPairs=2',settings(ini,dict(meta,profile=True,shader_pairs=2)))

    def test_order(self):
        meta=dict(engine='native',options='RenderThread=1',profile=False,opaque='order')
        ini=settings(b'[Display]\r\n',meta)
        self.assertIn(b'bBenchOrderGrass=1',ini)
        self.assertNotIn(b'bBenchOpaqueGrass=1',ini)
        self.assertIn(b'bBenchOpaqueProof=1',settings(ini,dict(meta,opaque='order-proof')))
        with self.assertRaises(ValueError):
            diagnostic_mode('order-proof',shader_pairs=1)
        log='OpaqueStats seen=17 eligible=7 drawn=7 fallback=0 triangles=250\nOrderActive commands=7 moved=14\n'
        stats(log,ordered=True)
        with self.assertRaises(ValueError):
            stats(log,ordered=False)
        for bad in (log.split('Order')[0],log.replace('moved=14','moved=13'),log.replace('commands=7','commands=6')):
            with self.assertRaises(ValueError):
                stats(bad,ordered=True)

    def test_receipts(self):
        log='OpaqueStats seen=17 eligible=7 drawn=7 fallback=0 triangles=250\n'
        stats(log)
        for bad in (log*2,log.replace('fallback=0','fallback=1'),log.replace('drawn=7','drawn=6'),
                    log+'OpaqueProof\n'):
            with self.assertRaises(ValueError):
                stats(bad)
        stats(log.replace('drawn=7','drawn=4'),phase=1)
        replay='OpaqueInput\nOpaqueRepeat ref=0 refZ=0 test=0 testZ=0\n'+log.replace('drawn=7','drawn=8')
        replay+='OpaqueProof size=1280x800 vertices=6840 triangles=2280 touched=3 colour=0 depth=0\n'*2
        compare(replay,(1280,800))
        for key in ('refZ=0','ref=0','test=0','testZ=0','colour=0','depth=0','triangles=2280','size=1280x800'):
            with self.assertRaises(ValueError):
                compare(replay.replace(key,key[:-1]+'1'),(1280,800))
        with self.assertRaises(ValueError):
            compare(replay.replace('touched=3','touched=0'),(1280,800))

    def test_adapter(self):
        for name in SITES:
            source=(HERE/name).read_text()
            if name=='GeometryFront.inc':
                source+='#include "FragmentFront.inc"\n'
            change=toggle(source,name,True)
            self.assertNotEqual(change,source)
            self.assertEqual(toggle(change,name,True),change)
            self.assertEqual(toggle(change,name,False),source)
            with self.assertRaises(ValueError):
                toggle(change.replace(SITES[name][-1][1],'unreviewed'),name,False)

    def test_coverage_then_order_rebuild(self):
        name='GeometryFront.inc'
        original=(HERE/name).read_text()+'#include "FragmentFront.inc"\n'
        base=replay_gate(original+'if (::vegetation::probe() && replayDepth(d)) return;\n')
        self.assertEqual(replay_gate(base),base)
        ordered=toggle(base,name,True)
        self.assertIn('!::grassorder::enabled() && replayDepth(',ordered)
        self.assertEqual(toggle(replay_gate(ordered),name,True),ordered)
        self.assertEqual(toggle(replay_gate(ordered),name,False),base)
        for drift in (ordered+base,ordered.replace('replayDepth(', 'other('),original):
            with self.assertRaises(ValueError):
                replay_gate(drift)

    def test_trace(self):
        def frame(ref):
            return WORK.pack(13,60,10,10*ref,0,0)+WORK.pack(11,30,3,3*ref,3*(1-ref),0)
        data=frame(1)+frame(0)+frame(0)+frame(1)
        result=decode(data,1)
        self.assertEqual(result[1],result[2])
        for bad in (data[1:],data[:32],frame(0),frame(1)[:32]+frame(0)[32:],
                    frame(1)[:32]+WORK.pack(0,63,3,3,0,0)):
            with self.assertRaises(ValueError):
                decode(bad,1)
