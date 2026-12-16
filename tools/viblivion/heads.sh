#!/bin/bash
cd /home/nadi/Projects/OBNG
one() { tools/viblivion/mods.sh $1 > /dev/null 2>&1; echo "== $1"; python3 tools/viblivion/stats.py artifacts/viblivion/$1/FPSFrames.csv; cp ~/.local/share/viblivion-run/bin/HarnessShot_60.bmp artifacts/viblivion/$1/ 2>/dev/null; tail -2 artifacts/viblivion/$1/Harness.log | cut -c1-60 | head -1; top -bn1 | sed -n 8,10p | awk '{print $9,$12}' | tr '\n' ' '; echo; }
one heads-own1
VIBLIVION_FACE_VOLATILE=1 one heads-retail
export VIBLIVION_BUILD=/home/nadi/Projects/viblivion-pr113/build/linux; one pr113-1; one pr113-2; unset VIBLIVION_BUILD
one heads-own2
