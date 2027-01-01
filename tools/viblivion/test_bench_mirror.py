from unittest import TestCase
from mirror_adapter import HEAD,MIRROR,SCOPE,stereo
from mirror_checks import PROOF,differences,settings
from paired_run import diagnostic_mode


class MirrorProbe(TestCase):
    def test_patch(self):
        old=HEAD+'\n'+MIRROR+'\n}\n'
        changed=stereo(old,True)
        self.assertIn(SCOPE,changed)
        self.assertEqual(changed,stereo(changed,True))
        self.assertEqual(old,stereo(changed,False))
        for bad in (old+old,changed.replace(SCOPE,'    benchMirror'),old.replace('Mirror','Mirror2')):
            with self.assertRaises(ValueError):
                stereo(bad,True)

    def test_settings(self):
        meta=dict(engine='native',options='RenderThread=1',vr=True,mirror=PROOF)
        self.assertIn(b'bBenchMirrorProof=1',settings(b'[Display]\r\n',meta))
        for k,v in (('profile',True),('vr',False),('gradient','coarse'),('clear','fold-clear'),('tile',1)):
            with self.assertRaises(ValueError):
                settings(b'',{**meta,k:v})
        with self.assertRaises(ValueError):
            diagnostic_mode(PROOF,shader_pairs=1)

    def test_trace(self):
        text=''.join(f'MirrorState id={i}\nMirrorProof id={i} size=4036x3376 bytes={4036*3376*4} '
                     'nonzero=4 rgb=3 alpha=0 max=1\n' for i in range(6))
        self.assertEqual(len(differences(text)),6)
        for k in ('4036','nonzero=4','id=4 size','max=1','MirrorState'):
            with self.assertRaises(ValueError):
                differences(text.replace(k,'0'))
