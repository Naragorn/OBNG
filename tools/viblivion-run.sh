#!/usr/bin/env bash
# Runs the local build of Viblivion (../viblivion, build/linux/Oblivion) by itself for a measurement against the flat
# game: its own INI, saves and plugin list under ~/.local/share/viblivion-run, the game's Data read only, no network,
# nothing else of the home folder visible (bubblewrap), in gamescope's headless backend at 2560x1440.
#
#   python3 tools/run-with-windows-mods.py -- tools/viblivion-run.sh <name> <seconds in the world> <console lines> [Section:Key=Value ...]
#
# The console lines are Viblivion's own harness format, "seconds:command;seconds:command" from the arrival in the world.
# GDB_AT="60 70": run under gdb, which stops the game that many seconds after its start and writes every thread's
# stack to gdb.txt - for a hang; the run ends after the last one.
#
# The run goes to artifacts/viblivion/<name>/: Harness.log, FPSFrames.csv (every frame), FPSUnlock.log, the pictures.
set -uo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
name="${1:?name}"; seconds="${2:?seconds}"; console="${3:?console lines}"; shift 3
save="${SAVE:-OBVRHarnessMOO}"
build="${VIBLIVION_BUILD:-$(realpath "$root/../viblivion")/build/linux}"  # VIBLIVION_BUILD: another checkout's
game="$HOME/.local/share/Steam/steamapps/common/Oblivion"
prefix="$HOME/.local/share/Steam/steamapps/compatdata/22330/pfx/drive_c/users/steamuser"
saves="${OBNG_SAVES:-/run/media/nadi/Programs/Users/Nadi/Documents/My Games/Oblivion/Saves}"
run="$HOME/.local/share/viblivion-run"
out="$root/artifacts/viblivion/$name"
rm -rf "${run:?}/bin"; mkdir -p "$run/bin" "$run/home" "$run/user/Local/Oblivion" "$run/user/My Games/Oblivion/Saves" "$out"
cp "${VIBLIVION_EXE:-$build/Oblivion}" "$run/bin/Oblivion"
cp -R "$build/VkShaders" "$build/Glyphs" "$run/bin/"
cp "$game/Oblivion_default.ini" "$run/bin/"
ln -s "$game/Data" "$run/bin/Data"
cp "${VIBLIVION_PLUGINS:-$prefix/AppData/Local/Oblivion/Plugins.txt}" "$run/user/Local/Oblivion/Plugins.txt" || exit 2
rm -f "$run/user/My Games/Oblivion/Saves/"*
cp "$saves/$save.ess" "$run/user/My Games/Oblivion/Saves/"  # not the .obse: its arrays and strings belong to plugins this engine does not load
ini="$run/user/My Games/Oblivion/Oblivion.ini"
cp "$prefix/Documents/My Games/Oblivion/Oblivion.ini" "$ini"
played=$(python3 "$root/tools/as-played-game-ini.py") || exit 2
read -r -a settings <<< "$played"
python3 -I - "$ini" "$save" "$seconds" "$console" "$@" "${settings[@]}" <<'PY' || exit 2
import sys
path, save, seconds, console, *more = sys.argv[1:]
keys = [("General", "SIntroSequence", ""), ("General", "SMainMenuMovieIntro", ""), ("General", "sHarnessLoadSave", save),
        ("General", "fHarnessQuitAfter", seconds), ("General", "bHarnessAlwaysActive", "1"), ("General", "bFPSLog", "1"),
        ("General", "bFPSLogFrames", "1"), ("General", "bHarnessGodMode", "1"), ("General", "sHarnessConsole", console),
        ("General", "bHarnessConsoleLog", "1"), ("Display", "bFull Screen", "0"), ("Display", "iSize W", "2560"),
        ("Display", "iSize H", "1440"), ("Display", "iPresentInterval", "0"), ("Display", "iMaxFPS", "0"),
        ("Display", "bNativeResolution", "0"), ("Display", "bDoSpecularPass", "1")]
keys += [(s, *rest.split("=", 1)) for s, rest in (m.split(":", 1) for m in more)]
lines = open(path, "rb").read().decode("latin-1").replace("\r\n", "\n").split("\n")
for section, key, value in keys:
    inside = at = None
    for i, line in enumerate(lines):
        if line.strip().startswith("["):
            inside = line.strip().lower() == f"[{section.lower()}]"
            at = i if inside else at
        elif inside and line.split("=", 1)[0].strip().lower() == key.lower():
            lines[i] = f"{key}={value}"
            break
    else:
        lines.insert(at + 1, f"{key}={value}") if at is not None else lines.extend([f"[{section}]", f"{key}={value}"])
