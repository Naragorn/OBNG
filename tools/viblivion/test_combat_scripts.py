import struct
import unittest
from unittest.mock import Mock

import combat_scripts as scripts


class ScriptTest(unittest.TestCase):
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
        self.assertEqual(evidence.names[0xFF000021], {'Imperial Legion Recruit'})
        self.assertEqual(evidence.placements[0xFF000021], {0x24000010})
        self.assertEqual(evidence.copies[0xFF000020], {0x24000012})
        self.assertEqual(evidence.starts[0x24000014], 1)
        self.assertEqual(evidence.contexts[0xFF000021], [(0x24000015, 0x24000014, 0xFF000021), (0, 0, 0)])
        for bad in (lines[:-1], lines + lines[-1:], [*lines[:-1], lines[-1].replace('FF000026', 'FF000027')]):
            with self.assertRaises(ValueError):
                scripts.collect(bad)

    def test_missing_and_conflicting_ids_are_not_assigned(self):
        self.assertEqual(scripts.label(0xFF00A123, 0x24, {0xA123: 'Thug'}), 'FF00A123')
        self.assertEqual(scripts.label(0x2400A123, 0x24, {0xA123: 'Thug'}), '2400A123/Thug')
        rows = ['CombatCopy FF000020 24000012 00000000', 'CombatCopy FF000020 24000013 00000000']
        self.assertEqual(len(scripts.collect(rows).copies[0xFF000020]), 2)
