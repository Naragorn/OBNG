import unittest

import light_compare


def line(index, start, end, routed, removes=600, walked=0):
    return f'LightAB {index} {int(start * 1e7)} {int(end * 1e7)} {routed} {removes} {walked}'


# Six steps a block: 30 ms with the walk, 18 ms with the index.
GROUP = [
    line(0, 1.0, 1.18, 0, walked=6000),
    line(1, 1.18, 1.288, 1),
    line(2, 1.288, 1.396, 1),
    line(3, 1.396, 1.576, 0, walked=12000),
]


class LightCompareTest(unittest.TestCase):
    def test_saving_and_nodes_a_step(self):
        (group,) = light_compare.parse(['other', *GROUP, line(4, 1.576, 1.7, 0)])
        saved, nodes, walk, index = light_compare.cost(group)
        self.assertAlmostEqual(saved, 12.0, 3)
        self.assertEqual(nodes, 1500)
        self.assertAlmostEqual(walk, 30.0, 3)
        self.assertAlmostEqual(index, 18.0, 3)

    def test_rejects_a_missing_block_and_a_wrong_arm(self):
        with self.assertRaises(ValueError):
            light_compare.parse([GROUP[0], GROUP[2]])
        with self.assertRaises(ValueError):
            light_compare.parse([line(0, 1.0, 1.1, 1)])


if __name__ == '__main__':
    unittest.main()
