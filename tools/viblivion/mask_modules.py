#!/usr/bin/env python3
"""Check all six exact private reference and sample-mask modules after a replay."""
import argparse
from pathlib import Path
import re
import subprocess

from bench_frames import require
from shader_delta_report import cache, cache_keys, module
from shader_modes import disassembled


def validate(lines, mask):
    text='\n'.join(lines)
    require(text.count('OpEntryPoint Fragment ')==1,'missing fragment main')
    require(not any(op in text for op in ('EarlyFragmentTests','EarlyAndLateFragmentTests',
            'DepthReplacing','OpDemoteToHelperInvocation','OpTerminateInvocation')),
            'unexpected fragment tests or termination')
    outputs=re.findall(r'OpDecorate (%\d+) BuiltIn SampleMask\b',text)
    kills=text.count('OpKill')
    reads=text.count('OpImageSample')
    require(reads>0,'missing diffuse fetch')
    if not mask:
        require(not outputs and kills==1,'wrong reference')
        return reads
    require(len(outputs)==1 and not kills,'unexpected kill or coverage decoration')
    var=outputs[0]
    require(re.search(r'^\s*'+var+r' = OpVariable %\d+ Output\b',text,re.M),'missing coverage output')
    targets=re.findall(r'^\s*(%\d+) = Op(?:InBounds)?AccessChain %\d+ '+var+r' %\d+\b',text,re.M)
    require(any(re.search(r'OpStore '+p+r' %\d+\b',text) for p in targets+[var]),'coverage was never written')
    return reads


def check(keys,name):
    folder=cache(name)
    result=[]
    for program,(ref,trial) in sorted(keys.items()):
        paths=[module(folder,k) for k in (ref,trial)]
        for path in paths:
            subprocess.run(['spirv-val','--target-env','vulkan1.2',str(path)],check=True)
        a=validate(disassembled(paths[0]),False)
        b=validate(disassembled(paths[1]),True)
        require(a==b,'changed number of texture instructions')
        result.append((program,a))
    return result


if __name__ == '__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('keys',type=Path)
    parser.add_argument('names',nargs='+')
    args=parser.parse_args()
    pairs=cache_keys(args.keys.read_text().splitlines(),columns=3)
    for name in args.names:
        print(name,check(pairs,name))
