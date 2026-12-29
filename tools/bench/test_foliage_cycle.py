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

    def test_refuse_changed_sites(self):
        src = (cycle.PROJECT / 'plugin/src/UnroutedDrawProbe.cpp').read_text()
        for code in ('', src + src, src.replace('return frame.Original<DrawPrimitiveFn>', 'forward')):
            with self.assertRaises(ValueError):
                cycle.instrument(code)

    def test_coverage_uses_stock_and_forwards_primitive_count(self):
        probe = (cycle.PROJECT / 'plugin/src/UnroutedDrawProbe.cpp').read_text()
        text = cycle.instrument(probe, coverage=True)
        self.assertEqual(text.count('coverage::Route(device, type, start, count, draw, part)'), 2)
        self.assertIn('coverage::Advance();', text)
        self.assertEqual(text.count('start + offset, amount);'), 2)
        with self.assertRaises(ValueError):
            cycle.instrument(probe.replace('start, count);', 'begin, count);'), coverage=True)
        self.assertNotIn('cycle::', text)
        with patch.object(cycle.package, 'digest', return_value=cycle.package.STOCK), \
                patch.object(cycle.package, 'programs', return_value=[
                    (tag.encode(), bytes(4)) for tag in cycle.package.EXPECTED]), \
                patch.object(cycle.package, 'build', side_effect=AssertionError):
            words = cycle.constants(b'test', coverage=True)
            self.assertIn('grassSource', words)
            self.assertIn('leafSource', words)
            self.assertNotIn('Trial', words)
