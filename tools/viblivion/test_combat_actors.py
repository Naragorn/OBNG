import unittest

import combat_actors as actors


class ActorTest(unittest.TestCase):
    def test_map_both_sides_by_base_and_keep_dynamic_ids_separate(self):
        lines = [
            'CombatSeed combat FF000011 2C000ABC FF000012 00069AD1 1',
            'CombatSeed combat FF000011 2C000ABC FF000013 FF000012 0',
            'CombatSeed detect 00000014 00000007 FF000011 2C000ABC 0',
        ]
        rows = actors.parse(lines, {'combat': (2, 1), 'detect': (1, 0)})
        self.assertEqual(actors.group(rows[0].first, 0x2C), 'Walkers')
        self.assertEqual(actors.group(rows[0].second, 0x2C), 'bandit')
        self.assertEqual(actors.group(rows[1].second, 0x2C), 'dynamic')
        self.assertEqual(actors.group(rows[2].first, None), 'player')
        self.assertEqual(actors.group(rows[0].first, None), 'plugin-2C')
        for wrong in [
            lines[:-1],
            lines + lines,
            [lines[0].replace(' 1', ' 0'), *lines[1:]],
            ['CombatSeed combat invalid'],
        ]:
            with self.assertRaises(ValueError):
                actors.parse(wrong, {'combat': (2, 1), 'detect': (1, 0)})

    def test_only_one_walkers_slot(self):
        marker = 'Walkers: OblivionWalkers.esp is at 2C000000 (a regular plugin), 64 walker creatures found'
        self.assertEqual(actors.walkers_id(marker), 44)
        self.assertIsNone(actors.walkers_id('ESP absent'))
        with self.assertRaises(ValueError):
            actors.walkers_id(marker + '\n' + marker.replace('2C00', '0100'))
