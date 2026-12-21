"""Recheck the seven consecutive holds in the December 21 retail session."""

import math
import os
import unittest
from pathlib import Path

import live


def rows(path):
    return [line.split() for line in path.read_text().splitlines()]


def xyz(row, offset):
    return tuple(map(float, row[offset : offset + 3]))


@unittest.skipUnless(os.getenv("ALTAR_LIVE"), "requires private game captures")
class LiveCapture(unittest.TestCase):
    def folder(self, run):
        return Path(os.environ["ALTAR_LIVE"]) / f"freeze-{run}"

    def hold(self, run):
        # The receiver appends to one log. Each file ends after that run's release.
        data = rows(self.folder(run) / "AltarLive.log")
        start = max(i for i, line in enumerate(data) if line[16] == "1")
        end = max(i for i, line in enumerate(data) if line[16] == "3")
        self.assertLess(start, end)
        self.assertEqual(data[start][1:4], ["1", "0", "0"])
        self.assertEqual(data[end][1:4], ["2", "4", "0"])
        clock = data[start][4]
        self.assertGreater(float(clock), float(data[start - 1][4]))
        self.assertTrue(
            any(
                r[1:4] == ["1", "0", "0"] and float(r[4]) > float(clock)
                for r in data[end + 1 :]
            )
        )
        for line in data[start + 1 : end + 1]:
            self.assertEqual(line[4:8], [clock, "6", "000260df", "000260df"])
            self.assertEqual(line[11], "1")
            self.assertIn("4", line[2:4])
            self.assertIn(line[16], ("2", "3", "4"))
        return data[start : end + 1]

    def stream(self, run, count, distinct, matches):
        folder = self.folder(run)
        hold = self.hold(run)
        source = (folder / "source/bin/Harness.log").read_text("latin-1").splitlines()
        sent = rows(folder / "sent.txt")
        self.assertEqual(len(sent), count)
        indices = [i for i, r in enumerate(hold) if r[16] == "2"]
        self.assertEqual(len(indices), count)
        self.assertEqual(len({xyz(r, 2)[:2] for r in sent}), distinct)
        samples = list(live.positions(source))
        self.assertEqual(samples, [(float(r[1]), *xyz(r, 2)) for r in sent])
        quit_at = next(float(s.split()[0]) for s in source if s.endswith(" quit"))
        self.assertLess(int(sent[-1][5]) / 1e9, quit_at)
        self.assertEqual(int(hold[-1][15]), int(hold[0][15]) + count + 1)
        hits = 0
        changed = 0
        for n, (i, packet) in enumerate(zip(indices, sent, strict=True), 1):
            row, after = hold[i], hold[i + 1]
            self.assertEqual(row[1:4], ["2", "4", "0"])
            self.assertEqual(int(packet[0]), int(hold[0][15]) + n)
            self.assertEqual(row[15], packet[0])
            self.assertEqual(xyz(row, 17), xyz(packet, 2))
            self.assertGreater(int(after[0]), int(row[0]))
            actual = xyz(after, 8)
            request = xyz(packet, 2)
            hits += math.dist(actual[:2], request[:2]) <= 0.1
            changed += math.dist(xyz(row, 8)[:2], request[:2]) > 0.1
            if run in "bc":
                later = hold[i + 10]
                self.assertAlmostEqual(int(later[0]) - int(row[0]), 1000, delta=15)
                self.assertEqual(
                    math.dist(xyz(later, 8)[:2], request[:2]) <= 0.1, run == "c"
                )
            if run in "fg":
                self.assertEqual(actual[:2], request[:2])
                self.assertAlmostEqual(actual[2] - request[2], 6.15, delta=0.1)
        if run in "fg":
            self.assertEqual(changed, distinct)
        self.assertEqual(hits, matches)
        return [xyz(r, 2) for r in sent]

    def test_controls(self):
        self.stream("a", 6, 6, 6)
        self.assertEqual(self.stream("b", 8, 8, 0), self.stream("c", 8, 8, 8))
        self.stream("d", 61, 20, 61)

    def test_wrong_floor(self):
        folder = self.folder("e")
        self.assertEqual(rows(folder / "sent.txt"), [])
        self.assertFalse(any(r[16] == "2" for r in self.hold("e")))
        with self.assertRaisesRegex(ValueError, "outside test volume"):
            list(
                live.positions(
                    (folder / "source/bin/Harness.log")
                    .read_text("latin-1")
                    .splitlines()
                )
            )

    def test_combat(self):
        self.assertNotEqual(self.stream("f", 32, 24, 32), self.stream("g", 32, 21, 32))
        for run in "fg":
            self.assertEqual(
                live.combat_scene() + "\n", (self.folder(run) / "scene.txt").read_text()
            )
            log = (self.folder(run) / "source/bin/Harness.log").read_text("latin-1")
            after = log.split(f"console: {live.ACTOR}startcombat player\n")[1]
            commands = [
                s.split("console: ")[1] for s in after.splitlines() if "console: " in s
            ]
            self.assertEqual(
                commands, [f"{live.ACTOR}getpos {axis}" for axis in "xyz"] * 32
            )
