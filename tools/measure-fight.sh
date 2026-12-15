#!/usr/bin/env bash
# One measuring run of the tutorial's fight held still (tools/hand-scripts/obng-profile-prison-fight-hold.txt, save
# OBNGPrisonFight) as Nadi plays it: the Windows mod list, the routes of the Windows OBNG.ini, Oblivion.ini's
# [Display] at the Windows values for the run. Waits first until no game and no harness run has been going for
# 30 seconds (it does not interrupt one), runs exclusive, and notes every other game seen beside the run.
#
#   tools/measure-fight.sh <name> [Section.Key=Value ...]        the keys go over the as-played OBNG.ini
#
#   PERF=1                 record the game with perf from the mark h01 (PERF_MARK, PERF_SECONDS: 42) (tools/perf-record-run.sh); the recording is
#                          put into the run's folder as perf/, for tools/re/perf-pass.py
#   OBNG_DLL=<file>        run with this OBNG.dll instead of the game's (put back afterwards; no deploy)
#   PLUGIN_FILES="<name>=<file> ..."   run with these files in place of the Linux game's Data/OBSE/Plugins/<name>, each
#                          put back afterwards and checked by md5 (tools/with-plugin-dll.sh): another plugin's INI with
#                          the plugin off, for the release films of FoliageAA and WaterAA
#   SPECULAR=0             bDoSpecularPass for the run (1)
#   GAME_INI="Section:Key=Value ..."   more keys of Oblivion.ini for the run (Display:bDoCanopyShadowPass=0)
#   PLAYED_INI=0           not the Windows game's Oblivion.ini values (the default since 2026-11-30: every key in
#                          which the two games differ), only the three display keys of the runs before
#   RECORD=<seconds>       film the right eye for that long from every mark (the harness's --record); the run is
#                          for its pictures then, not for its times
#   SCENARIO=, SAVE=, TIMEOUT=   another hand script, its save, the run's timeout in seconds
#   HZ=<rate>              the stand-in headset's rate (the harness's --hz; the Dream Air's default is 72, Nadi
#                          plays at 90)
#   RECORD_EVERY=<n>, RECORD_WIDTH=<pixels>   with RECORD: every n-th frame, the film's width (640)
#   ALONE=1                OBVR without OBNG: OBNG.dll moved out of the game for the run (tools/without-plugin-dll.sh)
#                          and the scenario without the single pass's lines, so OBVR renders its own two passes - what
#                          a player without OBNG has. The run's folder is artifacts/shadow/<scenario>-alone/.
#   FLAT=1                 the flat game: OBVR loaded but drawing nothing ([Render] Enabled=0, Stereo=none, no single
#                          pass), the game draws its own window (Oblivion.ini's iSize, 2560x1440) with the present
#                          interval 0; no OBVR capture (it needs the headset renderer) - MangoHud logs every frame into
#                          the run's folder (mangohud/), read with tools/release/mangohud.py. The folder's name ends
#                          in -flat (-alone-flat with ALONE=1).
#   RUNNER_ENV="K=V ..."   more environment for the game (the runner's --env)
#   CAPTURE_EARLIER=<s>    OBVR's capture that many seconds sooner than the scenario asks (see below)
#
# The player's autosave files are kept before the run and put back after it (OBNG_SAVES names the Saves folder).
# Prints the run's folder as its last line. Announce the run to the other sessions before and send FREE after.
set -uo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$root" || exit 2
name="${1:?usage: $0 <name> [Section.Key=Value ...]}"; shift
scenario="${SCENARIO:-tools/hand-scripts/obng-profile-prison-fight-hold.txt}"
save="${SAVE:-OBNGPrisonFight}"
work="artifacts/shadow/_measure/$name"; mkdir -p "$work"
ini="$work/OBNG-test.ini"
python3 tools/as-played-ini.py "$ini" Log.SummaryTimer=1 Log.SummaryEverySeconds=5 "$@" > /dev/null || exit 2

