import unittest

from paired_run import diagnostic_mode
from vegetation_checks import activation, mask_ini, selected


class SampleMask(unittest.TestCase):
    def test_isolation(self):
        meta=dict(engine='native',options='RenderThread=1',mask='mask')
        template=b'[Display]\r\n'
        for proof in (False,True):
            mode='mask-proof' if proof else 'mask'
            item=dict(meta,mask=mode)
            self.assertEqual(selected(item),mode)
            ini=mask_ini(template,item)
            self.assertIn(b'bBenchSampleCoverage=1',ini)
            self.assertIn(f'bBenchEarlyProof={int(proof)}'.encode(),ini)
            for key in ('wave','quad','dual','placement','presurvey','grass_survey','geometry','tile'):
                with self.assertRaises(ValueError):
                    mask_ini(template,{**item,key:key})
        for key in ('profile','shader_pairs','fragment_probe','validation'):
            with self.assertRaises(ValueError):
                mask_ini(template,dict(meta,mask='mask-proof',**{key:1}))
        for args in (dict(gpu_profile=True),dict(fragment_probe=True),dict(shader_pairs=1),dict(shader_validation='core')):
            with self.assertRaises(ValueError):
                diagnostic_mode('mask-proof',**args)

    def test_receipts(self):
        text = 'MaskStage grass ready proof=0\nMaskStage leaves ready proof=0\n'
        activation(text,'mask')
        activation(text.replace('proof=0','proof=1')+'AlphaProof','mask-proof')
        for bad in (text.replace('grass','leaves'),text.replace('Mask','Quad'),text+'MaskStage fallback\n',
                    text.replace('proof=0','proof=1'),text+'AlphaProof'):
            with self.assertRaises(ValueError):
                activation(bad,'mask')
