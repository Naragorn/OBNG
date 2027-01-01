"""Settings and receipts for a pending Vulkan attachment clear."""
import re
import struct

from bench_frames import require
from bench_plan import apply_settings

TRIAL='fold-clear'
PROOF='fold-clear-proof'
CHOICES=(TRIAL,PROOF)
ROW=struct.Struct('<Q6I')
CATEGORIES=('water','offscreen','scene','post','other')


def settings(template,meta):
    phase=meta.get('shader_pairs',0)
    proof=meta.get('clear')==PROOF
    require(not proof or not (phase or meta.get('profile') or meta.get('validation')),'clear proof must run alone')
    require(meta['engine']=='native' and meta['options']=='RenderThread=1' and meta.get('clear') in CHOICES and
            not any(meta.get(k) for k in ('post_trace','fragment_probe','coverage','grass_survey','release',
                'opaque','tile','geometry','placement','presurvey','previous','reference','early','alpha',
                'wave','mask','dual','quad','fog','gradient')), 'standalone clear trial required')
    require(phase in (0,1,2) and (not phase or (meta['profile'] and not meta.get('validation'))),
            'clear diagnostic overlap')
    return apply_settings(template,{'Display':{'bBenchFoldClear':1,'iBenchFoldClearPairs':phase,'bBenchFoldClearProof':int(proof)}})


def counters(text,phase,proof=False):
    rows=re.findall(r'^ClearChecks eligible=(\d+) folded=(\d+) refused=(\d+)$',text,re.M)
    require(len(rows)==text.count('ClearChecks')==1,'missing or duplicate clear counters')
    total,folded,refused=map(int,rows[0])
    require(('ClearProof ' in text)==proof and not refused and 0<folded<=total and
            bool(phase or proof)==(folded<total),'unexpected clear fallback')
    return total,folded


def activation(meta,text,options):
    if not meta.get('clear'):
        require('ClearChecks' not in text and 'ClearProof ' not in text,'unexpected clear experiment')
        return options
    require(options=='RenderThread=1' and meta['clear']==TRIAL,'diagnostic or mixed clear trial')
    counters(text,meta.get('shader_pairs',0))
    return options+'+'+TRIAL


def decode(data,phase,expected):
    require(phase in (1,2) and 0<len(data)<=32768*ROW.size and not len(data)%ROW.size,'bad clear trace')
    work={}
    events=folds=0
    for i,(signature,*counts) in enumerate(ROW.iter_unpack(data),1):
        active=((i-1)%4 in (1,2))==(phase==1)
        folded=counts.pop()
        total=sum(counts)
        require(folded==(total if active else 0) and (total or not signature),'bad clear phase')
        work[i]=(signature,*counts)
        events+=total
        folds+=folded
    require((events,folds)==expected,'incomplete clear trace')
    return work


def replays(text,size):
    total,folded=counters(text,0,True)
    fields=(r'^ClearProof slot=(\d) late=([01]) size=(\d+)x(\d+) bytes=(\d+) zbytes=(\d+) '
            r'colour=(\d+) depth=(\d+)$')
    rows=[tuple(map(int,m)) for m in re.findall(fields,text,re.M)]
    require(len(rows)==text.count('ClearProof ')==total-folded,'missing clear controls')
    for slot,_,w,h,n,z,colour,depth in rows:
        require(slot in (1,2,3) and (w,h)==tuple(size) and n==w*h*4 and (not z or z>=n),
                'invalid target readback')
        require(not colour and not depth,'rendering changed after folding')
    require(len(rows)>=2 and len({late for _,late,*_ in rows})==2,'missing clear windows')
    return rows
