from pathlib import Path
import tempfile
import unittest

import asset_profiles as assets

PLAYER = Path(__file__).resolve().parents[2] / 'plugin' / 'OBNG-player.ini'


class AssetProfilesTest(unittest.TestCase):
    def test_exact_delta(self):
        off, on = (assets.settings(PLAYER.read_text(), enabled) for enabled in (False, True))
        self.assertEqual(off.sections(), on.sections())
        for section in on.sections():
            if section != 'Route':
                self.assertEqual(dict(off[section]), dict(on[section]))
        a, b = off['Route'], on['Route']
        self.assertEqual(a.keys(), b.keys())
        self.assertEqual({k for k in a if a[k] != b[k]}, set(assets.ASSET_ROUTES))
        for key in assets.ASSET_ROUTES:
            self.assertEqual(a[key], '0')
        for key in ('MeshMerge', 'MeshTidy', 'MeshCollision', 'ArchiveInflate', 'JoinBodies', 'StripJoin'):
            self.assertEqual(b[key], '2')
        self.assertEqual(b['BodyTexturePreload'], '3')
        self.assertEqual(b['AssetOptimizer'], '1')
        for key in ('LodLists', 'LodMerge', 'BetterCitiesShapes', 'GrassCache', 'ActorViewHidden'):
            self.assertEqual(b[key], '0')
        self.assertEqual(on['Log']['SummaryTimer'], '1')
        self.assertEqual(on['Updates']['CheckForUpdates'], '0')

    def test_missing_or_disabled_input(self):
        for replacement in ('', 'ArchiveInflate=0'):
            with self.assertRaisesRegex(ValueError, 'ArchiveInflate'):
                assets.settings(PLAYER.read_text().replace('ArchiveInflate=2', replacement), True)

    def test_new_output_only(self):
        with tempfile.TemporaryDirectory() as folder:
            out = Path(folder) / 'new'
            assets.generate(PLAYER.read_text(), out)
            for name in ('off', 'on'):
                self.assertTrue((out / name / 'OBNG.ini').is_file())
            with self.assertRaises(FileExistsError):
                assets.generate(PLAYER.read_text(), out)
