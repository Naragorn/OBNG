"""Decode both private observers and enforce the query and draw contracts."""
from dataclasses import dataclass
from struct import Struct

from bench_frames import require

HEADER = Struct('<8s6IQ6I')
META = Struct('<4Q64I')
STRIDE = 4480
CAPACITY = 8192
PERIOD = 2_000_000_000
VECTOR = Struct('<4f')


@dataclass(frozen=True)
class Draw:
    stamp: int
    frame: int
    vb: int
    ib: int
    n: int
    start: int
    count: int
    state: tuple
    textures: tuple
    samples: tuple
    ready: bool
    live: int
    vs: bytes
    ps: bytes
    replay: int = 0

    @property
    def step(self):
        return {6840:10, 9120:20}[self.n]

    @property
    def groups(self):
        return self.count//self.step

    @property
    def blend(self):
        return self.state[6]

    def vector(self, index):
        return VECTOR.unpack_from(self.vs,index*16)

    def instances(self):
        first = 20+self.start//(3*self.step)
        return self.vs[first*16:(first+self.groups)*16]


def counters(samples, live):
    raw, alpha, depth, both = samples
    require(raw != 0xffffffff and both <= min(alpha,depth) and alpha+depth <= raw+both
            and live <= both, 'inconsistent occlusion controls')


def decode(record, index, dimensions, frozen=False):
    require(len(record)==STRIDE,'truncated observation')
    fields = META.unpack_from(record)
    stamp, frame, vb, ib, width, height, n, start, count, stride, primitive, tag = fields[:12]
    state, textures, samples = fields[12:28],fields[28:60],fields[60:64]
    ready, serial, replay, live = fields[64:]
    require((width,height) == dimensions and serial == index and stamp and frame and vb and ib,
            'missing binding, time or viewport')
    require(ready in (0,1) and bool(replay) == frozen and replay <= 384 and stride == 52 and primitive == 4 and tag == 405, 'unexpected draw')
    vs, ps = record[288:4256],record[4256:]
    item = Draw(stamp,frame,vb,ib,n,start,count,state,textures,samples,bool(ready),live,vs,ps,replay)
    require(n in (6840,9120) and count and not start%(item.step*3) and not count%item.step and
            start//3+count <= 228*item.step, 'invalid group bounds')
    require(state[0] and state[3] and state[6] in (0,1) and not state[12], 'unsafe replay')
    if ready and frozen:
        raw, alpha, never, reject = samples
        require(not never and not reject and raw != 0xffffffff and raw >= alpha == live, 'bad fixed controls')
    elif ready:
        counters(samples,live)
    return item


def read_trace(file, engine, dimensions, frozen=False, version=1):
    with file.open('rb') as src:
        head = src.read(HEADER.size)
        require(len(head) == HEADER.size, 'truncated observation header')
        magic, stride, cap, length, errors, frames, arm, period, issued, done, pending, skipped, w, h = HEADER.unpack(head)
        require(version in (1,2) and magic == (b'OBGRAS01' if version==1 else b'OBGRAS02')
                and stride == STRIDE and cap == CAPACITY and frames and period == PERIOD
                and arm == engine and (w,h) == dimensions, 'wrong observer or run settings')
        require(not errors and not skipped and 0 < length == issued == done+pending <= cap and done
                and file.stat().st_size == HEADER.size+stride*cap, f'incomplete survey or observer error {errors}')
        draws = []
        for i in range(1,length+1):
            d = decode(src.read(STRIDE),i,dimensions,frozen)
            if version == 2:
                require(any(d.textures[24:26]) and any(d.textures[26:28]) and any(d.textures[28:30]),'missing BC2 tag')
            require(d.ready == (i <= done), 'query completion order')
            if draws:
                prev = draws[-1]
                require((d.frame == prev.frame and d.stamp == prev.stamp) or
                        (d.frame > prev.frame and d.stamp >= prev.stamp+PERIOD), 'observation order')
            draws.append(d)
    return draws
