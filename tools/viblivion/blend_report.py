#!/usr/bin/env python3
"""Check complementary same-draw proofs for the blended grass path."""

import argparse
import json

from bench_frames import require
import bench_plan as plan
from merge_xr import ROOT
from vegetation_report import proof


def check(names):
    require(len(names) == 2, 'one blended proof per mode')
    modes, hashes, results = set(), set(), {}
    for name in names:
        run = ROOT/'runs'/name
        require(run.name == name and run.resolve() == run, 'private proof path')
        meta = json.loads((run/'meta.json').read_text())
        modes.add(meta['vr'])
        hashes.add(meta['binary'])
        require(meta['binary'] == plan.digest(run/'bin/Oblivion') and meta.get('early') == 'early-proof'
                and meta['assets'] == plan.digest(ROOT/'assets.json'), 'different inputs')
        result = proof(run, meta)
        require(all(blend == '1' for tag, _, blend in result['sampled_programs'] if tag == '406'),
                'unblended grass in complementary proof')
        results[name] = result
    require(len(modes) == 2 and len(hashes) == 1, 'incomplete blended proof')
    return results


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('names', nargs='+')
    print(json.dumps(check(parser.parse_args().names), indent=2))
