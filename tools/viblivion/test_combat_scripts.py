import struct
import unittest
from unittest.mock import Mock

import combat_scripts as scripts


class ScriptTest(unittest.TestCase):
    def test_separate_static_targets_using_the_run_slots(self):
        ev = scripts.Evidence()
        for base, expected in [(0x2C000912, 'Walkers'), (0x2462C7B4, 'MOO'), (0x69AD1, 'bandit')]:
            actor = scripts.actors.Actor(0xFF000021, base)
            self.assertEqual(scripts.role(ev, actor, 0x24, 0x2C), expected)
        with self.assertRaises(ValueError):
            scripts.role(ev, actor, 0x2C, 0x2C)

    def test_require_placement_and_cloner_in_same_slot(self):
        ev = scripts.collect(
            ['CombatPlace FF000021 0B2433EE 00000014 0B2433EE', 'CombatCopy FF000020 0B241802 0B48D4F8']
        )
        actor = scripts.actors.Actor(0xFF000021, 0xFF000020)
        self.assertEqual(scripts.role(ev, actor, 11), 'adventurer')
        self.assertEqual(scripts.role(ev, actor, 12), 'unknown')
        self.assertEqual(scripts.role(ev, actor, None), 'unknown')
        ev.cloners[actor.base].add(0x0B23281B)
        self.assertEqual(scripts.role(ev, actor, 11), 'unknown')
        ev.cloners[actor.base].remove(0x0B48D4F8)
        self.assertEqual(scripts.role(ev, actor, 11), 'wanted')
        ev.placements.clear()
        self.assertEqual(scripts.role(ev, actor, 11), 'unknown')

    def test_maskar_records_are_local_and_edid_is_binary(self):
        body = struct.pack('<4sH', b'EDID', 5) + b'Thug\0'
        esp = Mock()
        esp.read_bytes.return_value = b''.join(
            struct.pack('<4sIIII', b'NPC_', len(body), 0, form, 0) + body for form in (0x01000012, 0x14)
        )
        self.assertEqual(scripts.editor_ids(esp), {0x12: 'Thug'})

    def test_explicit_spawn_and_nested_command_are_distinct(self):
        lines = [
            'CombatPlace FF000021 24000010 00000014 24000011',
            'CombatCopy FF000020 24000012 24000013',
            'CombatName FF000021 FF000020 23 Imperial Legion Recruit',
            'CombatStart 24000014 FF000021 24000015',
            'CombatSeed combat FF000021 FF000020 FF000025 00069AD1 1',
            'CombatContext FF000021 FF000025 24000015 00000014 24000014 FF000021',
            'CombatSeed combat FF000021 FF000020 FF000026 00069AD1 1',
            'CombatContext FF000021 FF000026 00000000 00000000 00000000 00000000',
        ]
        evidence = scripts.collect(lines)
        self.assertEqual(evidence.enclosed, [(0x24000014, 0xFF000021, 0xFF000021, 0xFF000025)])
        self.assertEqual(evidence.names[0xFF000021], {'Imperial Legion Recruit'})
        self.assertEqual(evidence.placements[0xFF000021], {0x24000010})
        self.assertEqual(evidence.copies[0xFF000020], {0x24000012})
        self.assertEqual(evidence.cloners[0xFF000020], {0x24000013})
        self.assertEqual(evidence.starts[0x24000014], 1)
        again = scripts.collect(lines[:6] + [lines[3]] + lines[6:] + [lines[3]])
        self.assertEqual(again.orders[0xFF000021], [(0x24000014, 0), (0x24000014, 1), (0x24000014, 2)])
        self.assertEqual(evidence.contexts[0xFF000021], [(0x24000015, 0x24000014, 0xFF000021), (0, 0, 0)])
        for bad in (lines[:-1], lines + lines[-1:], [*lines[:-1], lines[-1].replace('FF000026', 'FF000027')]):
            with self.assertRaises(ValueError):
                scripts.collect(bad)

    def test_missing_and_conflicting_ids_are_not_assigned(self):
        self.assertEqual(scripts.label(0xFF00A123, 0x24, {0xA123: 'Thug'}), 'FF00A123')
        self.assertEqual(scripts.label(0x2400A123, 0x24, {0xA123: 'Thug'}), '2400A123/Thug')
        rows = ['CombatCopy FF000020 24000012 00000000', 'CombatCopy FF000020 24000013 00000000']
        self.assertEqual(len(scripts.collect(rows).copies[0xFF000020]), 2)
