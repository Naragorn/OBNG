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
cd "$obvr" && exec python3 tools/hand-script-run.py "$scenario" --headless --artifact-root "$root/artifacts/shadow" "$@"
