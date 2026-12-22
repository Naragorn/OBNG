#!/usr/bin/env bash
# Run from Linux. Classic uses OBNG.dll and OBNG.ini in artifacts/combat/.
# classic-player retains the slot's load order and Walkers settings.
# The walkers and moo controls add one mod to the official list or remove it from the player list.
# Native uses the fork's current Linux build or VIBLIVION_EXE. Neither deploys.
set -euo pipefail
cd "$(dirname "$0")/../.."
engine=${1:?classic, classic-player, classic-[no-]walkers, classic-[no-]moo or native}
mode=${2:?default, stress, guards, exits, idle, fifty, fifty-idle or fifty-hold}
case "$engine" in
    classic|classic-player|classic-walkers|classic-no-walkers|classic-moo|classic-no-moo|native) ;;
    *) exit 2 ;;
esac
overrides=()
if [[ -n ${COMBAT_STOP:-} ]]; then
    [[ $engine == native && $COMBAT_STOP =~ ^[0-4]$ ]] || exit 2
    overrides+=("General:iCombatStop=$COMBAT_STOP")
fi
if [[ -n ${COMBAT_LOOKUP:-} ]]; then
    [[ $engine == native && $COMBAT_LOOKUP =~ ^[0-8]$ ]] || exit 2
    overrides+=("General:iCombatLookup=$COMBAT_LOOKUP")
fi
if [[ -n ${DETECTION_CACHE:-} ]]; then
    [[ $engine == native && $DETECTION_CACHE =~ ^[012]$ ]] || exit 2
    overrides+=("General:iDetectionCache=$DETECTION_CACHE")
fi
if [[ -n ${PERIODIC_ALLIES:-} ]]; then
    [[ $engine == native && $PERIODIC_ALLIES =~ ^[01234]$ ]] || exit 2
    overrides+=("General:iPeriodicAllies=$PERIODIC_ALLIES")
fi
if [[ -n ${COMBAT_RHI_WORKERS:-} ]]; then
    [[ $engine == native && $COMBAT_RHI_WORKERS =~ ^[01]$ ]] || exit 2
    overrides+=("Display:iRHIWorkerThreads=$COMBAT_RHI_WORKERS")
fi
plan=$(python3 -B tools/viblivion/combat.py "${engine%%-*}" "$mode")
# COMBAT_LIGHTS=1: four of the game's torches (FireTorchLarge512) round the player before the fight, so that every
# moving fighter is under lights throughout (light_compare.py). Not comparable with a run without them.
if [[ ${COMBAT_LIGHTS:-0} == 1 ]]; then
    [[ $engine != native ]] || exit 2
    for side in 0 1 2 3; do plan="console-at there player.placeatme 0006C277 1 150 $side"$'\n'"$plan"; done
fi
# COMBAT_VR=1: the fight in OBVR's single-pass stereo at 90 Hz against the stand-in Dream Air, with OBVR's capture and
# render sampler (vr_ab.py). The longer end lets the capture finish before the game is closed.
vr=${COMBAT_VR:-0}
if [[ $vr == 1 ]]; then
    [[ $engine != native && $mode == fifty-hold ]] || exit 2
    plan=$(printf '%s\n' "$plan" | sed -e '/^ini Render /d' -e 's/^ini Hands Enabled=0$/ini Hands Enabled=1/')
    plan="$(cat tools/viblivion/combat-vr.txt)"$'\n'"$plan"$'\nwait 40'
    # COMBAT_EYES=1: both eyes' picture at every mark. For looking at, the marks' surroundings are not for timing.
    if [[ ${COMBAT_EYES:-0} == 1 ]]; then plan=$'ini Debug EyeDump=1\nini Debug EyeDumpDivisor=2\n'"$plan"; fi
fi
duration=144
if [[ $mode == fifty || $mode == fifty-idle ]]; then duration=108; fi
if [[ $mode == fifty-hold ]]; then duration=160; fi
if [[ ${COMBAT_LONG:-0} == 1 ]]; then
    [[ $mode == stress || $mode == guards || $mode == exits ]] || exit 2
    duration=184
    if [[ $engine != native ]]; then plan+=$'\nwait 40'; fi
