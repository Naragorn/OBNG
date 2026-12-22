"""The player's health bar and reactions. Set ALTAR_CELL to the private trial directories."""

import json
import math
import os
import unittest
from bisect import bisect_left

from test_cell_capture import Trace

FULL = 80  # Viblivion's player.


def lands(trace):
    """Viblivion's health after each blow that it let through."""
    log = (trace.home / "Harness.log").read_text().splitlines()
    return [float(r.split()[-1]) for r in log if " Altar blow " in r and "lands 1" in r]


def turned(a, b):
    dot = abs(sum(x * y for x, y in zip(a, b, strict=True)))
    return 2 * math.degrees(math.acos(min(1, dot)))


@unittest.skipUnless(os.getenv("ALTAR_CELL"), "requires private cell captures")
class HarmCapture(unittest.TestCase):
    def test_bar_is_the_authority_and_the_own_health_stays(self):
        for number, blows in ((24, 33), (25, 26)):
            trace = Trace(number)
            health = lands(trace)
            self.assertEqual(len(health), blows)
            bars = trace.of("bar")
            for r in bars:  # The widget's model holds what was sent.
                self.assertEqual(r[4], r[6])
            bound = [r for r in bars if r[5] == "1"]
            self.assertEqual({r[3] for r in bound}, {"1.000000"})
            shown = {round(float(r[4]) * FULL, 3) for r in bound}
            self.assertLessEqual({math.floor(h) for h in health}, shown)
            hurt = trace.of("hurt")
            self.assertEqual([int(r[3]) for r in hurt], [*range(1, blows + 1)])
            self.assertEqual({r[6] for r in hurt}, {"11"})

    def test_released_bar_is_the_games_own(self):
        last = Trace(25).of("bar")[-1]
        self.assertEqual(last[3:], ["1.000000", "1.000000", "0", "1.000000"])

    def test_every_blow_moves_the_head(self):
        for number in (24, 25):
            trace = Trace(number)
            text = (trace.home / "flinch.jsonl").read_text()
            rows = [json.loads(line) for line in text.splitlines()]
            # The log's clock moves in steps, the sampler's own runs evenly.
            clock = [rows[0]["tick"] + 1000 * r["t"] for r in rows]
            late = sorted(c - r["tick"] for c, r in zip(clock, rows, strict=True))
            late = late[len(late) // 2]
            peaks = []
            for blow in trace.of("hurt"):
                at = int(blow[1]) + late
                i, j = bisect_left(clock, at), bisect_left(clock, at + 350)
                if i and j < len(rows):
                    before = rows[i - 1]["q"]["head"]
                    peaks.append(max(turned(before, r["q"]["head"]) for r in rows[i:j]))
            self.assertGreater(len(peaks), 20)
            self.assertGreater(min(peaks), 30)


if __name__ == "__main__":
    unittest.main()
