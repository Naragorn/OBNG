from unittest import TestCase

from mask_modules import validate


class MaskModules(TestCase):
    def test_require_coverage_write(self):
        main = [' OpEntryPoint Fragment %1 "main"', '%2 = OpImageSampleImplicitLod %3 %4 %5']
        ref = main+['OpKill']
        trial = main+[' OpDecorate %93 BuiltIn SampleMask','%93 = OpVariable %66 Output',
                      '%8 = OpAccessChain %2 %93 %15','OpStore %8 %6']
        self.assertEqual(validate(ref,False),1)
        self.assertEqual(validate(trial,True),1)
        for extra in ('OpKill','EarlyFragmentTests','DepthReplacing','OpDemoteToHelperInvocation',
                      'OpDecorate %2 BuiltIn SampleMask'):
            with self.assertRaises(ValueError):
                validate(trial+[extra],True)
        for bad in (trial[:-1],trial[:-2]+['OpStore %9 %6'],ref,trial[1:]):
            with self.assertRaises(ValueError):
                validate(bad,True)
        with self.assertRaises(ValueError):
            validate(trial,False)
