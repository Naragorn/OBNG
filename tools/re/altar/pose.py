"""Measurements on the active component-space transform array of one bound pawn."""

import math
import struct
from typing import NamedTuple

HEADER = struct.Struct("<QQQII3d")
BONE = struct.Struct("<12d")


class Pose(NamedTuple):
    tick: int
    host: int
    mesh: int
    slot: int
    origin: tuple
    bones: tuple


class Delta(NamedTuple):
    distance: float
    angle: float
    joint: int


def records(stream):
    while raw := stream.read(HEADER.size):
        if len(raw) != HEADER.size:
            raise ValueError("short header")
        tick, host, mesh, slot, count, *origin = HEADER.unpack(raw)
        if (
            not host
            or not mesh
            or slot not in (0x320, 0x748)
            or not 1 <= count <= 1024
            or not all(map(math.isfinite, origin))
        ):
            raise ValueError("invalid binding")
        buf = stream.read(count * BONE.size)
        if len(buf) != count * BONE.size:
            raise ValueError("short transforms")
        bones = tuple(BONE.iter_unpack(buf))
        for bone in bones:
            if (
                not all(map(math.isfinite, bone[:7]))
                or not 0.99 < math.hypot(*bone[:4]) < 1.01
            ):
                raise ValueError("invalid transform")
        yield Pose(tick, host, mesh, slot, tuple(origin), bones)


def delta(a, b):
    if a[1:4] != b[1:4] or a.tick > b.tick or len(a.bones) != len(b.bones):
        raise ValueError("different meshes or unordered samples")
    peak = distance = 0.0
    joint = 0
    for i, (left, right) in enumerate(zip(a.bones, b.bones, strict=True)):
        distance = max(distance, math.dist(left[4:7], right[4:7]))
        q, r = left[:4], right[:4]
        cosine = abs(math.sumprod(q, r)) / (math.hypot(*q) * math.hypot(*r))
        angle = math.degrees(2 * math.acos(min(1.0, cosine)))
        if angle > peak:
            peak = angle
            joint = i
    return Delta(distance, peak, joint)
