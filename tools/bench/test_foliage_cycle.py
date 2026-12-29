from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import foliage_cycle as cycle


class CycleTest(unittest.TestCase):
    def test_isolated_copy(self):
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            (root / cycle.package.PACKAGE).write_bytes(b'unknown')
            with self.assertRaises(ValueError):
                cycle.stage(root, root / 'out')
            self.assertFalse((root / 'out').exists())
            with patch.object(cycle, 'constants', return_value='sample'):
                cycle.stage(root, root / 'out')
                with self.assertRaises(FileExistsError):
                    cycle.stage(root, root / 'out')
            code = (root / 'out/UnroutedDrawProbe.cpp').read_text()
            self.assertEqual(code.count('frame.level ? draw() : cycle::Route(device, draw)'), 2)
            self.assertEqual(code.count('cycle::Advance();'), 1)
            self.assertIn('return frame.Original<DrawIndexedPrimitiveUPFn>', code)
            self.assertIn('return frame.Original<DrawPrimitiveUPFn>', code)
            self.assertIn('CaptureSeconds=96', (root / 'out/cycle-vr.txt').read_text())
            self.assertIn('wait 80\nmark finish\nwait 18', (root / 'out/cycle-flat.txt').read_text())

    def test_refuse_changed_sites(self):
        src = (cycle.PROJECT / 'plugin/src/UnroutedDrawProbe.cpp').read_text()
        for code in ('', src + src, src.replace('return frame.Original<DrawPrimitiveFn>', 'forward')):
            with self.assertRaises(ValueError):
                cycle.instrument(code)
        for text in ('wait 24\n', 'wait 24\nwait 24\nwait 12\n'):
            with self.assertRaises(ValueError):
                cycle.script(text)
