"""Forward only measured Valen Dreth positions from a fresh Viblivion log."""

import os
import re
import struct
import sys
import tempfile
import time
from pathlib import Path

from replay import ACTOR, SCENE


def combat_scene():
    # Keep the tested insertion order. The harness executes overdue commands in order.
    commands = [
        "2:KeepRunning 1",
        f"3:{SCENE}",
        "9:player.setangle z 0",
        f"8:{ACTOR}enable",
        f"8:{ACTOR}setrestrained 1",
        f"8:{ACTOR}moveto player -80 180 0",
        f"9:{ACTOR}moveto player 90 200 0",
        f"10:{ACTOR}setpos x 275",
        f"10:{ACTOR}setpos y 435",
        f"10:{ACTOR}setpos z -153.90",
        f"10:{ACTOR}setangle z 0",
        "10:player.setangle z 160",
        f"11:{ACTOR}setrestrained 0",
        f"11:{ACTOR}startcombat player",
    ]
    for step in range(32):
        stamp = (11100 + 170 * step) / 1000
        commands.extend(f"{stamp:.3f}:{ACTOR}getpos {axis}" for axis in "xyz")
    return ";".join(commands)


def positions(lines):
    seen = False
    previous = ""
    xyz = []
    start = 0.0
    for row in lines:
        if re.search(
            r"syntax error|could not parse|invalid reference|unknown variable",
            row,
            re.IGNORECASE,
        ):
            raise ValueError("console error")
        match = re.fullmatch(r"([0-9]+[.][0-9]+) (.*)", row.rstrip())
        if not match:
            previous = ""
            continue
        stamp, text = float(match[1]), match[2]
        if text.startswith("console: coc "):
            if seen or text != "console: " + SCENE:
                raise ValueError("unexpected scene")
            seen = True
        if text.startswith("console: ") and ".getpos " in text:
            axis = "xyz"[len(xyz)]
            prefix = f"con: GetPos: {axis.upper()} >> "
            if (
                not seen
                or text != f"console: {ACTOR}getpos {axis}"
                or not previous.startswith(prefix)
            ):
                raise ValueError("unexpected source, axis or result")
            if not xyz:
                start = stamp
            if not 0 <= stamp - start <= 1:
                raise ValueError("stale group")
            value = float(previous[len(prefix) :])
            low, high = ((170, 510), (340, 560), (-210, -100))[len(xyz)]
            if not low <= value <= high:
                raise ValueError("outside test volume")
            xyz.append(value)
            if len(xyz) == 3:
                yield stamp, *xyz
                xyz = []
        previous = text


def publish(root, op, xyz=(0, 0, 0)):
    (run,) = struct.unpack("<I", (root / "AltarLive.private").read_bytes())
    seq = 1
    while (root / f"AltarLive.{seq}").exists():
        seq += 1
    with tempfile.NamedTemporaryFile(dir=root, delete=False) as out:
        out.write(struct.pack("<IIIfff", run, seq, op, *xyz))
    tmp = Path(out.name)
    try:
        os.link(tmp, root / f"AltarLive.{seq}")
    finally:
        tmp.unlink()
    return seq


def follow(path):
    end = time.monotonic() + 80
    if path.exists():
        raise ValueError("expected a fresh log")
    while not path.exists():
        if time.monotonic() >= end:
            raise TimeoutError("source did not start")
        time.sleep(0.03)
    with path.open(encoding="latin-1") as source:
        partial = ""
        while time.monotonic() < end:
            partial += source.readline()
            if partial.endswith("\n"):
                if partial.rstrip().endswith(" quit"):
                    return
                yield partial
                partial = ""
            else:
                time.sleep(0.02)
    raise TimeoutError("source did not quit")


def main(args):
    if args == ["--scene"]:
        print(combat_scene())
        return
    if len(args) != 2:
        raise SystemExit("usage: live.py --scene | WIN64 (freeze|release|NEW_LOG)")
    root = Path(args[0])
    if args[1] in ("freeze", "release"):
        print(publish(root, 1 if args[1] == "freeze" else 3))
        return
    count = 0
    for stamp, x, y, z in positions(follow(Path(args[1]))):
        seq = publish(root, 2, (x, y, z))
        print(seq, stamp, x, y, z, time.monotonic_ns(), flush=True)
        count += 1
    if not count:
        raise ValueError("no complete frames")


if __name__ == "__main__":
    main(sys.argv[1:])
