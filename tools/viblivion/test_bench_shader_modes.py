"""Verify the exact execution-mode delta and reject partial shader controls."""
import unittest
from shader_modes import DUAL, check_quad, original_lines


class ShaderModes(unittest.TestCase):
    def test_quad(self):
        before = ['OpExecutionMode %3 QuadDerivativesKHR','OpExecutionMode %3 RequireFullQuadsKHR',
                  'OpImageSampleImplicitLod','OpGroupNonUniformQuadAnyKHR']
        code = before+['OpImageSampleImplicitLod','OpKill']
        self.assertEqual(check_quad(code),1)
        self.assertEqual(check_quad(before+['OpKill']),0)
        for bad in (code[1:], code[:-1], code+before, code[:3]+code[4:], ['OpImageSample']+code):
            with self.assertRaises(ValueError):
                check_quad(bad)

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
