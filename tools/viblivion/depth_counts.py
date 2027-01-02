"""Check grass depth and colour invocations against the logical patch trace."""
from collections import Counter
from bench_frames import require
from shader_pair_report import reference

# Modes 3/4 are the depth draw and its equal colour draw. Mode 5 is
# the identical selected patch submitted once by the control.
STATES = {3:0xa537, 4:0xa52d, 5:0xa53f}


def calls(rows,work,phase):
    metrics={k:Counter() for k in ('selected_colour','depth','other','all')}
    draws,indices,selected,elements=(Counter() for _ in range(4))
    pending=None
    for frame,n,count,tag,state,sample,mode in rows:
        require(frame>0 and not sample and tag in (14,405) and n>0,'unexpected counter replay')
        require((mode==4)==bool(pending),'missing or unexpected equal pass')
        if tag==14:
            require(mode==0,'unexpected leaf trial')
            continue
        require(frame in work,'missing logical grass draw')
        if mode:
            require(mode in STATES and state==STATES[mode] and n in (2280,4560)
                    and reference(frame,phase)==(mode==5),'wrong depth state or phase')
        else:
            require(state&7==7,'unexpected grass state')
        metrics['all'][frame]+=count
        if mode==3:
            pending=(frame,n)
            metrics['depth'][frame]+=count
            continue
        if mode==4:
            require(pending==(frame,n),'changed geometry on equal pass')
            pending=None
        draws[frame]+=1
        indices[frame]+=3*n
        if mode:
            selected[frame]+=1
            elements[frame]+=3*n
            metrics['selected_colour'][frame]+=count
        else:
            metrics['other'][frame]+=count
    require(not pending,'missing final colour draw')
    for i in draws:
        require((indices[i],draws[i],elements[i],selected[i])==work[i][1:3]+work[i][4:6],
                'logical patch and physical draw counts differ')
    return metrics
