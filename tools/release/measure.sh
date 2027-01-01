#!/usr/bin/env bash
# The release's measuring runs: each place once without OBNG ("alone": OBVR renders its two passes) and once with
# the deployed OBNG.dll and the routes as played, at 90 Hz with the Windows mod list and the Windows game's
# Oblivion.ini values (tools/measure-fight.sh). Exclusive runs: announce BUSY before, FREE after.
#   tools/release/measure.sh <round> [place ...]      places: harbour market ride flight waterfront gold fight sutch watersedge
#                                                     waterfront-spot skingrad bravil bravil-open bravil-flight (default: the first three)
#   SIDES="alone obng"     which sides (both)
#   RECORD=<seconds>       film runs instead (RECORD_EVERY, RECORD_WIDTH as in measure-fight.sh); named film-...
#   FLAT=1                 the flat game (measure-fight.sh FLAT=1: the game's own window at 2560x1440, uncapped,
#                          MangoHud's frame log); named flat-...
#   WATCH=0                without the hitch watch. A VR measuring run with OBNG has it on (Nadi 2026-12-15):
#                          [Probe] HitchWatch=30 HitchWatchFrom=3 ScriptRuns=8 samples the main thread's stack in
#                          every step from 3 ms on and writes the steps over 30 ms, so a rare long step (the update
#                          of 60 ms in 2 of 16 flights that day) names its code when it comes again. Its cost is
#                          inside the spread between flights: 88.5 - 88.7 fps with it, 88.6 - 88.8 without, the
#                          flight round the Imperial City. Not in film runs, not in the flat game, and the side
#                          without OBNG has no watch to turn on. tools/release/hitches.py <run> reads it.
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
	# Three places players named when they saw no gain (Nexus comments, 2026-12-19), standing as the market:
	sutch) export SCENARIO=tools/hand-scripts/obng-profile-fort-sutch.txt SAVE=OBVRHarnessMOO ;;
	watersedge) export SCENARIO=tools/hand-scripts/obng-profile-waters-edge.txt SAVE=OBVRHarnessMOO ;;
	waterfront-spot) export SCENARIO=tools/hand-scripts/obng-profile-ic-waterfront-spot.txt SAVE=OBVRHarnessMOO ;;
	skingrad) export SCENARIO=tools/hand-scripts/obng-profile-skingrad-outskirts.txt SAVE=OBVRHarnessMOO ;;  # Better Cities' outskirts
	# Bravil's south gate with Better Cities, the city closed and with Open Bravil on (a player's place, 2027-01-01):
	bravil) export SCENARIO=tools/hand-scripts/obng-profile-bravil-south.txt SAVE=OBVRHarnessMOO ;;
	bravil-open) export SCENARIO=tools/hand-scripts/obng-profile-bravil-south-open.txt SAVE=OBVRHarnessMOO ;;
	ride) export SCENARIO=tools/hand-scripts/obng-profile-ride-anvil.txt SAVE=OBVRHarnessMOO ;;
	flight)  # the flight without a mark inside its 90 s (make-flight-script.py --quiet); the flat game's pitch scale is its own
		export SCENARIO=tools/hand-scripts/obng-profile-ic-flight-quiet.txt SAVE=OBVRHarnessMOO
		[[ -n "${FLAT:-}" ]] && export SCENARIO=tools/hand-scripts/obng-profile-ic-flightflat-quiet.txt ;;
	waterfront)  # a flight over every building of the Waterfront with Better Cities (make-town-flight.py); the hour is
		# set, so run it with OBNG_WITHOUT_PLUGINS="Basic Primary Needs.esp"; tools/release/flight-path.py says
		# whether a run stayed on the route
		export SCENARIO=tools/hand-scripts/obng-profile-ic-waterfront-quiet.txt SAVE=OBVRHarnessMOO ;;
	bravil-flight)  # a flight over Bravil and every building of it with Better Cities and Open Bravil on; the hour is set,
		# so without Basic Primary Needs too
		export SCENARIO=tools/hand-scripts/obng-profile-bravil-flight-quiet.txt SAVE=OBVRHarnessMOO ;;
	gold) export SCENARIO=tools/hand-scripts/obng-profile-gold-road-single-dreamair.txt SAVE=OBVRHarnessMOO ;;
	fight) export SCENARIO=tools/hand-scripts/obng-profile-prison-fight-hold.txt SAVE=OBNGPrisonFight ;;
	film-*) export SCENARIO="tools/hand-scripts/obng-release-$place.txt" SAVE="${FILM_SAVE:-OBVRHarnessMOO}" ;;
	*) echo "no place $place" >&2; exit 2 ;;
	esac
	# The stretch a VR run must have in its capture from its first frame on (the flights begin at their first mark).
	covers=""
	case "$place" in flight) covers="flight leg-5" ;; waterfront | bravil-flight) covers="flight flight-end" ;; film-*) covers="film" ;; esac
	for side in ${SIDES:-alone obng}; do
		name="$kind-$place-$side-$round"
		# Where the stretch begins at the first mark, the capture has to begin before it. The scripts time it for the
		# game without OBNG and hit the mark within a second (0.3 s late to 1.9 s early); with OBNG the game reaches
		# the script some 3 s sooner and the capture's start does not move with it (tools/measure-fight.sh
		# CAPTURE_EARLIER). So 2 s sooner without OBNG, 5 s sooner with it.
		unset CAPTURE_EARLIER
		if [[ -n "$covers" && -z "${FLAT:-}" ]]; then export CAPTURE_EARLIER=2; [[ $side == obng ]] && export CAPTURE_EARLIER=5; fi
		if [[ $side == alone ]]; then
			out="$(ALONE=1 tools/measure-fight.sh "$name")"
		else
			watch=(); [[ $kind == release && "${WATCH:-1}" != 0 ]] && watch=(Probe.HitchWatch=30 Probe.HitchWatchFrom=3 Probe.ScriptRuns=8)
			out="$(tools/measure-fight.sh "$name" "${watch[@]}")"
		fi
		echo "$out" | grep '^measure:'
		# A run measure-fight.sh refused (no Steam client, no free machine) has no folder: its last line is the
		# reason. It is no run for runs.txt, and the next one would be refused the same way (2026-12-15: six
		# refusals went into runs.txt as runs).
		[[ -d "$(echo "$out" | tail -1)" ]] || { echo "$name: no run - stopped"; exit 4; }
		echo "$name $(echo "$out" | tail -1)" | tee -a artifacts/release/runs.txt
		town=""; case "$place" in waterfront) town=waterfront ;; bravil-flight) town=bravil ;; esac
		[[ -n "$town" ]] && python3 tools/release/flight-path.py "$(echo "$out" | tail -1)" --town "$town" | tail -1
		if [[ $side == obng && $kind == release && "${WATCH:-1}" != 0 ]]; then
			python3 tools/release/hitches.py "$(echo "$out" | tail -1)" --from "${covers%% *}" --to "${covers##* }" --summary | grep '^== ' | sed 's/; samples.*//; s/^== /watch: /'
		fi
		if [[ -n "$covers" && -z "${FLAT:-}" ]]; then python3 tools/release/beats.py "$(echo "$out" | tail -1)" --covers $covers || failed=1; fi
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