if [[ "$(nvidia-smi 2>&1)" == *"Driver/library version mismatch"* ]]; then  # not a pipe into grep -q: with pipefail its early exit fails the pipeline
	echo "measure: the NVIDIA driver and its libraries differ (an upgrade without a reboot) - no game can start; reboot first"; exit 4
fi
# The Steam GOTY Oblivion.exe carries Steam's DRM (its .bind section): without the Steam client running it stops in an
# invisible message box before Direct3D, and the run times out after four minutes with "no world" (2026-12-06: Steam
# logged off at 17:59, fourteen runs hung there - the main thread in .bind at 0x00BB117E, in user32, by winedbg).
steam_pid="$(cat "$HOME/.steam/steam.pid" 2>/dev/null)"
if [[ -z "$steam_pid" || "$(readlink "/proc/$steam_pid/exe" 2>/dev/null)" != *steam* ]]; then
	echo "measure: the Steam client is not running - Oblivion.exe's Steam DRM would stop the game before its first frame; start Steam first"; exit 4
fi
quiet=0; waited=0
while (( quiet < 30 )); do
	if tools/machine-busy.py > /dev/null; then quiet=0; else quiet=$((quiet + 5)); fi
	sleep 5; waited=$((waited + 5))
	(( waited > 9000 )) && { echo "measure: gave up after 150 minutes of waiting"; exit 3; }
done
echo "measure: machine free after $waited s, $name starts $(date +%H:%M:%S); $(tools/machine-speed.sh)"

(while true; do tools/machine-busy.py --others | sed "s/^/$(date +%H:%M:%S) /"; sleep 5; done) > "$work/beside.txt" 2>&1 &
watch=$!
perf=""
if [[ -n "${PERF:-}" ]]; then
	rm -rf "$work/perf"
	tools/perf-record-run.sh "$work/perf" "${PERF_SECONDS:-42}" "${PERF_MARK:-h01}" > "$work/perf.log" 2>&1 &
	perf=$!
fi
# The player's autosave slot: the Linux game's Saves folder is the Windows one, and a run that starts a new game or
# travels writes autosave.ess over the player's own (found 2026-11-30: a bars run took Nadi's autosave of the evening
# before). The four files are kept for the run and put back after it.
saves="${OBNG_SAVES:-/run/media/nadi/Programs/Users/Nadi/Documents/My Games/Oblivion/Saves}"
kept="$work/autosave-kept"; rm -rf "$kept"; mkdir -p "$kept"
for f in autosave.ess autosave.obse autosave.bak autosave.obse.bak; do
	[[ -f "$saves/$f" ]] && cp -p "$saves/$f" "$kept/$f"
done
# A derived copy of the scenario for the side without OBNG (no single pass) and for the flat game (OBVR drawing
# nothing, no OBVR capture and none of its expects).
suffix=""; [[ -n "${ALONE:-}" ]] && suffix="-alone"; [[ -n "${FLAT:-}" ]] && suffix="$suffix-flat"
if [[ -n "$suffix" ]]; then
	derived="$work/$(basename "$scenario" .txt)$suffix.txt"
	edits=(-e '/^expect Single-pass stereo: OBNG took the eyes/d')
	if [[ -n "${FLAT:-}" ]]; then
		edits+=(-e 's/^ini Render SinglePassStereo=1/ini Render Enabled=0\nini Render Stereo=none\nini Render SinglePassStereo=0/'
			-e 's/^ini Performance Enabled=1/ini Performance Enabled=0/' -e '/^expect Performance: /d' -e '/^reject Performance: /d'
			-e '/^ini Render GameResolution/d')
	else
		edits+=(-e 's/^ini Render SinglePassStereo=1/ini Render SinglePassStereo=0/')
	fi
	sed "${edits[@]}" "$scenario" > "$derived"
	scenario="$derived"
