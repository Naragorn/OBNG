import struct
import tempfile
import unittest
from pathlib import Path

import live


def frame():
    return ["1.001 console: coc WeynonPrioryHouse"] + [
        row
        for axis, value in zip("xyz", (345, 476, -153))
        for row in [
            f"3.123 con: GetPos: {axis.upper()} >> {value}",
            f'3.123 console: "0001FC43".getpos {axis}',
        ]
    ]


class TestStream(unittest.TestCase):
    def test_only_complete_live_groups(self):
        lines = frame()
        self.assertEqual(list(live.positions(lines[:-1])), [])
        self.assertEqual(
            list(live.positions(lines + lines[1:])), [(3.123, 345, 476, -153)] * 2
        )

    def test_refuse_wrong_input(self):
        rows = frame()
        for old, new in (
            ("345", "nan"),
            ("345", "700"),
            ("0001FC43", "0001FC42"),
            ("GetPos: X", "GetPos: Y"),
            ("PrioryHouse", "Cave"),
        ):
            with self.assertRaises(ValueError):
                list(live.positions(row.replace(old, new) for row in rows))
        for bad in (
            rows[1:],
            rows[:3] + rows[5:],
            rows[:4] + ["syntax error"] + rows[4:],
            rows[:3] + [s.replace("3.123", "8.123") for s in rows[3:]],
        ):
            with self.assertRaises(ValueError):
                list(live.positions(bad))

    def test_sequence_and_layout(self):
        with tempfile.TemporaryDirectory() as work:
            root = Path(work)
            (root / "AltarLive.private").write_bytes(struct.pack("<I", 37))
            self.assertEqual(live.publish(root, 1), 1)
            self.assertEqual(live.publish(root, 2, (345, 476, -153)), 2)
            self.assertEqual(
                (root / "AltarLive.2").read_bytes(),
                struct.pack("<IIIfff", 37, 2, 2, 345, 476, -153),
            )
            self.assertEqual(live.publish(root, 3), 3)

    def test_existing_source_refused(self):
        with tempfile.TemporaryDirectory() as work:
            path = Path(work) / "Harness.log"
            path.write_text("\n".join(frame()))
            with self.assertRaisesRegex(ValueError, "fresh log"):
                list(live.follow(path))

    def test_combat_scene(self):
        script = live.combat_scene().split(";")
        commands = script[script.index('11:"0001FC43".startcombat player') + 1 :]
        self.assertEqual(len(commands), 96)
        self.assertEqual(commands[0], '11.100:"0001FC43".getpos x')
        self.assertEqual(commands[-1], '16.370:"0001FC43".getpos z')
        self.assertTrue(all("getpos" in c for c in commands))
