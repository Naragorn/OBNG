import struct
import tempfile
import unittest
from pathlib import Path

from loop import Bridge, contact, create, grant, packet, share, unpack


class TestLoop(unittest.TestCase):
    def setUp(self):
        self.home = tempfile.TemporaryDirectory()
        self.addCleanup(self.home.cleanup)
        self.root = Path(self.home.name)
        self.wire = self.root / "AltarLoop.bin"
        self.key = (25, 0x260DF, 1, 0x14, 1, 0x1FC43, 2, 55, 1)
        self.local = (25, 1, 4, 8)
        self.request = self.key + (100, 322, 613, -147, 16, 348, 510, -147)

    def test_create_once_and_read_negative(self):
        create(self.wire, 25)
        self.assertEqual(self.wire.stat().st_size, 8 + 128 * 212)
        with self.assertRaises(FileExistsError):
            create(self.wire, 25)
        with self.assertRaises(ValueError):
            Bridge(self.wire, 26)
        with Bridge(self.wire, 25) as b:
            with self.assertRaises(TimeoutError):
                b.send(3, self.request, timeout=0)
            self.assertEqual(
                struct.unpack_from("<I9I8f", self.wire.read_bytes(), 8),
                (3, *self.request),
            )
            with self.assertRaises(RuntimeError):
                b.send(3, self.request, timeout=0)
        raw = bytearray(212)
        struct.pack_into(
            "<4I10I5f", raw, 72, 1, 69, 0, 180, *self.key, 5, 0, 0, 0, 0, 0
        )
        result = unpack(raw)
        self.assertEqual(result["status"], 5)
        self.assertEqual(result["key"], self.key)

    def test_packet_bound_to_session(self):
        data = packet(self.local, self.key, 4, (15, 359, 462, -154), 3)
        self.assertEqual(len(data), 76)
        self.assertEqual(len(packet(self.local, self.key, 6)), 76)
        self.assertEqual(
            struct.unpack("<14I5f", data),
            (*self.local, *self.key, 4, 15, 359, 462, -154, 3),
        )
        with self.assertRaises(ValueError):
            packet((26, 1, 4, 8), self.key, 1)
        with self.assertRaises(ValueError):
            packet(self.local, self.key, 2)

    def test_stream_is_one_file_for_both_sides(self):
        create(self.wire, 25)
        stream = self.root / "AltarPose.bin"
        blows = self.root / "AltarBlow.bin"
        self.assertEqual(stream.read_bytes(), bytes(116))
        self.assertEqual(blows.read_bytes(), bytes(72))
        view = self.root / "view"
        view.mkdir()
        share(self.wire, view)
        stream.write_bytes(b"x" * 116)
        self.assertEqual((view / "AltarLive.stream").read_bytes(), b"x" * 116)
        (view / "AltarLive.blow").write_bytes(b"y" * 72)
        self.assertEqual(blows.read_bytes(), b"y" * 72)
        with self.assertRaises(FileExistsError):
            share(self.wire, view)

    def test_grant_only_for_a_live_pair(self):
        data = grant(self.local, self.key)
        self.assertEqual(struct.unpack("<11I", data), (*self.local, *self.key[:7]))
        for local, key in (
            ((26, 1, 4, 8), self.key),
            ((25, 0, 0, 0), self.key),
            (self.local, (25, 0x260DF, 1, 0x14, 1, 0x1FC43, 0, 0, 0)),
        ):
            with self.assertRaises(ValueError):
                grant(local, key)

    def test_contact_bound_to_actual_pair(self):
        self.assertEqual(
            contact(self.key, 0x14, 0x1FC43, self.request[9:]), self.request
        )
        for a, b in ((0x14, 0x1CB97), (4, 0x1FC43)):
            with self.assertRaises(ValueError):
                contact(self.key, a, b, self.request[9:])

    def test_wire_contact_checked_against_open_swing(self):
        from loop import receive

        data = struct.pack("<11I8f", *self.key, 0x14, 0x1FC43, *self.request[9:])
        self.assertEqual(receive(data, self.key), self.request)
        with self.assertRaises(ValueError):
            receive(data, (*self.key[:-1], 3))
        with self.assertRaises(ValueError):
            receive(data[:-1], self.key)

    def test_never_overwrite_an_earlier_dispatch(self):
        from loop import publish_reply

        data = packet(self.local, self.key, 1)
        with self.assertRaises(ValueError):
            publish_reply(self.root, 1, data[:-1])
        publish_reply(self.root, 1, data)
        path = self.root / "AltarLive.reply.1"
        with self.assertRaises(FileExistsError):
            publish_reply(self.root, 1, packet(self.local, self.key, 5))
        self.assertEqual(path.read_bytes(), data)
        self.assertEqual(list(self.root.iterdir()), [path])
