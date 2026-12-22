"""One writer per side, private Linux x86-64 lab. Never recycle a slot."""

import os
import struct
import tempfile
import time
from pathlib import Path

SIZE = 212
LIMIT = 128
TAG = 0x48495431
STREAM, FRAME = "AltarPose.bin", 116
BLOWS, NOTE = "AltarBlow.bin", 72
EMPTY = (0,) * 4
BODY = struct.Struct("<9I8f")


def create(path, run):
    if not run:
        raise ValueError("missing session")
    with Path(path).open("xb") as file:
        file.write(struct.pack("<II", TAG, run))
        file.truncate(8 + SIZE * LIMIT)
    for name, size in ((STREAM, FRAME), (BLOWS, NOTE)):
        with (Path(path).parent / name).open("xb") as file:
            file.truncate(size)


def share(path, win64):
    """Two files under two names each. One carries the pair, the other the target's blows back."""
    os.link(Path(path).parent / STREAM, Path(win64) / "AltarLive.stream")
    os.link(Path(path).parent / BLOWS, Path(win64) / "AltarLive.blow")


def contact(key, source, target, poses):
    if (source, target) != (0x14, 0x1FC43) or (key[3], key[5]) != (source, target):
        raise ValueError("wrong contact pair")
    return (*key, *poses)


def packet(local, key, status, pose=EMPTY, loss=0):
    if local[0] != key[0] or not all(local) or status not in (1, 4, 5, 6):
        raise ValueError("unexpected reply")
    return struct.pack("<14I5f", *local, *key, status, *pose, loss)


def grant(local, key):
    """Lets one presentation pair follow one pair of the authority."""
    if local[0] != key[0] or not all(local) or not all(key[:7]):
        raise ValueError("unbound pair")
    return struct.pack("<11I", *local, *key[:7])


def unpack(raw):
    fields = struct.unpack_from("<14I18f3I", raw, 72)
    return {
        "seq": fields[0],
        "tick": fields[1],
        "count": fields[2],
        "heading": fields[3],
        "key": fields[4:13],
        "status": fields[13],
        "pose": fields[14:18],
        "loss": fields[18],
        "player": fields[19:23],
        "target": fields[23:27],
        "control": fields[27:31],
        "reach": fields[31],
        "facing": fields[32],
        "action": fields[33],
        "tid": fields[34],
    }


class Bridge:
    def __init__(self, path, session):
        self.file = Path(path).open("r+b", buffering=0)  # noqa: SIM115 - Bridge owns and closes it in __exit__.
        if (
            not session
            or os.fstat(self.file.fileno()).st_size != 8 + LIMIT * SIZE
            or self.file.read(8) != struct.pack("<II", TAG, session)
        ):
            self.file.close()
            raise ValueError("wrong channel")
        self.cursor = 0

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.file.close()

    def send(self, op, body=(0,) * 17, timeout=10):
        fd = self.file.fileno()
        while self.cursor < LIMIT:
            pos = 8 + SIZE * self.cursor
            row = os.pread(fd, SIZE, pos)
            if not struct.unpack_from("<I", row)[0]:
                break
            if unpack(row)["seq"] != self.cursor + 1:
                raise RuntimeError("previous command still pending")
            self.cursor += 1
        else:
            raise RuntimeError("channel full")
        if not 1 <= op <= 19 or (op == 3 and not all(body[:9])):
            raise ValueError("invalid command")
        if os.pwrite(fd, BODY.pack(*body), pos + 4) != BODY.size:
            raise OSError("short command")
        if os.pwrite(fd, struct.pack("<I", op), pos) != 4:
            raise OSError("command publication failed")
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            if os.pread(fd, 4, pos + 72) == struct.pack("<I", self.cursor + 1):
                self.cursor += 1
                return unpack(os.pread(fd, SIZE, pos))
            time.sleep(0.005)
        raise TimeoutError("no response from simulation thread")


def receive(data, expected):
    if len(data) != struct.calcsize("<11I8f"):
        raise ValueError("invalid contact size")
    raw = struct.unpack("<11I8f", data)
    if raw[:9] != expected:
        raise ValueError("contact from another swing")
    return contact(expected, raw[9], raw[10], raw[11:])


def publish_reply(root, seq, data):
    if len(data) != struct.calcsize("<14I5f"):
        raise ValueError("invalid presentation packet")
    publish(root, "reply", seq, data)


def publish_grant(root, seq, data):
    if len(data) != struct.calcsize("<11I"):
        raise ValueError("invalid grant")
    publish(root, "place", seq, data)


def publish(root, kind, seq, data):
    if seq < 1:
        raise ValueError("invalid sequence")
    with tempfile.NamedTemporaryFile(dir=root, delete=False) as out:
        out.write(data)
    tmp = Path(out.name)
    try:
        os.link(tmp, root / f"AltarLive.{kind}.{seq}")
    finally:
        tmp.unlink()