fi
pair=${COMBAT_PLUGIN_DIR:-"$PWD/artifacts/combat"}
if [[ ${3:-} == --plan ]]; then
    if [[ $duration != 144 ]]; then printf 'duration=%s\n' "$duration" >&2; fi
    if ((${#overrides[@]})); then printf '%s\n' "${overrides[@]}" >&2; fi
    if [[ "$engine" != native ]]; then printf '%s\n' "$pair/OBNG.dll" "$pair/OBNG.ini" >&2; fi
    printf '%s\n' "$plan"
    exit
fi
[[ $# == 2 ]] || exit 2
name="combat-road-$mode-$(date +%Y%m%d-%H%M%S)"
if [[ "$engine" == classic-* ]]; then name="$name-${engine#classic-}"; fi
list="$PWD/tools/viblivion/official-plugins.txt"
slots="$HOME/.local/share/obvr-harness"
export SAVE=OBVRHarnessTall
mkdir -p "$slots"

run_native() {
    # Use the same exclusive locks as the OBVR harness.
    exec 8>>"$slots/exclusive-gate.lock"
    flock -w 1800 8
    exec 9>>"$slots/runs.lock"
    flock -w 1800 9
    if tools/game-running.sh || pgrep -x Oblivion; then echo "Game already running" >&2; exit 3; fi
    export VIBLIVION_PLUGINS="$list"
    local shots
    shots=$(python3 -B tools/viblivion/combat.py shots "$mode")
    powerprofilesctl launch -p performance -- tools/viblivion-run.sh "$name" "$duration" "$plan" \
        General:bDisplayMissingContentDialogue=0 General:bProfilePhases=1 General:iHarnessShotMethod=1 \
        "General:sHarnessShots=$shots" Audio:bSoundEnabled=0 "${overrides[@]}"
    local result="artifacts/viblivion/$name" capture="$HOME/.local/share/viblivion-run/bin/perf.data"
    if [[ ! -s "$result/Harness.log" || ! -s "$result/FPSFrames.csv" || ! -s "$result/stdout.log" ]]; then
        echo "Missing native capture, check $result/stdout.log" >&2
        return 1
    fi
    if grep -Fq VK_ERROR_DEVICE_LOST "$result/stdout.log"; then
        echo "Discarding capture after Vulkan device loss in $result" >&2
        return 1
    fi
    if [[ -n ${PERF:-} ]]; then
        [[ -s "$capture" ]] || { echo "Empty recording in $capture" >&2; return 1; }
        cp "$capture" "$result/"
    fi
}

run_classic() {
    local d="$PWD/artifacts/combat" m out rc=0 val played
    local -a opts=() settings
    [[ -f "$pair/OBNG.dll" && -f "$pair/OBNG.ini" ]] || { echo "Missing Classic build in $pair" >&2; exit 2; }
    local plugins="$HOME/.local/share/Steam/steamapps/compatdata/22330/pfx/drive_c/users/steamuser/AppData/Local/Oblivion/Plugins.txt"
    source tools/viblivion/combat-options.sh
    classic_options opts "$engine" "$plugins" "$list"
    printf '%s\n' "$plan" > "$d/$name.txt"
    m="$HOME/.cache/obng-mangohud/$name"
    mkdir -p "$HOME/.cache/obng-mangohud"
    mkdir "$m"
    played=$(python3 tools/as-played-game-ini.py)
    read -r -a settings <<< "$played"
    for val in "${settings[@]}" Display:bDoSpecularPass=1 Display:iPresentInterval=0 \
        Audio:bSoundEnabled=0 General:bDisplayMissingContentDialogue=0; do
        opts+=(--game-ini "$val")
    done
    if [[ $vr == 1 ]]; then
        opts+=(--hz 90 --run-timeout 420)
    else
        opts+=(--game-ini 'Display:iSize W=2560' --game-ini 'Display:iSize H=1440' --run-timeout 320 --env MANGOHUD=1
            --env "MANGOHUD_CONFIG=cpu_stats=0,gpu_stats=0,frame_timing=0,font_size=20,autostart_log=5,log_duration=900,log_interval=0,output_folder=$m")
    fi
    python3 -B tools/viblivion/beside.py "$m/beside.txt" &
    local sampler=$!
    powerprofilesctl launch -p performance -- python3 ../OBVR/tools/hand-script-run.py "$d/$name.txt" \
        --artifact-root "$d" --parallel --headless --exclusive --no-steamvr --save "$SAVE" \
        --plugin "$pair/OBNG.dll" --plugin "$pair/OBNG.ini" "${opts[@]}" \
        > "$d/$name.log" 2>&1 || rc=$?
    kill "$sampler" 2>/dev/null || true
    # Preserve the measurements even if OBVR rejects a flat run for missing eye textures.
    local -a runs=("$d/$name"/*/)
    out=${runs[0]}
    if [[ -d "$out" ]]; then
        cp -R "$m" "${out}mangohud"
        python3 -c 'import time; print(time.time()-time.monotonic())' > "${out}clock.txt"
        local -a logs=("$m"/Oblivion_*[0-9].csv)
        if [[ ${#logs[@]} == 1 && -f "${logs[0]}" ]]; then
            date -d "$(stat -c %w "${logs[0]}")" +%s.%N > "${out}mangohud-start.txt"
        fi
    fi
    echo "$d/$name.log (status $rc)"
    return "$rc"
}

echo "$name"
if [[ "$engine" == native ]]; then run_native; else run_classic; fi
