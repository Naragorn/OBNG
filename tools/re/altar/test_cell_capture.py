"""Cell changes recorded without a debugger. Set ALTAR_CELL to the private trial directories."""

import json
import os
import struct
import unittest
from pathlib import Path

ACTORS = {"14", "1fc43", "1cb97"}


class Trace:
    def __init__(self, number):
        self.home = Path(os.environ["ALTAR_CELL"]) / f"trial{number}"
        text = (self.home / "AltarLive.cell").read_text()
        # The last line can be cut off by the end of the process.
        self.rows = [row.split() for row in text.split("\n")[:-1]]

    def of(self, kind):
        return [row for row in self.rows if row[0] == kind]

    def changes(self):
        """Each departure with the rows up to the next one."""
        starts = [i for i, row in enumerate(self.rows) if row[0] == "change"]
        ends = [*starts[1:], len(self.rows)]
        return [self.rows[a:b] for a, b in zip(starts, ends, strict=True)]


def releases(rows, name):
    """Hold before and after each delayed release while the screen is dark."""
    return [
        (int(r[1]) - int(rows[0][1]), r[4], r[5])
        for r in rows
        if r[0] == "fade" and r[3] == name and r[6] in "12"
    ]


@unittest.skipUnless(os.getenv("ALTAR_CELL"), "requires private cell captures")
class CellCapture(unittest.TestCase):
    def test_controlled_drops_name_the_writer(self):
        trace = Trace(4)
        first = {}
        for row in trace.of("fall"):
            first.setdefault(row[3], row)
        expected = {"1fc43": -70.206276, "1cb97": -87.835709, "14": -66.225845}
        self.assertEqual(set(first), ACTORS)
        sampler = trace.of("begin")[0][2]
        for actor, loss in expected.items():
            row = first[actor]
            self.assertEqual(row[2], sampler)
            self.assertEqual(float(row[6]), 0)
            self.assertAlmostEqual(float(row[7]), loss, places=5)

    def test_stale_release_precedes_every_natural_fall(self):
        changes = Trace(5).changes()
        self.assertEqual(len(changes), 17)
        fallen = []
        for rows in changes:
            falls = {r[3] for r in rows if r[0] == "fall"}
            stale = releases(rows, "x")
            self.assertEqual(bool(falls), bool(stale))
            if falls:
                fallen.append(falls)
                ((delay, before, after),) = stale
                self.assertLess(delay, 250)
                self.assertEqual((before, after), ("1", "0"))
        self.assertEqual(fallen, [ACTORS, {"14"}])

    def test_refusing_the_stale_release_prevents_the_fall(self):
        trace = Trace(6)
        refused = [releases(rows, "X") for rows in trace.changes()]
        self.assertEqual(sum(map(bool, refused)), 6)
        for entry in filter(None, refused):
            self.assertEqual(entry[0][1:], ("1", "1"))
        self.assertEqual(trace.of("fall"), [])
        self.assertFalse([r for r in trace.of("lost") if r[3] in ACTORS])
        self.assertEqual(max(float(r[8]) for r in trace.of("body")), 0)

    def test_owned_actors_keep_their_health(self):
        for number in (7, 8):
            trace = Trace(number)
            kept = trace.of("kept")
            self.assertEqual({r[3] for r in kept}, ACTORS)
            self.assertTrue(all(float(r[5]) > 0.79 for r in kept))
            self.assertFalse([r for r in trace.of("fall") if r[3] in ACTORS])
            modifiers = {r[2]: set() for r in trace.of("body")}
            for r in trace.of("body"):
                if r[4] == "1" and r[3] == "000260df":
                    modifiers[r[2]].add(float(r[16]))
            self.assertEqual(modifiers["1fc43"], {0.0})
            self.assertEqual(modifiers["1cb97"], {0.0})

    def test_loop_without_debugger(self):
        trace = Trace(8)
        acts = [
            json.loads(line)
            for line in (trace.home / "relay.jsonl").read_text().splitlines()
        ]
        swings = [a for a in acts if a["act"] == "swing"]
        self.assertEqual(
            [(s["reply"]["status"], s["event"]) for s in swings],
            [(4, 3), (5, 1), (4, 3)],
        )
        self.assertEqual([s["local"][1:] for s in swings], [[1] * 3, [1] * 3, [2] * 3])
        for swing in swings:
            self.assertEqual(swing["before"]["valen"], swing["after"]["valen"])
            number = swing["key"][-1]
            raw = (trace.home / f"AltarLive.contact.{number}").read_bytes()
            self.assertEqual(struct.unpack("<9I", raw[:36]), tuple(swing["key"]))
        self.assertTrue(next(a for a in acts if a["act"] == "again")["same"])
        late = next(a for a in acts if a["act"] == "late")
        self.assertEqual((late["status"], late["event"]), (0, 1))
        routes = [row[6] for row in trace.of("melee")]
        self.assertEqual(routes, ["2"] * 3)

    def test_presentation_follows_the_authority(self):
        trace = Trace(10)
        acts = [
            json.loads(line)
            for line in (trace.home / "relay.jsonl").read_text().splitlines()
        ]
        swings = [a for a in acts if a["act"] == "swing"]
        self.assertEqual([s["reply"]["status"] for s in swings], [4, 5, 4, 4, 4, 4, 4])
        self.assertEqual([s["event"] for s in swings], [3, 1, 3, 3, 3, 3, 3])
        rows = {}
        for r in trace.of("place"):
            rows.setdefault(int(r[3]), []).append((int(r[4]), [*map(float, r[6:])]))
        verdicts = [tuple(v for v, _ in rows[n]) for n in sorted(rows)]
        done = (6, 7)
        self.assertEqual(
            verdicts, [(1,), *[done] * 6, (3,), (5,), (2,), (1,), (1,), done]
        )
        for number, found in rows.items():
            if len(found) < 2:
                continue
            raw = (trace.home / f"AltarLive.place.{number}").read_bytes()
            wanted = struct.unpack("<12I8f", raw)[12:]
            at = found[1][1]
            for got, want in zip(
                at[:2] + at[3:5], wanted[1:3] + wanted[5:7], strict=True
            ):
                self.assertAlmostEqual(got, want, delta=0.002)
        # Between orders nobody moves, and nothing local reaches the health of either NPC.
        held = [
            r.split()
            for r in (trace.home / "AltarLive.log").read_text().split("\n")[:-1]
            if not r.startswith("hit ")
        ]
        held = [r for r in held if r[1] == "2" and r[2] == "4"]
        spots = {(*r[8:10], *r[12:14]) for r in held}
        self.assertEqual(len(spots), 9)
        self.assertEqual(trace.of("fall") + trace.of("kept"), [])
        self.assertEqual({s["after"]["valen"] for s in swings}, {16.0})

    def test_gated_changes(self):
        """Leave only behind the finished verdict. No owned actor falls or is rescued."""
        rows = [
            r
            for r in Trace(8).changes()
            if int(r[0][1]) >= int(os.environ["ALTAR_CELL_GATED"])
        ]
        self.assertGreaterEqual(len(rows), 20)
        for change in rows:
            self.assertFalse([r for r in change if r[0] in ("fall", "kept")])
            self.assertFalse([r for r in change if r[0] == "lost" and r[3] in ACTORS])
            self.assertEqual(releases(change, "x"), [])


if __name__ == "__main__":
    unittest.main()
