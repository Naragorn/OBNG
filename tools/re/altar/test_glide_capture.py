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


def samples(home, name):
    return [json.loads(line) for line in (home / name).read_text().splitlines()]


def walks(row):
    return any(".Moving." in tag for tag in row["tags"])


def slip(path, pawn, span=0.1):
    """Median speed of the slower foot against the body. 1 is sliding."""
    rows = [r for r in samples(path.parent, path.name) if r["k"] == pawn]
    ratios, j = [], 0
    for a in rows:
        while j < len(rows) and rows[j]["t"] < a["t"] + span:
            j += 1
        if j == len(rows):
            break
        b = rows[j]
        took = b["t"] - a["t"]
        body = math.dist(a["root"][:2], b["root"][:2])
        if took < 0.15 and body / took > 60:
            feet = zip(a["feet"], b["feet"], strict=True)
            ratios.append(min(math.dist(m[:2], n[:2]) for m, n in feet) / body)
    return sorted(ratios)[len(ratios) // 2]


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

    def test_walk_reaches_the_animation(self):
        home = Trace(16).home
        rows = samples(home, "coupled.jsonl")
        for pawn in ("14", "1fc43"):
            own = [r for r in rows if r["k"] == pawn]
            moving = [r for r in own if math.hypot(*r["vel"][:2]) > 5]
            self.assertGreater(len(moving), 150)
            self.assertGreater(sum(map(walks, moving)) / len(moving), 0.85)
            # The tag comes first, the animation reads it in the next frames.
            ahead = "".join("x" if walks(r) and not r["mov"] else " " for r in own)
            self.assertLessEqual(max(map(len, ahead.split()), default=0), 4)
        # Released: nothing keeps walking.
        after = [r for r in samples(home, "release.jsonl") if r["t"] > 3.5]
        self.assertGreater(len(after), 200)
        self.assertFalse(any(walks(r) or any(r["vel"]) for r in after))

    def test_pair_stays_where_it_was_put(self):
        rows = pairs(Trace(19))
        close = [a for a, _ in rows if math.dist(a[10:12], a[13:15]) < ASIDE]
        # Where the scene itself used to move the target out of an obstacle.
        spot = [a for a, _ in rows if 445 <= a[13] <= 485 and 275 <= a[14] <= 370]
        self.assertGreater(len(close), 100)
        self.assertGreater(len(spot), 100)
        for a, b in rows:
            self.assertLess(math.dist(a[10:12], b[4:6]), 4)
            self.assertLess(math.dist(a[13:15], b[7:9]), 4)

    def test_controller_does_not_turn_the_target(self):
        # The controller's wanted rotation was held 180 degrees off by hand, the
        # column behind the pawn says whether the original turn was allowed.
        trace = Trace(20)
        joins = [int(r[1]) for r in trace.of("place")]
        rows = [list(map(float, r[1:])) for r in trace.of("glide")]
        worst = {"0": [], "1": []}
        for start, end in pairwise([*joins, math.inf]):
            own = [r for r in rows if start <= r[0] < end]
            switch = {r[3] for r in trace.of("turn") if start <= int(r[1]) < end}
            off = [
                abs(math.remainder(a[15] - b[9], math.tau)) for a, b in pairwise(own)
            ]
            worst[switch.pop()].append(max(off))
        self.assertLess(max(worst["0"]), 0.01)
        self.assertEqual(sum(w > 0.1 for w in worst["1"]), 3)

    def test_final_build_keeps_place_and_heading(self):
        trace = Trace(21)
        rows = pairs(trace)
        self.assertGreater(len(rows), 800)
        away = 0
        for a, b in rows:
            self.assertLess(math.dist(a[10:12], b[4:6]), 0.1)
            self.assertLess(math.dist(a[13:15], b[7:9]), 0.1)
            self.assertLess(abs(math.remainder(a[15] - b[9], math.tau)), 0.01)
            to_player = math.atan2(a[10] - a[13], a[11] - a[14])
            away += abs(math.remainder(a[15] - to_player, math.tau)) > 1.5
        self.assertGreater(away, 100)
        done = [s for s in swings(trace) if "error" not in s]
        self.assertEqual([s["reply"]["status"] for s in done], [4] * 6)
        self.assertEqual([r[4] for r in trace.of("place")], ["6"] * 3)
        self.assertEqual(trace.of("turn"), [])

    def test_target_swings_and_the_authority_decides(self):
        trace = Trace(23)
        shown = {int(r[3]): int(r[1]) for r in trace.of("act") if r[6] == "01"}
        touched = {int(r[3]): int(r[1]) for r in trace.of("blow")}
        self.assertEqual((len(shown), len(touched)), (52, 42))
        for number, tick in touched.items():
            self.assertGreaterEqual(tick - shown[number], 180)
        log = (trace.home / "Harness.log").read_text().splitlines()
        rows = [line.split()[3:] for line in log if " Altar blow " in line]
        self.assertEqual(sum(r[-1] == "kept" for r in rows), len(shown))
        self.assertFalse([r for r in rows if r[-1] == "alone"])
        done = {int(r[0]): r for r in rows if r[1] == "settled"}
        # No line for a blow whose successor reached its own hit moment first.
        self.assertEqual(set(shown) - set(done), {12, 22, 23})
        for number, r in done.items():
            hit = number in touched
            self.assertEqual((r[5], r[7], r[9]), (str(int(hit)),) * 3)
            self.assertEqual(float(r[13]) < float(r[11]), hit)
        self.assertFalse(set(touched) - set(done))
        steps = pairs(trace)
        self.assertGreater(len(steps), 1000)
        for a, b in steps:
            self.assertLess(math.dist(a[10:12], b[4:6]), 0.1)
            self.assertLess(math.dist(a[13:15], b[7:9]), 0.1)
        own = [s for s in swings(trace) if "error" not in s]
        self.assertEqual([s["reply"]["status"] for s in own], [4] * 3)
        self.assertEqual(trace.of("fall") + trace.of("kept"), [])

    def test_feet_stand_while_the_body_moves(self):
        natural = slip(Trace(15).home / "feet-natural.jsonl", "14")
        self.assertLess(slip(Trace(16).home / "feet.jsonl", "1fc43"), natural + 0.05)
        self.assertLess(slip(Trace(16).home / "far-feet.jsonl", "14"), 0.3)


if __name__ == "__main__":
    unittest.main()
