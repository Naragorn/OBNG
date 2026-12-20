import unittest
from pathlib import Path

import combat_probe as probe


class AnimationTests(unittest.TestCase):
    def test_prefer_local_object_to_archive(self):
        target = 'CMakeFiles/NiMain.dir/src/' + probe.ANIMATION + '.o'
        cmd = ': && clang++ -o Oblivion foo.o libNiMain.a && true'
        self.assertEqual(
            probe.link_args(cmd, {target: 'local.o'}, 'test')[-2:],
            ['local.o', 'libNiMain.a'],
        )
        with self.assertRaises(ValueError):
            probe.link_args(cmd.replace('libNiMain.a', ''), {target: 'local.o'}, 'test')

    def test_hash_and_scope(self):
        src = Path(__file__).resolve().parents[3] / 'viblivion/src'
        if not src.exists():
            self.skipTest('private fork is absent')
        name = probe.ANIMATION
        original = (src / name).read_bytes()
        with self.assertRaises(ValueError):
            probe.checked_source(original + b' ', name, animation='check')
        code = probe.checked_source(original, name, animation='check')
        self.assertEqual(code.count('ms_kCachedValuesLock.Lock();'), 1)
        self.assertEqual(code.count('ms_kCachedValuesLock.Unlock();'), 2)
        self.assertEqual(code.count('static thread_local '), 5)
        self.assertEqual(code.count('m_fWeightedLastTime +='), 1)
        self.assertEqual(code.count('animprobe::Measure'), 1)
        self.assertIn('return original;', code)
        self.assertNotIn('animprobe::localStep', code)
        ab = probe.checked_source(original, name, animation='alternate')
        self.assertNotIn('animprobe::Measure', ab)
        self.assertIn('animprobe::localStep', ab)
        self.assertEqual(ab.count('ms_kCachedValuesLock.Lock();'), 1)
        self.assertEqual(ab.count('static thread_local '), 5)
        fps = (src / 'FpsUnlock.cpp').read_bytes()
        reverse = probe.checked_source(fps, 'FpsUnlock.cpp', animation='reverse')
        self.assertIn('animprobe::Step<true>', reverse)
        self.assertEqual(ab, probe.checked_source(original, name, animation='reverse'))
        for mode in ('check', 'alternate'):
            code = probe.checked_source(fps, 'FpsUnlock.cpp', animation=mode)
            self.assertIn('animprobe::Step(', code)
            self.assertIn('in_world,pc,total', code)


class MetricsTests(unittest.TestCase):
    def test_intervals_deduct_clock_cost(self):
        import combat_animation as timing

        rows = [
            f'AnimLock {t} {t + 1000000} 10 1000 990 0 20 100 300 500 1 8000 0 0'
            for t in range(5000000, 15000000, 1000000)
        ]
        result = timing.locks(rows, 0)
        self.assertEqual(result['calls'], 100)
        self.assertAlmostEqual(result['hit_pct'], 99)
        self.assertAlmostEqual(result['pair_ms'], 0.003)
        for bad in [
            rows[:-3],
            rows[:3] + rows[4:],
            [x.replace(' 0 20 ', ' 1 20 ') for x in rows],
        ]:
            with self.assertRaises(ValueError):
                timing.locks(bad, 0)

    def test_only_complete_balanced_groups(self):
        import combat_animation as timing

        lines = [f'AnimBatch {i + 1} {5000000 + i * 10000} 10001 9999 9999 10001' for i in range(0, 1000, 4)]
        arms = timing.pairs(lines, 0)
        reverse = [line.replace('AnimBatch', 'AnimReverse') for line in lines]
        self.assertEqual(timing.pairs(reverse, 0), arms[::-1])
        with self.assertRaises(ValueError):
            timing.pairs(lines[:20] + reverse[20:], 0)
        self.assertEqual(len(arms[0]), 500)
        self.assertAlmostEqual(arms[0][0], 10.001)
        self.assertAlmostEqual(arms[1][0], 9.999)
        with self.assertRaises(ValueError):
            timing.pairs(lines[:10] + lines[11:], 0)
        with self.assertRaises(ValueError):
            timing.pairs(lines[30:], 0)
