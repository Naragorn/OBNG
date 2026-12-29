"""Small raster model for the rejected foliage prepass in render-thread-hardware-profile.md."""

from fractions import Fraction
from itertools import product
import unittest


def pixel(initial, fragments, prepass, *, blend=False, strict=False):
    """Single channel, depth writes on. Smaller is nearer. Zero fails the alpha test."""
    depth, colour = initial
    for writes_colour in ((False, True) if prepass else (True,)):
        for z, src, alpha in fragments:
            if not alpha or z > depth or (strict and z == depth):
                continue
            depth = z
            if writes_colour:
                colour = alpha * src + (1 - alpha) * colour if blend else src
    return depth, colour


class FoliageDepthTest(unittest.TestCase):
    def test_depth_and_colour_including_ties(self):
        fragments = list(product(range(3), (0, 1), (0, Fraction(1, 2), 1)))
        for length in range(4):
            for sequence in product(fragments, repeat=length):
                for initial in product(range(3), (0, 1)):
                    self.assertEqual(pixel(initial, sequence, False), pixel(initial, sequence, True))

    def test_less_rejects_the_nearest_sample_in_the_second_pass(self):
        single = [(1, 1, 1)]
        self.assertEqual(pixel((2, 0), single, False, strict=True), (1, 1))
        self.assertEqual(pixel((2, 0), single, True, strict=True), (1, 0))

    def test_blending_needs_the_background_fragment(self):
        overlap = [(1, 1, 1), (0, 0, Fraction(1, 2))]
        self.assertEqual(pixel((2, 0), overlap, False, blend=True), (0, Fraction(1, 2)))
        self.assertEqual(pixel((2, 0), overlap, True, blend=True), (0, 0))
