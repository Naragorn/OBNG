#!/usr/bin/env python3
"""Compare BC2 mip fingerprints from the live observers to the staged DDS files."""
import argparse
from pathlib import Path
import struct
import sys

from bench_frames import require
from merge_xr import ROOT
from survey_report import capture, frames

MASK = (1 << 64)-1
PRIME = 1099511628211
OFFSET = 14695981039346656037


def blocks(data, pitch):
    result = OFFSET
    for pos in range(0,len(data),pitch):
        row = OFFSET
        for b in data[pos:pos+pitch]:
            row = (row^b)*PRIME & MASK
        result = (result*PRIME & MASK)^row
    return result


def descriptor(data):
    if len(data)<128 or data[:4]!=b'DDS ' or data[84:88]!=b'DXT3':
        return None
    h,w,_,_,n = struct.unpack_from('<5I',data,12)
    return w,h,n


def mip_tags(data):
    size = descriptor(data)
    require(size and size[0:2]==(512,256) and size[2] in (9,10),'unsupported BC2 chain')
    width,height,num = size
    tags = [0]*4
    pos = 128
    for level in range(num):
        pitch = ((width+3)//4)*16
        end = pos+pitch*((height+3)//4)
        require(end<=len(data),'truncated BC2 level')
        index = 0 if not level else 1 if level < 8 else level-6
        tags[index] = (tags[index]*PRIME & MASK)^blocks(data[pos:end],pitch)
        width,height = max(width//2,1), max(height//2,1)
        pos = end
    require(pos==len(data),'trailing DDS data')
    return tuple(tags)


def catalogue():
    # The scanner only reads the isolated archive. No DDS bytes leave the process.
    sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'assets'))
    from archive import entries, read
    with (ROOT/'input/Data/Oblivion - Textures - Compressed.bsa').open('rb') as f:
        for entry in entries(f):
            if not entry.name.lower().startswith('textures/plants/') or not entry.name.lower().endswith('.dds'):
                continue
            desc = descriptor(read(f,entry,128))
            if desc and desc[:2]==(512,256) and desc[2] in (9,10):
                yield entry.name,desc[2],mip_tags(read(f,entry))


def live(run):
    meta, bounds, rows = capture(run)
    require(meta.get('grass_format')==2,'version 2 observer required')
    result = set()
    for _,views in frames(meta,bounds,rows):
        for draws in views.values():
            for d in draws:
                require(d.textures[:3]==(512,256,int.from_bytes(b'DXT3','little')),'wrong material')
                tags = struct.unpack('<4Q',struct.pack('<8I',*d.textures[24:]))
                result.add((d.textures[3],tags))
    require(result,'no settled observations')
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('runs',nargs='+')
    files = list(catalogue())
    for name in parser.parse_args().runs:
        for levels, tags in sorted(live(name)):
            found = [(file,count,asset) for file,count,asset in files if asset[0]==tags[0]]
            require(len(found)==1,'ambiguous or missing base mip')
            file,count,asset = found[0]
            print(name,file,levels,count,*('equal' if x==y else 'different' for x,y in zip(tags,asset)))


if __name__ == '__main__':
    main()
