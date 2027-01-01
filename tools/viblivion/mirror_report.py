#!/usr/bin/env python3
"""Prove the stereo mirror output before considering a transfer."""
import argparse
import json

import bench_plan as plan
from bench_frames import require
from merge_xr import FORK,ROOT,UPSTREAM
from mirror_checks import differences,settings
from paired_checks import native_script,render_thread
from paired_plan import preset


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('run')
    args=parser.parse_args()
    run=ROOT/'runs'/args.run
    require(run.name==args.run and run.resolve()==run and run.parent==ROOT/'runs','invalid run')
    meta=json.loads((run/'meta.json').read_text())
    require(meta['fork']==FORK and meta['upstream']==UPSTREAM and meta['scenario']=='paired' and
            meta['exit']==0 and meta['binary']==plan.digest(run/'bin/Oblivion') and
            meta['assets']==plan.digest(ROOT/'assets.json'),'failed launch or drift')
    template=(ROOT/'input/Oblivion_default.ini').read_bytes()
    require((run/'start.ini').read_bytes()==settings(preset(template,True,True),meta),'changed mirror settings')
    text=(run/'stdout.log').read_text(errors='replace')
    render_thread(text,'RenderThread=1')
    native_script((run/'bin/Harness.log').read_text(errors='replace'))
    require('RT watchdog:' not in text,'worker watchdog')
    rows=differences(text)
    for line in text.splitlines():
        if line.startswith(('MirrorProof ','MirrorState ','MirrorShape ')):
            print(line)
    require(not any(row[-1] for row in rows),'copy output differs')


if __name__=='__main__':
    main()
