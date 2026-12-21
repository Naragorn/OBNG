"""One manually armed player swing in the Valen lab. No persistence or engine calls."""

from dataclasses import dataclass


@dataclass(frozen=True)
class Hit:
    run: int
    generation: int
    source: int
    target: int
    swing: int


class Trial:
    """A shadow decision only. Generation must advance across every unload."""

    def __init__(self, run):
        if run <= 0:
            raise ValueError("private run ID required")
        self.run = run
        self.generation = self.newest = self.sequence = 0
        self.active = None
        self.contacted = self.resolved = False

    def bind(self, generation):
        if generation == self.generation:
            return
        self.active = None
        self.generation = generation if generation > self.newest else 0
        self.newest = max(self.newest, generation)

    def arm(self, hit: Hit) -> bool:
        if (
            not self.generation
            or hit != Hit(self.run, self.generation, 0x14, 0x1FC43, hit.swing)
            or hit.swing <= self.sequence
            or (self.active is not None and not self.resolved)
        ):
            return False
        self.sequence = hit.swing
        self.active = hit
        self.contacted = self.resolved = False
        return True

    def intercept(self, hit: Hit) -> bool:
        if self.active is None or hit != self.active:
            return False
        self.contacted = True
        return True

    def resolve(self, hit: Hit) -> bool:
        if (
            self.active is None
            or hit != self.active
            or not self.contacted
            or self.resolved
        ):
            return False
        self.resolved = True
        return True
