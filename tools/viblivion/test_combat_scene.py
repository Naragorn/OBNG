import re
import unittest
from pathlib import Path

import combat_probe as probe


class SceneTest(unittest.TestCase):
    def test_skeleton_window(self):
        import combat_scene as scene

        row = 'Skeleton 11 roots=9 ns=4400 transforms=60 controllers=12 collisions=10 upward=22 shared=18 skin=5 bones=40 skinNs=700 rootsCollision=6 rootsController=8 nested=0 lost=0'
        scene.check_coverage(scene.aggregate([row])['skeleton'], 1)
        with self.assertRaises(ValueError):
            scene.check_coverage(scene.aggregate([row])['skeleton'], 10)
        for bad in ['nested=1', 'shared=99', 'rootsController=12', 'skinNs=5500']:
            with self.assertRaises(ValueError):
                scene.aggregate([re.sub(bad.split('=')[0] + r'=\d+', bad, row)])

    def test_bookend_order_and_coverage(self):
        import combat_scene as scene

        rows = [f'JoinTimes 1 {i} {i * 100} {i * 100 + 100} {flag} 3 40' for i, flag in enumerate((0, 1, 1, 0))]
        self.assertEqual(scene.join_steps(rows)[2].team_us, 4)
        samples = scene.join_steps(rows)
        arms = scene.periodic.whole_groups(samples, 0, 40)
        self.assertEqual(scene.faster_groups(*arms), (0, 1))
        samples[0] = samples[0]._replace(team_us=6)
        self.assertEqual(scene.faster_groups(*scene.periodic.whole_groups(samples, 0, 40)), (1, 1))
        self.assertEqual(scene.faster_groups(arms[0], [r._replace(calls=0) for r in arms[1]]), (0, 0))
        for bad in [rows[1:], rows + rows, [rows[0].replace('3 40', '3 140')], [rows[0].replace('0 3 40', '1 3 40')]]:
            with self.assertRaises(ValueError):
                scene.join_steps(bad)

    def test_only_complete_counters(self):
        import combat_scene as scene

        line = 'CombatOrigin 14 combat new=3 pc1=1 pc2=2 old1=1 old2=2 pair=1 oldPC=2 maxPrior=9 noPC=0 queries=5 empty=2 multi=2 hits=7 max=3 player=3 playerHits=6 lost=0'
        totals = scene.aggregate([line, line.replace('14 combat', '16 combat')])
        self.assertEqual(totals['combat']['max'], 3)
        self.assertEqual(totals['combat']['maxPrior'], 9)
        self.assertEqual(totals['combat']['hits'], 14)
        self.assertEqual(totals['combat']['playerHits'], 12)
        for bad in (line[:-7], line[:-1] + '1', line.replace('pair=1', 'pair=3'), line.replace('hits=7', 'hits=5')):
            with self.assertRaises(ValueError):
                scene.aggregate([bad])
        with self.assertRaises(ValueError):
            scene.aggregate([line, line])

    def test_hash_pinned_overlay(self):
        src = Path(__file__).resolve().parents[3] / 'viblivion/src'
        if not src.exists():
            self.skipTest('private fork is absent')
        for name, points in probe.SCENE_POINTS.items():
            data = (src / name).read_bytes()
            with self.assertRaises(ValueError):
                probe.checked_source(data + b' ', name, scene=True)
            plain = probe.checked_source(data, name)
            instrumented = probe.checked_source(data, name, scene=True)
            for _, statement in points:
                self.assertEqual(instrumented.count(statement), 1)
                self.assertNotIn(statement, plain)
            self.assertNotIn('obscope::', instrumented)
            self.assertNotIn('ObngTrialJoin', instrumented)

    def test_relink_selected_nimain_object(self):
        name = 'CMakeFiles/NiMain.dir/src/Gamebryo2.0/CORELIBS/NiMain/NiNode.cpp.o'
        args = probe.link_args(': && clang++ main.o -o Oblivion libNiMain.a && :', {name: 'new.o'}, 'test')
        self.assertLess(args.index('new.o'), args.index('libNiMain.a'))
        with self.assertRaises(ValueError):
            probe.link_args(': && clang++ main.o -o Oblivion libNiMain.a && :', {'bad.o': 'new.o'}, 'test')
