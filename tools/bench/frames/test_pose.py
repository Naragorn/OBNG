import unittest

import pose

BLOCK = """HandScript: mark %s (t=5)
Grass: at the mark - 5 builds, 62 patches under the Grass node
RoomFollow: at the mark - not following, the feet at 10.1 3.2 1.0, text
Camera: at the mark the view's eye stands 111.5 units over the feet
"""
VR = "Camera: at the mark - the eyes at 9.0 0.1 121 look along 0 1 0 (pitch 0)\n"


def make(extra=''):
    return ('Config: Render.Enabled=%d GameFrame=1\n' % bool(extra)
            + BLOCK % 'forest' + extra + BLOCK % 'finish' + extra)


class PoseTest(unittest.TestCase):
    def test_comparison(self):
        for log in (make(), make(VR)):
            a = pose.captures(log)
            self.assertEqual(a[0].patches, 62)
            pose.compare(a + pose.captures(log.replace('10.1', '10.3')))
            with self.assertRaises(ValueError):
                pose.compare(a + pose.captures(log.replace('10.1', '10.4')))
        with self.assertRaises(ValueError):
            pose.compare(pose.captures(make()) + pose.captures(make(VR)))
        with self.assertRaises(ValueError):
            pose.compare(pose.captures(make(VR).replace('0 1 0', '0 1 0.001', 1)))

    def test_desktop_view_angles(self):
        angles = 'Free aim: at the mark - off; the view turned 102.0 tilted 0.0, text\n'
        log = make().replace('over the feet\n', 'over the feet\n' + angles)
        rows = pose.captures(log, require_desktop_angles=True)
        self.assertEqual(rows[1].direction, (102.0, 0.0))
        for bad in (log.replace(angles, '', 1), log.replace('102.0', 'nan'), log + angles,
                    log.replace('tilted 0.0', 'tilted 0.1', 1), log.replace('102.0', '102.1', 1)):
            with self.assertRaises(ValueError):
                pose.compare(pose.captures(bad, require_desktop_angles=True))
        self.assertEqual(pose.captures(make(VR), require_desktop_angles=True), pose.captures(make(VR)))

    def test_patch_count_at_every_mark(self):
        for log in (make(), make(VR)):
            a = pose.captures(log)
            pose.compare(a, same_patches=True)
            for changed in (log.replace('62 patches', '63 patches', 1), log.replace('62 patches', '63 patches')):
                rows = a + pose.captures(changed)
                pose.compare(rows)
                with self.assertRaisesRegex(ValueError, 'grass patch counts differ'):
                    pose.compare(rows, same_patches=True)

    def test_missing(self):
        log = make(VR)
        for bad in [log.replace('10.1', 'nan'), log.replace('62 patches', '0 patches'),
                    log.replace('finish', 'forest'), log.replace('finish', 'end'),
                    log.replace(VR, '', 1), log.replace('not following', 'following'), log + VR]:
            with self.assertRaises(ValueError):
                pose.captures(bad)
        with self.assertRaises(ValueError):
            pose.compare(pose.captures(log), float('nan'))