fi
# CAPTURE_EARLIER=<seconds>: OBVR's capture that much sooner. Its StartAfterSeconds counts from the game's start, a
# script's marks from the script's first line - and with OBNG the game reaches the script some 3 s sooner. A capture
# timed for the side without OBNG began 3.1 - 3.4 s after the flights' first mark on the side with it (found
# 2026-12-15, in every VR flight since 2026-12-09). The copy keeps the scenario's name: the run's folder is named by it.
if [[ -n "${CAPTURE_EARLIER:-}" ]]; then
	from="$(sed -n 's/^ini Performance StartAfterSeconds=\([0-9]*\)$/\1/p' "$scenario" | head -1)"
	if [[ -n "$from" ]]; then
		derived="$work/$(basename "$scenario")"
		sed "s/^ini Performance StartAfterSeconds=.*/ini Performance StartAfterSeconds=$((from - CAPTURE_EARLIER))/" "$scenario" > "$derived.tmp" && mv "$derived.tmp" "$derived"
		scenario="$derived"
	fi
fi
# The run is put together only now: it takes the scenario as derived above.
run=(python3 tools/run-with-windows-mods.py -- tools/shadow-run.sh --ini "$ini" "$scenario" --save "$save" --run-timeout "${TIMEOUT:-420}" --no-steamvr --exclusive)
if [[ -n "${ALONE:-}" ]]; then
	run=(tools/without-plugin-dll.sh OBNG.dll -- python3 tools/run-with-windows-mods.py -- tools/obvr-alone-run.sh "$scenario" --save "$save" --run-timeout "${TIMEOUT:-420}" --no-steamvr --exclusive)
elif [[ -n "${FLAT:-}" ]]; then
	run=(python3 tools/run-with-windows-mods.py -- tools/shadow-run.sh --ini "$ini" "$scenario" --save "$save" --run-timeout "${TIMEOUT:-420}" --no-steamvr --exclusive)
fi
# MangoHud's log for the flat game: every frame (log_interval 0), from 5 s after the game's start for MANGOHUD_SECONDS
# (900: to the run's end; MangoHud writes each row as it goes). Its overlay stays on, small: with no_display MangoHud
# never starts an autostart log (update_hud_info skips the frame update that checks autostart_log while no logger
# runs - read in MangoHud's source through DeepWiki, 2026-12-06; the runs of 2026-11-30 and 2026-12-06 with no_display
# wrote nothing, the one without it a full log). MANGOHUD_LOOK replaces the small overlay (the films show a larger one).
# Under the Steam runtime's container the home
# folder is shared, the game folder's disk is not - the log goes to ~/.cache first and is moved into the run's folder.
mango=""
if [[ -n "${FLAT:-}" ]]; then
	mango="$HOME/.cache/obng-mangohud/$name"; rm -rf "$mango"; mkdir -p "$mango"
	run+=(--env MANGOHUD=1 --env MANGOHUD_LOG_LEVEL=debug --env "MANGOHUD_CONFIG=${MANGOHUD_LOOK:-cpu_stats=0,gpu_stats=0,frame_timing=0,font_size=20,}autostart_log=5,log_duration=${MANGOHUD_SECONDS:-900},log_interval=0,output_folder=$mango")
	GAME_INI="${GAME_INI:-} Display:iPresentInterval=0"
