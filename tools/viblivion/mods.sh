#!/bin/bash
# mods.sh <name>: the Windows mod list (as the release's flat runs), market 40 s, then Tamriel 15 2; pictures at 60 and 150 s
cd /home/nadi/Projects/OBNG; export OBNG_WITHOUT_PLUGINS="Basic Primary Needs.esp;Maskar's Oblivion Overhaul.esp" SAVE=OBVRHarnessMOO
C='2:SetNumericINISetting "fAutoVanityModeDelay:Camera" 100000;3:coc ICMarketDistrict01;23:set gamehour to 12;23.2:set timescale to 0;23.4:fw 00038EEE;83:cow Tamriel 15 2;103:fw 00038EEE'
n=$1; shift
LIMIT=330 powerprofilesctl launch -p performance -- python3 tools/run-with-windows-mods.py -- tools/viblivion-run.sh $n 170 "$C" General:bDisplayMissingContentDialogue=0 General:bLogWarnings=1 "General:sHarnessShots=60,150" "$@"
