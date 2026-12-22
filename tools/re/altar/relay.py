"""Carry one swing between the two private games. No debugger, no retries."""

import os
import time
from dataclasses import dataclass
from pathlib import Path

from loop import packet, publish_reply, receive

MISS = (0,) * 8


@dataclass(frozen=True)
class View:
    local: tuple[int, ...]
    seq: int
    event: int
    total: int
    health: float


def views(win64):
    """Complete rows only, newest last."""
    with (win64 / "AltarLive.view").open("rb") as file:
        file.seek(max(os.fstat(file.fileno()).st_size - 8192, 0))
        rows = file.read().split(b"\n")[:-1]
    result = []
    for row in rows:
        f = row.split()
        if len(f) == 19:
            result.append(
                View(
                    tuple(map(int, f[1:5])),
                    int(f[5]),
                    int(f[6]),
                    int(f[7]),
                    float(f[18]),
                )
            )
    return result


def wait(check, seconds, what):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        if (found := check()) is not None:
            return found
        time.sleep(0.005)
    raise TimeoutError(what)


class Relay:
    def __init__(self, win64, bridge):
        self.win64 = Path(win64)
        self.bridge = bridge

    def publish(self, data):
        """Send one packet. Return the event the view logged for it."""
        seq = 1 + len(list(self.win64.glob("AltarLive.reply.*")))
        publish_reply(self.win64, seq, data)
        return wait(
            lambda: next((v.event for v in views(self.win64) if v.seq == seq), None),
            4,
            "presentation did not take the packet",
        )

    def swing(self, attack, patience=1.7):
        """Reserve, arm, swing, report, decide, show. A miss is still reported."""
        local = views(self.win64)[-1].local
        if not all(local):
            raise RuntimeError("no current binding")
        begun = self.bridge.send(2)
        if begun["status"] != 1:
            raise RuntimeError("authority refused the swing")
        key = begun["key"]
        if self.publish(packet(local, key, 1)) != 2:
            raise RuntimeError("presentation did not arm")
        attack()
        path = self.win64 / f"AltarLive.contact.{key[-1]}"
        try:
            data = wait(
                lambda: path.read_bytes() if path.exists() else None, patience, "miss"
            )
            body = receive(data, key)
        except TimeoutError:
            body = (*key, *MISS)
        reply = self.bridge.send(3, body)
        shown = None
        if reply["status"] in (4, 5, 6):
            data = packet(local, key, reply["status"], reply["pose"], reply["loss"])
            shown = self.publish(data)
        return {
            "key": key,
            "body": body,
            "reply": reply,
            "event": shown,
            "local": local,
        }