open(path, "wb").write("\r\n".join(lines).encode("latin-1"))
PY
cd "$run/bin" || exit 2
game_cmd=(./Oblivion)
# PERF=1: the whole run under perf, left as bin/perf.data in the run folder (perf report --sort symbol).
if [[ "${PERF:-}" == stack ]]; then
    game_cmd=(perf record -F 399 -e cycles:u --user-callchains --call-graph dwarf,8192 -o perf.data ./Oblivion)
elif [[ -n "${PERF:-}" ]]; then
    game_cmd=(perf record -F 999 -e cycles:u -o perf.data ./Oblivion)
fi
if [[ -n "${GDB_AT:-}" ]]; then
	cat > "$run/bin/stops.sh" <<STOPS
#!/bin/bash
last=0
for t in ${GDB_AT}; do sleep \$((t - last)); last=\$t; kill -INT "\$(pgrep -x Oblivion | head -1)"; done
STOPS
	{
		echo "set pagination off"; echo "set confirm off"; echo "set debuginfod enabled off"; echo "handle SIGPIPE SIGUSR1 nostop noprint pass"
		echo "shell bash ./stops.sh > /dev/null 2>&1 &"; echo "run > game-out.txt 2>&1"
		for t in ${GDB_AT}; do printf 'echo \\n=== stop at %s s\\n\n' "$t"; echo "thread 1"; echo "bt full 14"; echo "thread apply all bt 12"; echo "continue"; done
		echo "kill"
	} > "$run/bin/stops.gdb"
	game_cmd=(gdb -batch -x stops.gdb ./Oblivion)
fi
launch=(gamescope --backend headless -W 2560 -H 1440 -w 2560 -h 1440 -r 1000 -- \
	bwrap --ro-bind / / --dev-bind /dev /dev --proc /proc --bind /tmp /tmp --tmpfs "$HOME" --ro-bind "$game" "$game" \
	--bind "$run" "$run" --unshare-net --die-with-parent --chdir "$run/bin" --setenv HOME "$run/home" \
	--setenv XDG_DATA_HOME "$run/home/.local/share" --setenv VIBLIVION_USER_DIR "$run/user")
# HEADSET=1: for a real headset (tools/viblivion/headset.sh). The window opens on the desktop, and the game sees the
# network, the session's sockets and the home folder - read only but for Steam's own folder, where the VR runtime's
# client writes - so that the client can reach its server. The game folder stays read only.
[[ -n "${HEADSET:-}" ]] && launch=(bwrap --ro-bind / / --dev-bind /dev /dev --proc /proc --bind /tmp /tmp \
	--bind "$XDG_RUNTIME_DIR" "$XDG_RUNTIME_DIR" --bind "$HOME/.local/share/Steam" "$HOME/.local/share/Steam" \
	--ro-bind "$game" "$game" --bind "$run" "$run" --die-with-parent --chdir "$run/bin" \
	--setenv VIBLIVION_USER_DIR "$run/user")
timeout "${LIMIT:-$((seconds + 240))}" "${launch[@]}" "${game_cmd[@]}" > "$out/stdout.log" 2>&1
status=$?
for f in RHI.log Harness.log FPSPhases.csv VkProfile.csv FPSFrames.csv FPSUnlock.log FPSSections.csv Warnings.txt crash.log; do [[ -f "$f" ]] && cp "$f" "$out/"; done
# bin is fresh for this run. The game can save its INI after taking the last picture.
find "$run/bin" "$run/user" -maxdepth 4 -type f \( -iname '*.bmp' -o -iname '*.png' \) \
    \( -path "$run/bin/HarnessShot_*" -o -newer "$ini" \) -exec cp {} "$out/" \;
cp "$ini" "$out/Oblivion.ini"
[[ -n "${GDB_AT:-}" ]] && cp "$out/stdout.log" "$out/gdb.txt"
echo "viblivion: $name exit $status, $(find "$out" -mindepth 1 -maxdepth 1 -printf '%f ')"
exit "$status"
