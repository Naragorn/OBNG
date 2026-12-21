"""Translate only the isolated Valen Dreth fixture into console inputs. No game access."""

import json
import math
import re
import sys
from pathlib import Path

ACTOR = '"0001FC43".'
GETTERS = {"getpos " + axis: "GetPos: " + axis.upper() for axis in "xyz"}
GETTERS.update({"getav health": "GetActorValue: Health", "getdisabled": "GetDisabled"})
SCENE = "coc WeynonPrioryHouse"


def capture(lines):
    events = []
    previous = ""
    for line in lines:
        if re.search(
            r"syntax error|could not parse|invalid reference|unknown variable",
            line,
            re.IGNORECASE,
        ):
            raise ValueError("script fault")
        match = re.fullmatch(r"[0-9]+[.][0-9]+ (.*)", line)
        text = match[1] if match else ""
        if text == "quit":
            events.append(("quit", 0))
        if text.startswith("console: "):
            command = text[9:]
            if command.startswith("coc "):
                events.append((command, 0))
            if command.startswith(ACTOR):
                verb = command[len(ACTOR) :]
                if verb in GETTERS:
                    prefix = "con: " + GETTERS[verb] + " >> "
                    if not previous.startswith(prefix):
                        raise ValueError(f"no matching output for {verb}")
                    value = float(previous[len(prefix) :])
                    if not math.isfinite(value) or abs(value) > 4096:
                        raise ValueError("out of range")
                    events.append((verb, value))
                if verb.startswith("modav "):
                    events.append((verb, 0))
        previous = text
    xyz = ["getpos " + axis for axis in "xyz"]
    health = "getav health"
    hidden = "getdisabled"
    expected = [
        SCENE,
        *xyz,
        health,
        *xyz,
        "modav health -5",
        health,
        hidden,
        hidden,
        *xyz,
        health,
        hidden,
        "quit",
    ]
    if [name for name, _ in events] != expected:
        raise ValueError("incomplete or unexpected trace")
    values = [value for _, value in events]
    if [values[i] for i in (10, 11, 16)] != [1, 0, 1]:
        raise ValueError("disable / enable sequence")
    if values[4] - values[9] != 5 or values[9] <= 0 or values[15] != values[4]:
        raise ValueError("unexpected health transition")
    return values[1:4], values[5:8], values[12:15]


def plan(lines):
    first, second, returned = capture(lines)

    def position(values):
        return [
            f"{ACTOR}setpos {axis} {value:.2f}" for axis, value in zip("xyz", values)
        ]

    return {
        "scene": [SCENE],
        "pair": [ACTOR + "enable", ACTOR + "setrestrained 1", ACTOR + "moveto player"],
        "first": position(first),
        "second": position(second),
        "health": [ACTOR + "modav health -5"],
        "hide": [ACTOR + "disable"],
        "return": [ACTOR + "enable", *position(returned)],
        "retire": [ACTOR + "disable"],
    }


def matches(row, xyz, cell):
    """Match one TES sample. Timing and the rendered pose need separate checks."""
    fields = row.split()
    if len(fields) != 17 or len(xyz) != 3 or not cell:
        return False
    try:
        return (
            fields[1:4] == ["6", "0001fc43", "00025200"]
            and all(int(value, 16) == cell for value in fields[4:6])
            and fields[9:13] == ["1", "1", "1", "0"]
            and not int(fields[13], 16) & 0x800
            and all(abs(float(a) - b) <= 0.1 for a, b in zip(fields[6:9], xyz))
        )
    except ValueError:
        return False


if __name__ == "__main__":
    print(json.dumps(plan(Path(sys.argv[1]).read_text().splitlines()), indent=2))
