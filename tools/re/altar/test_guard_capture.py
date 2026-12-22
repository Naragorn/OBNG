"""Blows on the player's guard. Set ALTAR_CELL to the private trial directories."""

import json
import os
import unittest

from test_cell_capture import Trace


@unittest.skipUnless(os.getenv("ALTAR_CELL"), "requires private cell captures")
class GuardCapture(unittest.TestCase):
    def setUp(self):
        self.trace = Trace(28)
        log = (self.trace.home / "Harness.log").read_text().splitlines()
        self.parries = [r.split() for r in log if " Altar parry by " in r]

    def test_every_blow_on_the_guard_is_shown_once(self):
        shown = [r for r in self.trace.of("guard") if r[-1] != "0"]
        self.assertEqual(len(self.parries), 11)
        self.assertEqual([int(r[4]) for r in shown], [*range(1, 12)])
        self.assertEqual({r[-1] for r in shown}, {"1"})
        # The plain reaction is left out for exactly these.
        plain = [r[6] for r in self.trace.of("hurt")]
        self.assertEqual((plain.count("01"), plain.count("11")), (11, 19))

    def test_the_game_plays_guard_and_recoil(self):
        text = (self.trace.home / "guard.jsonl").read_text()
        rows = [json.loads(line) for line in text.splitlines()]
        for who, tag in (("14", "BlockingHit"), ("1fc43", "Recoiling")):
            starts, before = 0, False
            for tags in (r["tags" + who] for r in rows if "tags" + who in r):
                now = f"Actor.Action.Combat.{tag}" in tags
                starts += now and not before
                before = now
            self.assertEqual(starts, 11)

    def test_only_the_stance_of_the_target_was_seen(self):
        guard = self.trace.of("guard")
        self.assertEqual(sum(r[3] == "2" for r in guard), 4)
        self.assertEqual({r[5] for r in guard}, {"0"})


if __name__ == "__main__":
    unittest.main()
