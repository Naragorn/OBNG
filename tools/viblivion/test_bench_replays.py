"""Missing, duplicated, reordered and failed replays must stay visible."""
import unittest
from replay_report import read_replays, mixed_proof

SIZE = (32,24)


def draw(tag=406, blend=1, touched=3, receipt=True, colour=0):
    line = f'EarlySample tag={tag} bytes=452 blend={blend}\n'
    if receipt:
        line += f'ReplayCheck tag={tag} blend={blend} ref=0 refZ=0 test=0 testZ=0 cross={colour}\n'
    return line + f'AlphaProof tag={tag} func=5 size=32x24 touched={touched} colour={colour} depth=0\n'


class Replays(unittest.TestCase):
    def test_trace(self):
        leaf, grass, other = draw(15,0), draw(), draw(blend=0)
        hidden = draw(touched=0,receipt=False)
        valid = hidden + leaf + grass + other + draw(receipt=False)
        rows = mixed_proof(valid,SIZE)
        self.assertEqual([r.pass_id for r in rows],[405,14,405,405,405])
        self.assertEqual([r.ref_repeat for r in rows],[None,0,0,0,None])
        self.assertEqual(rows[0].touched,0)
        for incomplete in (hidden, hidden+leaf, leaf+grass, leaf+other, grass+other):
            with self.assertRaises(ValueError):
                mixed_proof(incomplete,SIZE)

    def test_failure_retention(self):
        initial = draw(15,0) + draw() + draw(blend=0)
        failed = initial + draw(colour=2)
        final = read_replays(failed,SIZE)[-1]
        self.assertEqual((final.colour_diff, final.ref_vs_candidate_repeat),(2,2))
        for bad in (failed, initial.replace('testZ=0','testZ=1'),initial.replace('ref=0','ref=6')):
            with self.assertRaises(ValueError):
                mixed_proof(bad,SIZE)

    def test_sequence(self):
        sample, check, proof = draw().splitlines(True)
        for bad in ('',sample,proof,check,draw(receipt=False),draw()+draw(),sample+check+check+proof,
                    sample+sample+proof,draw()+sample,check+sample+proof,'AlphaProof snapshot failed\n',
                    sample+check.replace('blend=1','blend=0')+proof,draw().replace('32x24','32x32'),
                    sample+check+proof.replace('406','15'),draw(touched=1000000),draw(touched=0),
                    draw()+draw(colour=1,receipt=False),draw().replace('bytes=452','bytes=0')):
            with self.assertRaises(ValueError):
                read_replays(bad,SIZE)
