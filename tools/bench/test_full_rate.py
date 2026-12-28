from pathlib import Path
import configparser
import io
import unittest

from full_rate import profile

PLAYER = Path(__file__).resolve().parents[2] / 'plugin' / 'OBNG-player.ini'


class ProfileTest(unittest.TestCase):
    def test_keep_every_step(self):
        p = profile(PLAYER.read_text())
        for key in ('ActorFarWhole', 'ActorViewRule', 'ActorViewHidden', 'WanderSearch',
                    'WanderNearDelay', 'WanderGiveUp', 'OcclusionCull', 'SoundCommit', 'TaskEndBudget'):
            self.assertEqual(p['Route'][key], '0', key)
        for key in ('ActorFarEvery', 'ActorFarSeenEvery', 'CellListFarEvery', 'CellScriptList',
                    'ReferenceAnimEvery', 'TreeUpdateEvery', 'ActorShadowEvery', 'WaterReflectionEvery'):
            self.assertEqual(p['Route'][key], '1', key)
        self.assertEqual(p['Probe']['Lighting30Kinds'], '0')
        self.assertEqual(p['Fix']['GrassAllAround'], '0')
        self.assertEqual(p['Fix']['GrassFade'], '0')
        self.assertEqual(p['Updates']['CheckForUpdates'], '0')

    def test_preserve_other_routes_and_round_trip(self):
        source = PLAYER.read_text().replace('[Route]', '[Route]\nExample=75%\n')
        p = profile(source)
        self.assertEqual(p['Route']['Example'], '75%')
        self.assertEqual(p['Route']['ActorUpdate'], '1')
        self.assertEqual(p['Route']['VolatilePack'], '2')
        first, second = io.StringIO(), io.StringIO()
        p.write(first, space_around_delimiters=False)
        profile(first.getvalue()).write(second, space_around_delimiters=False)
        self.assertEqual(first.getvalue(), second.getvalue())

    def test_checked_profile(self):
        for quiet in (False, True):
            p = profile(PLAYER.read_text(), checked=True, quiet=quiet)
            self.assertEqual(p['Log']['SummaryTimer'], '0' if quiet else '1')
            self.assertEqual(p['Route']['LoadingBarWait'], '0')
            self.assertEqual(p['Route']['ReferenceAnimEvery'], '1')
            self.assertEqual(p['Route']['CellAnimList'], '0')
            self.assertEqual(p['Route']['CellAnimPrefetchAlternate'], '0')
            for key in ('GrassSweep', 'GrassEmpty', 'GrassTerrain', 'AttachBoundReuse',
                        'BirdPreload', 'CellAnimPrefetch'):
                self.assertEqual(p['Route'][key], '2')
            self.assertEqual(p['Probe']['Lighting30Kinds'], '0')

    def test_invalid_source(self):
        with self.assertRaises(configparser.DuplicateOptionError):
            profile('[Route]\nActorUpdate=1\nActorUpdate=0')
        with self.assertRaises(KeyError):
            profile('[Route]\n')


if __name__ == '__main__':
    unittest.main()
