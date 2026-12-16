#!/bin/bash
# vib.sh <name> [Section:Key=Value ...]: as mods.sh, with the official add-ons only
cd /home/nadi/Projects/OBNG; export SAVE=OBVRHarnessTall; n=$1; shift
C='2:SetNumericINISetting "fAutoVanityModeDelay:Camera" 100000;3:coc ICMarketDistrict01;22.8:KeepRunning 1;23:set gamehour to 12;23.2:set timescale to 0;23.4:fw 00038EEE;83:cow Tamriel 15 2;103:fw 00038EEE'
LIMIT=330 powerprofilesctl launch -p performance -- tools/with-plugin-list.sh tools/viblivion/official-plugins.txt -- tools/viblivion-run.sh $n 170 "$C" General:bDisplayMissingContentDialogue=0 "$@"
