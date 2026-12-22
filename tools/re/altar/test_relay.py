import struct
import tempfile
import threading
import time
import unittest
from pathlib import Path

from relay import Relay, views

KEY = (25, 0x260DF, 1, 0x14, 1, 0x1FC43, 2, 55, 1)
LOCAL = (25, 1, 4, 8)
PLAYER, TARGET = (80.0, 327.0, 593.0, -154.0), (15.0, 353.0, 490.0, -154.0)
POSES = (100.0, 322.0, 613.0, -147.0, 16.0, 348.0, 510.0, -147.0)


class Authority:
    """The bridge's answers. Contact accepted once, a miss rejected."""

    def __init__(self, status=1):
        self.status = status
        self.sent = []
        self.moving = 0
        self.tick = 100

    def send(self, op, body=None):
        self.sent.append((op, body))
        if op == 2:
            return {"status": self.status, "key": KEY}
        if op == 1:
            self.tick += 1
            self.moving = max(self.moving - 1, 0)
            target = (15.0, 353.0, 490.0 + self.moving, -154.0)
            return {
                "key": (*KEY[:7], 0, 0),
                "tick": self.tick,
                "player": PLAYER,
                "target": target,
            }
        hit = any(body[9:])
        return {
            "status": 4 if hit else 5,
            "pose": (9, 350, 500, -150),
            "loss": 7 if hit else 0,
        }


class Presentation(threading.Thread):
    """Logs one view row per new packet, as the 100 ms sampler does."""

    def __init__(self, root, local=LOCAL):
        super().__init__(daemon=True)
        self.root, self.local, self.stop = root, local, False
        self.outcome = ((6, 3), (7, 0))
        (root / "AltarLive.cell").write_text("begin 1 2 1 0\n")
        self.row(0, 0, 0)

    def row(self, seq, event, total):
        with (self.root / "AltarLive.view").open("a") as file:
            head = (1, *self.local, seq, event, total)
            print(*head, *(0,) * 10, "100.0", file=file)

    def run(self):
        seq = placed = 1
        while not self.stop:
            path = self.root / f"AltarLive.reply.{seq}"
            if path.exists():
                status = struct.unpack("<14I5f", path.read_bytes())[13]
                self.row(seq, {1: 2, 4: 3}.get(status, 1), int(status == 4))
                seq += 1
            if (self.root / f"AltarLive.place.{placed}").exists():
                with (self.root / "AltarLive.cell").open("a") as file:
                    for verdict, moved in self.outcome:
                        print("place 1 2", placed, verdict, moved, "0 " * 6, file=file)
                placed += 1
            time.sleep(0.002)


class RelayTest(unittest.TestCase):
    def setUp(self):
        home = tempfile.TemporaryDirectory()
        self.addCleanup(home.cleanup)
        self.root = Path(home.name)

    def start(self, local=LOCAL, status=1):
        game = Presentation(self.root, local)
        game.start()
        self.addCleanup(game.join, 2)
        self.addCleanup(setattr, game, "stop", True)
        authority = Authority(status)
        self.game = game
        return Relay(self.root, authority), authority

    def contact(self, key=KEY):
        data = struct.pack("<11I8f", *key, 0x14, 0x1FC43, *POSES)
        (self.root / f"AltarLive.contact.{KEY[-1]}").write_bytes(data)

    def test_contact_is_decided_and_shown_once(self):
        relay, authority = self.start()
        result = relay.swing(self.contact)
        self.assertEqual(result["event"], 3)
        self.assertEqual(authority.sent, [(2, None), (3, (*KEY, *POSES))])
        self.assertEqual(views(self.root)[-1].total, 1)

    def test_miss_is_reported_without_display(self):
        relay, authority = self.start()
        result = relay.swing(lambda: None, patience=0.02)
        self.assertEqual((result["reply"]["status"], result["event"]), (5, 1))
        self.assertEqual(authority.sent[-1], (3, (*KEY, *(0,) * 8)))

    def test_refuses_without_binding_or_reservation(self):
        relay, authority = self.start(local=(25, 0, 0, 0))
        with self.assertRaises(RuntimeError):
            relay.swing(self.fail)
        self.assertEqual(authority.sent, [])
        (self.root / "AltarLive.view").unlink()
        relay, _ = self.start(status=0)
        with self.assertRaises(RuntimeError):
            relay.swing(self.fail)

    def test_placement_waits_for_rest_and_arrival(self):
        relay, authority = self.start()
        authority.moving = 3
        self.assertEqual(relay.follow(), 3)
        data = (self.root / "AltarLive.place.1").read_bytes()
        fields = struct.unpack("<12I8f", data)
        self.assertEqual(fields[:12], (*LOCAL, *KEY[:7], authority.tick))
        self.assertEqual(fields[12:], (*PLAYER, *TARGET))
        self.game.outcome = ((6, 0), (7, 0))
        self.assertEqual(relay.follow(), 0)

    def test_refused_or_lost_placement_stops_the_caller(self):
        relay, _ = self.start()
        for outcome in (((5, 0),), ((6, 1), (8, 0))):
            self.game.outcome = outcome
            with self.assertRaisesRegex(RuntimeError, f"verdict {outcome[-1][0]}"):
                relay.follow()

    def test_contact_of_another_swing_is_not_submitted(self):
        relay, authority = self.start()
        with self.assertRaises(ValueError):
            relay.swing(lambda: self.contact((*KEY[:-1], 9)))
        self.assertEqual(authority.sent, [(2, None)])


if __name__ == "__main__":
    unittest.main()
