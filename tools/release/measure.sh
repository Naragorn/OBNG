#!/usr/bin/env bash
# The release's measuring runs: each place once without OBNG ("alone": OBVR renders its two passes) and once with
# the deployed OBNG.dll and the routes as played, at 90 Hz with the Windows mod list and the Windows game's
# Oblivion.ini values (tools/measure-fight.sh). Exclusive runs: announce BUSY before, FREE after.
#   tools/release/measure.sh <round> [place ...]      places: harbour market ride flight waterfront gold fight (default: the first three)
#   SIDES="alone obng"     which sides (both)
#   RECORD=<seconds>       film runs instead (RECORD_EVERY, RECORD_WIDTH as in measure-fight.sh); named film-...
#   FLAT=1                 the flat game (measure-fight.sh FLAT=1: the game's own window at 2560x1440, uncapped,
#                          MangoHud's frame log); named flat-...
# The runs are named release-<place>-<side>-<round> (flat-..., film-...); their folders are listed in
# artifacts/release/runs.txt.
cd "$(dirname "$0")/../.." || exit 2
round="${1:?usage: $0 <round> [place ...]}"; shift
places=("$@"); [[ ${#places[@]} -eq 0 ]] && places=(harbour market ride)
export HZ=90 TIMEOUT=600
kind=release; [[ -n "${RECORD:-}" ]] && kind=film; [[ -n "${FLAT:-}" ]] && kind=flat
for place in "${places[@]}"; do
	case "$place" in
	harbour) export SCENARIO=tools/hand-scripts/obng-profile-anvil-harbour.txt SAVE=OBNGAnvilHarbourNadi ;;
	market) export SCENARIO=tools/hand-scripts/obng-profile-market.txt SAVE=OBVRHarnessMOO ;;
	ride) export SCENARIO=tools/hand-scripts/obng-profile-ride-anvil.txt SAVE=OBVRHarnessMOO ;;
	flight)  # the flight without a mark inside its 90 s (make-flight-script.py --quiet); the flat game's pitch scale is its own
		export SCENARIO=tools/hand-scripts/obng-profile-ic-flight-quiet.txt SAVE=OBVRHarnessMOO
		[[ -n "${FLAT:-}" ]] && export SCENARIO=tools/hand-scripts/obng-profile-ic-flightflat-quiet.txt ;;
	waterfront)  # a flight over every building of the Waterfront with Better Cities (make-town-flight.py); the hour is
		# set, so run it with OBNG_WITHOUT_PLUGINS="Basic Primary Needs.esp"; tools/release/flight-path.py says
		# whether a run stayed on the route
		export SCENARIO=tools/hand-scripts/obng-profile-ic-waterfront-quiet.txt SAVE=OBVRHarnessMOO ;;
	gold) export SCENARIO=tools/hand-scripts/obng-profile-gold-road-single-dreamair.txt SAVE=OBVRHarnessMOO ;;
	fight) export SCENARIO=tools/hand-scripts/obng-profile-prison-fight-hold.txt SAVE=OBNGPrisonFight ;;
	film-*) export SCENARIO="tools/hand-scripts/obng-release-$place.txt" SAVE="${FILM_SAVE:-OBVRHarnessMOO}" ;;
	*) echo "no place $place" >&2; exit 2 ;;
	esac
	for side in ${SIDES:-alone obng}; do
		name="$kind-$place-$side-$round"
		if [[ $side == alone ]]; then
			out="$(ALONE=1 tools/measure-fight.sh "$name")"
		else
			out="$(tools/measure-fight.sh "$name")"
		fi
		echo "$out" | grep '^measure:'
		# A run measure-fight.sh refused (no Steam client, no free machine) has no folder: its last line is the
		# reason. It is no run for runs.txt, and the next one would be refused the same way (2026-12-15: six
		# refusals went into runs.txt as runs).
		[[ -d "$(echo "$out" | tail -1)" ]] || { echo "$name: no run - stopped"; exit 4; }
		echo "$name $(echo "$out" | tail -1)" | tee -a artifacts/release/runs.txt
		[[ $place == waterfront ]] && python3 tools/release/flight-path.py "$(echo "$out" | tail -1)" --town waterfront | tail -1
		# A failed run must not count as a done step. The flat game has no headset, so its runs always fail the
		# stand-in headset check: there only another problem in the summary counts.
		if ! echo "$out" | grep -q '^measure: .* exit 0,'; then
			dir="$(echo "$out" | tail -1)"
			others="$(awk '/^Problems:/{p=1;next} /^Notes:/{p=0} p&&/^- /' "$dir/summary.md" 2>/dev/null | grep -vc "stand-in's headset is not the one asked for")"
			[[ -n "${FLAT:-}" && -f "$dir/summary.md" && "$others" == 0 ]] || failed=1
		fi
	done
done
echo "release runs done $(date +%H:%M:%S)"
exit "${failed:-0}"
