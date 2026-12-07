#!/usr/bin/env bash
# Films the flat game: gamescope's PipeWire stream (the node "gamescope", Video/Source) from the moment it appears
# until it ends, encoded on the GPU (nvh264enc) into a Matroska file, which survives the stream's abrupt end. The
# harness's VR runs show nothing in gamescope; the flat game (tools/measure-fight.sh FLAT=1) draws its own window
# there. Writes <out>.mkv and <out>.start (the CLOCK_MONOTONIC second the recording began, for cutting at a hand
# script's marks: under Proton the marks' ticks are CLOCK_MONOTONIC in 100 ns).
#
#   tools/release/flat-record.sh <out> [wait seconds]     waits up to that long (300) for the stream
# A recording that ends within 15 s is taken again from the next stream (2026-12-06 20:50: the first node of a run
# ended after 2 s - gst got EOS - and the film was 4 KB; the run's lasting node came 2 s later), at most three times.
set -uo pipefail
out="${1:?usage: $0 <out> [wait seconds]}"; wait_max="${2:-300}"
for attempt in 1 2 3; do
	serial=""
	for ((t = 0; t < wait_max; t++)); do
		serial="$(pw-cli ls Node 2>/dev/null | awk -F'"' -v prev="${serial_before:-}" '/object.serial/ {s = $2} /node.name = "gamescope"/ && s != prev {print s; exit}')"
		[[ -n "$serial" ]] && break
		sleep 1
	done
	[[ -n "$serial" ]] || { echo "flat-record: no gamescope stream in $wait_max s"; exit 3; }
	python3 -c 'import time; print(f"{time.monotonic():.3f}")' > "$out.start"
	echo "flat-record: recording node $serial from $(date +%H:%M:%S)"; began=$(date +%s)
	gst-launch-1.0 -e pipewiresrc target-object="$serial" do-timestamp=true always-copy=true \
		! videoconvert ! video/x-raw,format=NV12 ! nvh264enc preset=hq bitrate=24000 ! h264parse ! matroskamux \
		! filesink location="$out.mkv" > "$out.gst.log" 2>&1 &
	gst=$!
	# The stream's end: when the node is gone, gst-launch is asked to finish the file (an interrupt with -e is an EOS).
	while kill -0 "$gst" 2>/dev/null; do
		pw-cli ls Node 2>/dev/null | grep -q 'node.name = "gamescope"' || { sleep 2; kill -INT "$gst" 2>/dev/null; break; }
		sleep 1
	done
	for ((t = 0; t < 20; t++)); do kill -0 "$gst" 2>/dev/null || break; sleep 1; done
	kill -0 "$gst" 2>/dev/null && kill -TERM "$gst"
	wait "$gst" 2>/dev/null
	echo "flat-record: ended $(date +%H:%M:%S), $(du -h "$out.mkv" | cut -f1)"
	seconds=$(( $(date +%s) - began )); serial_before=$serial
	(( seconds >= 15 )) && break
	echo "flat-record: that stream lasted $seconds s - waiting for the next one (attempt $attempt)"
done
