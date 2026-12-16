#!/bin/bash
# vr32.sh <name> [harbour] : the 32-bit game in VR (OBVR with OBNG, one pass), the place of obng-flat-spots.txt, the Windows mod
# list as mods.sh, OBVR's stand-in Dream Air at 240 Hz (its most): a frame ends on a beat of
# 4.17 ms. The work in a frame is frame ms less poses_wait in the last table (OBVR's own capture).
export OBNG_WITHOUT_PLUGINS="Basic Primary Needs.esp;Maskar's Oblivion Overhaul.esp"; cd /home/nadi/Projects/OBNG || exit 2
n=$1; w=artifacts/shadow/_measure/$n; mkdir -p "$w"
python3 tools/as-played-ini.py "$w/OBNG-test.ini" Log.SummaryTimer=1 Log.SummaryEverySeconds=5 >/dev/null || exit 2
s=$w/obng-vr-spots.txt; spot=market end=market-end save=OBVRHarnessMOO
sed 's/^ini SelfCheck ShowPanel=0/&\nini Performance Enabled=1\nini Performance StartAfterSeconds=45\nini Performance CaptureSeconds=75\nini Performance MaxRecords=262144/' tools/hand-scripts/obng-flat-spots.txt > "$s"
if [[ "${2:-}" == harbour ]]; then  # standing on the pier (Anvil with Better Cities), the first part of obng-profile-anvil-harbour-nomoo.txt
	spot=stand end=stood; s=$w/obng-vr-harbour.txt
	sed -e '/^mark stood/q' -e 's/^ini Performance StartAfterSeconds=.*/ini Performance StartAfterSeconds=36/' -e 's/^ini Performance CaptureSeconds=.*/ini Performance CaptureSeconds=60/' -e '/^expect Performance: /d' -e 's/^ini Hands Enabled=1/ini Hands Enabled=0/' tools/hand-scripts/obng-profile-anvil-harbour-nomoo.txt > "$s"
	printf 'wait 12\nmark done\n' >> "$s"
fi
# EYES=1: both eyes' pictures at every mark; such a run is for its pictures, not its times
[[ -n "${EYES:-}" ]] && sed -i 's/^ini SelfCheck ShowPanel=0/&\nini Debug EyeDump=1\nini Debug EyeDumpFrames=1/' "$s"
m=$HOME/.cache/obng-mangohud/$n; rm -rf "$m"; mkdir -p "$m"
read -r -a played <<< "$(python3 tools/as-played-game-ini.py)"
powerprofilesctl launch -p performance -- python3 tools/run-with-windows-mods.py -- tools/without-plugin-dll.sh OblivionWalkers.dll -- tools/with-game-ini.sh "${played[@]}" Display:bDoSpecularPass=1 Display:iPresentInterval=0 -- tools/shadow-run.sh --ini "$w/OBNG-test.ini" "$s" --save $save --run-timeout 420 --no-steamvr --exclusive --hz 240 --env MANGOHUD=1 --env "MANGOHUD_CONFIG=cpu_stats=0,gpu_stats=0,frame_timing=0,font_size=20,autostart_log=5,log_duration=900,log_interval=0,output_folder=$m" > "$w/run.log" 2>&1
d=$(ls -d "artifacts/shadow/$(basename "$s" .txt)"/*/ | tail -1); mv "$m" "${d}mangohud"; python3 -c 'import time; print(f"{time.time() - time.monotonic():.6f}")' > "${d}clock.txt"
echo "$d"; grep -E 'PASS|FAIL|^- exp|^- the' "$w/run.log" | head -6; tail -2 "$w/run.log"
python3 tools/release/mangohud.py "$d" --from $spot --to $end --limit-ms 33.3
python3 ../OBVR/tools/perf-phases.py "$d" $spot $end
