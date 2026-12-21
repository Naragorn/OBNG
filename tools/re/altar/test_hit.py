"""Bounded checks on the local shipping image. No runtime or game objects."""

import os
import unittest
from pathlib import Path


@unittest.skipUnless(os.getenv("ALTAR_EXE"), "requires a local Remastered image")
class TestHit(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        from hit import Lab

        cls.lab = Lab(Path(os.environ["ALTAR_EXE"]))

    def test_records_are_not_interchangeable(self):
        for kind, callback, caller, expected in (
            ("melee", 0x146557770, 0x1465578CC, (1, 3, 0.625, 0)),
            ("bash", 0x146557B30, 0x1465C8C36, (0, 0, -1.0, 1)),
        ):
            with self.subTest(kind=kind):
                result = self.lab.deliver(kind)
                self.assertEqual(result, (callback, caller, 0x14, 0x1FC43, *expected))

    def test_blocked_source_and_missing_target(self):
        for kind in ("melee", "bash"):
            with self.subTest(kind=kind):
                self.assertIsNone(self.lab.deliver(kind, blocked=True))
                self.assertIsNone(self.lab.deliver(kind, missing="source"))
                # The diagnostic is stubbed as returning. Stop before a null target is used.
                result = self.lab.deliver(kind, missing="target")
                self.assertEqual(result[2:4], (0x14, None))

    def test_new_and_existing_health_modifiers(self):
        for process in ("high", "middle", "low"):
            with self.subTest(process=process):
                self.assertEqual(
                    self.lab.apply(process, None, 1.25), (0x146883E6B, -1.25)
                )
                self.assertEqual(
                    self.lab.apply(process, -1.25, 0.5), (0x146883EA3, -1.75)
                )

    def test_nonpositive_damage_skips_health(self):
        for value in (0.0, -0.5):
            self.assertEqual(self.lab.apply("high", -1.0, value), (None, -1.0))
            self.assertEqual(self.lab.apply("high", None, value), (None, 0.0))

    def test_slots_and_producers(self):
        self.lab.check_routes()

    def test_selective_skip_preserves_both_release_calls(self):
        from hit import FIRST, SECOND

        self.assertEqual(self.lab.skip_one_melee(), [FIRST, SECOND])
