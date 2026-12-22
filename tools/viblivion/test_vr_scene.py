import unittest

import vr_scene


class SceneTest(unittest.TestCase):
    def test_work_is_between_the_waits(self):
        events = {'poses_wait': [(0, 10_000), (160_000, 200_000), (330_000, 340_000)],
                  'scene_pass': [(20_000, 80_000), (210_000, 250_000), (400_000, 410_000)], 'present': [(90_000, 100_000)]}
        self.assertEqual(vr_scene.spans(events, (0, 400_000)), ([15.0, 13.0], [6.0, 4.0], [1.0, 0]))

    def test_share_within_the_budget(self):
        self.assertEqual(vr_scene.fits([9, 10], [6, 4], 1), 0)
        self.assertEqual(vr_scene.fits([9, 10], [6, 4], 0.25), 100)
        self.assertEqual(vr_scene.fits([9, 12], [6, 4], 0), 50)


if __name__ == '__main__':
    unittest.main()
