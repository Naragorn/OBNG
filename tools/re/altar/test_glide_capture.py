"""Streamed movement recorded without a debugger. Set ALTAR_CELL to the private trial directories."""

import json
import math
import os
import unittest
from itertools import pairwise

from test_cell_capture import Trace

ASIDE = 47.6  # Two capsule radii of 34 UE units, 1.42875 UE units for one TES unit.


def pairs(trace):
    """Each glide row with the one that reads its result, once another thread had time to move."""
    rows = [list(map(float, r[1:])) for r in trace.of("glide")]
    return [(a, b) for a, b in pairwise(rows) if 10 <= b[0] - a[0] <= 120]


def swings(trace):
    text = (trace.home / "relay.jsonl").read_text()
    acts = [json.loads(line) for line in text.splitlines()]
    return [a for a in acts if a.get("act") == "swing"]


def misplaced(rows):
    """Where the target came out, relative to the order, when it was not there."""
    offsets = [(b[7] - a[13], b[8] - a[14]) for a, b in rows]
    return [o for o in offsets if math.hypot(*o) > 12]


@unittest.skipUnless(os.getenv("ALTAR_CELL"), "requires private cell captures")
class GlideCapture(unittest.TestCase):
    def test_pawn_turns_with_the_authority(self):
        rows = [r for a in pairs(Trace(11)) for r in a]
        self.assertGreater(len({r[6] for r in rows}), 5)
        for r in rows:
            for heading, pawn in ((r[6], r[16]), (r[9], r[17])):
                off = math.remainder(math.degrees(heading) - 90 - pawn, 360)
                self.assertAlmostEqual(off, 0, delta=0.1)

    def test_free_spot_search_moved_pawns_aside(self):
        moved = misplaced(pairs(Trace(12)))
        self.assertGreater(len(moved), 30)
        steps = [
            o for o in moved if all(min(abs(v), abs(abs(v) - ASIDE)) < 1 for v in o)
        ]
        self.assertGreater(len(steps) / len(moved), 0.8)

    def test_fight_follows_within_one_step(self):
        trace = Trace(13)
        rows = pairs(trace)
        self.assertGreater(len(rows), 700)
        closer = [a for a, _ in rows if math.dist(a[10:12], a[13:15]) < ASIDE]
        self.assertGreater(len(closer), 100)
        self.assertEqual(misplaced(rows), [])
        done = [s for s in swings(trace) if "error" not in s]
        self.assertEqual([s["reply"]["status"] for s in done], [4] * 6)
        self.assertEqual([s["event"] for s in done], [3] * 6)
        self.assertEqual({s["after"]["valen"] for s in done}, {16.0})
        self.assertEqual([r[4] for r in trace.of("place")], ["6", "6", "1", "6"])
        self.assertEqual(trace.of("fall") + trace.of("kept"), [])
        # The move is carried out on another thread than the sampler.
        threads = {r[2] for r in trace.of("spot")}
        self.assertNotIn(trace.of("begin")[0][2], threads)


if __name__ == "__main__":
    unittest.main()
