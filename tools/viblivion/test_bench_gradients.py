import unittest
import struct

from gradient_checks import PROOFS,settings
from gradient_report import keys,check_module,readback,bindings
from paired_run import diagnostic_mode


class Gradients(unittest.TestCase):
    def test_time_and_activation(self):
        from gradient_checks import activation,LIVE
        template=b'[Display]\r\n'
        meta=dict(engine='native',options='RenderThread=1',profile=True)
        for live in LIVE:
            rate=PROOFS.index(live+'-proof')+1
            base=dict(meta,gradient=live,shader_pairs=2)
            result=settings(template,base)
            self.assertIn(f'iBenchGrassGradients={rate}'.encode(),result)
            self.assertIn(b'iBenchVegetationPairs=2',result)
            self.assertIn(b'bBenchEarlyProof=0',result)
            self.assertIsNone(diagnostic_mode(live,shader_pairs=1))
            self.assertEqual(diagnostic_mode(live,shader_validation='sync'),'sync')
            log=live.title()+'Stage grass ready proof=0\n'
            log+='ShadowReceipts original=0 candidate=1 fallback=0\n'
            activation(log,live)
            activation(log.replace("original=0","original=1"),live,2)
            for k in ("original=0","fallback=0"):
                with self.assertRaises(ValueError):
                    activation(log.replace(k,k[:-1]+'1'),live)
            for wrong in ('',log+'AlphaProof',log+'FineStage ',log.replace('proof=0','proof=1')):
                with self.assertRaises(ValueError):
                    activation(wrong,live)
            for k,v in (('profile',False),('gradient','fine'),('opaque','order'),('validation','core'),('shader_pairs',3)):
                with self.assertRaises(ValueError):
                    settings(template,{**base,k:v})
            with self.assertRaises(ValueError):
                activation(log,None)

    def test_grass_whole_gpu(self):
        from shader_pair_report import whole_gpu
        ids=[1,2,3,4]
        work={(i,405):(10,32,1,0) for i in ids}
        gpu={i:dict(gpu_ms=2 if i in (1,4) else 1,shaders_compiled=0,readbacks=0,
                    ring_overflows=0,pipelines_created=0) for i in ids}
        def paired():
            return list(whole_gpu(ids,work,gpu,1,(405,)))[1]
        self.assertEqual(paired()[4],1)
        self.assertEqual(paired()[-1],1)
        work[3,405]=(11,32,1,0)
        self.assertEqual(paired()[4],0)

    def test_isolation(self):
        for rate,name in enumerate(PROOFS,1):
            meta=dict(engine='native',options='RenderThread=1',gradient=name)
            self.assertIn(f'iBenchGrassGradients={rate}'.encode(),settings(b'[Display]\r\n',meta))
            for key in ('profile','shader_pairs','validation','mask','opaque','tile','geometry','placement'):
                with self.assertRaises(ValueError):
                    settings(b'',dict(meta,**{key:1}))
            for key in ('gpu_profile','fragment_probe','shader_pairs','shader_validation'):
                with self.assertRaises(ValueError):
                    diagnostic_mode(name,**{key:1})

    def test_bindings(self):
        span=struct.Struct('<24I')
        record=span.pack(4,12,*range(22))
        self.assertEqual(bindings(record*2),[dict(draws=8,first=tuple(range(11)),second=tuple(range(11,22)))])
        for bad in (b'',record[:-1],span.pack(4,11,*range(22))):
            with self.assertRaises(ValueError):
                bindings(bad)

    def test_modules(self):
        good='\n'.join(f'{i} '+s*32 for i,s in enumerate('abc'))
        self.assertEqual(len(keys(good)),3)
        for bad in (good.replace('b','a'),good[:-1],good.replace('2 ','1 ')):
            with self.assertRaises(ValueError):
                keys(bad)
        a=['OpEntryPoint Fragment %1','OpImageSampleImplicitLod']
        b=a+['OpDPdxFine','OpDPdyFine']*2+['OpKill']+['OpImageSampleExplicitLod Grad %1']*2
        check_module(a+['OpImageSampleImplicitLod']*2+['OpKill'],'')
        check_module(b,'Fine')
        for bad in (b[:-1],b+['DepthReplacing'],b+['OpKill'],a,b[:-3]+[b[-1],b[-3],b[-1]],b[:2]+[b[-3]]+b[2:6]+b[-2:]):
            with self.assertRaises(ValueError):
                check_module(bad,'Fine')
        with self.assertRaises(ValueError):
            check_module(b,'Coarse')

    def test_mask(self):
        cache='\n'.join(f'{i} '+s*32 for i,s in enumerate('abcd'))
        self.assertEqual(len(keys(cache)),4)
        sample='OpImageSampleImplicitLod'
        mask='OpImageSampleExplicitLod Lod %1'
        before=['OpEntryPoint Fragment %1',sample,sample]
        check_module(before+['OpKill',mask],'Canopy')
        for bad in (before+[mask,'OpKill'],before+['OpKill',mask,'OpDPdx'],before+['OpKill',sample]):
            with self.assertRaises(ValueError):
                check_module(bad,'Canopy')

    def test_differences(self):
        capture=('FineStage grass ready proof=1\nEarlyCompiled bytes=3128\n'
                 'EarlySample tag=406 bytes=652 blend=1\n'
                 'ReplayCheck tag=406 blend=1 ref=0 refZ=0 test=0 testZ=0 cross=0\n'
                 'AlphaProof tag=406 func=5 size=1280x800 touched=3 colour=0 depth=0\n')
        def check(text):
            return readback(text,(1280,800),'fine-proof')
        self.assertEqual(check(capture)['mismatches'],0)
        self.assertEqual(check(capture.replace('colour=0','colour=2').replace('cross=0','cross=2'))['mismatches'],1)
        canopy=capture.replace('FineStage','CanopyStage')
        for receipt in ('','CanopyChecks original=1 candidate=0\n','CanopyChecks original=2 candidate=2\n'*2):
            with self.assertRaises(ValueError):
                readback(canopy+receipt,(1280,800),'canopy-proof')
        readback(canopy+'CanopyChecks original=1 candidate=2\n',(1280,800),'canopy-proof')
        for bad in (capture.replace('FineStage','CoarseStage'),capture.replace('652','452'),capture.replace('touched=3','touched=0')):
            with self.assertRaises(ValueError):
                check(bad)
