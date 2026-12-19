#!/bin/bash
# headset.sh [minutes]: the fork's VR prototype in a real headset through the system's OpenXR runtime (SteamVR) -
# the Windows mod list, the Market District at noon, ten minutes unless told otherwise. Picture and head only: no
# hands, no menus in the headset; the window on the desktop shows the left eye and takes mouse and keyboard.
# NOT RUN YET (2026-12-19): written with the OpenXR path, which has only run on the fork's stand-in runtime.
#
# Before: start SteamVR, headset on and awake. The game then asks the runtime ~/.config/openxr/1/active_runtime.json
# names. Afterwards: artifacts/viblivion/headset/RHI.log has the OpenXR lines (runtime, picture size, session states,
# every failed call), stdout.log the rest.
cd /home/nadi/Projects/OBNG || exit 2
export OBNG_WITHOUT_PLUGINS="Basic Primary Needs.esp;Maskar's Oblivion Overhaul.esp" SAVE=OBVRHarnessMOO HEADSET=1
seconds=$(( ${1:-10} * 60 ))
C='2:SetNumericINISetting "fAutoVanityModeDelay:Camera" 100000;3:coc ICMarketDistrict01;22.8:KeepRunning 1;23:set gamehour to 12;23.2:set timescale to 0;23.4:fw 00038EEE'
LIMIT=$((seconds + 300)) VIBLIVION_BUILD=/home/nadi/Projects/viblivion/build/linux powerprofilesctl launch -p performance -- \
	python3 tools/run-with-windows-mods.py -- tools/viblivion-run.sh headset "$seconds" "$C" \
	General:bDisplayMissingContentDialogue=0 General:bLogWarnings=1 VR:bEnabled=1 VR:iHeadset=1 "Display:bFull Screen=1"
status=$?
grep -a "OpenXR\|VR:" artifacts/viblivion/headset/RHI.log
exit "$status"
