from unittest import TestCase

from clear_adapter import BEGIN,OLD,HELD,OFF,draw
from clear_checks import activation,ROW,TRIAL,PROOF,counters,decode,replays,settings
from clear_report import summarize
from paired_run import diagnostic_mode


class PendingClear(TestCase):
    def test_patch(self):
        src=BEGIN+'\n'+OLD
        on=draw(src,True)
        self.assertIn(HELD,on)
        self.assertLess(len(on.splitlines()),len(src.splitlines()))
        self.assertEqual(draw(on,True),on)
        self.assertEqual(draw(on,False),BEGIN+'\n'+OFF)
        self.assertEqual(draw(draw(on,False),True),on)
        for bad in (src+src,src.replace('EndRendering','other'),on.replace('clearHeld=false','broken')):
            with self.assertRaises(ValueError):
                draw(bad,True)

    def test_settings(self):
        ini=b'[Display]\r\n'
        meta=dict(engine='native',options='RenderThread=1',profile=True,clear=TRIAL,shader_pairs=1)
        self.assertIn(b'iBenchFoldClearPairs=1',settings(ini,meta))
        self.assertEqual(diagnostic_mode(TRIAL,shader_validation='sync'),'sync')
        for k,v in (('clear',PROOF),('profile',False),('gradient','coarse'),('shader_pairs',3),('validation','core')):
            with self.assertRaises(ValueError):
                settings(ini,{**meta,k:v})
        with self.assertRaises(ValueError):
            diagnostic_mode(PROOF,shader_pairs=1)

    def test_checks(self):
        summary='ClearChecks eligible=9 folded=7 refused=0\n'
        ctrl='ClearProof slot=1 late=0 size=1280x800 bytes=4096000 zbytes=0 colour=0 depth=0\n'
        log=summary+ctrl+ctrl.replace('late=0','late=1')
        self.assertEqual(len(replays(log,(1280,800))),2)
        for mutation in ('slot=1','4096000','depth=0','colour=0','late=1','refused=0','folded=7'):
            with self.assertRaises(ValueError):
                replays(log.replace(mutation,mutation[:-1]+'9'),(1280,800))
        with self.assertRaises(ValueError):
            counters(log,1)

    def test_activation(self):
        log='ClearChecks eligible=9 folded=9 refused=0'
        opt='RenderThread=1'
        self.assertEqual(activation({},'',opt),opt)
        self.assertEqual(activation(dict(clear=TRIAL),log,opt),opt+'+'+TRIAL)
        for meta,mode in (({},opt),(dict(clear=PROOF),opt),(dict(clear=TRIAL),'RenderThread=0')):
            with self.assertRaises(ValueError):
                activation(meta,log,mode)

    def test_trace(self):
        rows=b''.join(ROW.pack(89,0,0,1,1,0,folded) for folded in (0,2,2,0))
        data=decode(rows,1,(8,4))
        for bad,phase in ((rows[:-1],1),(rows,2),(rows*2,1)):
            with self.assertRaises(ValueError):
                decode(bad,phase,(8,4))
        gpu={i:dict(gpu_water=0,gpu_offscreen=0,gpu_scene=1,gpu_post=2 if i in (1,4) else 1,gpu_other=0,
                    gpu_ms=3 if i in (1,4) else 2,pipelines_created=0,shaders_compiled=0,readbacks=0,
                    ring_overflows=0) for i in data}
        def paired():
            return list(summarize(list(data),data,gpu,1))[-1]
        self.assertEqual(paired()[:4],['matched','gpu_ms',4,1])
        self.assertEqual(paired()[-1],1)
        gpu[2]['readbacks']=1
        with self.assertRaises(ValueError):
            paired()
        gpu[2]['readbacks']=0
        data[4]=(11,*data[4][1:])
        with self.assertRaises(ValueError):
            paired()
