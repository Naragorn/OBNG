#!/usr/bin/env bash
# One run of OBVR's harness without OBNG: the scenario driven by ../OBVR's runner (headless), its artifacts under
# artifacts/shadow like a run of tools/shadow-run.sh, and no look at OBNG.log - for the side "OBVR alone" of a
# comparison (tools/measure-fight.sh ALONE=1 moves OBNG.dll out for the run and calls this).
#   tools/obvr-alone-run.sh <scenario> [runner args...]
set -uo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
obvr="${OBNG_OBVR_DIR:-$root/../OBVR}"
scenario="$(readlink -f "${1:?usage: $0 <scenario> [runner args...]}")"; shift
[[ -f "$scenario" ]] || { echo "no scenario at $scenario" >&2; exit 2; }
[[ -f "$obvr/tools/hand-script-run.py" ]] || { echo "no OBVR harness at $obvr" >&2; exit 2; }
"$root/tools/game-running.sh" && { echo "Oblivion is already running - not started" >&2; exit 3; }
# The machine's load beside the run, as tools/shadow-run.sh keeps it: every 10 s the load average and the six busiest
# processes, machine-load.txt in the run's folder (tools/foreign-load.py reads it).
load_log="$(mktemp)"
( "$root/tools/machine-speed.sh"
while true; do
	printf '%s load %s | %s\n' "$(date +%H:%M:%S)" "$(cut -d' ' -f1-3 /proc/loadavg)" \
		"$(ps -eo pcpu,comm --sort=-pcpu --no-headers | head -6 | awk '{printf "%s %s; ", $1, $2}')"
	sleep 10
done ) > "$load_log" 2>/dev/null &
load_pid=$!
trap 'kill "$load_pid" 2>/dev/null; rm -f "$load_log"' EXIT
( cd "$obvr" && python3 tools/hand-script-run.py "$scenario" --headless --artifact-root "$root/artifacts/shadow" "$@" )
harness=$?
kill "$load_pid" 2>/dev/null
run_dir="$(ls -dt "$root/artifacts/shadow"/*/* 2>/dev/null | head -1)"
[[ -n "$run_dir" ]] && cp "$load_log" "$run_dir/machine-load.txt"
exit "$harness"