fi
for pair in ${RUNNER_ENV:-}; do run+=(--env "$pair"); done
[[ -n "${RECORD:-}" ]] && run+=(--record "$RECORD")
[[ -n "${RECORD_EVERY:-}" ]] && run+=(--record-every "$RECORD_EVERY")
[[ -n "${RECORD_WIDTH:-}" ]] && run+=(--record-width "$RECORD_WIDTH")
[[ -n "${HZ:-}" && -z "${FLAT:-}" ]] && run+=(--hz "$HZ")  # flat: no headset to ask a rate of
[[ -n "${OBNG_DLL:-}" ]] && run=(tools/with-plugin-dll.sh OBNG.dll "$OBNG_DLL" -- "${run[@]}")
for pair in ${PLUGIN_FILES:-}; do run=(tools/with-plugin-dll.sh "${pair%%=*}" "${pair#*=}" -- "${run[@]}"); done
read -r -a more <<< "${GAME_INI:-}"
# Every key in which the Linux game's Oblivion.ini differs from the Windows one Nadi plays (the view distance
# sliders, the grass's reach, the shadow counts: tools/as-played-game-ini.py); PLAYED_INI=0 leaves the Linux values
# but the three display keys the runs before 2026-11-30 set.
played=(Display:fSpecularLOD1=500.0000 Display:fSpecularLOD2=800.0000 Display:iActorShadowCountInt=4)
[[ "${PLAYED_INI:-1}" == 1 ]] && read -r -a played <<< "$(python3 tools/as-played-game-ini.py)"
echo "measure: Oblivion.ini for the run: ${played[*]} ${GAME_INI:-}"
runs_dir="artifacts/shadow/$(basename "$scenario" .txt)"
newest_before="$(ls -d "$runs_dir"/*/ 2>/dev/null | tail -1)"
tools/with-game-ini.sh "${played[@]}" "Display:bDoSpecularPass=${SPECULAR:-1}" "${more[@]}" -- \
	"${run[@]}" > "$work/run.log" 2>&1
status=$?
for f in autosave.ess autosave.obse autosave.bak autosave.obse.bak; do
	if [[ -f "$kept/$f" ]]; then cp -p "$kept/$f" "$saves/$f"; else rm -f "$saves/$f"; fi
done
kill "$watch" 2>/dev/null
# The recording waits for the game and for its mark: when the run ended without either (a refused start, a game that
# never came up), nothing will come - it is ended instead of waited for (2026-12-03: two runs hung for that).
if [[ -n "$perf" ]]; then
	grep -q "^perf: recording" "$work/perf.log" 2>/dev/null || { pkill -P "$perf" 2>/dev/null; kill "$perf" 2>/dev/null; echo "measure: no perf recording (the run ended before its mark)"; }
	wait "$perf" 2>/dev/null
fi
# The run's folder is the scenario's newest one - unless the run made none (refused before the game started: a file an
# earlier run left behind, the game running). Then the newest is an earlier run's, and nothing of this run goes into it
# (2026-12-07: a refused flat run moved its empty MangoHud folder over the earlier run's, and the block script took
# that run's folder for this one's).
folder="$(ls -d "$runs_dir"/*/ 2>/dev/null | tail -1)"
[[ "$folder" == "$newest_before" ]] && { echo "measure: $name made no run folder"; folder=""; }
if [[ -n "$mango" && -n "$folder" ]]; then
	rm -rf "${folder}mangohud" && mv "$mango" "${folder}mangohud"
	echo "measure: MangoHud: $(ls "${folder}mangohud" | tr '\n' ' ')"
fi
echo "measure: $name exit $status, $(grep -E 'PASS|FAIL' "$work/run.log" | head -1 | cut -c1-120)"
[[ -s "$work/beside.txt" ]] && echo "measure: OTHER GAMES RAN BESIDE IT: $(awk '{print $2}' "$work/beside.txt" | sort | uniq -c | tr '\n' ' ')"
if [[ -n "$perf" ]]; then
	cat "$work/perf.log"
	[[ -n "$folder" && -f "$work/perf/perf.data" ]] && rm -rf "${folder}perf" && mv "$work/perf" "${folder}perf"
fi
# The offset between the wall clock and the monotonic one the marks count in, as it held during the run (it changes
# with every boot and suspend): tools/release/mangohud.py places MangoHud's wall-time frames with it.
[[ -n "$folder" ]] && python3 -c 'import time; print(f"{time.time() - time.monotonic():.6f}")' > "${folder}clock.txt"
[[ -n "${OBNG_DLL:-}" && -n "$folder" ]] && cp "$(dirname "$OBNG_DLL")/OBNG.map" "${folder}OBNG.map" 2>/dev/null
[[ -n "$folder" ]] && echo "$folder"
