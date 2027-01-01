"""Verify the exact execution-mode delta and reject partial shader controls."""
import unittest
from shader_modes import DUAL, check_quad, original_lines, check_depth
from shader_delta_report import cache_keys


class ShaderModes(unittest.TestCase):
    def test_cache_pairs(self):
        names = [f'GRASS200{i}.pso' for i in range(2,6)] + ['STLEAF2000.pso','STLEAF2001.pso']
        lines = [name+' '+' '.join(f'{3*i+j:032x}' for j in range(3)) for i,name in enumerate(names)]
        self.assertEqual(list(cache_keys(lines)),names)
        for bad in (lines[1:],lines+lines[:1],lines[:5]+[lines[4]],
                    [lines[0].replace('GRASS2002','../unknown')]+lines[1:],
                    [lines[0].replace('0000','../../')]+lines[1:],
                    [lines[0].replace('0001','0000')]+lines[1:]):
            with self.assertRaises(ValueError):
                cache_keys(bad)

    def test_quad(self):
        before = ['OpExecutionMode %3 QuadDerivativesKHR','OpExecutionMode %3 RequireFullQuadsKHR',
                  'OpImageSampleImplicitLod','OpGroupNonUniformQuadAnyKHR']
        code = before+['OpImageSampleImplicitLod','OpKill']
        self.assertEqual(check_quad(code),1)
        self.assertEqual(check_quad(before+['OpKill']),0)
        for bad in (code[1:], code[:-1], code+before, code[:3]+code[4:], ['OpImageSample']+code):
            with self.assertRaises(ValueError):
                check_quad(bad)

    def test_depth(self):
        lines = ['OpEntryPoint Fragment %8 "main" %11',f'OpExtension "{DUAL}"',
                 'OpExecutionMode %8 EarlyAndLateFragmentTestsAMD','OpExecutionMode %8 DepthReplacing',
                 'OpExecutionMode %8 DepthUnchanged','OpDecorate %11 BuiltIn FragDepth','OpKill','OpStore %11 %45']
        check_depth(lines)
        for i in range(len(lines)):
            with self.assertRaises(ValueError):
                check_depth(lines[:i]+lines[i+1:])
        for extra in (lines[5],lines[7]):
            with self.assertRaises(ValueError):
                check_depth(lines+[extra])

    def test_dual(self):
        header = ['OpCapability Shader', 'OpEntryPoint Fragment %8 "main" %11']
        body = ['  OpExecutionMode %8 OriginUpperLeft','OpKill']
        mode = '  OpExecutionMode %8 EarlyAndLateFragmentTestsAMD'
        extension = f'OpExtension "{DUAL}"'
        lines = header+[mode,extension]+body
        self.assertEqual(original_lines(lines),header+body)
        for bad in (lines+[mode],lines+[extension],lines+['OpExecutionMode %8 EarlyFragmentTests'],
                    lines[2:],header+body,header+[mode.replace('%8','%7'),extension]+body):
            with self.assertRaises(ValueError):
                original_lines(bad)
