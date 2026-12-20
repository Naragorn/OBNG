import unittest
from pathlib import Path

import combat


class CombatTest(unittest.TestCase):
    def test_same_waves(self):
        for idle in (True, False):
            commands = combat.events(idle)
            classic = combat.classic(idle)
            native = combat.native(idle)
            total = 0
            counts = []
            for _, mark, lines in commands:
                for line in lines:
                    if line.startswith('player.placeatme'):
                        total += int(line.split()[2])
                        self.assertIn(f'console-at {mark} {line}', classic)
                if mark.startswith('check'):
                    counts.append(total)
            self.assertEqual(counts, [10, 25, 50, 100, 150])
            self.assertIn('cow Tamriel -27 -3', classic)
            self.assertIn('cow Tamriel -27 -3', native)
            self.assertEqual('tcai' in classic, idle)
            self.assertEqual('tcai' in native, idle)
            self.assertEqual(native.count('placeatme'), classic.count('placeatme'))

    def test_paused_or_truncated(self):
        with self.assertRaises(ValueError):
            combat.summary([(i, 1, 2 if i == 3 else 1) for i in range(10)], 1, 8)
        with self.assertRaises(ValueError):
            combat.summary([(i, 1, 1) for i in range(6)], 1, 8)

    def test_only_stress_changes_limit(self):
        for render in (combat.native, combat.classic):
            self.assertNotIn('setgs iNumberActorsInCombatPlayer', render(False))
            self.assertIn('setgs fVanityModeAutoDelay 100000', render(False))
            self.assertIn('getgs iNumberActorsInCombatPlayer', render(False, True))
            self.assertIn('setgs iNumberActorsInCombatPlayer 200', render(False, True))

    def test_gap(self):
        rows = [(i / 100, 10, 1) for i in range(1000) if not 200 <= i < 400]
        with self.assertRaises(ValueError):
            combat.summary(rows, 1, 8)

    def test_bounds(self):
        self.assertEqual(combat.summary([(i / 100, 10, 1) for i in range(1000)], 1, 8), (700, 10, 10, 10, 10, 0))

    def test_bad_frame_values(self):
        for value in (0, -1, float('nan'), float('inf')):
            rows = [(i / 100, value if i == 30 else 10, 1) for i in range(100)]
            with self.assertRaises(ValueError):
                combat.summary(rows, 0, 1)

    def test_private_list(self):
        self.assertIn('VIBLIVION_PLUGINS', (Path(__file__).parents[1] / 'viblivion-run.sh').read_text())


if __name__ == '__main__':
    unittest.main()
