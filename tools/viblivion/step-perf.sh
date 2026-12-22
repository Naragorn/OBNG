#!/usr/bin/env bash
# Beside a combat-run.sh run: count the game's work per step from a mark of its hand script on. Needs no root.
# Fixed periods, so a sample is a known amount: main thread 1M cycles or instructions, 5k demand loads from memory,
# every thread 2M cycles with its CPU. The clock is Wine's QueryPerformanceCounter (-k raw). procs.txt holds
# the CPU milliseconds of every process each 100 ms: a burst beside the game evicts its L3 data.
set -uo pipefail
cd "$(dirname "$0")/../.."
out="${1:?output folder}"; seconds="${2:-35}"; mark="${3:-return50}"
mkdir -p "$out"
pid=""; log=""
for _ in $(seq 1 7200); do
    pid="$(tools/machine-busy.py | awk '$1=="oblivion"{print $2; exit}')"
    if [[ -n "$pid" ]]; then
        log="$(readlink "/proc/$pid/cwd")/OBVR.log"
        [[ -f "$log" ]] && break
    fi
    sleep 0.5
done
[[ -f "$log" ]] || { echo "no game"; exit 2; }
echo "game $pid, $log"
sleep 20
until grep -q "HandScript: mark $mark " "$log"; do
    [[ -d "/proc/$pid" ]] || { echo "the game ended before $mark"; exit 3; }
    sleep 0.2
done
for t in /proc/"$pid"/task/*; do echo "${t##*/} $(cat "$t/comm")"; done > "$out/threads.txt"
python3 -B tools/viblivion/beside.py "$out/procs.txt" "$seconds" &
perf record -q -t "$pid" -k raw -T --sample-cpu -e cpu/cpu-cycles,period=1000000/u -e cpu/instructions,period=1000000/u \
    -e cpu/ls_dmnd_fills_from_sys.dram_io_near,period=5000/u -o "$out/main.data" -- sleep "$seconds" 2> "$out/main.err" &
perf record -q -p "$pid" -k raw -T --sample-cpu -e cpu/cpu-cycles,period=2000000/u -o "$out/all.data" -- sleep "$seconds" \
    2> "$out/all.err"
wait
ls -la "$out"
