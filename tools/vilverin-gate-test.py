#!/usr/bin/env python3
"""Check the gate's engine calls in one instrumented obng-vilverin-gate run.

Run with python3 tools/vilverin-gate-test.py <run directory>. The harness
verdict checks the scene separately. This test cannot check audible output.
"""

import re
import sys
from itertools import pairwise
from pathlib import Path
from typing import NamedTuple


class Event(NamedTuple):
    tick: int
    calls: dict[str, int]
    gate_ended: bool
    has_keys: bool


def matches_gate(start, events):
    if len(events) != 2:
        return False
    sound, end = events
    return (
        sound.calls == {"Lookup": 1, "Play": 1}
        and sound.has_keys
        and end.calls == {"End": 1}
        and end.gate_ended
        and sound.tick - start < (end.tick - start) // 4
    )


def check_run(folder):
    script = (folder / "OBVR.log").read_text(errors="replace")
    log = folder / "plugin-logs/OBNG.log"
    if not log.exists():
        log = folder / "OBNG.log"
    trace = log.read_text(errors="replace")
    marks = re.findall(r"HandScript: mark (gate\d+|done) .*?tick (\d+)\)", script)
    if [name for name, _ in marks] != [f"gate{i:02}" for i in range(1, 13)] + ["done"]:
        raise ValueError("missing or out-of-order gate marks")
    if script.count('HandScript: console "00066EC0.activate player" handed') != 12:
        raise ValueError("expected twelve activation commands")
    if (
        "Timed: 6 of 6 functions timed" not in trace
        or "more spikes in this window" in trace
    ):
        raise ValueError("missing probes or incomplete trace")

    # The cell contains other animations. Require lookup and play together in
    # one early cell update, followed by the tagged end of this exact gate.
    events = []
    for tick, line in re.findall(
        r"Timed spike: Cell .*?ending at tick (\d+) - (.*)", trace
    ):
        calls = {
            key: int(n)
            for key, n in re.findall(r"(Lookup|Play|End) [\d.]+ ms \((\d+) call", line)
        }
        if calls:
            gate_ended = " by 00066EC0 of 000228CC)" in line
            events.append(Event(int(tick), calls, gate_ended, "Keys " in line))

    missed = []
    for (name, start), (_, stop) in pairwise(marks):
        window = [row for row in events if int(start) <= row.tick < int(stop)]
        if not matches_gate(int(start), window):
            missed.append(name)
            print(name, "unexpected events", window)
    print(
        f"{12 - len(missed)}/12 activations with one early play and a completed gate sequence"
    )
    return not missed


if __name__ == "__main__":
    try:
        sys.exit(0 if check_run(Path(sys.argv[1])) else 1)
    except (IndexError, ValueError, OSError) as exc:
        sys.exit(f"Cannot check this run. {exc}")
