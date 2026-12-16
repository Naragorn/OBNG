#!/bin/bash
# harbour.sh <name> [Section:Key=Value ...]: Viblivion in VR standing on the pier of Anvil with Better Cities at 22:00,
# the place of obng-profile-anvil-harbour-nomoo.txt (vr32.sh <name> harbour), 30 s measured
cd /home/nadi/Projects/OBNG || exit 2
export OBNG_WITHOUT_PLUGINS="Basic Primary Needs.esp;Maskar's Oblivion Overhaul.esp" SAVE=OBVRHarnessMOO
n=$1; shift
C='2:SetNumericINISetting "fAutoVanityModeDelay:Camera" 100000;3:cow Tamriel -47 -9;18.8:KeepRunning 1;19:player.setpos x -192218.8;19.2:player.setpos y -33365.6;19.4:player.setpos z 229.2;19.6:player.setangle z 310.1;19.8:set gamehour to 22;20:fw 00038EEE;20.2:set timescale to 0;20.4:player.removeallitems'
LIMIT=330 powerprofilesctl launch -p performance -- python3 tools/run-with-windows-mods.py -- tools/viblivion-run.sh $n 85 "$C" General:bDisplayMissingContentDialogue=0 General:bLogWarnings=1 General:sHarnessShots=75 VR:bEnabled=1 "Display:bFull Screen=1" "$@" > /dev/null 2>&1
python3 - "artifacts/viblivion/$n/FPSFrames.csv" <<'PY'
import csv,sys
r=[(float(a),float(b),int(c)) for a,b,c in (x for x in list(csv.reader(open(sys.argv[1])))[1:] if len(x)==3 and x[2])]
t0=next(t for t,f,w in r if w); r=[q for q in r if 40000<=q[0]-t0<70000]; f=sorted(x for t,x,w in r); paused=sum(w==2 for t,x,w in r)
print('harbour',round(1000*len(f)/sum(f),1),'fps, median',f[len(f)//2],'p99',f[int(len(f)*.99)],'max',f[-1],f'PAUSED in {paused} of {len(f)} frames' if paused else 'running')
PY
