"""Opt-in checks on a locally installed, pinned executable. No game required to run."""

import os
import unittest
from pathlib import Path


@unittest.skipUnless(os.getenv("ALTAR_EXE"), "requires a local Remastered image")
class TestCallbacks(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        from callbacks import Probe, load_pages

        cls.probe = Probe
        cls.pages = load_pages(Path(os.environ["ALTAR_EXE"]))

    def test_completion_and_duplicate(self):
        p = self.probe(self.pages)
        p.begin_teleport()
        self.assertEqual(p.run("transform"), "pending")
        self.assertTrue(p.pending())
        self.assertEqual(p.run("teleport"), "MobileObject")
        self.assertFalse(p.pending())
        self.assertEqual(p.run("teleport"), "unexpected")
        self.assertEqual(p.run("transform"), "MobileObject")

    def test_same_completion_after_rearming(self):
        p = self.probe(self.pages)
        for _ in range(2):
            p.begin_teleport()
            self.assertEqual(p.run("teleport"), "MobileObject")
            self.assertFalse(p.pending())

    def test_disconnected(self):
        for callback in ("transform", "teleport", "hit"):
            for missing, reason in (
                ("pair", "unpaired"),
                ("active", "unpaired"),
                ("original", "missing"),
            ):
                with self.subTest(callback=callback, missing=missing):
                    p = self.probe(self.pages, missing)
                    p.begin_teleport()
                    self.assertEqual(p.run(callback), reason)
                    self.assertTrue(p.pending())

    def test_host_absent(self):
        p = self.probe(self.pages, "host")
        p.begin_teleport()
        self.assertEqual(p.run("teleport"), "unpaired")
        self.assertEqual(p.run("transform"), "unpaired")
        self.assertTrue(p.pending())
        self.assertEqual(p.run("hit"), "Actor")

    def test_hit_during_teleport(self):
        p = self.probe(self.pages)
        p.begin_teleport()
        self.assertEqual(p.run("hit"), "Actor")
        self.assertTrue(p.pending())

    def test_freeze_is_a_paired_request(self):
        p = self.probe(self.pages)
        self.assertEqual(p.run("freeze"), "returned")
        self.assertEqual(p.pause_state(), (3, (4,)))
        self.assertEqual(p.run("freeze"), "already frozen")
        self.assertEqual(p.pause_state(), (3, (4,)))
        # Direct delivery tests the callback only. No queue or frame runs here.
        self.assertEqual(p.run("transform"), "MobileObject")
        self.assertEqual(p.run("hit"), "Actor")
        self.assertEqual(p.run("unfreeze"), "returned")
        self.assertEqual(p.pause_state(), (4, ()))
        self.assertEqual(p.run("unfreeze"), "not frozen")

    def test_freeze_preserves_other_reason(self):
        p = self.probe(self.pages)
        p.set_pause_state(2, (1,))
        self.assertEqual(p.run("freeze"), "returned")
        self.assertEqual(p.pause_state(), (2, (1, 4)))
        self.assertEqual(p.run("unfreeze"), "returned")
        self.assertEqual(p.pause_state(), (2, (1,)))

    def test_transform_and_hit_guards_in_later_modes(self):
        for mode in (5, 2):
            with self.subTest(mode=mode):
                p = self.probe(self.pages)
                p.set_pause_state(mode, (4,))
                self.assertEqual(p.run("transform"), "MobileObject")
                self.assertEqual(p.run("hit"), "Actor")
                self.assertEqual(p.pause_state(), (mode, (4,)))

    def test_full_reason_list(self):
        p = self.probe(self.pages)
        other = tuple(range(10, 20))
        p.set_pause_state(2, other)
        self.assertEqual(p.run("freeze"), "returned")
        self.assertEqual(p.pause_state(), (2, other))
        self.assertEqual(p.run("unfreeze"), "not frozen")


if __name__ == "__main__":
    unittest.main()
